#include "status_bar.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"

#include "bsp/esp32_s3_touch_amoled_1_8.h"
#include "brookesia/lib_utils.hpp"

namespace espha {

namespace {

constexpr char kTag[] = "status_bar";
constexpr uint32_t kTextDim = 0x9ca3af;
constexpr uint32_t kTextBright = 0xffffff;
constexpr char kTimezone[] = "GMT0BST,M3.5.0/1,M10.5.0/2";  // UK

} // namespace

StatusBar::StatusBar() = default;

StatusBar::~StatusBar()
{
    if (timer_ != nullptr) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
}

void StatusBar::subscribe_wifi()
{
    if (!WifiHelper::is_available()) {
        ESP_LOGW(kTag, "Wi-Fi helper unavailable; status bar will show offline");
        return;
    }

    auto on_general = [this](const std::string &, const std::string &event, bool) {
        if (event == BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralEvent::Connected)) {
            WifiHelper::ConnectApInfo info;
            auto got = WifiHelper::call_function_sync<boost::json::object>(
                           WifiHelper::FunctionId::GetConnectAp);
            std::string ssid;
            if (got) {
                BROOKESIA_DESCRIBE_FROM_JSON(got.value(), info);
                ssid = info.ssid;
            }
            {
                std::lock_guard<std::mutex> lk(mutex_);
                connected_ = true;
                ssid_ = std::move(ssid);
                ensure_sntp_started_locked();
            }
        } else if (event == BROOKESIA_DESCRIBE_TO_STR(WifiHelper::GeneralEvent::Disconnected)) {
            std::lock_guard<std::mutex> lk(mutex_);
            connected_ = false;
            ssid_.clear();
        } else {
            return;
        }
        if (bsp_display_lock(100)) {
            refresh_all();
            bsp_display_unlock();
        }
    };
    connections_.push_back(
        WifiHelper::subscribe_event(WifiHelper::EventId::GeneralEventHappened, on_general));
}

void StatusBar::ensure_sntp_started_locked()
{
    if (sntp_started_) {
        return;
    }
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_err_t err = esp_netif_sntp_init(&cfg);
    if (err == ESP_OK) {
        sntp_started_ = true;
        ESP_LOGI(kTag, "SNTP started (pool.ntp.org, TZ=%s)", kTimezone);
    } else if (err == ESP_ERR_INVALID_STATE) {
        sntp_started_ = true;  // already initialized elsewhere, fine
    } else {
        ESP_LOGW(kTag, "esp_netif_sntp_init failed: %d", err);
    }
}

void StatusBar::attach(lv_obj_t *parent)
{
    if (!wired_) {
        wired_ = true;
        setenv("TZ", kTimezone, 1);
        tzset();
        subscribe_wifi();
    }
    build_instance(parent);
    if (timer_ == nullptr) {
        timer_ = lv_timer_create([](lv_timer_t *t) {
            static_cast<StatusBar *>(lv_timer_get_user_data(t))->tick();
        }, 1000, this);
    }
    refresh_all();
}

void StatusBar::build_instance(lv_obj_t *parent)
{
    Instance inst{};

    inst.root = lv_obj_create(parent);
    lv_obj_remove_style_all(inst.root);
    lv_obj_set_width(inst.root, lv_pct(100));
    lv_obj_set_height(inst.root, 28);
    lv_obj_set_flex_flow(inst.root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(inst.root, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(inst.root, 4, 0);
    lv_obj_clear_flag(inst.root, LV_OBJ_FLAG_SCROLLABLE);

    inst.wifi_icon = lv_label_create(inst.root);
    lv_label_set_text(inst.wifi_icon, LV_SYMBOL_CLOSE);

    inst.time_label = lv_label_create(inst.root);
    lv_label_set_text(inst.time_label, "--:--");
    lv_obj_set_style_text_color(inst.time_label, lv_color_hex(kTextBright), 0);

    lv_obj_set_user_data(inst.root, this);
    lv_obj_add_event_cb(inst.root, [](lv_event_t *e) {
        auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
        auto *self = static_cast<StatusBar *>(lv_obj_get_user_data(target));
        self->on_root_deleted(target);
    }, LV_EVENT_DELETE, nullptr);

    instances_.push_back(inst);
}

void StatusBar::on_root_deleted(lv_obj_t *root)
{
    auto it = std::find_if(instances_.begin(), instances_.end(),
    [&](const Instance &i) {
        return i.root == root;
    });
    if (it != instances_.end()) {
        instances_.erase(it);
    }
}

void StatusBar::refresh_all()
{
    bool connected;
    {
        std::lock_guard<std::mutex> lk(mutex_);
        connected = connected_;
    }

    char time_buf[16];
    time_t now = std::time(nullptr);
    struct tm lt;
    localtime_r(&now, &lt);
    if (lt.tm_year >= (2024 - 1900)) {
        std::strftime(time_buf, sizeof(time_buf), "%H:%M", &lt);
    } else {
        std::snprintf(time_buf, sizeof(time_buf), "--:--");
    }

    for (auto &inst : instances_) {
        lv_label_set_text(inst.wifi_icon, connected ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE);
        lv_obj_set_style_text_color(inst.wifi_icon,
                                    lv_color_hex(connected ? kTextBright : kTextDim), 0);
        lv_label_set_text(inst.time_label, time_buf);
    }
}

void StatusBar::tick()
{
    refresh_all();
}

} // namespace espha
