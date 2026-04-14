# Display bring-up notes — ESP32-S3-Touch-AMOLED-1.8

This project targets the Waveshare ESP32-S3-Touch-AMOLED-1.8 board
(ESP32-S3R8, SH8601 QSPI AMOLED 368×448, FT3168 touch, TCA9554 IO expander,
AXP2101 PMU). It uses ESP-IDF v5.5.4, LVGL v9.5.0, and the Waveshare BSP
component `waveshare/esp32_s3_touch_amoled_1_8`.

There are four independent bring-up bugs between the stock BSP and this
panel. All four must be fixed or the screen renders garbage. Future agents:
read this before changing anything in `main/main.cpp` around display init,
anything in `sdkconfig.defaults` under `BSP_DISPLAY_LVGL_*` /
`BSP_LCD_RGB_*`, or the BSP's `bsp_display_lcd_init()`. It will save you
hours.

## TL;DR — four layered problems, four fixes

1. **BSP routes SPI panel through the RGB port helper.**
   `bsp_display_lcd_init()` calls `lvgl_port_add_disp_rgb()`, which is for
   RGB parallel panels. With `AVOID_TEAR/FULL_REFRESH=y` its setup hangs on
   a vsync event that never arrives on QSPI. Without those, it still tags
   the display `DISP_TYPE_RGB`, which makes `esp_lvgl_port`'s flush callback
   call `lv_disp_flush_ready()` synchronously right after
   `esp_lcd_panel_draw_bitmap()`. On SPI that bitmap call is async (DMA
   queued); LVGL starts rendering the next strip into the same draw buffer
   before DMA finishes — partially byte-swapped pixels stream to the panel
   as pink/yellow/green stripes.
   **Fix:** patch BSP to call `lvgl_port_add_disp()` instead, which
   registers an `on_color_trans_done` callback that fires `flush_ready`
   when DMA actually completes.

2. **BSP allocates the LVGL draw buffer in non-DMA memory.**
   Default `buff_dma = false`, no `buff_spiram` hint → buffer lands in
   `MALLOC_CAP_DEFAULT`. SPI master falls back to allocating a buffer-sized
   (~72 KB) DMA shadow per flush via `setup_dma_priv_buffer()`. Under heap
   pressure (Brookesia + Wi-Fi) those allocs fail intermittently, the flush
   is dropped, and horizontal bars appear.
   **Fix:** patch BSP to `buff_dma = true`.

3. **`sw_rotate = true` OOMs once buffer is DMA-capable.**
   Once (2) is applied, `esp_lvgl_port` tries to allocate a second
   DMA-capable rotation buffer and fails. The panel has no rotation support
   anyway.
   **Fix:** patch BSP to `sw_rotate = false`.

