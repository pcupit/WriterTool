#include "ui_internal.h"

#include "writeros/persistence.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void menu_item_event(lv_event_t *event)
{
    ui_action_binding *binding = lv_event_get_user_data(event);
    if(lv_event_get_code(event) == LV_EVENT_CLICKED) {
        writeros_ui *ui = binding->ui;
        ui_action action = binding->action;
        lv_area_t anchor;
        if(action == UI_ACTION_MARKDOWN_MENU) lv_obj_get_coords(ui->menu_popup, &anchor);
        writeros_ui_close_menu(ui);
        if(action == UI_ACTION_MARKDOWN_MENU) writeros_ui_open_markdown_menu(ui, anchor.x1, anchor.y1);
        else writeros_ui_activate(ui, action);
    }
}

static void dismiss_menu_event(lv_event_t *event)
{
    writeros_ui_close_menu(lv_event_get_user_data(event));
}

static void add_shortcut_item(writeros_ui *ui, const char *label_text, const char *shortcut, ui_action action, bool enabled)
{
    lv_obj_t *button;
    lv_obj_t *label;
    ui_action_binding *binding;
    if(ui->action_binding_count >= sizeof(ui->action_bindings) / sizeof(ui->action_bindings[0])) return;
    binding = &ui->action_bindings[ui->action_binding_count++];
    binding->ui = ui;
    binding->action = action;
    button = lv_button_create(ui->menu_popup);
    lv_obj_set_size(button, LV_PCT(100), 34);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, 0);
    lv_color_t foreground = lv_color_hex(ui->colours.rgb[WRITEROS_MENU_TEXT]);
    lv_color_t background = lv_color_hex(ui->colours.rgb[WRITEROS_MENU_BACKGROUND]);
    lv_obj_set_style_bg_color(button, lv_color_mix(foreground, background, 26U), LV_STATE_FOCUSED | LV_STATE_HOVERED);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_FOCUSED | LV_STATE_HOVERED);
    /* Reserve the focus border's space on every row so its shortcut stays fixed. */
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN);
    lv_obj_set_style_border_opa(button, LV_OPA_TRANSP, LV_PART_MAIN);
    writeros_style_focusable(button);
    label = lv_label_create(button);
    lv_label_set_text(label, label_text);
    lv_color_t text_color = enabled ? foreground : lv_color_mix(foreground, background, 136U);
    lv_obj_set_style_text_color(label, text_color, 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 4, 0);
    if(shortcut != NULL) {
        /* M13-06: Proportional text and changing captions share the same right edge. */
        lv_obj_t *key = lv_label_create(button);
        lv_label_set_text(key, shortcut);
        lv_obj_set_style_text_color(key, text_color, 0);
        lv_obj_align(key, LV_ALIGN_RIGHT_MID, -4, 0);
    }
    lv_obj_add_event_cb(button, menu_item_event, LV_EVENT_CLICKED, binding);
    if(enabled && ui->overlay_group != NULL) lv_group_add_obj(ui->overlay_group, button);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

static void add_item(writeros_ui *ui, const char *label_text, ui_action action, bool enabled)
{
    add_shortcut_item(ui, label_text, NULL, action, enabled);
}

void writeros_ui_close_menu(writeros_ui *ui)
{
    if(ui == NULL || ui->menu_popup == NULL) return;
    lv_obj_delete(ui->menu_backdrop);
    ui->menu_backdrop = NULL;
    ui->menu_anchor = NULL;
    ui->menu_popup = NULL;
    ui->action_binding_count = 0U;
    writeros_ui_overlay_end(ui);
}

