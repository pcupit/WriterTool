#include "ui_internal.h"
#include "writeros/persistence.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

lv_obj_t *writeros_ui_modal_panel(writeros_ui *ui, const char *title_text)
{
    lv_obj_t *overlay;
    lv_obj_t *panel;
    lv_obj_t *title;
    writeros_ui_close_modal(ui);
    writeros_ui_close_menu(ui);
    writeros_ui_overlay_begin(ui);
    overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_clickable(overlay, true);
    lv_obj_set_scrollable(overlay, false);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_40, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_pad_all(overlay, 0, 0);
    panel = lv_obj_create(overlay);
    writeros_style_panel(panel);
    lv_obj_set_size(panel, 520, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(panel, 20, 0);
    lv_obj_set_style_pad_row(panel, 12, 0);
    lv_obj_set_layout(panel, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_center(panel);
    title = lv_label_create(panel);
    lv_label_set_text(title, title_text);
    lv_obj_set_style_text_font(title, &writeros_font_24, 0);
    ui->modal = overlay;
    ui->modal_input = NULL;
    return panel;
}

void writeros_ui_close_modal(writeros_ui *ui)
{
    if(ui == NULL || ui->modal == NULL) return;
    lv_obj_delete(ui->modal);
    ui->modal = NULL;
    ui->modal_input = NULL;
    writeros_projects_free(ui->snapshot_entries, ui->snapshot_entry_count);
    ui->snapshot_entries = NULL;
    ui->snapshot_entry_count = 0;
    writeros_ui_overlay_end(ui);
    writeros_ui_replace_close(ui);
}

lv_obj_t *writeros_ui_modal_button(lv_obj_t *parent, const char *text)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_set_height(button, 38);
    writeros_style_focusable(button);
    return button;
}

static void cancel_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    if(lv_event_get_code(event) == LV_EVENT_CLICKED) writeros_ui_close_modal(ui);
}

static bool unicode_text(const char *digits, unsigned char text[5])
{
    char *end;
    unsigned long value;
    size_t length = strlen(digits);
    if(length == 0U || length > 6U || strspn(digits, "0123456789abcdefABCDEF") != length) return false;
    value = strtoul(digits, &end, 16);
    if(*end != '\0' || value < 32UL || value > 0x10ffffUL ||
       (value >= 0xd800UL && value <= 0xdfffUL)) return false;
    if(value < 0x80UL) text[0] = (unsigned char)value;
    else if(value < 0x800UL) {
        text[0] = (unsigned char)(0xc0UL | (value >> 6));
        text[1] = (unsigned char)(0x80UL | (value & 0x3fUL));
    }
    else if(value < 0x10000UL) {
        text[0] = (unsigned char)(0xe0UL | (value >> 12));
        text[1] = (unsigned char)(0x80UL | ((value >> 6) & 0x3fUL));
        text[2] = (unsigned char)(0x80UL | (value & 0x3fUL));
    }
    else {
        text[0] = (unsigned char)(0xf0UL | (value >> 18));
        text[1] = (unsigned char)(0x80UL | ((value >> 12) & 0x3fUL));
        text[2] = (unsigned char)(0x80UL | ((value >> 6) & 0x3fUL));
        text[3] = (unsigned char)(0x80UL | (value & 0x3fUL));
    }
    return true;
}