4. **SH8601 requires 2-pixel-aligned draw windows.**
   Column/row window registers silently drop the LSB, so partial dirty
   areas with odd coords land shifted. The BSP installs no rounder.
   **Fix:** attach a coordinate-only rounder to the returned `lv_display_t`
   via `LV_EVENT_INVALIDATE_AREA` in `main.cpp` (LVGL v9 equivalent of
   v8's `rounder_cb`).

Problems 1–3 live in the BSP and are patched via `override_path` in
`main/idf_component.yml` (local copy at
`../../Waveshare-ESP32-components/bsp/esp32_s3_touch_amoled_1_8`). Problem
4 is fixed in `main/main.cpp`.

## What doesn't work, and exactly why

### 1. Stock BSP, partial mode, no other changes
Symptoms: screen lights up, LVGL logs flow, widgets render with pink/
yellow/green striping. `E spi_master: setup_dma_priv_buffer(...) Failed to
allocate priv TX buffer` in the log, especially after Wi-Fi comes up.
Root causes: problems (1), (2), and (4) from TL;DR all firing at once.
The striping is the RGB-path async/sync race (problem 1); the dropped
strips are DMA-shadow allocation failures (problem 2); any surviving
strips with odd x/y coords land shifted (problem 4).

### 2. `BSP_DISPLAY_LVGL_AVOID_TEAR=y`, `BSP_LCD_RGB_BUFFER_NUMS=2`, `FULL_REFRESH=y`
Symptom: panel stays blank; task watchdog fires ~5 s after
`sh8601: LCD panel create success`.
Root cause: `lvgl_port_add_disp_rgb()`'s avoid-tear / full-refresh setup
installs RGB panel event callbacks (`on_vsync`-style hooks). The SH8601 is
QSPI and emits none, so the port's setup blocks forever. Don't re-enable
these configs.

### 3. BSP patched for DMA/rotation only (no `add_disp` patch)
Symptom: fewer bars on a static UI, but the moment anything scrolls or a
list of widgets rerenders you get a burst of pink and yellow bands over
the intended graphics.
Root cause: problem (1) unfixed. The SPI draw is still async but
`esp_lvgl_port` thinks the display is RGB and signals `flush_ready` before
DMA drains. A coordinate-only rounder can't save you — the coords are
correct; the pixels themselves are corrupted in-flight.

### 4. Rounder that forces full panel width
Symptom: per-flush DMA alloc size blows up (`buffer_size` worth of pixels
becomes `H_RES` worth per strip), heap pressure increases, more `priv TX
buffer` failures. Don't do this — coordinate-only alignment is sufficient
(see "why" in the fix section).

## The fix we're using

### 1. `sdkconfig.defaults` — keep partial mode on
```
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y
CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y
CONFIG_BSP_LCD_RGB_BUFFER_NUMS=1
CONFIG_BSP_DISPLAY_LVGL_BUF_HEIGHT=100
```
Do **not** set `CONFIG_BSP_DISPLAY_LVGL_AVOID_TEAR`,
`CONFIG_BSP_DISPLAY_LVGL_FULL_REFRESH`, or bump
`CONFIG_BSP_LCD_RGB_BUFFER_NUMS` above 1. Those route through the broken
`_rgb` path.

### 2. BSP patches — `bsp_display_lcd_init()` in `esp32_s3_touch_amoled_1_8.c`
Three local edits (see around line 478–550):

```c
.flags = {
    .sw_rotate = false,   // was true — avoids DMA rotation-buffer OOM
    .buff_dma = true,     // was false — draw buffer in MALLOC_CAP_DMA
    ...
}
...
// Was: return lvgl_port_add_disp_rgb(&disp_cfg, &rgb_cfg);
(void)rgb_cfg;
return lvgl_port_add_disp(&disp_cfg);
```

`lvgl_port_add_disp()` tags the display `DISP_TYPE_OTHER` and registers an
`on_color_trans_done` IO callback on the panel. That callback calls
`lv_disp_flush_ready()` once DMA actually completes, so LVGL waits before
reusing the draw buffer.

### 3. `main/main.cpp` — 2-pixel rounder
Right after `bsp_display_start()`:
```cpp
void sh8601_even_align_cb(lv_event_t *e) {
    lv_area_t *area = static_cast<lv_area_t *>(lv_event_get_param(e));
    area->x1 &= ~1;
    area->y1 &= ~1;
    area->x2 |= 1;
    area->y2 |= 1;
}
// ...
lv_display_add_event_cb(display, sh8601_even_align_cb,
                        LV_EVENT_INVALIDATE_AREA, nullptr);
```
Coordinate-only is sufficient. LVGL's strip splitter in
`lv_refr.c::refr_invalid_areas` preserves the rounded `x1/x2` across every
sub-strip, and `get_max_row()` re-fires the same event on a probe area so
`max_row` also ends up even. Forcing full panel width is harmful — it
increases per-flush transfer size and worsens heap pressure.

Attach this to **every** `lv_display_t` on this panel. If some library
creates additional displays, they need their own rounder.

### 4. Power rail bring-up
`enable_board_power_rails()` in `main.cpp` must run before
`bsp_display_start()`. It toggles TCA9554 pins 0/1/2 (low, 20 ms wait,
high). Without this, the panel stays dark even though init logs succeed.
The working Waveshare example uses 200 ms; 20 ms is empirically enough but
lengthen it if you see intermittent blank boots.

## Known-good reference implementations

Useful to compare against when changing anything:

- Waveshare's own raw-driver LVGL v8 example:
  `ESP32-S3-Touch-AMOLED-1.8/examples/ESP-IDF-v5.3.2/05_LVGL_WITH_RAM/main/example_qspi_with_ram.c`.
  Bypasses the BSP entirely, uses `esp_lcd_new_panel_sh8601` directly with
  its own flush + rounder + tick timer. Gold reference for panel behavior.
- `Maucke/esp_lcd_sh8601` (component registry) — README documents the
  even-alignment requirement and shows an LVGL rounder snippet.
- LVGL forum thread "SH8601 with LVGL 9 — Waveshare ESP32-S3-Touch-AMOLED-1.8"
  (`forum.lvgl.io/t/.../21818`) — working LVGL v9 recipe: raw driver + two
  PSRAM partial buffers + `lv_draw_sw_rgb565_swap` in flush + rounder. Also
  documents a `user_ctx` gotcha: the flush-ready callback's `user_ctx` must
  be `&disp` and filled in after `lv_display_create`.
- `espressif/esp-bsp` PR #689 (esp_lvgl_port v2.7.1) — adds built-in
  rounder-cb support. Upgrading the managed component to ≥ 2.7.1 would let
  us drop the manual `LV_EVENT_INVALIDATE_AREA` hook. Does not fix the
  `add_disp_rgb` routing bug — that is a BSP issue, not esp_lvgl_port.

## Structural escape hatch

If the BSP's limitations keep biting (e.g. for double-buffered smooth
rendering), replicate `05_LVGL_WITH_RAM` directly in `main.cpp` using the
raw `esp_lcd_sh8601` driver. Keep the IO-expander power toggle and touch
setup. Costs ~150 lines of boilerplate, removes every coupling to the BSP.
Don't do this preemptively — only when the current approach blocks work.

## Red flags that mean "stop and re-read this file"

- Pink / yellow / green stripes over the UI, especially during scrolling
  or when many widgets redraw. → The BSP is back on the `_rgb` path.
  Re-apply the `lvgl_port_add_disp()` patch.
- `E spi_master: setup_dma_priv_buffer(...) Failed to allocate priv TX
  buffer` in the log, paired with missing strips / horizontal bars. → The
  draw buffer isn't DMA-capable. Confirm `buff_dma = true` is still in the
  local BSP.
- `Not enough memory for LVGL buffer (rotation buffer) allocation!` then a
  StoreProhibited crash. → `sw_rotate` got flipped back to `true`. Set it
  to `false`.
- `task_wdt: ... CPU 0: main` shortly after
  `sh8601: LCD panel create success`. → `CONFIG_BSP_DISPLAY_LVGL_AVOID_TEAR`
  or `_FULL_REFRESH` crept back into sdkconfig. Revert.
- Clean colors but widgets render as shifted rectangular bands while text
  edges look fine. → Rounder is missing, attached to the wrong display, or
  a second `lv_display_t` was created without one.
- Blank panel but logs show successful init. → Power rail toggle is
  missing, reordered, or the `vTaskDelay(20ms)` is too short.
