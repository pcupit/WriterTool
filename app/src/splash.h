#ifndef WRITEROS_SPLASH_H
#define WRITEROS_SPLASH_H

#include <lvgl/lvgl.h>
#include <stdint.h>

lv_obj_t *writeros_splash_create(lv_display_t *display, uint32_t seed, uint32_t duration_ms);

#endif