static void text_confirm_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    const char *text;
    writeros_error error;
    writeros_node *created = NULL;
    writeros_node_type type;
    char *snapshot;
    if(lv_event_get_code(event) != LV_EVENT_CLICKED && lv_event_get_code(event) != LV_EVENT_READY) return;
    text = lv_textarea_get_text(ui->modal_input);
    if(ui->modal_action == UI_ACTION_UNICODE) {
        unsigned char encoded[5] = {0};
        if(!unicode_text(text, encoded)) {
            writeros_ui_status(ui, "Enter a Unicode code point in hexadecimal, such as 00E9", true);
            return;
        }
        writeros_ui_close_modal(ui);
        writeros_ui_page_insert(ui, (const char *)encoded);
        return;
    }
    if(!writeros_ui_page_flush(ui, false)) return;
    snapshot = writeros_ui_structure_snapshot(ui);
    if(snapshot == NULL) return;
    if(ui->modal_action == UI_ACTION_RENAME) {
        if(writeros_book_rename(ui->book, ui->selection, text, &error) != 0) {
            free(snapshot);
            writeros_ui_status(ui, error.message, true);
            return;
        }
        writeros_ui_status(ui, "Renamed item", false);
    }
    else if(ui->modal_action == UI_ACTION_SYNOPSIS) {
        if(writeros_book_set_synopsis(ui->book, ui->selection, text, &error) != 0) {
            free(snapshot);
            writeros_ui_status(ui, error.message, true);
            return;
        }
        writeros_ui_status(ui, "Updated summary", false);
    }
    else {
        type = ui->modal_action == UI_ACTION_ADD_SECTION ? WRITEROS_NODE_SECTION :
               ui->modal_action == UI_ACTION_ADD_CHAPTER ? WRITEROS_NODE_CHAPTER : WRITEROS_NODE_PAGE;
        if(writeros_book_add(ui->book, ui->selection, type, text, &created, &error) != 0) {
            free(snapshot);
            writeros_ui_status(ui, error.message, true);
            return;
        }
        if(created->parent != NULL) writeros_ui_set_expanded(ui, created->parent, true);
        ui->selection = created;
        writeros_ui_status(ui, "Added structure item", false);
    }
    writeros_ui_structure_record(ui, snapshot);
    writeros_ui_close_modal(ui);
    writeros_ui_render(ui);
    if(created != NULL && created->type == WRITEROS_NODE_PAGE && ui->editor != NULL) lv_group_focus_obj(ui->editor);
}