static void start_menu(writeros_ui *ui, int32_t x, int32_t y, int32_t width)
{
    writeros_ui_close_menu(ui);
    writeros_ui_overlay_begin(ui);
    ui->menu_backdrop = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ui->menu_backdrop);
    lv_obj_set_size(ui->menu_backdrop, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(ui->menu_backdrop, false);
    lv_obj_add_event_cb(ui->menu_backdrop, dismiss_menu_event, LV_EVENT_CLICKED, ui);
    ui->menu_popup = lv_obj_create(ui->menu_backdrop);
    writeros_style_panel(ui->menu_popup);
    lv_obj_set_style_bg_color(ui->menu_popup, lv_color_hex(ui->colours.rgb[WRITEROS_MENU_BACKGROUND]), 0);
    lv_obj_set_width(ui->menu_popup, width);
    lv_obj_set_height(ui->menu_popup, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(ui->menu_popup, 4, 0);
    lv_obj_set_style_pad_row(ui->menu_popup, 1, 0);
    lv_obj_set_layout(ui->menu_popup, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(ui->menu_popup, LV_FLEX_FLOW_COLUMN);
    int32_t right = lv_display_get_horizontal_resolution(lv_display_get_default()) - width;
    lv_obj_set_pos(ui->menu_popup, LV_CLAMP(0, x, right), y);
    ui->action_binding_count = 0U;
}

static void fit_context_menu(writeros_ui *ui, int32_t y)
{
    lv_obj_update_layout(ui->menu_popup);
    int32_t bottom = lv_display_get_vertical_resolution(lv_display_get_default()) - lv_obj_get_height(ui->menu_popup);
    lv_obj_set_y(ui->menu_popup, LV_CLAMP(0, y, bottom));
}

void writeros_ui_open_organizer_menu(writeros_ui *ui, writeros_node *node, int32_t x, int32_t y)
{
    if(node == NULL) return;
    writeros_ui_close_menu(ui);
    bool marked = false;
    for(size_t index = 0U; ui->batch_selecting && index < ui->row_count; ++index) {
        if(ui->rows[index].node == node) marked = ui->rows[index].marked;
    }
    if(marked) {
        if(!writeros_ui_focus_node(ui, node)) return;
        writeros_ui_organizer_refresh_selection(ui);
        writeros_ui_refresh_navigation(ui);
    }
    else writeros_ui_select(ui, node);
    if(ui->selection != node) return;
    start_menu(ui, x, y, 235);
    add_item(ui, "Edit summary", UI_ACTION_SYNOPSIS, !ui->read_only);
    add_item(ui, "Rename", UI_ACTION_RENAME, !ui->read_only);
    add_item(ui, "Cut", UI_ACTION_CUT, writeros_ui_organizer_clipboard_enabled(ui, UI_ACTION_CUT));
    add_item(ui, "Copy", UI_ACTION_COPY, writeros_ui_organizer_clipboard_enabled(ui, UI_ACTION_COPY));
    add_item(ui, "Paste", UI_ACTION_PASTE, writeros_ui_organizer_clipboard_enabled(ui, UI_ACTION_PASTE));
    add_item(ui, "Find", UI_ACTION_FIND_BRANCH, true);
    add_item(ui, "Find and Replace", UI_ACTION_REPLACE_BRANCH, !ui->read_only);
    add_item(ui, "Move Up", UI_ACTION_MOVE_UP, !ui->read_only && writeros_can_move(ui->book, node, -1));
    add_item(ui, "Move Down", UI_ACTION_MOVE_DOWN, !ui->read_only && writeros_can_move(ui->book, node, 1));
    add_item(ui, "Scroll to Top", UI_ACTION_SCROLL_TOP, true);
    add_item(ui, "Scroll to Bottom", UI_ACTION_SCROLL_BOTTOM, true);
    fit_context_menu(ui, y);
}

void writeros_ui_open_editor_menu(writeros_ui *ui, int32_t x, int32_t y)
{
    start_menu(ui, x, y, 235);
    add_item(ui, "Find", UI_ACTION_FIND_PAGE, true);
    add_item(ui, "Find and Replace", UI_ACTION_REPLACE_PAGE, !ui->read_only);
    add_item(ui, "Format Markdown", UI_ACTION_MARKDOWN_MENU, !ui->read_only && ui->preview == NULL);
    fit_context_menu(ui, y);
}

void writeros_ui_open_markdown_menu(writeros_ui *ui, int32_t x, int32_t y)
{
    if(ui->editor == NULL || ui->preview != NULL || ui->read_only || ui->modal != NULL) return;
    start_menu(ui, x, y, 215);
    static const char *const formats[] = {
        "Bold", "Italic", "Inline code", "Link", "Heading", "Subheading",
        "Block quote", "Bulleted list", "Numbered list", "Code block"
    };
    for(size_t index = 0U; index < sizeof(formats) / sizeof(formats[0]); ++index)
        add_item(ui, formats[index], (ui_action)(UI_ACTION_MD_BOLD + index), true);
    fit_context_menu(ui, y);
}

void writeros_ui_open_library_menu(writeros_ui *ui, size_t index, int32_t x, int32_t y)
{
    if(!writeros_ui_library_select(ui, index)) return;
    lv_group_focus_obj(writeros_ui_library_row(ui, index));
    start_menu(ui, x, y, 210);
    add_shortcut_item(ui, "Rename", "F2", UI_ACTION_RENAME_PROJECT, ui->library_writable);
    fit_context_menu(ui, y);
}

static bool clipboard_enabled(writeros_ui *ui, ui_action action)
{
    return ui->editing_text ? writeros_ui_text_clipboard_enabled(ui, action) :
           writeros_ui_organizer_clipboard_enabled(ui, action);
}

void writeros_ui_open_menu(writeros_ui *ui, lv_obj_t *anchor, const char *name)
{
    lv_area_t coordinates;
    if(ui->modal != NULL) return;
    if(ui->book == NULL && (strcmp(name, "Structure") == 0 || strcmp(name, "Search") == 0)) {
        writeros_ui_close_menu(ui);
        return;
    }
    lv_obj_get_coords(anchor, &coordinates);
    start_menu(ui, coordinates.x1, coordinates.y2 + 1, 300);
    ui->menu_anchor = anchor;
    if(strcmp(name, "File") == 0) {
        if(ui->book != NULL) {
            add_shortcut_item(ui, "Save", "Ctrl+S", UI_ACTION_SAVE, !ui->read_only);
            add_shortcut_item(ui, "Reload", "Ctrl+R", UI_ACTION_RELOAD, true);
        }
        if(ui->book != NULL && ui->data_root != NULL) {
#ifdef __linux__
            add_item(ui, "Export as Markdown", UI_ACTION_EXPORT_MARKDOWN, true);
            add_item(ui, "Export as HTML", UI_ACTION_EXPORT_HTML, true);
            add_item(ui, "Export as Word", UI_ACTION_EXPORT_WORD, true);
            add_item(ui, "Export as ZIP", UI_ACTION_EXPORT_ZIP, true);
#endif
            add_item(ui, "Save snapshot", UI_ACTION_SNAPSHOT, !ui->read_only);
            add_item(ui, "Version history", UI_ACTION_HISTORY, ui->library_writable);
        }
        if(ui->book == NULL && ui->library_writable) {
            add_item(ui, "Create from template", UI_ACTION_TEMPLATE_PROJECT, true);
            add_item(ui, "Archive book", UI_ACTION_ARCHIVE_PROJECT, ui->project_entry_count > 0U &&
                     !ui->project_entries[ui->project_selection].archived);
        }
        if(ui->book != NULL) add_shortcut_item(ui, "Close Book", "Ctrl+W", UI_ACTION_CLOSE_BOOK, ui->data_root != NULL);
        add_shortcut_item(ui, "Shut down", "Ctrl+Q", UI_ACTION_EXIT, true);
    }
    else if(strcmp(name, "Book") == 0) {
        if(ui->book == NULL) {
            bool selected = ui->project_entry_count > 0U;
            add_shortcut_item(ui, "Create", "Ctrl+N", UI_ACTION_NEW_PROJECT, ui->library_writable);
            add_shortcut_item(ui, "Open", "Enter", UI_ACTION_OPEN_PROJECT, selected);
            add_shortcut_item(ui, "Rename", "F2", UI_ACTION_RENAME_PROJECT, selected && ui->library_writable);
            add_item(ui, "Import book", UI_ACTION_IMPORT_BOOK, ui->library_writable);
        }
    }
    else if(strcmp(name, "Structure") == 0) {
        add_shortcut_item(ui, "Add Section", "Ctrl+Shift+S", UI_ACTION_ADD_SECTION,
                 writeros_can_add(ui->book, ui->selection, WRITEROS_NODE_SECTION));
        add_shortcut_item(ui, "Add Chapter", "Ctrl+Shift+C", UI_ACTION_ADD_CHAPTER,
                 writeros_can_add(ui->book, ui->selection, WRITEROS_NODE_CHAPTER));
        add_shortcut_item(ui, "Add Page", "Ctrl+Shift+P", UI_ACTION_ADD_PAGE,
                 writeros_can_add(ui->book, ui->selection, WRITEROS_NODE_PAGE));
        add_shortcut_item(ui, "Rename", "F2", UI_ACTION_RENAME, ui->selection != NULL && !ui->read_only);
        add_item(ui, "Edit summary", UI_ACTION_SYNOPSIS, ui->selection != NULL && !ui->read_only);
        add_shortcut_item(ui, "Move Up", "Ctrl+Up", UI_ACTION_MOVE_UP,
                 writeros_can_move(ui->book, ui->selection, -1));
        add_shortcut_item(ui, "Move Down", "Ctrl+Down", UI_ACTION_MOVE_DOWN,
                 writeros_can_move(ui->book, ui->selection, 1));
        add_item(ui, "Scroll to Top", UI_ACTION_SCROLL_TOP, ui->book->child_count > 0U);
        add_item(ui, "Scroll to Bottom", UI_ACTION_SCROLL_BOTTOM, ui->book->child_count > 0U);
        add_shortcut_item(ui, "Delete", "Delete", UI_ACTION_DELETE, ui->selection != NULL);
        add_item(ui, "Import Markdown page", UI_ACTION_IMPORT_PAGE,
                 writeros_can_add(ui->book, ui->selection, WRITEROS_NODE_PAGE) && !ui->read_only);
        add_shortcut_item(ui, "Undo structure", "Ctrl+Z", UI_ACTION_UNDO, ui->tree_undo.count > 0U);
        add_shortcut_item(ui, "Redo structure", "Ctrl+Y", UI_ACTION_REDO, ui->tree_redo.count > 0U);
    }
    else if(strcmp(name, "Edit") == 0) {
        add_shortcut_item(ui, "Undo", "Ctrl+Z", UI_ACTION_TEXT_UNDO, writeros_ui_text_history_enabled(ui, false));
        add_shortcut_item(ui, "Redo", "Ctrl+Y", UI_ACTION_TEXT_REDO, writeros_ui_text_history_enabled(ui, true));
        add_shortcut_item(ui, "Cut", "Ctrl+X", UI_ACTION_CUT, clipboard_enabled(ui, UI_ACTION_CUT));
        add_shortcut_item(ui, "Copy", "Ctrl+C", UI_ACTION_COPY, clipboard_enabled(ui, UI_ACTION_COPY));
        add_shortcut_item(ui, "Paste", "Ctrl+V", UI_ACTION_PASTE, clipboard_enabled(ui, UI_ACTION_PASTE));
    }
    else if(strcmp(name, "Search") == 0) {
        add_shortcut_item(ui, "Find", "Ctrl+F", UI_ACTION_SEARCH, true);
        add_item(ui, "Find and Replace", UI_ACTION_REPLACE, !ui->read_only);
        add_item(ui, "Find and Replace (Regex)", UI_ACTION_REGEX, !ui->read_only);
    }
    else if(strcmp(name, "Pomodoro") == 0) {
        add_item(ui, "Set durations", UI_ACTION_TIMER_SETTINGS, true);
        add_shortcut_item(ui, "Start", "F5", UI_ACTION_TIMER_START, true);
        add_shortcut_item(ui, "Pause or resume", "F6", UI_ACTION_TIMER_PAUSE, ui->pomodoro_phase != UI_TIMER_STOPPED);
        add_shortcut_item(ui, "Stop", "F8", UI_ACTION_TIMER_STOP, ui->pomodoro_phase != UI_TIMER_STOPPED);
    }
    else if(strcmp(name, "View") == 0) {
        add_item(ui, "Interface colours", UI_ACTION_COLOURS, ui->library_writable);
        if(ui->book == NULL) return;
        add_item(ui, "Editor font and size", UI_ACTION_EDITOR_FONT, true);
        add_shortcut_item(ui, "Expand Selected", "Right", UI_ACTION_EXPAND,
                 ui->selection != NULL && ui->selection->type != WRITEROS_NODE_PAGE);
        add_shortcut_item(ui, "Collapse Selected", "Left", UI_ACTION_COLLAPSE,
                 ui->selection != NULL && ui->selection->type != WRITEROS_NODE_PAGE);
        add_shortcut_item(ui, "Expand All", "Ctrl+Shift+Right", UI_ACTION_EXPAND_ALL, true);
        add_shortcut_item(ui, "Collapse All", "Ctrl+Shift+Left", UI_ACTION_COLLAPSE_ALL, true);
        add_shortcut_item(ui, "Toggle page preview", "F4", UI_ACTION_PREVIEW, ui->editor != NULL);
        add_item(ui, "Check book file", UI_ACTION_CHECK_PAGES, true);
    }
    else if(strcmp(name, "Tools") == 0) {
        char shortcut[16];
        (void)snprintf(shortcut, sizeof(shortcut), "Ctrl+F%u", (unsigned)ui->shell_shortcut);
        add_shortcut_item(ui, "Command shell", shortcut, UI_ACTION_CONSOLE, ui->console_available);
        add_item(ui, "Command shell shortcut", UI_ACTION_CONSOLE_SHORTCUT, ui->console_available);
        add_item(ui, "Wi-Fi settings", UI_ACTION_WIFI, ui->network_request != NULL);
        add_item(ui, "Network sharing", UI_ACTION_BOOK_SHARING, ui->internal_sharing);
    }
    else {
        add_item(ui, "Power and display", UI_ACTION_POWER, true);
        add_item(ui, "About WriterOS", UI_ACTION_ABOUT, true);
    }
}

char *writeros_ui_structure_snapshot(writeros_ui *ui)
{
    char *snapshot = NULL;
    size_t length;
    writeros_error error;
    if(writeros_book_serialize(ui->book, &snapshot, &length, &error) != 0) writeros_ui_show_error(ui, &error);
    return snapshot;
}

void writeros_ui_structure_record(writeros_ui *ui, char *snapshot)
{
    writeros_ui_history_push(&ui->tree_undo, snapshot, 0U);
    writeros_ui_history_clear(&ui->tree_redo);
    ++ui->structure_revision;
    ui->last_structure_edit = lv_tick_get();
}

/* Restore text deleted with an item and keep current text for pages still in the book. */
static int keep_page_edits(writeros_node *node, const writeros_book *current, writeros_error *error)
{
    if(node->type == WRITEROS_NODE_PAGE) {
        const writeros_node *page = writeros_book_find_const(current, node->id);
        return page == NULL ? 0 : writeros_page_set_text(node, page->text, error);
    }
    for(size_t index = 0U; index < node->child_count; ++index) {
        if(keep_page_edits(node->children[index], current, error) != 0) return -1;
    }
    return 0;
}

static void structure_history(writeros_ui *ui, bool redo)
{
    ui_history *from = redo ? &ui->tree_redo : &ui->tree_undo;
    ui_history *to = redo ? &ui->tree_undo : &ui->tree_redo;
    writeros_book *replacement;
    writeros_error error;
    char *snapshot;
    char *saved;
    if(from->count == 0U || !writeros_ui_page_flush(ui)) return;
    snapshot = writeros_ui_structure_snapshot(ui);
    if(snapshot == NULL) return;
    saved = from->text[from->count - 1U];
    if(writeros_book_parse(saved, strlen(saved), &replacement, &error) != 0) {
        free(snapshot);
        writeros_ui_show_error(ui, &error);
        return;
    }
    for(size_t index = 0U; index < replacement->child_count; ++index) {
        if(keep_page_edits(replacement->children[index], ui->book, &error) != 0) {
            writeros_book_destroy(replacement);
            free(snapshot);
            writeros_ui_show_error(ui, &error);
            return;
        }
    }
    replacement->storage_revision = ui->book->storage_revision;
    --from->count;
    free(saved);
    writeros_ui_history_push(to, snapshot, 0U);
    replacement->dirty = true;
    writeros_ui_adopt_book(ui, replacement);
    writeros_ui_status(ui, redo ? "Structure change redone" : "Structure change undone", false);
}

void writeros_ui_adopt_book(writeros_ui *ui, writeros_book *replacement)
{
    writeros_ui_page_wait(ui);
    ++ui->structure_revision;
    ui->last_structure_edit = lv_tick_get();
    char selected_id[WRITEROS_UUID_STRING_SIZE] = {0};
    if(ui->selection != NULL) (void)snprintf(selected_id, sizeof(selected_id), "%s", ui->selection->id);
    writeros_ui_page_dispose(ui);
    writeros_book_destroy(ui->book);
    ui->book = replacement;
    ui->selection = selected_id[0] != '\0' ? writeros_book_find(ui->book, selected_id) : NULL;
    if(ui->selection == NULL && ui->book->child_count > 0U) ui->selection = ui->book->children[0];
    writeros_ui_render(ui);
}

void writeros_ui_reload_now(writeros_ui *ui)
{
    writeros_book *replacement = NULL;
    writeros_error error;
    if(!ui->external_book_change && !writeros_ui_page_flush(ui)) return;
    if(writeros_book_load(ui->book_path, &replacement, &error) != 0) {
        writeros_ui_recovery_dialog(ui, &error);
        return;
    }
    writeros_ui_page_dispose(ui);
    writeros_ui_history_clear(&ui->tree_undo);
    writeros_ui_history_clear(&ui->tree_redo);
    ui->save_failed = false;
    writeros_book_destroy(ui->book);
    ui->book = replacement;
    if(ui->external_book_change) {
        writeros_session_checkpoint_all(ui->session);
        ui->read_only = ui->read_only_before_conflict;
        ui->external_book_change = false;
    }
    writeros_ui_restore_book(ui);
    if(!ui->page_dirty) writeros_ui_status(ui, "Reloaded book", false);
}

static bool save_book_state(writeros_ui *ui, bool discard)
{
    if(ui->read_only || ui->book == NULL) return true;
    writeros_error error;
    writeros_book *book = ui->book;
    if(discard && (ui->book->dirty || ui->page_dirty) && writeros_book_load(ui->book_path, &book, &error) != 0) {
        writeros_ui_show_error(ui, &error);
        return false;
    }
    const char *id = "";
    uint32_t cursor = 0U;
    if(ui->editor != NULL && ui->selection != NULL) {
        const writeros_node *page = writeros_book_find_const(book, ui->selection->id);
        if(page != NULL && page->type == WRITEROS_NODE_PAGE) {
            id = page->id;
            cursor = lv_textarea_get_cursor_pos(ui->editor);
        }
    }
    char previous_id[WRITEROS_UUID_STRING_SIZE];
    memcpy(previous_id, book->open_page_id, sizeof(previous_id));
    uint32_t previous_cursor = book->cursor;
    bool was_dirty = book->dirty;
    book->dirty = was_dirty || strcmp(id, previous_id) != 0 || cursor != previous_cursor;
    (void)snprintf(book->open_page_id, sizeof(book->open_page_id), "%s", id);
    book->cursor = cursor;
    bool saved = writeros_book_save(book, ui->book_path, &error) == 0;
    if(!saved) {
        memcpy(book->open_page_id, previous_id, sizeof(previous_id));
        book->cursor = previous_cursor;
        book->dirty = was_dirty;
        writeros_ui_show_error(ui, &error);
    }
    if(book != ui->book) writeros_book_destroy(book);
    return saved;
}

bool writeros_ui_save_current(writeros_ui *ui)
{
    if(ui->read_only) {
        writeros_ui_status(ui, "Data is read-only; Save is disabled", true);
        return false;
    }
    bool page_saved = writeros_ui_page_flush(ui);
    if(!page_saved || !save_book_state(ui, false)) return false;
    writeros_ui_update_save_state(ui, false);
    writeros_ui_status(ui, "Saved book and open page", false);
    return true;
}

bool writeros_ui_finish_book(writeros_ui *ui, ui_action action, bool discard)
{
    writeros_ui_page_wait(ui);
    if(discard && ui->page_dirty && !ui->read_only) {
        if(ui->selection != NULL) writeros_session_checkpoint(ui->session, ui->selection->id, true);
    }
    if(!save_book_state(ui, discard) && (!discard || action != UI_ACTION_EXIT)) return false;
    if(action == UI_ACTION_CLOSE_BOOK) return writeros_ui_close_book(ui);
    writeros_ui_close_modal(ui);
    ui->exit_requested = true;
    return true;
}

void writeros_ui_activate(writeros_ui *ui, ui_action action)
{
    writeros_error error;
    if(ui == NULL || ui->modal != NULL) return;
    if(action >= UI_ACTION_TIMER_SETTINGS && action <= UI_ACTION_TIMER_STOP) {
        writeros_ui_pomodoro_action(ui, action);
        return;
    }
    if(action == UI_ACTION_CONSOLE || action == UI_ACTION_CONSOLE_SHORTCUT) {
        if(!ui->console_available) return;
        if(action == UI_ACTION_CONSOLE) ui->console_requested = true;
        else writeros_ui_console_shortcut_dialog(ui);
        return;
    }
    if(action == UI_ACTION_WIFI) {
        if(ui->network_request != NULL) writeros_ui_wifi_dialog(ui);
        return;
    }
    if(action == UI_ACTION_BOOK_SHARING) {
        if(ui->internal_sharing) writeros_ui_sharing_dialog(ui);
        return;
    }
    if(action == UI_ACTION_COLOURS) {
        writeros_ui_colours_dialog(ui);
        return;
    }
    if(action >= UI_ACTION_MD_BOLD && action <= UI_ACTION_MD_CODE_BLOCK) {
        writeros_ui_markdown_format(ui, action);
        return;
    }
    if(ui->book == NULL && action != UI_ACTION_EXIT && action != UI_ACTION_POWER && action != UI_ACTION_ABOUT &&
       action != UI_ACTION_OPEN_PROJECT && action != UI_ACTION_NEW_PROJECT && action != UI_ACTION_TEMPLATE_PROJECT &&
       action != UI_ACTION_RENAME_PROJECT && action != UI_ACTION_ARCHIVE_PROJECT &&
       action != UI_ACTION_IMPORT_BOOK) return;
    if(ui->read_only && action >= UI_ACTION_ADD_SECTION && action <= UI_ACTION_REDO &&
       action != UI_ACTION_SCROLL_TOP && action != UI_ACTION_SCROLL_BOTTOM) {
        writeros_ui_status(ui, "Structure changes are disabled in the read-only view", true);
        return;
    }
    switch(action) {
        case UI_ACTION_TEXT_UNDO:
        case UI_ACTION_TEXT_REDO:
            writeros_ui_text_history(ui, action == UI_ACTION_TEXT_REDO);
            break;
        case UI_ACTION_CUT:
        case UI_ACTION_COPY:
        case UI_ACTION_PASTE:
            if(ui->editing_text) writeros_ui_text_clipboard_action(ui, action);
            else writeros_ui_organizer_clipboard_action(ui, action);
            break;
        case UI_ACTION_EDITOR_FONT:
            writeros_ui_editor_font_dialog(ui);
            break;
#ifdef __linux__
        case UI_ACTION_EXPORT_MARKDOWN:
            writeros_ui_export_dialog(ui, WRITEROS_EXPORT_MARKDOWN);
            break;
        case UI_ACTION_EXPORT_HTML:
            writeros_ui_export_dialog(ui, WRITEROS_EXPORT_HTML);
            break;
        case UI_ACTION_EXPORT_WORD:
            writeros_ui_export_dialog(ui, WRITEROS_EXPORT_WORD);
            break;
        case UI_ACTION_EXPORT_ZIP:
            writeros_ui_export_dialog(ui, WRITEROS_EXPORT_ZIP);
            break;
#endif
        case UI_ACTION_SAVE:
            (void)writeros_ui_save_current(ui);
            break;
        case UI_ACTION_RELOAD:
            writeros_ui_page_wait(ui);
            if(ui->book->dirty) writeros_ui_discard_dialog(ui, UI_ACTION_RELOAD);
            else writeros_ui_reload_now(ui);
            break;
        case UI_ACTION_EXIT:
            if(!writeros_ui_page_flush(ui) || (ui->book != NULL && ui->book->dirty) ||
               !writeros_ui_finish_book(ui, action, false)) writeros_ui_discard_dialog(ui, action);
            break;
        case UI_ACTION_CLOSE_BOOK:
            if(ui->data_root == NULL) break;
            writeros_ui_page_wait(ui);
            if(ui->page_dirty || ui->book->dirty) writeros_ui_discard_dialog(ui, action);
            else (void)writeros_ui_finish_book(ui, action, false);
            break;
        case UI_ACTION_ADD_SECTION:
        case UI_ACTION_ADD_CHAPTER:
            if(!writeros_can_add(ui->book, ui->selection, action == UI_ACTION_ADD_SECTION ? WRITEROS_NODE_SECTION :
                                 WRITEROS_NODE_CHAPTER)) {
                writeros_ui_status(ui, "Select a destination section", true);
                break;
            }
            writeros_ui_text_dialog(ui, action);
            break;
        case UI_ACTION_ADD_PAGE:
            if(!writeros_can_add(ui->book, ui->selection, WRITEROS_NODE_PAGE)) {
                writeros_ui_status(ui, "Select a destination chapter", true);
                break;
            }
            writeros_ui_text_dialog(ui, action);
            break;
        case UI_ACTION_RENAME:
        case UI_ACTION_SYNOPSIS:
            if(ui->selection == NULL) break;
            writeros_ui_text_dialog(ui, action);
            break;
        case UI_ACTION_SCROLL_TOP:
        case UI_ACTION_SCROLL_BOTTOM:
            writeros_ui_organizer_edge(ui, action == UI_ACTION_SCROLL_TOP);
            break;
        case UI_ACTION_MOVE_UP:
        case UI_ACTION_MOVE_DOWN: {
            char *snapshot = writeros_ui_structure_snapshot(ui);
            if(snapshot == NULL) return;
            int moved = writeros_book_move(ui->book, ui->selection, action == UI_ACTION_MOVE_UP ? -1 : 1, &error);
            if(moved != 0) {
                free(snapshot);
                writeros_ui_status(ui, error.message, true);
            }
            else {
                writeros_ui_structure_record(ui, snapshot);
                for(writeros_node *parent = ui->selection->parent; parent != NULL; parent = parent->parent) {
                    writeros_ui_set_expanded(ui, parent, true);
                }
                writeros_ui_render(ui);
                writeros_ui_status(ui, "Moved item", false);
            }
            break;
        }
        case UI_ACTION_DELETE:
            writeros_ui_delete_dialog(ui);
            break;
        case UI_ACTION_UNDO:
        case UI_ACTION_REDO:
            structure_history(ui, action == UI_ACTION_REDO);
            break;
        case UI_ACTION_PREVIEW:
            writeros_ui_toggle_preview(ui);
            break;
        case UI_ACTION_CHECK_PAGES: {
            writeros_book *checked = NULL;
            if(writeros_book_load(ui->book_path, &checked, &error) != 0) {
                writeros_ui_show_error(ui, &error);
                break;
            }
            writeros_book_destroy(checked);
            writeros_ui_status(ui, "Book file passed validation", false);
            break;
        }
        case UI_ACTION_UNICODE:
            break;
        case UI_ACTION_EXPAND:
        case UI_ACTION_COLLAPSE:
            if(ui->selection != NULL) writeros_ui_set_expanded(ui, ui->selection, action == UI_ACTION_EXPAND);
            writeros_ui_render(ui);
            break;
        case UI_ACTION_EXPAND_ALL:
        case UI_ACTION_COLLAPSE_ALL:
            writeros_ui_set_all_expanded(ui, action == UI_ACTION_EXPAND_ALL);
            writeros_ui_render(ui);
            break;
        case UI_ACTION_ABOUT:
            writeros_ui_about_dialog(ui);
            break;
        default:
            writeros_ui_project_action(ui, action);
            break;
    }
}

