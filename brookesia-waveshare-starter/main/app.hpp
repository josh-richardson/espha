#pragma once

#include "lvgl.h"

namespace espha {

class App {
public:
    virtual ~App() = default;
    virtual const char *name() const = 0;
    virtual void enter(lv_obj_t *parent) = 0;
    virtual void exit() = 0;
};

} // namespace espha
