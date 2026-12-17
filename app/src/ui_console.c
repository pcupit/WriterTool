#include "ui_internal.h"

#include <stdio.h>

static const uint32_t shortcuts[] = {9U, 11U, 12U};

void writeros_ui_enable_console(writeros_ui *ui)
{
    ui->console_available = true;
}

bool writeros_ui_console_key(writeros_ui *ui, writeros_key key, uint32_t modifiers)
{
    if(!ui->console_available || modifiers != WRITEROS_MOD_CTRL) return false;
    uint32_t function = key == WRITEROS_KEY_F9 ? 9U : key == WRITEROS_KEY_F11 ? 11U : key == WRITEROS_KEY_F12 ? 12U : 0U;
    if(function != ui->shell_shortcut) return false;
    writeros_ui_close_menu(ui);
    writeros_ui_activate(ui, UI_ACTION_CONSOLE);
    return true;
}

bool writeros_ui_take_console_request(writeros_ui *ui, const char **book_path)
{
    if(!ui->console_requested) return false;
    ui->console_requested = false;
    if(ui->book != NULL && !ui->read_only && !writeros_ui_save_current(ui)) {
        writeros_ui_status(ui, "Save the manuscript successfully before opening the shell", true);
        return false;
    }
    writeros_ui_page_wait(ui);
    *book_path = ui->book != NULL ? ui->book_path : NULL;
    return true;
}

void writeros_ui_return_from_console(writeros_ui *ui, bool changed)
{
    if(changed && ui->book != NULL) {
        if(!ui->external_book_change) ui->read_only_before_conflict = ui->read_only;
        ui->external_book_change = true;
        writeros_ui_set_read_only(ui, true);
        writeros_ui_status(ui, "Manuscript changed outside WriterOS. Use File > Reload before editing.", true);
        (void)fprintf(stderr, "writeros: external manuscript changes detected; editing locked until reload\n");
        return;
    }
    if(ui->editing_text && ui->editor != NULL && !ui->read_only) lv_group_focus_obj(ui->editor);
    else if(ui->book == NULL && ui->project_entry_count > 0U) {
        lv_group_focus_obj(writeros_ui_library_row(ui, ui->project_selection));
    }
    else {
        for(size_t index = 0; index < ui->row_count; ++index) {
            if(ui->rows[index].node == ui->selection) {
                lv_group_focus_obj(ui->rows[index].object);
                break;
            }
        }
    }
    writeros_ui_status(ui, "Returned from command shell", false);
}

static void change_shortcut(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    uint32_t index = lv_dropdown_get_selected(ui->modal_input);
    if(index >= sizeof(shortcuts) / sizeof(shortcuts[0])) return;
    if(ui->library_writable) {
        writeros_error error;
        writeros_settings settings;
        if(writeros_settings_load(ui->data_root, false, &settings, &error) != 0) {
            writeros_ui_show_error(ui, &error);
            return;
        }
        settings.shell_shortcut = shortcuts[index];
        if(writeros_settings_save(ui->data_root, &settings, &error) != 0) {
            writeros_ui_show_error(ui, &error);
            return;
        }
    }
    ui->shell_shortcut = shortcuts[index];
    writeros_ui_close_modal(ui);
    writeros_ui_status(ui, "Command shell shortcut updated", false);
}

static void cancel(lv_event_t *event)
{
    writeros_ui_close_modal(lv_event_get_user_data(event));
}

void writeros_ui_console_shortcut_dialog(writeros_ui *ui)
{
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Command shell shortcut");
    lv_label_set_text(lv_label_create(panel), "Return from the shell with Alt+F1 or exit.");
    ui->modal_input = lv_dropdown_create(panel);
    lv_obj_set_width(ui->modal_input, LV_PCT(100));
    lv_dropdown_set_options_static(ui->modal_input, "Ctrl+F9\nCtrl+F11\nCtrl+F12");
    for(uint32_t index = 0; index < sizeof(shortcuts) / sizeof(shortcuts[0]); ++index) {
        if(shortcuts[index] == ui->shell_shortcut) lv_dropdown_set_selected(ui->modal_input, index);
    }
    lv_group_add_obj(ui->overlay_group, ui->modal_input);
    lv_obj_t *apply = writeros_ui_modal_button(panel, "Apply");
    writeros_style_primary(apply);
    lv_obj_add_event_cb(apply, change_shortcut, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, apply);
    lv_obj_t *close = writeros_ui_modal_button(panel, "Cancel");
    lv_obj_add_event_cb(close, cancel, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, close);
    lv_group_focus_obj(ui->modal_input);
}
