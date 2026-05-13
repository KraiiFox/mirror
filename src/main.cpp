#include "advertiser.h"
#include <chrono>
#include <iostream>
#include <libnotify/notify.h>
#include <mutex>
#include <simpleble/SimpleBLE.h>
#include <string>
#include <thread>
#include <vector>

const std::string ANCS_SERVICE_UUID = "7905f431-b5ce-4e99-a40f-4b1e122d00d0";
const std::string ANCS_NOTIFICATION_SOURCE_UUID =
    "9fbf120d-6301-42d9-8c58-25e699a21dbd";
const std::string ANCS_CONTROL_POINT_UUID =
    "69d1d8f3-45e1-49a8-9821-9bbdfdaad9d9";
const std::string ANCS_DATA_SOURCE_UUID =
    "22eac6e9-24d6-4bb5-be44-b36ace7c7bfb";

std::mutex data_mutex;
std::string data_buffer;
uint32_t expected_uid = 0;

std::string get_icon_for_app(const std::string &app_id) {
  if (app_id == "com.apple.MobileSMS")
    return "message-new";
  if (app_id == "com.apple.mobilemail")
    return "mail-unread";
  if (app_id == "com.apple.mobilecal")
    return "x-office-calendar";
  if (app_id == "com.apple.camera")
    return "camera-photo";
  if (app_id == "com.apple.reminders")
    return "view-list-symbolic";
  if (app_id == "com.apple.mobilephone")
    return "call-start";
  if (app_id.find("whatsapp") != std::string::npos)
    return "whatsapp";
  if (app_id.find("instagram") != std::string::npos)
    return "camera-photo";
  if (app_id.find("snapchat") != std::string::npos)
    return "snapchat";
  if (app_id.find("discord") != std::string::npos)
    return "discord";
  return "dialog-information";
}

void show_notification(const std::string &title, const std::string &message,
                       const std::string &icon) {
  NotifyNotification *n =
      notify_notification_new(title.c_str(), message.c_str(), icon.c_str());
  notify_notification_show(n, nullptr);
  g_object_unref(G_OBJECT(n));
}

void parse_data_buffer() {
  if (data_buffer.size() < 5)
    return;

  uint8_t command_id = data_buffer[0];
  if (command_id != 0)
    return;

  uint32_t uid = (static_cast<uint8_t>(data_buffer[1]) << 0) |
                 (static_cast<uint8_t>(data_buffer[2]) << 8) |
                 (static_cast<uint8_t>(data_buffer[3]) << 16) |
                 (static_cast<uint8_t>(data_buffer[4]) << 24);

  size_t offset = 5;
  std::string title = "New Notification";
  std::string message = "";
  std::string app_id = "";

  while (offset + 3 <= data_buffer.size()) {
    uint8_t attr_id = data_buffer[offset];
    uint16_t attr_len = (static_cast<uint8_t>(data_buffer[offset + 1]) << 0) |
                        (static_cast<uint8_t>(data_buffer[offset + 2]) << 8);

    if (offset + 3 + attr_len > data_buffer.size()) {
      // Wait for more chunks
      return;
    }

    std::string attr_data = data_buffer.substr(offset + 3, attr_len);
    if (attr_id == 0) { // AppIdentifier
      app_id = attr_data;
    } else if (attr_id == 1) { // Title
      title = attr_data;
    } else if (attr_id == 3) { // Message
      message = attr_data;
    }

    offset += 3 + attr_len;
  }

  std::string icon = get_icon_for_app(app_id);

  std::cout << "\n========================================\n";
  std::cout << "NOTIFICATION RECEIVED!\n";
  std::cout << "App: " << app_id << "\n";
  std::cout << "Title: " << title << "\n";
  std::cout << "Message: " << message << "\n";
  std::cout << "========================================\n\n";
  show_notification(title, message, icon);

  data_buffer.clear();
}