void writeros_ui_text_dialog(writeros_ui *ui, ui_action action)
{
    bool synopsis = action == UI_ACTION_SYNOPSIS;
    const char *title = action == UI_ACTION_RENAME ? "Rename" :
                        synopsis ? "Edit summary" :
                        action == UI_ACTION_UNICODE ? "Insert Unicode character" :
                        action == UI_ACTION_ADD_SECTION ? "Add section" :
                        action == UI_ACTION_ADD_CHAPTER ? "Add chapter" : "Add page";
    lv_obj_t *panel = writeros_ui_modal_panel(ui, title);
    lv_obj_t *label = lv_label_create(panel);
    lv_obj_t *buttons;
    lv_obj_t *cancel;
    lv_obj_t *confirm;
    if(synopsis) {
        char name[WRITEROS_NODE_LABEL_SIZE];
        writeros_node_label(ui->selection, name);
        lv_label_set_text(label, name);
    }
    else if(action == UI_ACTION_RENAME) {
        char prefix[32];
        writeros_node_prefix(ui->selection, prefix);
        lv_label_set_text_fmt(label, "%s (editable name)", prefix);
    }
    else lv_label_set_text(label, action == UI_ACTION_UNICODE ? "Hexadecimal code point, e.g. 00E9" : "Name (optional)");
    lv_obj_set_width(label, LV_PCT(100));
    ui->modal_input = lv_textarea_create(panel);
    lv_obj_set_width(ui->modal_input, LV_PCT(100));
    lv_textarea_set_one_line(ui->modal_input, !synopsis);
    lv_textarea_set_max_length(ui->modal_input, synopsis ? WRITEROS_MAX_SYNOPSIS_SCALARS :
                               action == UI_ACTION_UNICODE ? 6U : WRITEROS_MAX_TITLE_SCALARS);
    if(action == UI_ACTION_RENAME && ui->selection != NULL) {
        lv_textarea_set_text(ui->modal_input, ui->selection->title);
        lv_textarea_set_cursor_pos(ui->modal_input, LV_TEXTAREA_CURSOR_LAST);
    }
    else if(synopsis) {
        extern const lv_font_t writeros_editor_18;
        lv_obj_set_height(ui->modal_input, 160);
        lv_obj_set_style_text_font(ui->modal_input, &writeros_editor_18, 0);
        lv_textarea_set_text(ui->modal_input, ui->selection->synopsis != NULL ? ui->selection->synopsis : "");
        lv_textarea_set_cursor_pos(ui->modal_input, LV_TEXTAREA_CURSOR_LAST);
    }
    ui->modal_action = action;
    buttons = lv_obj_create(panel);
    lv_obj_set_size(buttons, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(buttons, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(buttons, 0, 0);
    lv_obj_set_style_pad_all(buttons, 0, 0);
    lv_obj_set_style_pad_column(buttons, 8, 0);
    lv_obj_set_layout(buttons, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    cancel = writeros_ui_modal_button(buttons, "Cancel");
    confirm = writeros_ui_modal_button(buttons, synopsis ? "Apply" : action == UI_ACTION_RENAME ? "Rename" :
                                       action == UI_ACTION_UNICODE ? "Insert" : "Add");
    writeros_style_primary(confirm);
    lv_obj_add_event_cb(cancel, cancel_event, LV_EVENT_CLICKED, ui);
    lv_obj_add_event_cb(confirm, text_confirm_event, LV_EVENT_CLICKED, ui);
    if(!synopsis) lv_obj_add_event_cb(ui->modal_input, text_confirm_event, LV_EVENT_READY, ui);
    lv_group_add_obj(ui->overlay_group, ui->modal_input);
    lv_group_add_obj(ui->overlay_group, cancel);
    lv_group_add_obj(ui->overlay_group, confirm);
    lv_group_focus_obj(ui->modal_input);
}

static void delete_confirm_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    writeros_error error;
    writeros_node *replacement = NULL;
    char *snapshot;
    if(lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    if(!writeros_ui_page_flush(ui, false)) return;
    snapshot = writeros_ui_structure_snapshot(ui);
    if(snapshot == NULL) return;
    if(writeros_book_delete(ui->book, ui->selection, &replacement, &error) != 0) {
        free(snapshot);
        writeros_ui_status(ui, error.message, true);
        return;
    }
    writeros_ui_structure_record(ui, snapshot);
    ui->selection = replacement;
    writeros_ui_close_modal(ui);
    writeros_ui_render(ui);
    writeros_ui_status(ui, "Deleted structure item", false);
}

void writeros_ui_delete_dialog(writeros_ui *ui)
{
    char title[WRITEROS_NODE_LABEL_SIZE + 24U], name[WRITEROS_NODE_LABEL_SIZE];
    char body[256];
    lv_obj_t *panel;
    lv_obj_t *message;
    lv_obj_t *buttons;
    lv_obj_t *cancel;
    lv_obj_t *confirm;
    if(ui->selection == NULL) return;
    writeros_node_label(ui->selection, name);
    (void)snprintf(title, sizeof(title), "Delete “%s”?", name);
    panel = writeros_ui_modal_panel(ui, title);
    message = lv_label_create(panel);
    if(ui->selection->type == WRITEROS_NODE_PAGE) (void)snprintf(body, sizeof(body), "This page will be removed.");
    else (void)snprintf(body, sizeof(body), "%zu descendant items will also be removed.",
                        writeros_node_descendant_count(ui->selection));
    lv_label_set_text(message, body);
    buttons = lv_obj_create(panel);
    lv_obj_set_size(buttons, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(buttons, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(buttons, 0, 0);
    lv_obj_set_layout(buttons, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    cancel = writeros_ui_modal_button(buttons, "Cancel");
    confirm = writeros_ui_modal_button(buttons, "Delete");
    writeros_style_danger(confirm);
    lv_obj_add_event_cb(cancel, cancel_event, LV_EVENT_CLICKED, ui);
    lv_obj_add_event_cb(confirm, delete_confirm_event, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, cancel);
    lv_group_add_obj(ui->overlay_group, confirm);
    lv_group_focus_obj(cancel);
}

static void complete_discard(void *context)
{
    writeros_ui *ui = context;
    if(ui->modal == NULL) return;
    if(ui->modal_action == UI_ACTION_RELOAD) {
        writeros_ui_close_modal(ui);
        writeros_ui_reload_now(ui);
    }
    else (void)writeros_ui_finish_book(ui, ui->modal_action, true);
}

static void complete_save(void *context)
{
    writeros_ui *ui = context;
    if(ui->modal != NULL && writeros_ui_save_current(ui)) (void)writeros_ui_finish_book(ui, ui->modal_action, false);
}

static void discard_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    /* Finish after LVGL has released the button and its keyboard focus group. */
    if(lv_async_call(complete_discard, ui) != LV_RESULT_OK) writeros_ui_status(ui, "Unable to confirm discard", true);
}

static void save_and_exit(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    if(lv_async_call(complete_save, ui) != LV_RESULT_OK) writeros_ui_status(ui, "Unable to confirm save", true);
}

void writeros_ui_discard_dialog(writeros_ui *ui, ui_action action)
{
    bool exiting = action == UI_ACTION_EXIT;
    bool closing = action == UI_ACTION_CLOSE_BOOK;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, closing ? "Close book?" :
                                             exiting ? "Shut down?" : "Reload with unsaved changes?");
    lv_obj_set_width(panel, 640);
    lv_obj_t *message = lv_label_create(panel);
    lv_obj_t *buttons = lv_obj_create(panel);
    lv_obj_t *cancel;
    lv_obj_t *discard;
    lv_label_set_text(message, closing ? "The current book has unsaved changes." :
                      exiting ? "Some changes still need to be saved." : "Reloading discards unsaved structure changes.");
    lv_obj_remove_style_all(buttons);
    lv_obj_set_size(buttons, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(buttons, 8, 0);
    lv_obj_set_layout(buttons, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    cancel = writeros_ui_modal_button(buttons, "Cancel");
    discard = writeros_ui_modal_button(buttons, "Discard changes");
    ui->modal_action = action;
    lv_obj_add_event_cb(cancel, cancel_event, LV_EVENT_CLICKED, ui);
    lv_obj_add_event_cb(discard, discard_event, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, cancel);
    lv_group_add_obj(ui->overlay_group, discard);
    if((exiting || closing) && !ui->read_only) {
        lv_obj_t *save = writeros_ui_modal_button(buttons, closing ? "Save and close" : "Save and shut down");
        lv_obj_add_event_cb(save, save_and_exit, LV_EVENT_CLICKED, ui);
        lv_group_add_obj(ui->overlay_group, save);
    }
    lv_group_focus_obj(cancel);
}

void writeros_ui_about_dialog(writeros_ui *ui)
{
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "About WriterOS");
    lv_obj_t *message = lv_label_create(panel);
    lv_obj_t *close = writeros_ui_modal_button(panel, "Close");
    lv_label_set_text(message, "WriterOS " WRITEROS_VERSION "\nEnter opens the selection. F4 toggles page preview.\nCtrl+Shift+U inserts a Unicode code point.");
    lv_obj_add_event_cb(close, cancel_event, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, close);
    lv_group_focus_obj(close);
}

static void recovery_retry_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    writeros_ui_close_modal(ui);
    writeros_ui_reload_now(ui);
}

static void recovery_backup_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    writeros_book *replacement = NULL;
    writeros_error error;
    writeros_ui_close_modal(ui);
    if(writeros_book_recover_backup(ui->book_path, &replacement, &error) != 0) {
        writeros_ui_recovery_dialog(ui, &error);
        return;
    }
    writeros_ui_set_read_only(ui, false);
    writeros_ui_adopt_book(ui, replacement);
    writeros_ui_status(ui, "Recovered last-known-good backup", false);
}

void writeros_ui_recovery_dialog(writeros_ui *ui, const writeros_error *error)
{
    char text[700];
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Unable to load the book");
    lv_obj_t *message = lv_label_create(panel);
    lv_obj_t *dismiss = writeros_ui_modal_button(panel, ui->read_only ? "View sample read-only" : "Keep current view");
    lv_obj_t *retry = writeros_ui_modal_button(panel, "Retry");
    (void)snprintf(text, sizeof(text), "%s\n%s", error->path, error->message);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_text(message, text);
    lv_label_set_long_mode(message, LV_LABEL_LONG_MODE_WRAP);
    writeros_ui_status(ui, error->message, true);
    lv_obj_add_event_cb(dismiss, cancel_event, LV_EVENT_CLICKED, ui);
    lv_obj_add_event_cb(retry, recovery_retry_event, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, dismiss);
    lv_group_add_obj(ui->overlay_group, retry);
    if(writeros_book_has_valid_backup(ui->book_path)) {
        lv_obj_t *backup = writeros_ui_modal_button(panel, "Use last-known-good backup");
        lv_obj_add_event_cb(backup, recovery_backup_event, LV_EVENT_CLICKED, ui);
        lv_group_add_obj(ui->overlay_group, backup);
    }
    lv_group_focus_obj(dismiss);
}

