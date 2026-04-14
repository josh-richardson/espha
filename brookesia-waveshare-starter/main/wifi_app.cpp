#include "wifi_app.hpp"

#include <algorithm>
#include <string>

#include "esp_log.h"

#include "bsp/esp32_s3_touch_amoled_1_8.h"
#include "brookesia/lib_utils.hpp"

#if __has_include("wifi_credentials.h")
#include "wifi_credentials.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASS
#define WIFI_PASS ""
#endif

namespace espha {

namespace {

constexpr char kTag[] = "wifi_app";

constexpr uint32_t kScanIntervalMs = 10000;
constexpr uint32_t kScanTimeoutMs = 60000;
constexpr size_t kScanMaxAps = 20;

constexpr uint32_t kRowBg = 0x1f2937;
constexpr uint32_t kListBg = 0x111827;
constexpr uint32_t kTextDim = 0x9ca3af;
constexpr uint32_t kTextDisabled = 0x6b7280;
constexpr uint32_t kScanBlue = 0x2563eb;
constexpr uint32_t kConnectGreen = 0x059669;

} // namespace

bool WifiApp::start_service()
{
    if (service_started_) {
        return true;
    }
    auto &mgr = esp_brookesia::service::ServiceManager::get_instance();
    if (!WifiHelper::is_available()) {
        ESP_LOGE(kTag, "Wi-Fi service not available");
        return false;
    }
    binding_ = mgr.bind(WifiHelper::get_name().data());
    if (!binding_.is_valid()) {
        ESP_LOGE(kTag, "Failed to bind Wi-Fi service");
        return false;
    }

    subscribe_events();

    auto started = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::TriggerGeneralAction,
        BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralAction::Start));
    if (!started) {
        ESP_LOGE(kTag, "Failed to start Wi-Fi");
        return false;
    }
    service_started_ = true;
    return true;
}

void WifiApp::subscribe_events()
{
    auto on_general_event = [this](const std::string & /*event_name*/,
    const std::string &event, bool /*is_unexpected*/) {
        ESP_LOGI(kTag, "Wi-Fi event: %s", event.c_str());
        if (event == BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralEvent::Started)) {
            wifi_ready_ = true;
            try_auto_connect();
            if (root_ != nullptr) {
                set_status("Ready - tap Scan");
            }
        } else if (event == BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralEvent::Connected)) {
            WifiHelper::ConnectApInfo info;
            auto got = WifiHelper::call_function_sync<boost::json::object>(
                           WifiHelper::FunctionId::GetConnectAp);
            if (got) {
                BROOKESIA_DESCRIBE_FROM_JSON(got.value(), info);
            }
            {
                std::lock_guard<std::mutex> lk(state_mutex_);
                connected_ = true;
                current_ssid_ = info.ssid;
            }
            if (root_ != nullptr) {
                std::string s = "Connected: " + info.ssid;
                set_status(s.c_str());
            }
        } else if (event == BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralEvent::Disconnected)) {
            {
                std::lock_guard<std::mutex> lk(state_mutex_);
                connected_ = false;
                current_ssid_.clear();
            }
            if (root_ != nullptr) {
                set_status("Disconnected");
            }
        }
    };
    connections_.push_back(
        WifiHelper::subscribe_event(WifiHelper::EventId::GeneralEventHappened, on_general_event));

    auto on_scan_state = [](const std::string &, const bool is_running) {
        if (!is_running) {
            ESP_LOGI(kTag, "Scan finished");
        }
    };
    connections_.push_back(
        WifiHelper::subscribe_event(WifiHelper::EventId::ScanStateChanged, on_scan_state));

    auto on_scan_results = [this](const std::string &, const boost::json::array &ap_infos) {
        std::vector<WifiHelper::ScanApInfo> parsed;
        if (!BROOKESIA_DESCRIBE_FROM_JSON(ap_infos, parsed)) {
            return;
        }
        ESP_LOGI(kTag, "Scan returned %u APs", static_cast<unsigned>(parsed.size()));
        update_ap_list(std::move(parsed));
    };
    connections_.push_back(
        WifiHelper::subscribe_event(WifiHelper::EventId::ScanApInfosUpdated, on_scan_results));
}

void WifiApp::enter(lv_obj_t *parent)
{
    build(parent);
    std::string current;
    bool is_connected;
    {
        std::lock_guard<std::mutex> lk(state_mutex_);
        is_connected = connected_;
        current = current_ssid_;
    }
    if (is_connected && !current.empty()) {
        std::string s = "Connected: " + current;
        set_status(s.c_str());
    } else if (wifi_ready_) {
        set_status("Ready - tap Scan");
    } else {
        set_status("Waiting for Wi-Fi...");
    }
    {
        std::lock_guard<std::mutex> lk(aps_mutex_);
        if (aps_.empty()) {
            // placeholder row created by build()
        } else {
            rebuild_ap_list_locked();
        }
    }
}

