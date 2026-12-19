#include "ui_internal.h"

#include "writeros/persistence.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MENU_FILE, MENU_EDIT, MENU_STRUCTURE, MENU_SEARCH, MENU_VIEW, MENU_POMODORO,
       MENU_TOOLS, MENU_HELP, MENU_COUNT };

static void menu_button_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    lv_obj_t *button = lv_event_get_target_obj(event);
    const char *name = lv_label_get_text(lv_obj_get_child(button, 0));
    if(lv_event_get_code(event) == LV_EVENT_CLICKED) writeros_ui_open_menu(ui, button, name);
}

static lv_obj_t *create_menu_button(writeros_ui *ui, const char *text, int32_t width)
{
    lv_obj_t *button = lv_button_create(ui->top_bar);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(0x222522), 0);
    lv_obj_center(label);
    lv_obj_set_size(button, width, 32);
    lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    writeros_style_focusable(button);
    lv_group_add_obj(ui->group, button);
    return button;
}

void writeros_ui_refresh_navigation(writeros_ui *ui)
{
    static const int directions[] = {-1, 1, 0};
    for(size_t index = 0U; index < 3U; ++index) {
        size_t position;
        writeros_node *node = ui->selection;
        if(writeros_session_navigation(ui->session, ui->book, directions[index], &position, &node)) {
            lv_obj_remove_state(ui->navigation[index], LV_STATE_DISABLED);
        }
        else lv_obj_add_state(ui->navigation[index], LV_STATE_DISABLED);
    }
}

static void navigation_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    lv_obj_t *button = lv_event_get_current_target_obj(event);
    writeros_node *node = ui->selection;
    size_t position;
    int direction = button == ui->navigation[0] ? -1 : (button == ui->navigation[1] ? 1 : 0);
    if(ui->modal != NULL || !writeros_session_navigation(ui->session, ui->book, direction, &position, &node)) return;
    if(writeros_ui_reveal_node(ui, node)) (void)writeros_session_navigate(ui->session, position);
    writeros_ui_refresh_navigation(ui);
}

void writeros_ui_session_book(writeros_ui *ui)
{
    writeros_session_close(ui->session);
    ui->session = ui->book == NULL ? NULL : writeros_session_open(getenv("WRITEROS_SESSION_DIR"), ui->book->id);
}

static char *duplicate_text(const char *value)
{
    size_t length = strlen(value);
    char *copy = malloc(length + 1U);
    if(copy != NULL) memcpy(copy, value, length + 1U);
    return copy;
}

