#include <iostream>
#include "advertiser.h"
#include <simpleble/SimpleBLE.h>
#include <libnotify/notify.h>
#include <gtk/gtk.h>
#include <vector>
#include <string>
#include <thread>
#include <chrono>
#include <mutex>

const std::string ANCS_SERVICE_UUID = "7905f431-b5ce-4e99-a40f-4b1e122d00d0";
const std::string ANCS_NOTIFICATION_SOURCE_UUID = "9fbf120d-6301-42d9-8c58-25e699a21dbd";
const std::string ANCS_CONTROL_POINT_UUID = "69d1d8f3-45e1-49a8-9821-9bbdfdaad9d9";
const std::string ANCS_DATA_SOURCE_UUID = "22eac6e9-24d6-4bb5-be44-b36ace7c7bfb";

std::mutex data_mutex;
std::string data_buffer;
uint32_t expected_uid = 0;
SimpleBLE::Peripheral current_phone;

// GTK UI Widgets
GtkWidget* window;
GtkWidget* status_label;
GtkWidget* devices_listbox;
GtkWidget* notifications_listbox;

struct NotificationData {
    std::string title;
    std::string message;
    std::string app_id;
};

gboolean update_status_idle(gpointer data) {
    char* text = (char*)data;
    gtk_label_set_text(GTK_LABEL(status_label), text);
    g_free(text);
    return G_SOURCE_REMOVE;
}

void set_status(const std::string& text) {
    g_idle_add(update_status_idle, g_strdup(text.c_str()));
}

gboolean add_notification_ui_idle(gpointer data) {
    NotificationData* notif = (NotificationData*)data;
    
    GtkWidget* row = gtk_list_box_row_new();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_start(box, 10);
    gtk_widget_set_margin_end(box, 10);
    gtk_widget_set_margin_top(box, 5);
    gtk_widget_set_margin_bottom(box, 5);
    
    std::string title_str = "<b>" + notif->title + "</b> <span foreground='gray' size='small'>(" + notif->app_id + ")</span>";
    GtkWidget* title_label = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title_label), title_str.c_str());
    gtk_widget_set_halign(title_label, GTK_ALIGN_START);
    
    GtkWidget* msg_label = gtk_label_new(notif->message.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(msg_label), TRUE);
    gtk_widget_set_halign(msg_label, GTK_ALIGN_START);
    
    gtk_box_pack_start(GTK_BOX(box), title_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), msg_label, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(row), box);
    
    gtk_list_box_insert(GTK_LIST_BOX(notifications_listbox), row, 0); // insert at top
    gtk_widget_show_all(row);
    
    delete notif;
    return G_SOURCE_REMOVE;
}

std::string get_icon_for_app(const std::string& app_id) {
    if (app_id == "com.apple.MobileSMS") return "message-new";
    if (app_id == "com.apple.mobilemail") return "mail-unread";
    if (app_id == "com.apple.mobilecal") return "x-office-calendar";
    if (app_id == "com.apple.camera") return "camera-photo";
    if (app_id == "com.apple.reminders") return "view-list-symbolic";
    if (app_id == "com.apple.mobilephone") return "call-start";
    if (app_id.find("whatsapp") != std::string::npos) return "whatsapp";
    if (app_id.find("instagram") != std::string::npos) return "camera-photo";
    if (app_id.find("snapchat") != std::string::npos) return "snapchat";
    if (app_id.find("discord") != std::string::npos) return "discord";
    return "dialog-information";
}

void show_notification(const std::string& title, const std::string& message, const std::string& icon) {
    NotifyNotification* n = notify_notification_new(title.c_str(), message.c_str(), icon.c_str());
    notify_notification_show(n, nullptr);
    g_object_unref(G_OBJECT(n));
}

