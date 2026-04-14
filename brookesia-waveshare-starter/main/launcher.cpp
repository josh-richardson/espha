#include "launcher.hpp"

namespace espha {

namespace {

constexpr uint32_t kHomeBg = 0x0b1220;
constexpr uint32_t kHomeBtnBg = 0x1f2937;
constexpr uint32_t kHomeBtnBgPressed = 0x374151;
constexpr uint32_t kBackChipBg = 0x374151;
constexpr uint32_t kTextDim = 0x9ca3af;

void apply_screen_chrome(lv_obj_t *screen)
{
    lv_obj_set_style_bg_color(screen, lv_color_hex(kHomeBg), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 16, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(screen, 12, 0);
}

} // namespace

void Launcher::register_app(App *app)
{
    apps_.push_back(app);
}

void Launcher::show()
{
    build_home();
    lv_screen_load(home_screen_);
}

void Launcher::build_home()
{
    if (home_screen_ != nullptr) {
        lv_obj_clean(home_screen_);
    } else {
        home_screen_ = lv_obj_create(nullptr);
    }
    apply_screen_chrome(home_screen_);

    status_bar_.attach(home_screen_);

    lv_obj_t *title = lv_label_create(home_screen_);
    lv_label_set_text(title, "espha");
    lv_obj_set_style_text_color(title, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);

    lv_obj_t *grid = lv_obj_create(home_screen_);
    lv_obj_remove_style_all(grid);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(grid, 12, 0);
    lv_obj_set_style_pad_column(grid, 12, 0);
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);

    for (App *app : apps_) {
        lv_obj_t *btn = lv_button_create(grid);
        lv_obj_set_size(btn, lv_pct(48), 110);
        lv_obj_set_style_bg_color(btn, lv_color_hex(kHomeBtnBg), 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(kHomeBtnBgPressed), LV_STATE_PRESSED);
        lv_obj_set_style_radius(btn, 14, 0);
        lv_obj_set_user_data(btn, app);
        lv_obj_add_event_cb(btn, [](lv_event_t *e) {
            auto *self = static_cast<Launcher *>(lv_event_get_user_data(e));
            auto *target = static_cast<lv_obj_t *>(lv_event_get_target(e));
            auto *app = static_cast<App *>(lv_obj_get_user_data(target));
            self->open_app(app);
        }, LV_EVENT_CLICKED, this);

        lv_obj_t *label = lv_label_create(btn);
        lv_label_set_text(label, app->name());
        lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), 0);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_18, 0);
        lv_obj_center(label);
    }
}

void Launcher::open_app(App *app)
{
    if (app == nullptr) {
        return;
    }
    if (app_screen_ != nullptr) {
        lv_obj_delete(app_screen_);
        app_screen_ = nullptr;
    }
    app_screen_ = lv_obj_create(nullptr);
    apply_screen_chrome(app_screen_);

    status_bar_.attach(app_screen_);

    lv_obj_t *back_chip = lv_button_create(app_screen_);
    lv_obj_set_size(back_chip, 88, 48);
    lv_obj_set_style_bg_color(back_chip, lv_color_hex(kBackChipBg), 0);
    lv_obj_set_style_radius(back_chip, 12, 0);
    lv_obj_add_event_cb(back_chip, [](lv_event_t *e) {
        auto *self = static_cast<Launcher *>(lv_event_get_user_data(e));
        self->close_app();
    }, LV_EVENT_CLICKED, this);
    lv_obj_t *back_label = lv_label_create(back_chip);
    lv_label_set_text(back_label, LV_SYMBOL_LEFT "  Home");
    lv_obj_set_style_text_color(back_label, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(back_label, &lv_font_montserrat_18, 0);
    lv_obj_center(back_label);

    lv_obj_t *body = lv_obj_create(app_screen_);
    lv_obj_remove_style_all(body);
    lv_obj_set_width(body, lv_pct(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, 12, 0);

    current_app_ = app;
    app->enter(body);
    lv_screen_load(app_screen_);
}

void Launcher::close_app()
{
    if (current_app_ != nullptr) {
        current_app_->exit();
        current_app_ = nullptr;
    }
    lv_screen_load(home_screen_);
    if (app_screen_ != nullptr) {
        lv_obj_delete(app_screen_);
        app_screen_ = nullptr;
    }
}

} // namespace espha