writeros_ui *writeros_ui_create(writeros_book *book, const char *book_path)
{
    lv_display_t *display = lv_display_get_default();
    int32_t width = lv_display_get_horizontal_resolution(display);
    int32_t height = lv_display_get_vertical_resolution(display);
    writeros_ui *ui;
    lv_obj_t *main_row;
    lv_obj_t *spacer;

    if(book_path == NULL) return NULL;
    ui = calloc(1U, sizeof(*ui));
    if(ui == NULL) return NULL;
    ui->range_anchor = SIZE_MAX;
    ui->editor_size = 18U;
    ui->shell_shortcut = 12U;
    ui->book = book;
    ui->book_path = duplicate_text(book_path);
    if(ui->book_path == NULL) {
        free(ui);
        return NULL;
    }
    ui->group = lv_group_create();
    writeros_theme_setup(display);
    ui->screen = lv_screen_active();
    lv_obj_set_style_bg_color(ui->screen, lv_color_hex(0xf5f3ee), 0);
    lv_obj_set_style_bg_opa(ui->screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(ui->screen, 0, 0);
    lv_obj_set_layout(ui->screen, LV_LAYOUT_FLEX);
    lv_obj_set_scrollable(ui->screen, false);
    lv_obj_set_flex_flow(ui->screen, LV_FLEX_FLOW_COLUMN);

    ui->top_bar = lv_obj_create(ui->screen);
    writeros_style_panel(ui->top_bar);
    lv_obj_set_scrollable(ui->top_bar, false);
    lv_obj_set_size(ui->top_bar, LV_PCT(100), 36);
    lv_obj_set_style_pad_all(ui->top_bar, 2, 0);
    lv_obj_set_style_pad_right(ui->top_bar, 10, 0);
    lv_obj_set_style_pad_column(ui->top_bar, 6, 0);
    lv_obj_set_layout(ui->top_bar, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(ui->top_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui->top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    static const struct { const char *label; int32_t width; } menus[] = {
        {"File", 52}, {"Edit", 52}, {"Structure", 90}, {"Search", 72},
        {"View", 54}, {"Pomodoro", 98}, {"Tools", 58}, {"Help", 54}
    };
    for(size_t index = 0U; index < MENU_COUNT; ++index) {
        lv_obj_t *button = create_menu_button(ui, menus[index].label, menus[index].width);
        lv_obj_add_event_cb(button, menu_button_event, LV_EVENT_CLICKED, ui);
    }
    const char *navigation[] = {"Prev", "Next", "Curr"};
    for(size_t index = 0U; index < 3U; ++index) {
        ui->navigation[index] = create_menu_button(ui, navigation[index], 54);
        lv_obj_add_event_cb(ui->navigation[index], navigation_event, LV_EVENT_CLICKED, ui);
    }
    spacer = lv_obj_create(ui->top_bar);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_set_height(spacer, 1);
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spacer, 0, 0);
    ui->project_name = lv_label_create(ui->top_bar);
    lv_obj_set_style_max_width(ui->project_name, LV_MAX(70, width - 880), 0);
    lv_label_set_long_mode(ui->project_name, LV_LABEL_LONG_MODE_DOTS);
    ui->save_state = lv_label_create(ui->top_bar);

    main_row = lv_obj_create(ui->screen);
    lv_obj_set_width(main_row, LV_PCT(100));
    lv_obj_set_flex_grow(main_row, 1);
    lv_obj_set_style_pad_all(main_row, 0, 0);
    lv_obj_set_style_pad_gap(main_row, 0, 0);
    lv_obj_set_style_border_width(main_row, 0, 0);
    lv_obj_set_layout(main_row, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(main_row, LV_FLEX_FLOW_ROW);

    ui->organizer = lv_obj_create(main_row);
    writeros_style_panel(ui->organizer);
    lv_obj_set_height(ui->organizer, LV_PCT(100));
    lv_obj_set_width(ui->organizer, width > 1280 ? 320 : 280);
    lv_obj_set_style_max_width(ui->organizer, (width * 38) / 100, 0);
    lv_obj_set_style_pad_all(ui->organizer, 0, 0);
    lv_obj_set_style_pad_right(ui->organizer, 18, 0);
    ui->organizer_rows = lv_obj_create(ui->organizer);
    lv_obj_set_size(ui->organizer_rows, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(ui->organizer_rows, 8, 0);
    lv_obj_set_style_pad_row(ui->organizer_rows, 2, 0);
    lv_obj_set_style_border_width(ui->organizer_rows, 0, 0);
    lv_obj_set_style_bg_opa(ui->organizer_rows, LV_OPA_TRANSP, 0);
    lv_obj_set_layout(ui->organizer_rows, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(ui->organizer_rows, LV_FLEX_FLOW_COLUMN);
    writeros_ui_attach_scrollbar(ui->organizer, ui->organizer_rows);

    ui->detail = lv_obj_create(main_row);
    lv_obj_set_height(ui->detail, LV_PCT(100));
    lv_obj_set_flex_grow(ui->detail, 1);
    lv_obj_set_style_border_width(ui->detail, 0, 0);
    lv_obj_set_style_bg_color(ui->detail, lv_color_hex(0xf5f3ee), 0);
    lv_obj_set_style_bg_opa(ui->detail, LV_OPA_COVER, 0);

    lv_obj_t *status_bar = lv_obj_create(ui->screen);
    writeros_style_panel(status_bar);
    lv_obj_set_size(status_bar, LV_PCT(100), 26);
    lv_obj_set_style_pad_all(status_bar, 0, 0);
    lv_obj_set_style_pad_hor(status_bar, 8, 0);
    lv_obj_set_style_pad_column(status_bar, 12, 0);
    lv_obj_set_flex_flow(status_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui->status = lv_label_create(status_bar);
    lv_label_set_long_mode(ui->status, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_flex_grow(ui->status, 1);
    writeros_ui_pomodoro_setup(ui, status_bar);

    if(width < 900 || height < 540) {
        writeros_ui_status(ui, "Unsupported display resolution — minimum 1024x600", true);
    }
    else writeros_ui_status(ui, "Ready · Tab moves focus · Ctrl+S Save · F4 Preview", false);
    writeros_ui_session_book(ui);
    writeros_ui_restore_book(ui);
    ui->page_writer = writeros_page_writer_create();
    if(ui->page_writer == NULL) {
        (void)fprintf(stderr, "writeros: background page writer unavailable; using foreground saves\n");
    }
    ui->autosave = lv_timer_create(writeros_ui_page_timer, 200, ui);
    return ui;
}

void writeros_ui_destroy(writeros_ui *ui)
{
    if(ui == NULL) return;
    writeros_ui_close_menu(ui);
    writeros_ui_close_modal(ui);
    if(ui->autosave != NULL) lv_timer_delete(ui->autosave);
    if(ui->pomodoro_timer != NULL) lv_timer_delete(ui->pomodoro_timer);
    writeros_ui_page_dispose(ui);
    writeros_session_close(ui->session);
    writeros_page_writer_destroy(ui->page_writer);
    writeros_ui_history_clear(&ui->tree_undo);
    writeros_ui_history_clear(&ui->tree_redo);
    free(ui->clipboard);
    writeros_clipboard_destroy(ui->organizer_clipboard);
    writeros_ui_bell_reap(ui);
    ui->rebuilding_rows = true;
    lv_obj_clean(ui->screen);
    if(ui->editor_font != NULL) lv_tiny_ttf_destroy(ui->editor_font);
    free(ui->editor_font_bytes);
    for(size_t index = 0U; index < ui->expanded_count; ++index) free(ui->expanded[index]);
    free(ui->expanded);
    free(ui->rows);
    writeros_projects_free(ui->project_entries, ui->project_entry_count);
    free(ui->book_path);
    free(ui->data_root);
    writeros_book_destroy(ui->book);
    if(ui->group != NULL) lv_group_delete(ui->group);
    free(ui);
}

void writeros_ui_set_data_root(writeros_ui *ui, const char *path, bool writable)
{
    free(ui->data_root);
    ui->data_root = path != NULL ? duplicate_text(path) : NULL;
    ui->library_writable = ui->data_root != NULL && writable;
    if(ui->data_root != NULL) {
        writeros_settings settings;
        writeros_error error;
        if(writeros_settings_load(ui->data_root, false, &settings, &error) == 0) {
            ui->pomodoro_focus = settings.focus_minutes;
            ui->pomodoro_interval = settings.break_minutes;
            ui->shell_shortcut = settings.shell_shortcut;
            (void)writeros_ui_set_editor_font(ui, settings.font, settings.font_size, false);
        }
        else writeros_ui_show_error(ui, &error);
    }
    if(ui->book == NULL) writeros_ui_library_rebuild(ui);
}

bool writeros_ui_save_preferences(writeros_ui *ui, uint32_t focus, uint32_t interval,
                                  writeros_font_family family, uint32_t size)
{
    if(!ui->library_writable) return true;
    writeros_settings settings;
    writeros_error error;
    if(writeros_settings_load(ui->data_root, false, &settings, &error) == 0) {
        settings.focus_minutes = focus;
        settings.break_minutes = interval;
        settings.font = family;
        settings.font_size = size;
        if(writeros_settings_save(ui->data_root, &settings, &error) == 0) return true;
    }
    writeros_ui_show_error(ui, &error);
    return false;
}

void writeros_ui_restore_book(writeros_ui *ui)
{
    ui->selection = NULL;
    if(ui->book != NULL && ui->book->child_count > 0U) {
        writeros_node *saved = writeros_book_find(ui->book, ui->book->open_page_id);
        if(saved != NULL && saved->type == WRITEROS_NODE_PAGE) {
            ui->selection = saved;
            ui->restoring_editor = true;
            for(writeros_node *parent = saved->parent; parent != NULL; parent = parent->parent) {
                writeros_ui_set_expanded(ui, parent, true);
            }
        }
        else {
            ui->selection = ui->book->children[0];
            writeros_ui_set_expanded(ui, ui->selection, true);
            if(ui->selection->child_count > 0U) writeros_ui_set_expanded(ui, ui->selection->children[0], true);
        }
    }
    writeros_ui_render(ui);
    if(ui->restoring_editor && ui->editor != NULL) lv_group_focus_obj(ui->editor);
    ui->restoring_editor = false;
}

void writeros_ui_overlay_begin(writeros_ui *ui)
{
    if(ui == NULL) return;
    writeros_ui_overlay_end(ui);
    ui->overlay_group = lv_group_create();
    if(ui->keyboard != NULL && ui->overlay_group != NULL) {
        lv_indev_set_group(ui->keyboard, ui->overlay_group);
    }
}

void writeros_ui_overlay_end(writeros_ui *ui)
{
    if(ui == NULL) return;
    if(ui->keyboard != NULL) lv_indev_set_group(ui->keyboard, ui->group);
    if(ui->overlay_group != NULL) lv_group_delete(ui->overlay_group);
    ui->overlay_group = NULL;
}

void writeros_ui_status(writeros_ui *ui, const char *message, bool error)
{
    if(ui == NULL || ui->status == NULL) return;
    lv_label_set_text(ui->status, message != NULL ? message : "");
    lv_obj_set_style_text_color(ui->status, lv_color_hex(error ? 0x8d2020 : 0x222522), 0);
}

void writeros_ui_update_save_state(writeros_ui *ui, bool failed)
{
    ui->save_failed = failed;
    if(ui->read_only) {
        lv_label_set_text(ui->save_state, "Read-only");
        lv_obj_set_style_text_color(ui->save_state, lv_color_hex(0x8d2020), 0);
    }
    else if(failed) {
        lv_label_set_text(ui->save_state, "! Save failed");
        lv_obj_set_style_text_color(ui->save_state, lv_color_hex(0x8d2020), 0);
    }
    else if(ui->book == NULL) {
        lv_label_set_text(ui->save_state, "");
    }
    else if(ui->book->dirty || ui->page_dirty) {
        lv_label_set_text(ui->save_state, "● Unsaved");
        lv_obj_set_style_text_color(ui->save_state, lv_color_hex(0xa12828), 0);
    }
    else {
        lv_label_set_text(ui->save_state, "● Saved");
        lv_obj_set_style_text_color(ui->save_state, lv_color_hex(0x315c4b), 0);
    }
}

void writeros_ui_render(writeros_ui *ui)
{
    lv_obj_t *structure = lv_obj_get_child(ui->top_bar, MENU_STRUCTURE);
    lv_obj_t *view = lv_obj_get_child(ui->top_bar, MENU_VIEW);
    bool library = ui->book == NULL;
    lv_label_set_text(lv_obj_get_child(structure, 0), library ? "Book" : "Structure");
    lv_obj_set_hidden(lv_obj_get_child(ui->top_bar, MENU_EDIT), library);
    lv_obj_set_hidden(lv_obj_get_child(ui->top_bar, MENU_SEARCH), library);
    lv_obj_set_hidden(lv_obj_get_child(ui->top_bar, MENU_POMODORO), library);
    for(size_t index = 0U; index < 3U; ++index) lv_obj_set_hidden(ui->navigation[index], library);
    if(library) {
        lv_obj_add_state(view, LV_STATE_DISABLED);
    }
    else {
        lv_obj_remove_state(view, LV_STATE_DISABLED);
        writeros_projects_free(ui->project_entries, ui->project_entry_count);
        ui->project_entries = NULL;
        ui->project_entry_count = 0U;
    }
    lv_label_set_text(ui->project_name, ui->book != NULL ? ui->book->title : "");
    writeros_ui_organizer_rebuild(ui);
    writeros_ui_detail_rebuild(ui);
    if(library) writeros_ui_library_rebuild(ui);
    writeros_ui_refresh_navigation(ui);
    writeros_ui_update_save_state(ui, ui->save_failed);
}

void writeros_ui_select(writeros_ui *ui, writeros_node *node)
{
    if(!writeros_ui_focus_node(ui, node)) return;
    writeros_ui_organizer_clear_batch(ui);
    writeros_ui_organizer_refresh_selection(ui);
    writeros_ui_refresh_navigation(ui);
}

bool writeros_ui_reveal_node(writeros_ui *ui, writeros_node *node)
{
    if(node == NULL || !writeros_ui_focus_node(ui, node)) return false;
    bool expanded = false;
    for(writeros_node *parent = node->parent; parent != NULL; parent = parent->parent) {
        if(!writeros_ui_is_expanded(ui, parent)) {
            writeros_ui_set_expanded(ui, parent, true);
            expanded = true;
        }
    }
    if(expanded) writeros_ui_organizer_rebuild(ui);
    else {
        writeros_ui_organizer_clear_batch(ui);
        writeros_ui_organizer_refresh_selection(ui);
    }
    for(size_t index = 0U; index < ui->row_count; ++index) {
        if(ui->rows[index].node == node) {
            lv_group_focus_obj(ui->rows[index].object);
            break;
        }
    }
    return true;
}

bool writeros_ui_focus_node(writeros_ui *ui, writeros_node *node)
{
    if(ui == NULL) return false;
    if(ui->selection != node) {
        if(!writeros_ui_page_flush(ui, false)) return false;
        ui->selection = node;
        writeros_ui_detail_rebuild(ui);
    }
    ui->editing_text = false;
    return true;
}

bool writeros_ui_is_expanded(const writeros_ui *ui, const writeros_node *node)
{
    if(ui == NULL || node == NULL) return false;
    for(size_t index = 0U; index < ui->expanded_count; ++index) {
        if(strcmp(ui->expanded[index], node->id) == 0) return true;
    }
    return false;
}

void writeros_ui_set_expanded(writeros_ui *ui, const writeros_node *node, bool expanded)
{
    size_t index;
    if(ui == NULL || node == NULL || node->type == WRITEROS_NODE_PAGE) return;
    for(index = 0U; index < ui->expanded_count; ++index) {
        if(strcmp(ui->expanded[index], node->id) == 0) break;
    }
    if(expanded && index == ui->expanded_count) {
        if(ui->expanded_count == ui->expanded_capacity) {
            size_t capacity = ui->expanded_capacity == 0U ? 16U : ui->expanded_capacity * 2U;
            char **resized = realloc(ui->expanded, capacity * sizeof(*resized));
            if(resized == NULL) return;
            ui->expanded = resized;
            ui->expanded_capacity = capacity;
        }
        ui->expanded[ui->expanded_count] = duplicate_text(node->id);
        if(ui->expanded[ui->expanded_count] != NULL) ++ui->expanded_count;
    }
    else if(!expanded && index < ui->expanded_count) {
        free(ui->expanded[index]);
        memmove(ui->expanded + index, ui->expanded + index + 1U,
                (ui->expanded_count - index - 1U) * sizeof(*ui->expanded));
        --ui->expanded_count;
    }
}

static void expand_tree(writeros_ui *ui, writeros_node *node)
{
    if(node->type != WRITEROS_NODE_PAGE) writeros_ui_set_expanded(ui, node, true);
    for(size_t index = 0U; index < node->child_count; ++index) expand_tree(ui, node->children[index]);
}

void writeros_ui_set_all_expanded(writeros_ui *ui, bool expanded)
{
    if(!expanded) {
        for(size_t index = 0U; index < ui->expanded_count; ++index) free(ui->expanded[index]);
        ui->expanded_count = 0U;
        return;
    }
    for(size_t index = 0U; index < ui->book->child_count; ++index) expand_tree(ui, ui->book->children[index]);
}

static void select_visible_delta(writeros_ui *ui, int delta, bool extend)
{
    size_t index;
    if(ui->row_count == 0U) return;
    for(index = 0U; index < ui->row_count; ++index) if(ui->rows[index].node == ui->selection) break;
    if(index == ui->row_count) {
        writeros_ui_organizer_select_row(ui, 0U, 0U);
        lv_group_focus_obj(ui->rows[0].object);
        return;
    }
    do {
        if(delta < 0 && index > 0U) --index;
        else if(delta > 0 && index + 1U < ui->row_count) ++index;
        else return;
    } while(extend && ui->rows[index].node->type != ui->selection->type);
    writeros_ui_organizer_select_row(ui, index, extend ? WRITEROS_MOD_SHIFT : 0U);
    if(ui->selection == ui->rows[index].node) lv_group_focus_obj(ui->rows[index].object);
}

bool writeros_ui_handle_key(writeros_key key, bool pressed, uint32_t modifiers, void *context)
{
    writeros_ui *ui = context;
    if(ui == NULL) return false;
    ui->modifiers = modifiers;
    if(!pressed) return false;
    if(ui->modal != NULL) {
        if(ui->book == NULL && (key == WRITEROS_KEY_POWER ||
           (key == WRITEROS_KEY_Q && (modifiers & WRITEROS_MOD_CTRL) != 0U))) {
            writeros_ui_close_modal(ui);
            writeros_ui_activate(ui, UI_ACTION_EXIT);
            return true;
        }
        if(key != WRITEROS_KEY_ESCAPE) return false;
        writeros_ui_close_modal(ui);
        return true;
    }
    if(key == WRITEROS_KEY_POWER) {
        writeros_ui_close_menu(ui);
        writeros_ui_activate(ui, UI_ACTION_EXIT);
        return true;
    }
    if(writeros_ui_console_key(ui, key, modifiers)) return true;
    if(key == WRITEROS_KEY_F5 || key == WRITEROS_KEY_F6 || key == WRITEROS_KEY_F8) {
        writeros_ui_pomodoro_action(ui, key == WRITEROS_KEY_F5 ? UI_ACTION_TIMER_START :
                                   key == WRITEROS_KEY_F6 ? UI_ACTION_TIMER_PAUSE : UI_ACTION_TIMER_STOP);
        return true;
    }
    if(ui->menu_popup != NULL) {
        if(key == WRITEROS_KEY_ESCAPE || key == WRITEROS_KEY_ALT) writeros_ui_close_menu(ui);
        else if(key == WRITEROS_KEY_UP) lv_group_focus_prev(ui->overlay_group);
        else if(key == WRITEROS_KEY_DOWN) lv_group_focus_next(ui->overlay_group);
        else if(ui->menu_anchor != NULL && (key == WRITEROS_KEY_LEFT || key == WRITEROS_KEY_RIGHT)) {
            int32_t offset = key == WRITEROS_KEY_LEFT ? MENU_COUNT - 1 : 1;
            int32_t index = lv_obj_get_index(ui->menu_anchor);
            lv_obj_t *anchor;
            do {
                index = (index + offset) % MENU_COUNT;
                anchor = lv_obj_get_child(ui->top_bar, index);
            } while(lv_obj_is_hidden(anchor) || lv_obj_has_state(anchor, LV_STATE_DISABLED));
            lv_group_focus_obj(anchor);
            writeros_ui_open_menu(ui, anchor, lv_label_get_text(lv_obj_get_child(anchor, 0)));
        }
        else return false;
        return true;
    }
    if(key == WRITEROS_KEY_ALT) {
        lv_obj_t *file = lv_obj_get_child(ui->top_bar, MENU_FILE);
        lv_group_focus_obj(file);
        writeros_ui_open_menu(ui, file, "File");
        return true;
    }
    if(key == WRITEROS_KEY_F4) {
        writeros_ui_toggle_preview(ui);
        return true;
    }
    if(key == WRITEROS_KEY_CONTEXT || (key == WRITEROS_KEY_F10 && (modifiers & WRITEROS_MOD_SHIFT) != 0U)) {
        if(ui->book == NULL && ui->project_entry_count > 0U) {
            lv_area_t point;
            lv_obj_get_coords(writeros_ui_library_row(ui, ui->project_selection), &point);
            writeros_ui_open_library_menu(ui, ui->project_selection, point.x1 + 16, point.y2 + 1);
            return true;
        }
        if(ui->editor != NULL && lv_group_get_focused(ui->group) == ui->editor) {
            lv_area_t point;
            lv_obj_get_coords(ui->editor, &point);
            writeros_ui_open_editor_menu(ui, point.x1 + 16, point.y1 + 16);
            return true;
        }
        for(size_t index = 0U; index < ui->row_count; ++index) {
            if(ui->rows[index].node == ui->selection) {
                lv_area_t point;
                lv_obj_get_coords(ui->rows[index].object, &point);
                writeros_ui_open_organizer_menu(ui, ui->selection, point.x1 + 16, point.y2 + 1);
                break;
            }
        }
        return true;
    }
    if(ui->editor != NULL && lv_group_get_focused(ui->group) == ui->editor &&
       writeros_ui_editor_key(ui, key, modifiers)) return true;
    if((modifiers & WRITEROS_MOD_CTRL) != 0U) {
        if(key == WRITEROS_KEY_S && (modifiers & WRITEROS_MOD_SHIFT) == 0U) writeros_ui_activate(ui, UI_ACTION_SAVE);
        else if(ui->book != NULL && (modifiers & (WRITEROS_MOD_SHIFT | WRITEROS_MOD_ALT)) == 0U &&
                (key == WRITEROS_KEY_X || key == WRITEROS_KEY_C || key == WRITEROS_KEY_V)) {
            writeros_ui_activate(ui, key == WRITEROS_KEY_X ? UI_ACTION_CUT :
                                 key == WRITEROS_KEY_C ? UI_ACTION_COPY : UI_ACTION_PASTE);
        }
        else if(ui->book != NULL && key == WRITEROS_KEY_SPACE && !ui->editing_text) {
            for(size_t index = 0U; index < ui->row_count; ++index) {
                if(ui->rows[index].node == ui->selection) writeros_ui_organizer_select_row(ui, index, WRITEROS_MOD_CTRL);
            }
        }
        else if(key == WRITEROS_KEY_R) writeros_ui_activate(ui, UI_ACTION_RELOAD);
        else if(key == WRITEROS_KEY_Q) writeros_ui_activate(ui, UI_ACTION_EXIT);
        else if(key == WRITEROS_KEY_O && (ui->book == NULL || ui->data_root != NULL)) {
            if(ui->book == NULL) writeros_ui_open_menu(ui, lv_obj_get_child(ui->top_bar, MENU_STRUCTURE), "Book");
            else writeros_ui_open_menu(ui, lv_obj_get_child(ui->top_bar, MENU_FILE), "File");
        }
        else if(key == WRITEROS_KEY_W && ui->data_root != NULL) writeros_ui_activate(ui, UI_ACTION_CLOSE_BOOK);
        else if(key == WRITEROS_KEY_N && ui->book == NULL) writeros_ui_activate(ui, UI_ACTION_NEW_PROJECT);
        else if(key == WRITEROS_KEY_F) writeros_ui_activate(ui, UI_ACTION_SEARCH);
        else if(key == WRITEROS_KEY_Z) writeros_ui_activate(ui, UI_ACTION_UNDO);
        else if(key == WRITEROS_KEY_Y) writeros_ui_activate(ui, UI_ACTION_REDO);
        else if(key == WRITEROS_KEY_M) writeros_ui_activate(ui, ui->move_id[0] == '\0' ?
                                                            UI_ACTION_MARK_MOVE : UI_ACTION_MOVE_HERE);
        else if(key == WRITEROS_KEY_UP || key == WRITEROS_KEY_DOWN) {
            if(ui->book == NULL) writeros_ui_library_move(ui, key == WRITEROS_KEY_UP ? -1 : 1);
            else writeros_ui_activate(ui, key == WRITEROS_KEY_UP ? UI_ACTION_MOVE_UP : UI_ACTION_MOVE_DOWN);
        }
        else if(key == WRITEROS_KEY_S && (modifiers & WRITEROS_MOD_SHIFT) != 0U) writeros_ui_activate(ui, UI_ACTION_ADD_SECTION);
        else if(key == WRITEROS_KEY_C && (modifiers & WRITEROS_MOD_SHIFT) != 0U) writeros_ui_activate(ui, UI_ACTION_ADD_CHAPTER);
        else if(key == WRITEROS_KEY_P && (modifiers & WRITEROS_MOD_SHIFT) != 0U) writeros_ui_activate(ui, UI_ACTION_ADD_PAGE);
        else if(key == WRITEROS_KEY_RIGHT && (modifiers & WRITEROS_MOD_SHIFT) != 0U) writeros_ui_activate(ui, UI_ACTION_EXPAND_ALL);
        else if(key == WRITEROS_KEY_LEFT && (modifiers & WRITEROS_MOD_SHIFT) != 0U) writeros_ui_activate(ui, UI_ACTION_COLLAPSE_ALL);
        else return false;
        return true;
    }
    if(ui->book == NULL) {
        lv_obj_t *focused = lv_group_get_focused(ui->group);
        if(focused == NULL || lv_obj_get_parent(focused) != ui->organizer_rows) return false;
        if(key == WRITEROS_KEY_ENTER) writeros_ui_activate(ui, UI_ACTION_OPEN_PROJECT);
        else if(key == WRITEROS_KEY_F2) writeros_ui_activate(ui, UI_ACTION_RENAME_PROJECT);
        else if(key == WRITEROS_KEY_UP || key == WRITEROS_KEY_DOWN) {
            writeros_ui_library_move(ui, key == WRITEROS_KEY_UP ? -1 : 1);
        }
        else return false;
        return true;
    }
    if(ui->editor != NULL && lv_group_get_focused(ui->group) == ui->editor && key != WRITEROS_KEY_F2) return false;
    if(key == WRITEROS_KEY_ENTER && ui->editor != NULL && ui->preview == NULL) {
        lv_obj_t *focused = lv_group_get_focused(ui->group);
        if(focused != NULL && lv_obj_get_parent(focused) == ui->top_bar) return false;
        lv_group_focus_obj(ui->editor);
    }
    else if(key == WRITEROS_KEY_F2) writeros_ui_activate(ui, UI_ACTION_RENAME);
    else if(key == WRITEROS_KEY_DELETE) writeros_ui_activate(ui, UI_ACTION_DELETE);
    else if(key == WRITEROS_KEY_UP || key == WRITEROS_KEY_DOWN) {
        select_visible_delta(ui, key == WRITEROS_KEY_UP ? -1 : 1, (modifiers & WRITEROS_MOD_SHIFT) != 0U);
    }
    else if((key == WRITEROS_KEY_HOME || key == WRITEROS_KEY_END) && ui->row_count > 0U) {
        ui_row *row = &ui->rows[key == WRITEROS_KEY_HOME ? 0U : ui->row_count - 1U];
        writeros_ui_select(ui, row->node);
        if(ui->selection == row->node) lv_group_focus_obj(row->object);
    }
    else if((key == WRITEROS_KEY_ENTER || key == WRITEROS_KEY_SPACE) && ui->selection != NULL &&
            ui->selection->type != WRITEROS_NODE_PAGE) {
        lv_obj_t *focused = lv_group_get_focused(ui->group);
        if(focused == NULL || lv_obj_get_parent(focused) != ui->organizer_rows) return false;
        writeros_ui_set_expanded(ui, ui->selection, !writeros_ui_is_expanded(ui, ui->selection));
        writeros_ui_render(ui);
    }
    else if(key == WRITEROS_KEY_RIGHT && ui->selection != NULL) {
        if(ui->selection->type != WRITEROS_NODE_PAGE && !writeros_ui_is_expanded(ui, ui->selection)) {
            writeros_ui_set_expanded(ui, ui->selection, true);
            writeros_ui_render(ui);
        }
        else if(ui->selection->child_count > 0U) writeros_ui_select(ui, ui->selection->children[0]);
    }
    else if(key == WRITEROS_KEY_LEFT && ui->selection != NULL) {
        if(ui->selection->type != WRITEROS_NODE_PAGE && writeros_ui_is_expanded(ui, ui->selection)) {
            writeros_ui_set_expanded(ui, ui->selection, false);
            writeros_ui_render(ui);
        }
        else if(ui->selection->parent != NULL) writeros_ui_select(ui, ui->selection->parent);
    }
    else return false;
    return true;
}

void writeros_ui_handle_context(int32_t x, int32_t y, void *context)
{
    writeros_ui *ui = context;
    if(ui == NULL || ui->modal != NULL) return;
    lv_area_t visible;
    if(ui->editor != NULL && ui->preview == NULL) {
        lv_obj_get_coords(ui->editor, &visible);
        if(x >= visible.x1 && x <= visible.x2 && y >= visible.y1 && y <= visible.y2) {
            writeros_ui_open_editor_menu(ui, x, y);
            return;
        }
    }
    lv_obj_get_content_coords(ui->organizer, &visible);
    if(x < visible.x1 || x > visible.x2 || y < visible.y1 || y > visible.y2) return;
    if(ui->book == NULL) {
        for(size_t index = 0U; index < ui->project_entry_count; ++index) {
            lv_area_t row;
            lv_obj_get_coords(writeros_ui_library_row(ui, index), &row);
            if(x >= row.x1 && x <= row.x2 && y >= row.y1 && y <= row.y2) {
                writeros_ui_open_library_menu(ui, index, x, y);
                return;
            }
        }
        return;
    }
    for(size_t index = 0U; index < ui->row_count; ++index) {
        lv_area_t row;
        lv_obj_get_coords(ui->rows[index].object, &row);
        if(x >= row.x1 && x <= row.x2 && y >= row.y1 && y <= row.y2) {
            writeros_ui_open_organizer_menu(ui, ui->rows[index].node, x, y);
            return;
        }
    }
}

bool writeros_ui_should_exit(const writeros_ui *ui)
{
    return ui != NULL && ui->exit_requested;
}

void writeros_ui_bind_keyboard(writeros_ui *ui, lv_indev_t *keyboard)
{
    if(ui == NULL || keyboard == NULL) return;
    ui->keyboard = keyboard;
    lv_indev_set_group(keyboard, ui->overlay_group != NULL ? ui->overlay_group : ui->group);
}

void writeros_ui_set_read_only(writeros_ui *ui, bool read_only)
{
    if(ui == NULL) return;
    ui->read_only = read_only;
    if(ui->editor != NULL) {
        if(read_only) lv_obj_add_state(ui->editor, LV_STATE_DISABLED);
        else lv_obj_remove_state(ui->editor, LV_STATE_DISABLED);
    }
    if(read_only) writeros_ui_status(ui, "Data is read-only — navigation remains available", true);
    writeros_ui_update_save_state(ui, false);
}

void writeros_ui_show_error(writeros_ui *ui, const writeros_error *error)
{
    char message[700];
    if(ui == NULL || error == NULL) return;
    (void)snprintf(message, sizeof(message), "%s at %s: %s",
                   writeros_error_code_name(error->code), error->path, error->message);
    (void)fprintf(stderr, "writeros: %s (errno %d)\n", message, error->system_errno);
    if(error->system_errno == EROFS) writeros_ui_status(ui, "The data partition is read-only", true);
    else if(error->system_errno == ENOSPC) writeros_ui_status(ui, "The data partition is full", true);
    else if(error->system_errno == EIO) writeros_ui_status(ui, "The data drive reported an I/O error", true);
    else writeros_ui_status(ui, message, true);
    writeros_ui_update_save_state(ui, true);
}