void parse_data_buffer() {
    if (data_buffer.size() < 5) return;
    
    uint8_t command_id = data_buffer[0];
    if (command_id != 0) return; 
    
    size_t offset = 5;
    std::string title = "New Notification";
    std::string message = "";
    std::string app_id = "";
    
    while (offset + 3 <= data_buffer.size()) {
        uint8_t attr_id = data_buffer[offset];
        uint16_t attr_len = (static_cast<uint8_t>(data_buffer[offset+1]) << 0) | 
                            (static_cast<uint8_t>(data_buffer[offset+2]) << 8);
                            
        if (offset + 3 + attr_len > data_buffer.size()) {
            return;
        }
        
        std::string attr_data = data_buffer.substr(offset + 3, attr_len);
        if (attr_id == 0) app_id = attr_data;
        else if (attr_id == 1) title = attr_data;
        else if (attr_id == 3) message = attr_data;
        
        offset += 3 + attr_len;
    }
    
    std::string icon = get_icon_for_app(app_id);
    show_notification(title, message, icon);
    
    NotificationData* nd = new NotificationData{title, message, app_id};
    g_idle_add(add_notification_ui_idle, nd);
    
    data_buffer.clear();
}

void on_device_connect(GtkWidget* widget, gpointer data) {
    SimpleBLE::Peripheral* phone_ptr = (SimpleBLE::Peripheral*)data;
    SimpleBLE::Peripheral phone = *phone_ptr;
    current_phone = phone; // Store globally to keep alive
    
    set_status("Connecting to " + phone.identifier() + "...");
    gtk_widget_set_sensitive(devices_listbox, FALSE);
    
    std::thread([phone]() mutable {
        try {
            phone.connect();
            set_status("Connected to " + phone.identifier() + "!");
            
            phone.notify(ANCS_SERVICE_UUID, ANCS_DATA_SOURCE_UUID, [](SimpleBLE::ByteArray data) {
                std::lock_guard<std::mutex> lock(data_mutex);
                for (size_t i = 0; i < data.size(); i++) {
                    data_buffer += data[i];
                }
                parse_data_buffer();
            });

            phone.notify(ANCS_SERVICE_UUID, ANCS_NOTIFICATION_SOURCE_UUID, [&phone](SimpleBLE::ByteArray data) {
                if (data.size() < 8) return;
                uint8_t eventID = data[0];
                if (eventID == 0) { // Event Added
                    std::lock_guard<std::mutex> lock(data_mutex);
                    data_buffer.clear();
                    std::string request;
                    request += (char)0x00; 
                    request += data[4]; request += data[5]; request += data[6]; request += data[7]; 
                    request += (char)0x00; 
                    request += (char)0x01; 
                    request += (char)0xFF; request += (char)0x00; 
                    request += (char)0x03; 
                    request += (char)0xFF; request += (char)0x00; 
                    
                    try {
                        phone.write_request(ANCS_SERVICE_UUID, ANCS_CONTROL_POINT_UUID, request);
                    } catch (...) {}
                }
            });
            
        } catch (const std::exception& e) {
            set_status(std::string("Connection failed: ") + e.what());
            g_idle_add([](gpointer) -> gboolean {
                gtk_widget_set_sensitive(devices_listbox, TRUE);
                return G_SOURCE_REMOVE;
            }, nullptr);
        }
    }).detach();
}

