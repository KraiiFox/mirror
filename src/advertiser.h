#pragma once
#include <memory>
#include <string>
#include <sdbus-c++/sdbus-c++.h>

class AncsAdvertiser {
public:
    AncsAdvertiser(const std::string& adapter_path);
    ~AncsAdvertiser();
    void start();
    void stop();

private:
    std::string adapter_path_;
    std::unique_ptr<sdbus::IConnection> connection_;
    std::unique_ptr<sdbus::IObject> object_;
    std::unique_ptr<sdbus::IProxy> adapter_proxy_;
};