void WifiApp::exit()
{
    root_ = nullptr;
    status_label_ = nullptr;
    ap_list_ = nullptr;
}

void WifiApp::build(lv_obj_t *parent)
{
    root_ = parent;

    status_label_ = lv_label_create(parent);
    lv_label_set_text(status_label_, "Waiting for Wi-Fi...");
    lv_obj_set_style_text_color(status_label_, lv_color_hex(kTextDim), 0);
    lv_label_set_long_mode(status_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(status_label_, lv_pct(100));

    ap_list_ = lv_obj_create(parent);
    lv_obj_set_width(ap_list_, lv_pct(100));
    lv_obj_set_flex_grow(ap_list_, 1);
    lv_obj_set_style_pad_all(ap_list_, 8, 0);
    lv_obj_set_style_pad_row(ap_list_, 6, 0);
    lv_obj_set_style_radius(ap_list_, 12, 0);
    lv_obj_set_style_bg_color(ap_list_, lv_color_hex(kListBg), 0);
    lv_obj_set_style_border_width(ap_list_, 0, 0);
    lv_obj_set_flex_flow(ap_list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(ap_list_, LV_DIR_VER);

    {
        lv_obj_t *placeholder = lv_label_create(ap_list_);
        lv_label_set_text(placeholder, "Tap Scan to search");
        lv_obj_set_style_text_color(placeholder, lv_color_hex(kTextDisabled), 0);
        lv_obj_set_style_pad_all(placeholder, 8, 0);
    }

    lv_obj_t *scan_btn = lv_button_create(parent);
    lv_obj_set_width(scan_btn, lv_pct(100));
    lv_obj_set_height(scan_btn, 64);
    lv_obj_set_style_bg_color(scan_btn, lv_color_hex(kScanBlue), 0);
    lv_obj_set_style_radius(scan_btn, 14, 0);
    lv_obj_set_user_data(scan_btn, this);
    lv_obj_add_event_cb(scan_btn, [](lv_event_t *e) {
        auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
        auto *self = static_cast<WifiApp *>(lv_obj_get_user_data(target));
        self->on_scan_clicked();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *scan_label = lv_label_create(scan_btn);
    lv_label_set_text(scan_label, LV_SYMBOL_REFRESH "  Scan");
    lv_obj_set_style_text_font(scan_label, &lv_font_montserrat_18, 0);
    lv_obj_center(scan_label);

    lv_obj_t *connect_btn = lv_button_create(parent);
    lv_obj_set_width(connect_btn, lv_pct(100));
    lv_obj_set_height(connect_btn, 64);
    lv_obj_set_style_bg_color(connect_btn, lv_color_hex(kConnectGreen), 0);
    lv_obj_set_style_radius(connect_btn, 14, 0);
    lv_obj_set_user_data(connect_btn, this);
    lv_obj_add_event_cb(connect_btn, [](lv_event_t *e) {
        auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
        auto *self = static_cast<WifiApp *>(lv_obj_get_user_data(target));
        self->on_connect_clicked();
    }, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *connect_label = lv_label_create(connect_btn);
    const char *connect_text = (sizeof(WIFI_SSID) > 1)
        ? LV_SYMBOL_WIFI "  Connect: " WIFI_SSID
        : LV_SYMBOL_WIFI "  Connect (no creds)";
    lv_label_set_text(connect_label, connect_text);
    lv_label_set_long_mode(connect_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(connect_label, lv_pct(90));
    lv_obj_set_style_text_font(connect_label, &lv_font_montserrat_18, 0);
    lv_obj_center(connect_label);
}

void WifiApp::on_connect_clicked()
{
    if (!wifi_ready_) {
        set_status("Wi-Fi not ready");
        return;
    }
    if (sizeof(WIFI_SSID) <= 1) {
        set_status("No credentials configured");
        return;
    }
    std::string s = std::string{"Connecting to "} + WIFI_SSID + "...";
    set_status(s.c_str());

    auto set_ap = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::SetConnectAp,
        std::string{WIFI_SSID}, std::string{WIFI_PASS});
    if (!set_ap) {
        set_status("Set AP failed");
        return;
    }
    auto connect = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::TriggerGeneralAction,
        BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralAction::Connect));
    if (!connect) {
        set_status("Connect call failed");
    }
}

void WifiApp::set_status(const char *text)
{
    if (status_label_ == nullptr) {
        return;
    }
    if (!bsp_display_lock(200)) {
        return;
    }
    lv_label_set_text(status_label_, text);
    bsp_display_unlock();
}

void WifiApp::rebuild_ap_list_locked()
{
    if (ap_list_ == nullptr) {
        return;
    }
    lv_obj_clean(ap_list_);

    if (aps_.empty()) {
        lv_obj_t *placeholder = lv_label_create(ap_list_);
        lv_label_set_text(placeholder, "No networks found");
        lv_obj_set_style_text_color(placeholder, lv_color_hex(kTextDisabled), 0);
        lv_obj_set_style_pad_all(placeholder, 8, 0);
        return;
    }

    for (size_t i = 0; i < aps_.size(); ++i) {
        const auto &ap = aps_[i];

        lv_obj_t *row = lv_obj_create(ap_list_);
        lv_obj_remove_style_all(row);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(kRowBg), 0);
        lv_obj_set_style_pad_ver(row, 10, 0);
        lv_obj_set_style_pad_hor(row, 12, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 10, 0);
        lv_obj_set_user_data(row, reinterpret_cast<void *>(static_cast<uintptr_t>(i)));

        lv_obj_t *icon = lv_label_create(row);
        lv_label_set_text(icon, ap.is_locked ? LV_SYMBOL_CLOSE : LV_SYMBOL_WIFI);

        lv_obj_t *name = lv_label_create(row);
        lv_label_set_text(name, ap.ssid.empty() ? "(hidden)" : ap.ssid.c_str());
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(name, 1);

        lv_obj_t *rssi = lv_label_create(row);
        lv_label_set_text_fmt(rssi, "%ddBm", ap.rssi);
        lv_obj_set_style_text_color(rssi, lv_color_hex(kTextDim), 0);

        if (ap.is_locked) {
            lv_obj_set_style_text_color(icon, lv_color_hex(kTextDisabled), 0);
            lv_obj_set_style_text_color(name, lv_color_hex(kTextDisabled), 0);
        } else {
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_user_data(row, reinterpret_cast<void *>(
                                     (static_cast<uintptr_t>(i) << 1) | 0x1));
            lv_obj_add_event_cb(row, [](lv_event_t *e) {
                auto *self = static_cast<WifiApp *>(lv_event_get_user_data(e));
                auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
                auto packed = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(target));
                self->on_ap_row_clicked(packed >> 1);
            }, LV_EVENT_CLICKED, this);
        }
    }
}

void WifiApp::update_ap_list(std::vector<WifiHelper::ScanApInfo> aps)
{
    std::sort(aps.begin(), aps.end(), [](const auto &a, const auto &b) {
        return a.rssi > b.rssi;
    });

    if (!bsp_display_lock(500)) {
        return;
    }
    {
        std::lock_guard<std::mutex> lk(aps_mutex_);
        aps_ = std::move(aps);
        rebuild_ap_list_locked();
    }
    bsp_display_unlock();
}

void WifiApp::on_scan_clicked()
{
    if (!wifi_ready_) {
        set_status("Wi-Fi not ready");
        return;
    }
    set_status("Scanning...");

    WifiHelper::ScanParams params{
        .ap_count = kScanMaxAps,
        .interval_ms = kScanIntervalMs,
        .timeout_ms = kScanTimeoutMs,
    };
    auto set_params = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::SetScanParams,
        BROOKESIA_DESCRIBE_TO_JSON(params).as_object());
    if (!set_params) {
        set_status("Scan setup failed");
        return;
    }

    auto start = WifiHelper::call_function_sync(WifiHelper::FunctionId::TriggerScanStart);
    if (!start) {
        set_status("Scan start failed");
    }
}

