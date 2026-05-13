#include "advertiser.h"
#include <iostream>

const std::string AD_PATH = "/org/bluez/example/advertisement0";

AncsAdvertiser::AncsAdvertiser(const std::string& adapter_path) 
    : adapter_path_(adapter_path) {
    
    connection_ = sdbus::createSystemBusConnection();
    
    object_ = sdbus::createObject(*connection_, AD_PATH);
    
    auto type_getter = []() { return "peripheral"; };
    object_->registerProperty("Type").onInterface("org.bluez.LEAdvertisement1").withGetter(type_getter);
    
    auto name_getter = []() { return "ANCS Linux Mirror"; };
    object_->registerProperty("LocalName").onInterface("org.bluez.LEAdvertisement1").withGetter(name_getter);
    
    auto solicit_getter = []() { return std::vector<std::string>{"7905f431-b5ce-4e99-a40f-4b1e122d00d0"}; };
    object_->registerProperty("SolicitUUIDs").onInterface("org.bluez.LEAdvertisement1").withGetter(solicit_getter);
    
    auto includes_getter = []() { return std::vector<std::string>{"tx-power"}; };
    object_->registerProperty("Includes").onInterface("org.bluez.LEAdvertisement1").withGetter(includes_getter);
    
    auto release_method = []() {
        std::cout << "Advertisement released by BlueZ\n";
    };
    object_->registerMethod("Release").onInterface("org.bluez.LEAdvertisement1").implementedAs(release_method);
    
    object_->finishRegistration();
    
    adapter_proxy_ = sdbus::createProxy(*connection_, "org.bluez", adapter_path_);
}

AncsAdvertiser::~AncsAdvertiser() {
    stop();
}

void AncsAdvertiser::start() {
    connection_->enterEventLoopAsync();
    try {
        adapter_proxy_->callMethod("RegisterAdvertisement")
            .onInterface("org.bluez.LEAdvertisingManager1")
            .withArguments(sdbus::ObjectPath(AD_PATH), std::map<std::string, sdbus::Variant>{});
        std::cout << "Native D-Bus Advertisement registered successfully.\n";
    } catch(const sdbus::Error& e) {
        std::cerr << "Failed to register native advertisement: " << e.what() << "\n";
    }
}

void AncsAdvertiser::stop() {
    try {
        adapter_proxy_->callMethod("UnregisterAdvertisement")
            .onInterface("org.bluez.LEAdvertisingManager1")
            .withArguments(sdbus::ObjectPath(AD_PATH));
        std::cout << "Native D-Bus Advertisement unregistered.\n";
    } catch(...) {}
    connection_->leaveEventLoop();
}
