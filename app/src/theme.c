#include "ui_internal.h"

static lv_style_t focus_style;
static lv_style_t primary_style;
static lv_style_t danger_style;
static bool styles_ready;

extern const lv_font_t writeros_symbols_14;
extern const lv_font_t writeros_symbols_16;
extern const lv_font_t writeros_symbols_18;
extern const lv_font_t writeros_symbols_24;
lv_font_t writeros_font_14;
static lv_font_t writeros_font_16;
lv_font_t writeros_font_18;
lv_font_t writeros_font_24;

void writeros_theme_setup(lv_display_t *display)
{
    writeros_font_14 = lv_font_montserrat_14;
    writeros_font_14.fallback = &writeros_symbols_14;
    writeros_font_16 = lv_font_montserrat_16;
    writeros_font_16.fallback = &writeros_symbols_16;
    writeros_font_18 = lv_font_montserrat_18;
    writeros_font_18.fallback = &writeros_symbols_18;
    writeros_font_24 = lv_font_montserrat_24;
    writeros_font_24.fallback = &writeros_symbols_24;
    lv_theme_t *theme = lv_theme_default_init(display, lv_color_hex(0x315c4b),
                                               lv_color_hex(0x626861), false,
                                               &writeros_font_16);
    lv_display_set_theme(display, theme);
    if(styles_ready) return;
    lv_style_init(&focus_style);
    lv_style_set_border_width(&focus_style, 2);
    lv_style_set_border_color(&focus_style, lv_color_hex(0x1f6feb));
    lv_style_set_border_opa(&focus_style, LV_OPA_COVER);
    lv_style_init(&primary_style);
    lv_style_set_bg_color(&primary_style, lv_color_hex(0x315c4b));
    lv_style_set_bg_opa(&primary_style, LV_OPA_COVER);
    lv_style_set_text_color(&primary_style, lv_color_hex(0xffffff));
    lv_style_init(&danger_style);
    lv_style_set_bg_color(&danger_style, lv_color_hex(0xa12828));
    lv_style_set_bg_opa(&danger_style, LV_OPA_COVER);
    lv_style_set_text_color(&danger_style, lv_color_hex(0xffffff));
    styles_ready = true;
}

void writeros_style_panel(lv_obj_t *object)
{
    lv_obj_set_style_bg_color(object, lv_color_hex(0xebe8e1), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(object, lv_color_hex(0xc7c3ba), 0);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_radius(object, 0, 0);
}

void writeros_style_focusable(lv_obj_t *object)
{
    lv_obj_add_style(object, &focus_style, LV_STATE_FOCUSED);
}

void writeros_style_primary(lv_obj_t *object)
{
    lv_obj_add_style(object, &primary_style, 0);
    writeros_style_focusable(object);
}

void writeros_style_danger(lv_obj_t *object)
{
    lv_obj_add_style(object, &danger_style, 0);
    writeros_style_focusable(object);
}