int main(int argc, char *argv[]) {
  if (!notify_init("ANCS Mirror")) {
    std::cerr << "Failed to initialize libnotify!\n";
    return 1;
  }

  auto adapters = SimpleBLE::Adapter::get_adapters();
  if (adapters.empty())
    return 1;
  auto adapter = adapters[0];

  std::cout << "Starting native D-Bus advertisement on /org/bluez/"
            << adapter.identifier() << "...\n";
  AncsAdvertiser advertiser("/org/bluez/" + adapter.identifier());
  advertiser.start();

  std::vector<SimpleBLE::Peripheral> peripherals =
      adapter.get_paired_peripherals();

  while (peripherals.empty()) {
    std::cout << "\nNo paired devices found.\n";
    std::cout << "Please go to your iPhone's Bluetooth settings and pair with "
                 "this computer.\n";
    std::cout << "Press Enter once you have paired to check again...";
    std::cin.get();
    peripherals = adapter.get_paired_peripherals();
  }

  SimpleBLE::Peripheral target_phone;

  if (peripherals.size() == 1) {
    target_phone = peripherals[0];
    std::cout << "Auto-selecting only paired device: "
              << target_phone.identifier() << " (" << target_phone.address()
              << ")\n";
  } else {
    std::cout << "\nSelect a device to connect to:\n";
    for (size_t i = 0; i < peripherals.size(); ++i) {
      std::cout << "[" << i + 1 << "] " << peripherals[i].identifier() << " ("
                << peripherals[i].address() << ")\n";
    }

    int choice = 0;
    while (true) {
      std::cout << "Enter device number: ";
      if (std::cin >> choice && choice >= 1 && choice <= peripherals.size()) {
        break;
      }
      std::cout << "Invalid choice. Please try again.\n";
      std::cin.clear();
      std::cin.ignore(10000, '\n');
    }
    target_phone = peripherals[choice - 1];
  }

  std::cout << "Connecting to " << target_phone.identifier() << "...\n";

  try {
    target_phone.connect();
    std::cout << "Successfully connected!\n";

    std::cout << "Subscribing to Data Source...\n";
    target_phone.notify(ANCS_SERVICE_UUID, ANCS_DATA_SOURCE_UUID,
                        [](SimpleBLE::ByteArray data) {
                          std::lock_guard<std::mutex> lock(data_mutex);
                          for (size_t i = 0; i < data.size(); i++) {
                            data_buffer += data[i];
                          }
                          parse_data_buffer();
                        });

    std::cout << "Subscribing to Notification Source...\n";
    target_phone.notify(
        ANCS_SERVICE_UUID, ANCS_NOTIFICATION_SOURCE_UUID,
        [&target_phone](SimpleBLE::ByteArray data) {
          if (data.size() < 8)
            return;

          uint8_t eventID = data[0];
          uint32_t uid = (static_cast<uint8_t>(data[4]) << 0) |
                         (static_cast<uint8_t>(data[5]) << 8) |
                         (static_cast<uint8_t>(data[6]) << 16) |
                         (static_cast<uint8_t>(data[7]) << 24);

          if (eventID == 0) { // Event Added
            std::lock_guard<std::mutex> lock(data_mutex);
            data_buffer.clear();
            expected_uid = uid;

            std::string request;
            request += (char)0x00; // CommandID
            request += data[4];    // UID 0
            request += data[5];    // UID 1
            request += data[6];    // UID 2
            request += data[7];    // UID 3
            request += (char)0x00; // Attr 0 (AppIdentifier)
            request += (char)0x01; // Attr 1 (Title)
            request += (char)0xFF;
            request += (char)0x00; // Max length 255
            request += (char)0x03; // Attr 3 (Message)
            request += (char)0xFF;
            request += (char)0x00; // Max length 255

            try {
              target_phone.write_request(ANCS_SERVICE_UUID,
                                         ANCS_CONTROL_POINT_UUID, request);
            } catch (const std::exception &e) {
              std::cerr << "Failed to request attributes: " << e.what() << "\n";
            }
          }
        });

    std::cout << "Listening for notifications. Send a test notification to "
                 "your iPhone!\n";
    while (true) {
      std::this_thread::sleep_for(std::chrono::seconds(1));
    }

  } catch (const std::exception &e) {
    std::cerr << "Exception: " << e.what() << "\n";
  }

  notify_uninit();
  return 0;
}