void WifiApp::try_auto_connect()
{
    if (auto_connect_attempted_) {
        return;
    }
    if (sizeof(WIFI_SSID) <= 1) {
        return;
    }
    auto_connect_attempted_ = true;

    ESP_LOGI(kTag, "Auto-connecting to %s", WIFI_SSID);
    auto set_ap = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::SetConnectAp,
        std::string{WIFI_SSID}, std::string{WIFI_PASS});
    if (!set_ap) {
        ESP_LOGW(kTag, "Auto-connect SetConnectAp failed");
        return;
    }
    auto connect = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::TriggerGeneralAction,
        BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralAction::Connect));
    if (!connect) {
        ESP_LOGW(kTag, "Auto-connect Connect call failed");
    }
}

void WifiApp::on_ap_row_clicked(size_t index)
{
    WifiHelper::ScanApInfo ap;
    {
        std::lock_guard<std::mutex> lk(aps_mutex_);
        if (index >= aps_.size()) {
            return;
        }
        ap = aps_[index];
    }

    if (ap.is_locked) {
        set_status("Secured network; open-only in this build");
        return;
    }

    std::string s = "Connecting to " + ap.ssid + "...";
    set_status(s.c_str());

    auto set_ap = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::SetConnectAp, ap.ssid, std::string{});
    if (!set_ap) {
        set_status("Set AP failed");
        return;
    }
    auto connect = WifiHelper::call_function_sync(
        WifiHelper::FunctionId::TriggerGeneralAction,
        BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralAction::Connect));
    if (!connect) {
        set_status("Connect call failed");
    }
}

} // namespace espha
