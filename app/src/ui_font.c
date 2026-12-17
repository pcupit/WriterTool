#include "ui_internal.h"
#include "core_internal.h"

#include <stdlib.h>

#ifndef WRITEROS_FONT_DIR
#define WRITEROS_FONT_DIR "/usr/share/writeros/fonts"
#endif

extern const lv_font_t writeros_editor_18;

const lv_font_t *writeros_ui_editor_font(const writeros_ui *ui)
{
    return ui->editor_font != NULL ? ui->editor_font : &writeros_editor_18;
}

bool writeros_ui_set_editor_font(writeros_ui *ui, writeros_font_family family, uint32_t size, bool save)
{
    static const char *const paths[] = {
        WRITEROS_FONT_DIR "/DejaVuSans.ttf",
        WRITEROS_FONT_DIR "/Literata-Regular.ttf",
        WRITEROS_FONT_DIR "/SourceSerif4-Regular.ttf"
    };
    if((unsigned int)family >= WRITEROS_FONT_COUNT || size < WRITEROS_FONT_MIN_SIZE || size > WRITEROS_FONT_MAX_SIZE) return false;
    if(ui->editor_family == family && ui->editor_size == size) return true;
    lv_font_t *font = NULL;
    char *bytes = NULL;
    if(family != WRITEROS_FONT_DEJAVU || size != 18U) {
        writeros_error error;
        size_t length;
        if(writeros_file_read(paths[family], 2U * 1024U * 1024U, &bytes, &length, &error) != 0) {
            writeros_ui_show_error(ui, &error);
            return false;
        }
        font = lv_tiny_ttf_create_data_ex(bytes, length, (int32_t)size, LV_FONT_KERNING_NORMAL, 256U);
        if(font == NULL) {
            free(bytes);
            writeros_ui_status(ui, "Unable to load the editor font", true);
            return false;
        }
        font->fallback = &writeros_editor_18;
    }
    if(save && !writeros_ui_save_preferences(ui, ui->pomodoro_focus, ui->pomodoro_interval, family, size)) {
        if(font != NULL) lv_tiny_ttf_destroy(font);
        free(bytes);
        return false;
    }

    lv_font_t *previous = ui->editor_font;
    void *previous_bytes = ui->editor_font_bytes;
    ui->editor_family = family;
    ui->editor_size = size;
    ui->editor_font = font;
    ui->editor_font_bytes = bytes;
    if(ui->editor != NULL) {
        uint32_t cursor = lv_textarea_get_cursor_pos(ui->editor);
        lv_obj_set_style_text_font(ui->editor, writeros_ui_editor_font(ui), 0);
        lv_obj_update_layout(ui->editor);
        lv_textarea_set_cursor_pos(ui->editor, (int32_t)cursor);
    }
    if(ui->preview != NULL) {
        lv_obj_set_style_text_font(lv_obj_get_child(ui->preview, 0), writeros_ui_editor_font(ui), 0);
    }
    if(previous != NULL) lv_tiny_ttf_destroy(previous);
    free(previous_bytes);
    return true;
}

static void apply_font(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    lv_obj_t *family = lv_obj_get_user_data(lv_event_get_current_target_obj(event));
    unsigned long size = strtoul(lv_textarea_get_text(ui->modal_input), NULL, 10);
    if(size < WRITEROS_FONT_MIN_SIZE || size > WRITEROS_FONT_MAX_SIZE) {
        writeros_ui_status(ui, "Enter a font size from 12 to 36", true);
        return;
    }
    if(!writeros_ui_set_editor_font(ui, (writeros_font_family)lv_dropdown_get_selected(family), (uint32_t)size, true)) return;
    writeros_ui_close_modal(ui);
    if(ui->editing_text && ui->editor != NULL && ui->preview == NULL) lv_group_focus_obj(ui->editor);
    writeros_ui_status(ui, "Editor font set", false);
}

static void cancel_font(lv_event_t *event)
{
    writeros_ui_close_modal(lv_event_get_user_data(event));
}

void writeros_ui_editor_font_dialog(writeros_ui *ui)
{
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Editor font and size");
    ui->modal_action = UI_ACTION_EDITOR_FONT;
    lv_label_set_text(lv_label_create(panel), "Font family");
    lv_obj_t *family = lv_dropdown_create(panel);
    lv_dropdown_set_options_static(family, "DejaVu Sans\nLiterata\nSource Serif 4");
    lv_dropdown_set_selected(family, (uint32_t)ui->editor_family);
    lv_obj_set_width(family, LV_PCT(100));
    lv_group_add_obj(ui->overlay_group, family);

    lv_label_set_text(lv_label_create(panel), "Font size (12–36 pixels)");
    ui->modal_input = lv_textarea_create(panel);
    lv_textarea_set_one_line(ui->modal_input, true);
    lv_textarea_set_max_length(ui->modal_input, 2U);
    lv_textarea_set_accepted_chars(ui->modal_input, "0123456789");
    char current[12];
    (void)snprintf(current, sizeof(current), "%u", (unsigned int)ui->editor_size);
    lv_textarea_set_text(ui->modal_input, current);
    lv_obj_set_width(ui->modal_input, LV_PCT(100));
    lv_group_add_obj(ui->overlay_group, ui->modal_input);

    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_t *cancel = writeros_ui_modal_button(row, "Cancel");
    lv_obj_add_event_cb(cancel, cancel_font, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, cancel);
    lv_obj_t *apply = writeros_ui_modal_button(row, "Apply");
    writeros_style_primary(apply);
    lv_obj_set_user_data(apply, family);
    lv_obj_add_event_cb(apply, apply_font, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, apply);
    lv_group_focus_obj(family);
}
