#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "lvgl.h"

#include "brookesia/service_helper/wifi.hpp"
#include "brookesia/service_manager.hpp"

#include "app.hpp"

namespace espha {

class WifiApp : public App {
public:
    using WifiHelper = esp_brookesia::service::helper::Wifi;

    bool start_service();

    const char *name() const override { return "Wi-Fi"; }
    void enter(lv_obj_t *parent) override;
    void exit() override;

private:
    void build(lv_obj_t *parent);
    void rebuild_ap_list_locked();
    void update_ap_list(std::vector<WifiHelper::ScanApInfo> aps);
    void set_status(const char *text);
    void on_scan_clicked();
    void on_connect_clicked();
    void on_ap_row_clicked(size_t index);
    void subscribe_events();
    void try_auto_connect();

    lv_obj_t *root_ = nullptr;
    lv_obj_t *status_label_ = nullptr;
    lv_obj_t *ap_list_ = nullptr;
    std::vector<WifiHelper::ScanApInfo> aps_;
    std::mutex aps_mutex_;
    bool wifi_ready_ = false;
    bool service_started_ = false;
    bool auto_connect_attempted_ = false;
    bool connected_ = false;
    std::string current_ssid_;
    std::mutex state_mutex_;
    esp_brookesia::service::ServiceBinding binding_;
    std::vector<esp_brookesia::service::EventRegistry::SignalConnection> connections_;
};

} // namespace espha
