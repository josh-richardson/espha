# BSP local-patch for Waveshare ESP32-S3-Touch-AMOLED-1.8 (SH8601 QSPI)
#
# These changes are applied to the local clone of:
#   Waveshare-ESP32-components/bsp/esp32_s3_touch_amoled_1_8/esp32_s3_touch_amoled_1_8.c
# inside bsp_display_lcd_init().
#
# The Claude session at 2026-04-13 made three textual edits to that function;
# both blocks below show the original upstream code and the patched
# replacement. The full patched function body was confirmed by re-reading the
# file at offset 470 limit 90 right after the edits (toolu_01VJzSAuSThEEnbp9EGG1Awr,
# 2026-04-13T17:00:24Z).
#
# NOTE: the LV_EVENT_INVALIDATE_AREA 2-pixel rounder and the TCA9554 power-rail
# sequence are NOT in the BSP — they live in main.cpp (see
# enable_board_power_rails() and sh8601_even_align_cb()).

# === Edit 1 + 2: .flags block (sw_rotate, buff_dma) ===

ORIGINAL:
        .flags = {
            .sw_rotate = true,
            .buff_dma = false,
#if CONFIG_BSP_DISPLAY_LVGL_PSRAM
            .buff_spiram = false,
#endif
#if CONFIG_BSP_DISPLAY_LVGL_FULL_REFRESH
            .full_refresh = 1,
#elif CONFIG_BSP_DISPLAY_LVGL_DIRECT_MODE
            .direct_mode = 1,
#endif
#if LVGL_VERSION_MAJOR >= 9
            .swap_bytes = true,
#endif
        }};

PATCHED:
        .flags = {
            // Local patch: sw_rotate=false so esp_lvgl_port doesn't allocate a
            // second DMA-capable rotation buffer (OOM with buff_dma=true below).
            // This panel has no hardware rotation support anyway.
            .sw_rotate = false,
            // Local patch: allocate LVGL draw buffer in DMA-capable internal RAM.
            // Default (buff_dma=false, buff_spiram=unset) lands the buffer in
            // MALLOC_CAP_DEFAULT memory, which is not DMA-accessible. The SPI
            // master then tries to allocate a ~buffer-sized shadow per flush via
            // setup_dma_priv_buffer; once heap fragments (Brookesia+WiFi) those
            // allocs fail intermittently and strips silently drop, producing
            // horizontal bars. See DISPLAY_BRINGUP_NOTES.md.
            .buff_dma = true,
#if CONFIG_BSP_DISPLAY_LVGL_PSRAM
            .buff_spiram = false,
#endif
#if CONFIG_BSP_DISPLAY_LVGL_FULL_REFRESH
            .full_refresh = 1,
#elif CONFIG_BSP_DISPLAY_LVGL_DIRECT_MODE
            .direct_mode = 1,
#endif
#if LVGL_VERSION_MAJOR >= 9
            .swap_bytes = true,
#endif
        }};

# === Edit 3: replace lvgl_port_add_disp_rgb() with lvgl_port_add_disp() ===

ORIGINAL:
    return lvgl_port_add_disp_rgb(&disp_cfg, &rgb_cfg);

PATCHED:
    // Local patch: this is a QSPI SPI panel, not an RGB parallel panel.
    // lvgl_port_add_disp_rgb() tags the display as DISP_TYPE_RGB, which makes
    // esp_lvgl_port's flush callback call lv_disp_flush_ready() synchronously
    // right after esp_lcd_panel_draw_bitmap(). On SPI that call is async (DMA
    // queued), so LVGL starts rendering the next strip into the same draw
    // buffer before DMA finishes reading it. Result: color corruption as
    // partly-byte-swapped and partly-raw pixels race into the panel. Use the
    // standard lvgl_port_add_disp() path, which registers an
    // on_color_trans_done callback that fires flush_ready after DMA actually
    // completes. See DISPLAY_BRINGUP_NOTES.md.
    (void)rgb_cfg;
    return lvgl_port_add_disp(&disp_cfg);

# ===========================================================================
# Unified diff (apply with `patch -p1` from inside the Waveshare-ESP32-components
# clone, after stripping the `a/Waveshare-ESP32-components/...` and
# `b/Waveshare-ESP32-components/...` path prefixes as needed).
# ===========================================================================

--- a/Waveshare-ESP32-components/bsp/esp32_s3_touch_amoled_1_8/esp32_s3_touch_amoled_1_8.c
+++ b/Waveshare-ESP32-components/bsp/esp32_s3_touch_amoled_1_8/esp32_s3_touch_amoled_1_8.c
@@ -1,6 +1,16 @@
         .flags = {
-            .sw_rotate = true,
-            .buff_dma = false,
+            // Local patch: sw_rotate=false so esp_lvgl_port doesn't allocate a
+            // second DMA-capable rotation buffer (OOM with buff_dma=true below).
+            // This panel has no hardware rotation support anyway.
+            .sw_rotate = false,
+            // Local patch: allocate LVGL draw buffer in DMA-capable internal RAM.
+            // Default (buff_dma=false, buff_spiram=unset) lands the buffer in
+            // MALLOC_CAP_DEFAULT memory, which is not DMA-accessible. The SPI
+            // master then tries to allocate a ~buffer-sized shadow per flush via
+            // setup_dma_priv_buffer; once heap fragments (Brookesia+WiFi) those
+            // allocs fail intermittently and strips silently drop, producing
+            // horizontal bars. See DISPLAY_BRINGUP_NOTES.md.
+            .buff_dma = true,
 #if CONFIG_BSP_DISPLAY_LVGL_PSRAM
             .buff_spiram = false,
 #endif

--- a/Waveshare-ESP32-components/bsp/esp32_s3_touch_amoled_1_8/esp32_s3_touch_amoled_1_8.c
+++ b/Waveshare-ESP32-components/bsp/esp32_s3_touch_amoled_1_8/esp32_s3_touch_amoled_1_8.c
@@ -1 +1,12 @@
-    return lvgl_port_add_disp_rgb(&disp_cfg, &rgb_cfg);
+    // Local patch: this is a QSPI SPI panel, not an RGB parallel panel.
+    // lvgl_port_add_disp_rgb() tags the display as DISP_TYPE_RGB, which makes
+    // esp_lvgl_port's flush callback call lv_disp_flush_ready() synchronously
+    // right after esp_lcd_panel_draw_bitmap(). On SPI that call is async (DMA
+    // queued), so LVGL starts rendering the next strip into the same draw
+    // buffer before DMA finishes reading it. Result: color corruption as
+    // partly-byte-swapped and partly-raw pixels race into the panel. Use the
+    // standard lvgl_port_add_disp() path, which registers an
+    // on_color_trans_done callback that fires flush_ready after DMA actually
+    // completes. See DISPLAY_BRINGUP_NOTES.md.
+    (void)rgb_cfg;
+    return lvgl_port_add_disp(&disp_cfg);