gboolean populate_devices_idle(gpointer data) {
    std::vector<SimpleBLE::Peripheral>* devices = (std::vector<SimpleBLE::Peripheral>*)data;
    
    // Clear listbox
    GList* children = gtk_container_get_children(GTK_CONTAINER(devices_listbox));
    for (GList* iter = children; iter != NULL; iter = g_list_next(iter)) {
        gtk_widget_destroy(GTK_WIDGET(iter->data));
    }
    g_list_free(children);
    
    if (devices->empty()) {
        set_status("No paired devices found. Pair from iPhone Settings.");
    } else {
        set_status("Select a device to connect to:");
    }
    
    for (auto& p : *devices) {
        GtkWidget* row = gtk_list_box_row_new();
        GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_set_margin_start(hbox, 10);
        gtk_widget_set_margin_end(hbox, 10);
        gtk_widget_set_margin_top(hbox, 5);
        gtk_widget_set_margin_bottom(hbox, 5);
        
        std::string label_text = p.identifier() + " (" + p.address() + ")";
        GtkWidget* label = gtk_label_new(label_text.c_str());
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        
        GtkWidget* btn = gtk_button_new_with_label("Connect");
        gtk_widget_set_halign(btn, GTK_ALIGN_END);
        gtk_box_pack_start(GTK_BOX(hbox), label, TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(hbox), btn, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(row), hbox);
        
        SimpleBLE::Peripheral* p_ptr = new SimpleBLE::Peripheral(p);
        g_signal_connect_data(btn, "clicked", G_CALLBACK(on_device_connect), p_ptr, (GClosureNotify)[](gpointer data, GClosure*){ delete (SimpleBLE::Peripheral*)data; }, (GConnectFlags)0);
        
        gtk_list_box_insert(GTK_LIST_BOX(devices_listbox), row, -1);
    }
    gtk_widget_show_all(devices_listbox);
    
    delete devices;
    return G_SOURCE_REMOVE;
}

void scan_devices(SimpleBLE::Adapter adapter) {
    set_status("Scanning for paired devices...");
    std::thread([adapter]() mutable {
        auto devices = new std::vector<SimpleBLE::Peripheral>(adapter.get_paired_peripherals());
        g_idle_add(populate_devices_idle, devices);
    }).detach();
}

static void activate(GtkApplication* app, gpointer user_data) {
    window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "ANCS Mirror");
    gtk_window_set_default_size(GTK_WINDOW(window), 450, 600);
    
    GtkWidget* header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_title(GTK_HEADER_BAR(header), "ANCS Mirror");
    gtk_window_set_titlebar(GTK_WINDOW(window), header);
    
    GtkWidget* main_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(main_vbox, 10);
    gtk_widget_set_margin_end(main_vbox, 10);
    gtk_widget_set_margin_top(main_vbox, 10);
    gtk_widget_set_margin_bottom(main_vbox, 10);
    gtk_container_add(GTK_CONTAINER(window), main_vbox);
    
    status_label = gtk_label_new("Initializing...");
    gtk_widget_set_halign(status_label, GTK_ALIGN_CENTER);
    
    // Devices frame
    GtkWidget* dev_frame = gtk_frame_new("Paired Devices");
    devices_listbox = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(devices_listbox), GTK_SELECTION_NONE);
    gtk_container_add(GTK_CONTAINER(dev_frame), devices_listbox);
    
    // Notifications frame
    GtkWidget* notif_frame = gtk_frame_new("Notifications");
    GtkWidget* scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scrolled, TRUE);
    notifications_listbox = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(notifications_listbox), GTK_SELECTION_NONE);
    gtk_container_add(GTK_CONTAINER(scrolled), notifications_listbox);
    gtk_container_add(GTK_CONTAINER(notif_frame), scrolled);
    
    gtk_box_pack_start(GTK_BOX(main_vbox), status_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(main_vbox), dev_frame, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(main_vbox), notif_frame, TRUE, TRUE, 0);
    
    gtk_widget_show_all(window);
    
    // Start BLE
    std::thread([]() {
        if (!notify_init("ANCS Mirror")) {
            std::cerr << "Failed to initialize libnotify!\n";
        }
        
        auto adapters = SimpleBLE::Adapter::get_adapters();
        if (adapters.empty()) {
            set_status("No Bluetooth adapter found.");
            return;
        }
        auto adapter = adapters[0];
        
        static AncsAdvertiser* advertiser = new AncsAdvertiser("/org/bluez/" + adapter.identifier());
        advertiser->start();
        
        scan_devices(adapter);
    }).detach();
}

int main(int argc, char** argv) {
    GtkApplication* app = gtk_application_new("com.kraii.ancsmirror", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    notify_uninit();
    return status;
}
