#pragma once

#include <vector>

#include "lvgl.h"

#include "app.hpp"
#include "status_bar.hpp"

namespace espha {

class Launcher {
public:
    void register_app(App *app);
    void show();

private:
    void build_home();
    void open_app(App *app);
    void close_app();

    std::vector<App *> apps_;
    lv_obj_t *home_screen_ = nullptr;
    lv_obj_t *app_screen_ = nullptr;
    App *current_app_ = nullptr;
    StatusBar status_bar_;
};

} // namespace espha
