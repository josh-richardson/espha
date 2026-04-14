/*
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "bsp/esp32_s3_touch_amoled_1_8.h"
#include "esp_io_expander.h"

#include "brookesia/service_manager.hpp"

#include "launcher.hpp"
#include "wifi_app.hpp"

// See DISPLAY_BRINGUP_NOTES.md for why the BSP patches and the LVGL rounder
// below are load-bearing on this SH8601 QSPI panel.

namespace {

constexpr char kTag[] = "starter";

espha::Launcher g_launcher;
espha::WifiApp g_wifi_app;

void enable_board_power_rails()
{
    auto expander = bsp_io_expander_init();
    if (expander == nullptr) {
        ESP_LOGW(kTag, "IO expander init failed, skipping power rail toggle");
        return;
    }

    constexpr auto rail_pins = static_cast<esp_io_expander_pin_num_t>(
        IO_EXPANDER_PIN_NUM_0 | IO_EXPANDER_PIN_NUM_1 | IO_EXPANDER_PIN_NUM_2);

    ESP_ERROR_CHECK(esp_io_expander_set_dir(expander, rail_pins, IO_EXPANDER_OUTPUT));
    ESP_ERROR_CHECK(esp_io_expander_set_level(expander, rail_pins, 0));
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_ERROR_CHECK(esp_io_expander_set_level(expander, rail_pins, 1));
}

void sh8601_even_align_cb(lv_event_t *e)
{
    lv_area_t *area = static_cast<lv_area_t *>(lv_event_get_param(e));
    area->x1 &= ~1;
    area->y1 &= ~1;
    area->x2 |= 1;
    area->y2 |= 1;
}

bool start_brookesia_services()
{
    auto &mgr = esp_brookesia::service::ServiceManager::get_instance();
    if (!mgr.init()) {
        ESP_LOGE(kTag, "ServiceManager::init() failed");
        return false;
    }
    if (!mgr.start()) {
        ESP_LOGE(kTag, "ServiceManager::start() failed");
        return false;
    }
    ESP_LOGI(kTag, "Brookesia ServiceManager started");
    return true;
}

} // namespace

extern "C" void app_main(void)
{
    ESP_LOGI(kTag, "=== espha launcher ===");

    enable_board_power_rails();

    lv_display_t *display = bsp_display_start();
    if (display == nullptr) {
        ESP_LOGE(kTag, "Failed to start BSP display");
        return;
    }
    ESP_ERROR_CHECK(bsp_display_brightness_set(100));
    lv_display_add_event_cb(display, sh8601_even_align_cb,
                            LV_EVENT_INVALIDATE_AREA, nullptr);

    if (!start_brookesia_services()) {
        return;
    }

    if (!g_wifi_app.start_service()) {
        ESP_LOGW(kTag, "Wi-Fi service failed to start; app entry will show error");
    }

    g_launcher.register_app(&g_wifi_app);

    if (!bsp_display_lock(1000)) {
        ESP_LOGE(kTag, "Failed to lock display during launcher creation");
        return;
    }
    g_launcher.show();
    bsp_display_unlock();

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
