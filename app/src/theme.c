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
    lv_theme_t *theme = lv_theme_default_init(display, lv_color_hex(WRITEROS_ACCENT),
                                               lv_color_hex(0x626861), false,
                                               &writeros_font_16);
    lv_display_set_theme(display, theme);
    if(styles_ready) return;
    lv_style_init(&focus_style);
    lv_style_set_border_width(&focus_style, 2);
    lv_style_set_border_color(&focus_style, lv_color_hex(0x1f6feb));
    lv_style_set_border_opa(&focus_style, LV_OPA_COVER);
    lv_style_init(&primary_style);
    lv_style_set_bg_color(&primary_style, lv_color_hex(WRITEROS_ACCENT));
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

void writeros_ui_editor_colours(writeros_ui *ui)
{
    lv_color_t background = lv_color_hex(ui->colours.rgb[WRITEROS_EDITOR_BACKGROUND]);
    lv_color_t foreground = lv_color_hex(ui->colours.rgb[WRITEROS_EDITOR_TEXT]);
    if(ui->editor != NULL) {
        lv_obj_set_style_bg_color(ui->editor, background, LV_PART_MAIN);
        lv_obj_set_style_text_color(ui->editor, foreground, LV_PART_MAIN);
        lv_obj_set_style_text_color(lv_textarea_get_label(ui->editor), foreground, LV_PART_MAIN);
    }
    if(ui->preview != NULL) {
        lv_obj_set_style_bg_color(ui->preview, background, LV_PART_MAIN);
        lv_obj_set_style_text_color(lv_obj_get_child(ui->preview, 0), foreground, LV_PART_MAIN);
    }
}

void writeros_ui_apply_colours(writeros_ui *ui, const writeros_colours *colours)
{
    ui->colours = *colours;
    lv_color_t menu_text = lv_color_hex(colours->rgb[WRITEROS_MENU_TEXT]);
    lv_color_t menu_bg = lv_color_hex(colours->rgb[WRITEROS_MENU_BACKGROUND]);
    lv_obj_set_style_bg_color(ui->top_bar, menu_bg, 0);
    lv_obj_set_style_text_color(ui->top_bar, menu_text, 0);
    for(uint32_t index = 0U; index < lv_obj_get_child_count(ui->top_bar); ++index) {
        lv_obj_t *child = lv_obj_get_child(ui->top_bar, (int32_t)index);
        if(lv_obj_check_type(child, &lv_button_class))
            lv_obj_set_style_text_color(lv_obj_get_child(child, 0), menu_text, 0);
    }
    lv_obj_set_style_text_color(ui->project_name, menu_text, 0);
    writeros_ui_update_save_state(ui, ui->save_failed);
    lv_obj_set_style_bg_color(ui->toolbar, menu_bg, 0);
    lv_obj_set_style_text_color(ui->toolbar, menu_text, 0);

    lv_color_t organizer_fg = lv_color_hex(colours->rgb[WRITEROS_ORGANIZER_TEXT]);
    lv_obj_set_style_bg_color(ui->organizer, lv_color_hex(colours->rgb[WRITEROS_ORGANIZER_BACKGROUND]), 0);
    lv_obj_set_style_text_color(ui->organizer_rows, organizer_fg, 0);
    writeros_ui_organizer_colours(ui);
    for(size_t index = 0; ui->book == NULL && index < ui->project_entry_count; ++index)
        lv_obj_set_style_text_color(writeros_ui_library_row(ui, index), organizer_fg, 0);

    lv_color_t editor_fg = lv_color_hex(colours->rgb[WRITEROS_EDITOR_TEXT]);
    lv_color_t editor_bg = lv_color_hex(colours->rgb[WRITEROS_EDITOR_BACKGROUND]);
    lv_color_t surround = lv_color_mix(editor_fg, editor_bg, 12U);
    lv_obj_set_style_bg_color(ui->screen, surround, 0);
    lv_obj_set_style_bg_color(ui->detail, surround, 0);
    lv_obj_set_style_text_color(ui->detail, editor_fg, 0);
    writeros_ui_editor_colours(ui);
}

