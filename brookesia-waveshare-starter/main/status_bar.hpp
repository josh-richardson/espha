#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "lvgl.h"

#include "brookesia/service_helper/wifi.hpp"

namespace espha {

class StatusBar {
public:
    using WifiHelper = esp_brookesia::service::helper::Wifi;

    StatusBar();
    ~StatusBar();
    StatusBar(const StatusBar &) = delete;
    StatusBar &operator=(const StatusBar &) = delete;

    void attach(lv_obj_t *parent);

private:
    struct Instance {
        lv_obj_t *root;
        lv_obj_t *wifi_icon;
        lv_obj_t *time_label;
    };

    void subscribe_wifi();
    void ensure_sntp_started_locked();
    void build_instance(lv_obj_t *parent);
    void on_root_deleted(lv_obj_t *root);
    void refresh_all();
    void tick();

    std::mutex mutex_;
    std::vector<Instance> instances_;
    std::vector<esp_brookesia::service::EventRegistry::SignalConnection> connections_;
    lv_timer_t *timer_ = nullptr;

    bool connected_ = false;
    bool sntp_started_ = false;
    bool wired_ = false;
    std::string ssid_;
};

} // namespace espha
