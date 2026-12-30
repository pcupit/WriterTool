#include "ui_internal.h"
#include "writeros/export.h"
#include "writeros/persistence.h"
#include "writeros/replace.h"
#include "core_internal.h"
#ifdef __linux__
#include "usb_export.h"
#endif

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static void cancel(lv_event_t *event)
{
    writeros_ui_close_modal(lv_event_get_user_data(event));
}

static lv_obj_t *button(writeros_ui *ui, lv_obj_t *parent, const char *label, lv_event_cb_t event)
{
    lv_obj_t *control = writeros_ui_modal_button(parent, label);
    lv_obj_add_event_cb(control, event, LV_EVENT_CLICKED, ui);
    lv_obj_set_scroll_on_focus(control, true);
    lv_group_add_obj(ui->overlay_group, control);
    return control;
}

static lv_obj_t *button_row(lv_obj_t *panel)
{
    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    return row;
}

static lv_obj_t *scroll_list(lv_obj_t *panel)
{
    lv_obj_t *list = lv_obj_create(panel);
    lv_obj_set_size(list, LV_PCT(100), 250);
    lv_obj_set_style_pad_all(list, 6, 0);
    lv_obj_set_style_pad_row(list, 5, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    return list;
}

static bool library_directory(writeros_ui *ui, const char *name, bool create, char path[WRITEROS_PROJECT_PATH])
{
    writeros_error error;
    if(ui->data_root == NULL) {
        writeros_ui_status(ui, "Book library is unavailable", true);
        return false;
    }
    if(writeros_project_directory(ui->data_root, name, create, path, &error) == 0) return true;
    writeros_ui_status(ui, error.message, true);
    return false;
}

static void switch_to(writeros_ui *ui, writeros_book *book, char *path)
{
    if(book == NULL) writeros_ui_pomodoro_stop(ui);
    writeros_ui_close_modal(ui);
    writeros_ui_page_dispose(ui);
    writeros_ui_set_all_expanded(ui, false);
    writeros_ui_history_clear(&ui->tree_undo);
    writeros_ui_history_clear(&ui->tree_redo);
    ui->selection = NULL;
    ui->external_book_change = false;
    writeros_clipboard_destroy(ui->organizer_clipboard);
    ui->organizer_clipboard = NULL;
    ui->save_failed = false;
    free(ui->book_path);
    ui->book_path = path;
    ui->read_only = !ui->library_writable;
    writeros_book_destroy(ui->book);
    ui->book = book;
    writeros_ui_session_book(ui);
    writeros_ui_restore_book(ui);
    if(book != NULL && !ui->page_dirty) writeros_ui_status(ui, "Opened book", false);
}

bool writeros_ui_close_book(writeros_ui *ui)
{
    writeros_error error;
    if(ui->library_writable && writeros_project_remember(ui->data_root, NULL, &error) != 0) {
        writeros_ui_show_error(ui, &error);
        return false;
    }
    switch_to(ui, NULL, NULL);
    if(ui->project_entry_count > 0U) writeros_ui_status(ui, "Book closed", false);
    return true;
}

static int create_template(writeros_book *book, writeros_error *error)
{
    writeros_node *section;
    writeros_node *chapter;
    if(writeros_book_add(book, NULL, WRITEROS_NODE_SECTION, "First section", &section, error) != 0 ||
       writeros_book_add(book, section, WRITEROS_NODE_CHAPTER, "First chapter", &chapter, error) != 0) return -1;
    return writeros_book_add(book, chapter, WRITEROS_NODE_PAGE, NULL, NULL, error);
}

static void open_project(writeros_ui *ui, ui_action action, const char *value)
{
    char library[WRITEROS_PROJECT_PATH];
    char path[WRITEROS_PROJECT_PATH];
    writeros_book *book = NULL;
    writeros_error error;
    char *new_path;
    if(action == UI_ACTION_OPEN_PROJECT) {
        (void)snprintf(path, sizeof(path), "%s", value);
        if(writeros_book_load(path, &book, &error) != 0) goto failure;
    }
    else {
        if(!library_directory(ui, WRITEROS_BOOKS_DIRECTORY, true, library)) return;
        book = writeros_book_create(value, &error);
        if(book == NULL || (action == UI_ACTION_TEMPLATE_PROJECT && create_template(book, &error) != 0)) goto failure;
        if(writeros_project_copy(library, NULL, book, path, &error) != 0) goto failure;
        writeros_book_destroy(book);
        if(writeros_book_load(path, &book, &error) != 0) goto failure;
    }
    new_path = writeros_string_duplicate(path);
    if(new_path == NULL) {
        writeros_error_set(&error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to open book path");
        goto failure;
    }
    if(ui->library_writable && ((action == UI_ACTION_OPEN_PROJECT && writeros_project_archive(path, false, &error) != 0) ||
       writeros_project_remember(ui->data_root, path, &error) != 0)) {
        free(new_path);
        goto failure;
    }
    switch_to(ui, book, new_path);
    return;

failure:
    writeros_book_destroy(book);
    writeros_ui_status(ui, error.message, true);
}

static bool project_entry_path(writeros_ui *ui, const char *folder, const writeros_project_entry *entry,
                               char path[WRITEROS_PROJECT_PATH])
{
    char dir[WRITEROS_PROJECT_PATH];
    writeros_error error;
    if(!library_directory(ui, folder, false, dir)) return false;
    if(writeros_project_path(dir, entry->id, path, &error) == 0) return true;
    writeros_ui_status(ui, error.message, true);
    return false;
}

static void restore_confirmed(void *context)
{
    writeros_ui *ui = context;
    if(ui->modal == NULL || ui->book == NULL || ui->modal_action != UI_ACTION_HISTORY) return;
    writeros_ui_page_wait(ui);
    char *path = writeros_string_duplicate(ui->book_path);
    if(path == NULL) {
        writeros_ui_status(ui, "Unable to open the restored book", true);
        return;
    }
    writeros_book *restored;
    writeros_error error;
    if(writeros_snapshot_restore(path, ui->pending_value, ui->book, &restored, &error) != 0) {
        free(path);
        writeros_ui_show_error(ui, &error);
        return;
    }
    /* Snapshot restoration supersedes edits still recorded in the boot recovery log. */
    writeros_session_checkpoint_all(ui->session);
    switch_to(ui, restored, path);
    writeros_ui_status(ui, "Snapshot restored to this book", false);
}

static void restore_click(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    if(lv_async_call(restore_confirmed, ui) != LV_RESULT_OK) writeros_ui_status(ui, "Unable to start restore", true);
}

static void restore_snapshot(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    const writeros_project_entry *entry = lv_obj_get_user_data(lv_event_get_current_target_obj(event));
    char folder[WRITEROS_PROJECT_PATH];
    writeros_error error;
    if(writeros_book_snapshots(ui->book_path, false, folder, &error) != 0 ||
       writeros_project_path(folder, entry->id, ui->pending_value, &error) != 0) {
        writeros_ui_show_error(ui, &error);
        return;
    }
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Overwrite this book?");
    ui->modal_action = UI_ACTION_HISTORY;
    lv_obj_t *message = lv_label_create(panel);
    lv_obj_set_width(message, LV_PCT(100));
    lv_label_set_text(message, "Restoring replaces the current structure and page text with this snapshot. Unsaved changes will be lost.");
    lv_obj_t *row = button_row(panel);
    lv_group_focus_obj(button(ui, row, "Cancel", cancel));
    writeros_style_danger(button(ui, row, "Restore snapshot", restore_click));
}

lv_obj_t *writeros_ui_library_row(writeros_ui *ui, size_t index)
{
    return lv_obj_get_child(ui->organizer_rows, (int32_t)index + 1);
}

bool writeros_ui_library_select(writeros_ui *ui, size_t index)
{
    if(index >= ui->project_entry_count) return false;
    if(ui->project_selection < ui->project_entry_count) {
        lv_obj_remove_state(writeros_ui_library_row(ui, ui->project_selection), LV_STATE_USER_1);
    }
    ui->project_selection = index;
    memcpy(ui->selected_project_id, ui->project_entries[index].id, sizeof(ui->selected_project_id));
    lv_obj_t *row = writeros_ui_library_row(ui, index);
    lv_obj_add_state(row, LV_STATE_USER_1);
    lv_obj_scroll_to_view_recursive(row, LV_ANIM_OFF);
    if(ui->detail_title != NULL) lv_label_set_text(ui->detail_title, ui->project_entries[index].title);
    return true;
}

static void project_row_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    if(ui->book != NULL || ui->rebuilding_rows) return;
    lv_event_code_t code = lv_event_get_code(event);
    if(code != LV_EVENT_FOCUSED && code != LV_EVENT_CLICKED && code != LV_EVENT_DOUBLE_CLICKED) return;
    lv_obj_t *row = lv_event_get_current_target_obj(event);
    size_t index = (size_t)(lv_obj_get_index(row) - 1);
    if(!writeros_ui_library_select(ui, index)) return;
    if(code == LV_EVENT_DOUBLE_CLICKED) writeros_ui_project_action(ui, UI_ACTION_OPEN_PROJECT);
}

void writeros_ui_library_move(writeros_ui *ui, int delta)
{
    if(ui->project_entry_count == 0U) return;
    size_t index = ui->project_selection;
    if(delta < 0 && index > 0U) --index;
    else if(delta > 0 && index + 1U < ui->project_entry_count) ++index;
    lv_obj_t *row = writeros_ui_library_row(ui, index);
    if(lv_group_get_focused(ui->group) == row) (void)writeros_ui_library_select(ui, index);
    else lv_group_focus_obj(row);
}

void writeros_ui_library_rebuild(writeros_ui *ui)
{
    char directory[WRITEROS_PROJECT_PATH];
    writeros_error error;
    ui->rebuilding_rows = true;
    lv_obj_clean(ui->organizer_rows);
    writeros_projects_free(ui->project_entries, ui->project_entry_count);
    ui->project_entries = NULL;
    ui->project_entry_count = 0U;
    ui->project_selection = 0U;

    lv_obj_t *heading = lv_label_create(ui->organizer_rows);
    lv_label_set_text(heading, "Books");
    lv_obj_set_style_text_font(heading, &writeros_font_18, 0);
    lv_obj_set_style_pad_bottom(heading, 8, 0);
    bool unavailable = ui->data_root == NULL;
    if(!unavailable) {
        if(writeros_project_directory(ui->data_root, WRITEROS_BOOKS_DIRECTORY, ui->library_writable, directory, &error) != 0) {
            unavailable = error.code != WRITEROS_ERROR_NOT_FOUND;
        }
        else unavailable = writeros_projects_list(directory, &ui->project_entries, &ui->project_entry_count, &error) != 0;
        if(unavailable) writeros_ui_show_error(ui, &error);
    }

    size_t selected = 0U;
    for(size_t index = 0U; index < ui->project_entry_count; ++index) {
        const writeros_project_entry *entry = &ui->project_entries[index];
        char caption[900];
        (void)snprintf(caption, sizeof(caption), "%s%s", entry->archived ? "Archived: " : "", entry->title);
        lv_obj_t *row = writeros_ui_modal_button(ui->organizer_rows, caption);
        lv_obj_set_size(row, LV_PCT(100), 34);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(row, lv_color_hex(ui->colours.rgb[WRITEROS_ORGANIZER_TEXT]), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(WRITEROS_ACCENT), LV_STATE_USER_1);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_USER_1);
        lv_obj_set_style_text_color(row, lv_color_hex(0xffffff), LV_STATE_USER_1);
        lv_obj_t *label = lv_obj_get_child(row, 0);
        lv_obj_set_width(label, LV_PCT(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_event_cb(row, project_row_event, LV_EVENT_ALL, ui);
        lv_group_add_obj(ui->group, row);
        if(strcmp(entry->id, ui->selected_project_id) == 0) selected = index;
    }
    ui->rebuilding_rows = false;
    if(ui->project_entry_count > 0U) {
        lv_obj_update_layout(ui->organizer);
        (void)writeros_ui_library_select(ui, selected);
    }
    else {
        lv_obj_t *empty = lv_label_create(ui->organizer_rows);
        lv_label_set_text(empty, unavailable ? "Book storage unavailable" : "No saved books");
        lv_label_set_text(ui->detail_title, ui->library_writable && !unavailable ? "Create a book from the Book menu" : "No books available");
    }
}

static void run_action(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    const ui_action *action = lv_obj_get_user_data(lv_event_get_current_target_obj(event));
    writeros_ui_close_modal(ui);
    writeros_ui_activate(ui, *action);
}

static void action_button(writeros_ui *ui, lv_obj_t *row, const char *label, const ui_action *action)
{
    lv_obj_t *control = button(ui, row, label, run_action);
    lv_obj_set_user_data(control, (void *)action);
}

static void snapshot_history(writeros_ui *ui)
{
    char directory[WRITEROS_PROJECT_PATH];
    writeros_error error;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Version history");
    ui->modal_action = UI_ACTION_HISTORY;
    size_t visible = 0U;
    if(writeros_book_snapshots(ui->book_path, ui->library_writable, directory, &error) == 0 &&
       writeros_projects_list(directory, &ui->snapshot_entries, &ui->snapshot_entry_count, &error) == 0) {
        lv_obj_t *list = scroll_list(panel);
        for(size_t index = 0; index < ui->snapshot_entry_count; ++index) {
            writeros_project_entry *entry = &ui->snapshot_entries[index];
            char caption[900];
            if(strcmp(entry->book_id, ui->book->id) != 0) continue;
            (void)snprintf(caption, sizeof(caption), "%s | %s", entry->title, entry->modified);
            lv_obj_t *row = button_row(list);
            lv_obj_t *control = button(ui, row, caption, restore_snapshot);
            lv_obj_set_flex_grow(control, 1);
            lv_obj_t *label = lv_obj_get_child(control, 0);
            lv_obj_set_width(label, LV_PCT(88));
            lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_user_data(control, entry);
            ++visible;
        }
        if(visible == 0U) {
            lv_obj_t *empty = lv_label_create(list);
            lv_label_set_text(empty, "No snapshots for this book");
        }
    }
    else {
        lv_obj_t *empty = lv_label_create(panel);
        lv_label_set_text(empty, "Snapshot storage is unavailable");
    }
    if(visible > 0U) {
        lv_obj_t *note = lv_label_create(panel);
        lv_label_set_text(note, "Choose a snapshot to restore it to this book.");
    }
    (void)button(ui, panel, "Close", cancel);
}

typedef struct {
    writeros_ui *ui;
    lv_obj_t *list;
    size_t count;
} search_context;

static void hit_selected(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    writeros_node *node = lv_obj_get_user_data(lv_event_get_current_target_obj(event));
    if(!writeros_ui_page_flush(ui)) return;
    writeros_ui_close_modal(ui);
    for(writeros_node *parent = node->parent; parent != NULL; parent = parent->parent) {
        writeros_ui_set_expanded(ui, parent, true);
    }
    writeros_ui_select(ui, node);
    writeros_ui_render(ui);
}

static bool add_search_hit(const writeros_node *node, void *opaque)
{
    search_context *context = opaque;
    char label[WRITEROS_NODE_LABEL_SIZE];
    writeros_node_label(node, label);
    lv_obj_t *control = button(context->ui, context->list, label, hit_selected);
    lv_obj_set_width(control, LV_PCT(100));
    lv_obj_set_width(lv_obj_get_child(control, 0), LV_PCT(90));
    lv_label_set_long_mode(lv_obj_get_child(control, 0), LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_user_data(control, (void *)node);
    return ++context->count < 50U;
}

void writeros_ui_search_results(writeros_ui *ui, const writeros_node *scope, writeros_replace *pattern)
{
    writeros_error error;
    if(!writeros_ui_page_flush(ui)) return;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Search results");
    search_context context = {.ui = ui, .list = scroll_list(panel), .count = 0U};
    if(writeros_search_scope(ui->book, scope, ui->book_path, ui->find_text, pattern, add_search_hit, &context, &error) != 0) {
        writeros_ui_status(ui, error.message, true);
    }
    if(context.count == 0U) {
        lv_obj_t *empty = lv_label_create(context.list);
        lv_label_set_text(empty, "No matching pages or headings");
    }
    (void)button(ui, panel, "Close", cancel);
}

void writeros_ui_find_in_page(writeros_ui *ui, writeros_replace *find)
{
    writeros_error error;
    const char *text = lv_textarea_get_text(ui->editor);
    uint32_t cursor = lv_textarea_get_cursor_pos(ui->editor);
    size_t offset = 0U;
    for(uint32_t character = 0U; character < cursor && text[offset] != '\0'; ++character) {
        do ++offset; while(((unsigned char)text[offset] & 0xc0U) == 0x80U);
    }
    writeros_match match;
    int result = writeros_replace_find(find, text, offset, false, &match, &error);
    if(result == 0 && offset > 0U) result = writeros_replace_find(find, text, 0U, false, &match, &error);
    writeros_ui_close_modal(ui);
    lv_group_focus_obj(ui->editor);
    if(result <= 0) {
        writeros_ui_status(ui, result == 0 ? "No match on this page" : error.message, result < 0);
        return;
    }
    uint32_t start = 0U, end = 0U;
    for(size_t index = 0U; index < match.end; ++index) {
        if(((unsigned char)text[index] & 0xc0U) == 0x80U) continue;
        ++end;
        if(index < match.start) ++start;
    }
    lv_textarea_set_cursor_pos(ui->editor, (int32_t)end);
    lv_obj_t *label = lv_textarea_get_label(ui->editor);
    lv_label_set_text_selection_start(label, start);
    lv_label_set_text_selection_end(label, end);
    ui->selection_anchor = start;
    lv_obj_invalidate(label);
    writeros_ui_status(ui, "Found on this page", false);
}

static void import_page(writeros_ui *ui, const char *path)
{
    writeros_error error;
    writeros_node *page;
    char *text;
    if(!writeros_ui_page_flush(ui)) return;
    if(writeros_import_markdown(path, &text, &error) != 0) {
        writeros_ui_status(ui, error.message, true);
        return;
    }
    char *snapshot = writeros_ui_structure_snapshot(ui);
    if(snapshot == NULL) {
        free(text);
        return;
    }
    bool previous_dirty = ui->book->dirty;
    if(writeros_book_add(ui->book, ui->selection, WRITEROS_NODE_PAGE, NULL, &page, &error) != 0) {
        free(text);
        free(snapshot);
        writeros_ui_status(ui, error.message, true);
        return;
    }
    int result = writeros_page_set_text(page, text, &error);
    free(text);
    if(result != 0) {
        writeros_error ignored;
        (void)writeros_book_delete(ui->book, page, NULL, &ignored);
        ui->book->dirty = previous_dirty;
        free(snapshot);
        writeros_ui_show_error(ui, &error);
        return;
    }
    writeros_ui_structure_record(ui, snapshot);
    writeros_ui_set_expanded(ui, page->parent, true);
    ui->selection = page;
    writeros_ui_close_modal(ui);
    writeros_ui_render(ui);
    writeros_ui_status(ui, "Imported page", false);
}

typedef struct {
    char *name;
    bool folder;
} import_entry;

static bool browse_join(char path[WRITEROS_PROJECT_PATH], const char *folder, const char *name)
{
    size_t length = strlen(folder);
    int written = snprintf(path, WRITEROS_PROJECT_PATH, "%s%s%s", folder,
                           length > 0U && folder[length - 1U] == '/' ? "" : "/", name);
    return written >= 0 && (size_t)written < WRITEROS_PROJECT_PATH;
}

static bool import_extension(const char *name, const char *suffix)
{
    const char *extension = strrchr(name, '.');
    if(extension == NULL) return false;
    for(; *extension != '\0' && *suffix != '\0'; ++extension, ++suffix) {
        char c = *extension;
        if((c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c) != *suffix) return false;
    }
    return *extension == *suffix;
}

static bool add_import_entry(import_entry **items, size_t *count, size_t *capacity, const char *name, bool folder,
                             bool book)
{
    if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return true;
    if(!folder && !import_extension(name, ".md") && !import_extension(name, ".markdown") &&
       (book ? !import_extension(name, ".json") && !import_extension(name, ".zip") :
        !import_extension(name, ".txt"))) return true;
    if(*count == *capacity) {
        size_t capacity_new = *capacity == 0U ? 32U : *capacity * 2U;
        import_entry *resized = realloc(*items, capacity_new * sizeof(**items));
        if(resized == NULL) return false;
        *items = resized;
        *capacity = capacity_new;
    }
    char *copy = writeros_string_duplicate(name);
    if(copy == NULL) return false;
    (*items)[(*count)++] = (import_entry){.name = copy, .folder = folder};
    return true;
}

static bool browse_entries(const char *folder, import_entry **items, size_t *count, bool book)
{
    size_t capacity = 0U;
    bool success = true;
#ifdef _WIN32
    char path[WRITEROS_PROJECT_PATH];
    struct _finddata_t entry;
    if(!browse_join(path, folder, "*")) return false;
    intptr_t listing = _findfirst(path, &entry);
    if(listing == -1) return errno == ENOENT;
    do {
        success = add_import_entry(items, count, &capacity, entry.name, (entry.attrib & _A_SUBDIR) != 0, book);
    } while(success && _findnext(listing, &entry) == 0);
    (void)_findclose(listing);
#else
    DIR *listing = opendir(folder);
    if(listing == NULL) return false;
    while(success) {
        errno = 0;
        struct dirent *entry = readdir(listing);
        if(entry == NULL) {
            success = errno == 0;
            break;
        }
        char path[WRITEROS_PROJECT_PATH];
        struct stat status;
        if(!browse_join(path, folder, entry->d_name) || lstat(path, &status) != 0) continue;
        if(S_ISDIR(status.st_mode) || S_ISREG(status.st_mode)) {
            success = add_import_entry(items, count, &capacity, entry->d_name, S_ISDIR(status.st_mode), book);
        }
    }
    (void)closedir(listing);
#endif
    return success;
}

static int import_order(const void *left, const void *right)
{
    const import_entry *a = left;
    const import_entry *b = right;
    if(a->folder != b->folder) return a->folder ? -1 : 1;
    return strcmp(a->name, b->name);
}

static void import_browser(writeros_ui *ui, const char *folder, bool book);

static void import_book(writeros_ui *ui, const char *source)
{
    char library[WRITEROS_PROJECT_PATH], destination[WRITEROS_PROJECT_PATH];
    if(!library_directory(ui, WRITEROS_BOOKS_DIRECTORY, true, library)) return;
    writeros_book *book = NULL;
    writeros_error error;
    int result;
#ifdef __linux__
    if(import_extension(source, ".zip")) result = writeros_import_zip_book(source, &book, &error);
    else
#endif
    if(import_extension(source, ".json")) {
        char *bytes;
        size_t length;
        result = writeros_file_read(source, WRITEROS_MAX_JSON_SIZE, &bytes, &length, &error);
        if(result == 0) {
            result = writeros_book_parse(bytes, length, &book, &error);
            free(bytes);
        }
    }
    else result = writeros_import_markdown_book(source, &book, &error);
    if(result == 0 && book->legacy_storage) {
        writeros_error_set(&error, WRITEROS_ERROR_INVALID_FORMAT, source, 0, "Choose a complete WriterOS v4 book");
        result = -1;
    }
    if(result == 0) result = writeros_uuid_generate(book->id, &error);
    if(result == 0) result = writeros_project_copy(library, NULL, book, destination, &error);
    writeros_book_destroy(book);
    if(result != 0) {
        writeros_ui_show_error(ui, &error);
        return;
    }
    open_project(ui, UI_ACTION_OPEN_PROJECT, destination);
    writeros_ui_status(ui, "Imported as a separate book", false);
}

static void open_import_path(writeros_ui *ui, const char *path)
{
    writeros_error error;
    bool book = ui->modal_action == UI_ACTION_IMPORT_BOOK;
    if(writeros_directory(path, false, false, &error) == 0) import_browser(ui, path, book);
    else if(book) import_book(ui, path);
    else import_page(ui, path);
}

static void browse_typed(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    char path[WRITEROS_PROJECT_PATH];
    const char *text = lv_textarea_get_text(ui->modal_input);
    size_t length = strlen(text);
    if(length == 0U || length >= sizeof(path)) {
        writeros_ui_status(ui, "Enter a folder or file path", true);
        return;
    }
    memcpy(path, text, length + 1U);
#ifdef _WIN32
    for(char *character = path; *character != '\0'; ++character) if(*character == '\\') *character = '/';
#endif
    open_import_path(ui, path);
}

static void browse_up(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    char path[WRITEROS_PROJECT_PATH];
    (void)snprintf(path, sizeof(path), "%s", ui->pending_value);
    char *slash = strrchr(path, '/');
    if(slash == NULL) return;
    if(slash == path || (slash == path + 2 && path[1] == ':')) ++slash;
    *slash = '\0';
    import_browser(ui, path, ui->modal_action == UI_ACTION_IMPORT_BOOK);
}

static void browse_choice(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    const char *value = lv_obj_get_user_data(lv_event_get_current_target_obj(event));
    char path[WRITEROS_PROJECT_PATH];
    (void)snprintf(path, sizeof(path), "%s", value);
    open_import_path(ui, path);
}

static void free_browse_path(lv_event_t *event)
{
    free(lv_obj_get_user_data(lv_event_get_current_target_obj(event)));
}

static void import_browser(writeros_ui *ui, const char *folder, bool book)
{
    size_t length = strlen(folder);
    while(length > 1U && folder[length - 1U] == '/' && folder[length - 2U] != ':') --length;
    (void)snprintf(ui->pending_value, sizeof(ui->pending_value), "%.*s", (int)length, folder);
    lv_obj_t *panel = writeros_ui_modal_panel(ui, book ? "Import book" : "Import Markdown page");
    lv_obj_set_width(panel, 640);
    ui->modal_action = book ? UI_ACTION_IMPORT_BOOK : UI_ACTION_IMPORT_PAGE;
    lv_obj_t *caption = lv_label_create(panel);
    lv_label_set_text(caption, "Folder or file path");
    ui->modal_input = lv_textarea_create(panel);
    lv_textarea_set_one_line(ui->modal_input, true);
    lv_textarea_set_max_length(ui->modal_input, WRITEROS_PROJECT_PATH - 1U);
    lv_obj_set_width(ui->modal_input, LV_PCT(100));
    lv_textarea_set_text(ui->modal_input, ui->pending_value);
    lv_textarea_set_cursor_pos(ui->modal_input, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_event_cb(ui->modal_input, browse_typed, LV_EVENT_READY, ui);
    lv_group_add_obj(ui->overlay_group, ui->modal_input);
    lv_obj_t *row = button_row(panel);
    (void)button(ui, row, "Cancel", cancel);
    (void)button(ui, row, "Up one folder", browse_up);
    writeros_style_primary(button(ui, row, "Open path", browse_typed));

    import_entry *items = NULL;
    size_t count = 0U;
    bool success = browse_entries(ui->pending_value, &items, &count, book);
    if(count > 1U) qsort(items, count, sizeof(*items), import_order);
    lv_obj_t *list = scroll_list(panel);
    for(size_t index = 0U; index < count; ++index) {
        char path[WRITEROS_PROJECT_PATH];
        if(browse_join(path, ui->pending_value, items[index].name)) {
            char *copy = writeros_string_duplicate(path);
            if(copy != NULL) {
                char text[WRITEROS_PROJECT_PATH];
                (void)snprintf(text, sizeof(text), "%s%s", items[index].name, items[index].folder ? "/" : "");
                lv_obj_t *control = button(ui, list, text, browse_choice);
                lv_obj_set_width(control, LV_PCT(100));
                lv_obj_t *label = lv_obj_get_child(control, 0);
                lv_obj_set_width(label, LV_PCT(95));
                lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
                lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
                lv_obj_set_user_data(control, copy);
                lv_obj_add_event_cb(control, free_browse_path, LV_EVENT_DELETE, NULL);
            }
        }
        free(items[index].name);
    }
    free(items);
    if(!success || count == 0U) {
        lv_obj_t *label = lv_label_create(list);
        lv_label_set_text(label, success ? "No folders or importable files" : "Unable to list the folder");
    }
    lv_group_focus_obj(ui->modal_input);
}

static void submit(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    char value[WRITEROS_PROJECT_PATH];
    const char *text = lv_textarea_get_text(ui->modal_input);
    writeros_error error;
    if(text[0] == '\0' || strlen(text) >= sizeof(value)) {
        writeros_ui_status(ui, "Enter a name or path", true);
        return;
    }
    memcpy(value, text, strlen(text) + 1U);
    switch(ui->modal_action) {
        case UI_ACTION_NEW_PROJECT:
        case UI_ACTION_TEMPLATE_PROJECT:
            open_project(ui, ui->modal_action, value);
            return;
        case UI_ACTION_RENAME_PROJECT: {
            char id[WRITEROS_UUID_STRING_SIZE];
            memcpy(id, ui->project_entries[ui->project_selection].book_id, sizeof(id));
            if(writeros_book_folder_rename(ui->pending_value, value, &error) != 0) {
                writeros_ui_status(ui, error.message, true);
                return;
            }
            writeros_ui_close_modal(ui);
            writeros_ui_library_rebuild(ui);
            for(size_t index = 0U; index < ui->project_entry_count; ++index) {
                if(strcmp(ui->project_entries[index].book_id, id) == 0) {
                    (void)writeros_ui_library_select(ui, index);
                    break;
                }
            }
            writeros_ui_status(ui, "Book renamed", false);
            return;
        }
        default:
            return;
    }
}

static void form(writeros_ui *ui, ui_action action, const char *title, const char *label, const char *initial)
{
    lv_obj_t *panel = writeros_ui_modal_panel(ui, title);
    lv_obj_t *caption = lv_label_create(panel);
    lv_label_set_text(caption, label);
    ui->modal_action = action;
    ui->modal_input = lv_textarea_create(panel);
    lv_textarea_set_one_line(ui->modal_input, true);
    lv_textarea_set_max_length(ui->modal_input, WRITEROS_PROJECT_PATH - 1U);
    lv_obj_set_width(ui->modal_input, LV_PCT(100));
    lv_textarea_set_text(ui->modal_input, initial);
    lv_textarea_set_cursor_pos(ui->modal_input, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_event_cb(ui->modal_input, submit, LV_EVENT_READY, ui);
    lv_group_add_obj(ui->overlay_group, ui->modal_input);
    lv_obj_t *row = button_row(panel);
    (void)button(ui, row, "Cancel", cancel);
    writeros_style_primary(button(ui, row, "Continue", submit));
    lv_group_focus_obj(ui->modal_input);
}

static void confirm_archive(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    writeros_error error;
    if(writeros_project_archive(ui->pending_value, true, &error) != 0) {
        writeros_ui_status(ui, error.message, true);
        return;
    }
    writeros_ui_close_modal(ui);
    writeros_ui_library_rebuild(ui);
    writeros_ui_status(ui, "Book archived. Open it from Books to restore it.", false);
}

static void power_dialog(writeros_ui *ui);

static void adjust_brightness(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    bool raise = lv_obj_get_user_data(lv_event_get_current_target_obj(event)) != NULL;
    int value = writeros_power_brightness(raise ? 1 : -1);
    power_dialog(ui);
    if(value < 0) writeros_ui_status(ui, "Cannot adjust brightness on this display", true);
}

static void power_dialog(writeros_ui *ui)
{
    static const ui_action shutdown_action = UI_ACTION_EXIT;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Power and display");
    char text[96];
    lv_obj_t *battery = lv_label_create(panel);
    writeros_power_battery(text, sizeof(text));
    lv_label_set_text(battery, text);
    lv_obj_t *brightness = lv_label_create(panel);
    int value = writeros_power_brightness(0);
    if(value >= 0) {
        (void)snprintf(text, sizeof(text), "Brightness %d%%", value);
        lv_label_set_text(brightness, text);
        lv_obj_t *row = button_row(panel);
        (void)button(ui, row, "Dim", adjust_brightness);
        lv_obj_set_user_data(button(ui, row, "Brighten", adjust_brightness), ui);
    }
    else lv_label_set_text(brightness, "Brightness control unavailable");
    lv_obj_t *row = button_row(panel);
    lv_group_focus_obj(button(ui, row, "Close", cancel));
    action_button(ui, row, "Shut down", &shutdown_action);
}

void writeros_ui_project_action(writeros_ui *ui, ui_action action)
{
    char initial[WRITEROS_PROJECT_PATH] = "";
    writeros_error error;
    bool library_action = action == UI_ACTION_OPEN_PROJECT || action == UI_ACTION_NEW_PROJECT ||
                          action == UI_ACTION_TEMPLATE_PROJECT || action == UI_ACTION_RENAME_PROJECT ||
                          action == UI_ACTION_ARCHIVE_PROJECT || action == UI_ACTION_IMPORT_BOOK;
    if((library_action && ui->book != NULL) || (ui->book == NULL && !library_action && action != UI_ACTION_POWER)) return;
    if(!ui->library_writable && (action == UI_ACTION_NEW_PROJECT || action == UI_ACTION_TEMPLATE_PROJECT ||
       action == UI_ACTION_RENAME_PROJECT || action == UI_ACTION_ARCHIVE_PROJECT ||
       action == UI_ACTION_HISTORY || action == UI_ACTION_IMPORT_BOOK)) return;
    if(ui->read_only && (action == UI_ACTION_IMPORT_PAGE || action == UI_ACTION_SNAPSHOT)) return;
    switch(action) {
        case UI_ACTION_OPEN_PROJECT:
            if(ui->project_selection < ui->project_entry_count &&
               project_entry_path(ui, WRITEROS_BOOKS_DIRECTORY, &ui->project_entries[ui->project_selection], initial)) {
                open_project(ui, action, initial);
            }
            break;
        case UI_ACTION_HISTORY:
            snapshot_history(ui);
            break;
        case UI_ACTION_NEW_PROJECT:
        case UI_ACTION_TEMPLATE_PROJECT:
            form(ui, action, "Create book", "Book name", "");
            break;
        case UI_ACTION_RENAME_PROJECT: {
            writeros_book *book = NULL;
            if(ui->project_selection >= ui->project_entry_count ||
               !project_entry_path(ui, WRITEROS_BOOKS_DIRECTORY, &ui->project_entries[ui->project_selection], ui->pending_value)) break;
            if(writeros_book_load(ui->pending_value, &book, &error) != 0) {
                writeros_ui_status(ui, error.message, true);
                break;
            }
            form(ui, action, "Rename book", "Book name", book->title);
            writeros_book_destroy(book);
            break;
        }
        case UI_ACTION_ARCHIVE_PROJECT: {
            if(ui->project_selection >= ui->project_entry_count || ui->project_entries[ui->project_selection].archived ||
               !project_entry_path(ui, WRITEROS_BOOKS_DIRECTORY, &ui->project_entries[ui->project_selection], ui->pending_value)) break;
            lv_obj_t *panel = writeros_ui_modal_panel(ui, "Archive this book?");
            ui->modal_action = action;
            lv_obj_t *message = lv_label_create(panel);
            lv_label_set_text(message, "Open the archived book to restore it.");
            lv_obj_t *row = button_row(panel);
            lv_group_focus_obj(button(ui, row, "Cancel", cancel));
            (void)button(ui, row, "Archive", confirm_archive);
            break;
        }
        case UI_ACTION_SNAPSHOT:
            if(!writeros_ui_save_current(ui)) return;
            if(writeros_snapshot_save(ui->book_path, ui->book, &error) != 0) {
                writeros_ui_status(ui, error.message, true);
            }
            else writeros_ui_status(ui, "Saved snapshot", false);
            break;
        case UI_ACTION_IMPORT_PAGE:
            if(!writeros_can_add(ui->book, ui->selection, WRITEROS_NODE_PAGE)) {
                writeros_ui_status(ui, "Select a chapter first", true);
                return;
            }
            import_browser(ui, ui->data_root != NULL ? ui->data_root : "/", false);
            break;
        case UI_ACTION_IMPORT_BOOK:
            if(library_directory(ui, "Incoming", true, initial)) import_browser(ui, initial, true);
            break;
        case UI_ACTION_SEARCH:
        case UI_ACTION_REPLACE:
        case UI_ACTION_REGEX:
            writeros_ui_search_dialog(ui, ui->editor != NULL && ui->preview == NULL ? UI_SEARCH_PAGE : UI_SEARCH_BOOK,
                                      action != UI_ACTION_SEARCH, action == UI_ACTION_REGEX);
            break;
        case UI_ACTION_FIND_BRANCH:
        case UI_ACTION_REPLACE_BRANCH:
            writeros_ui_search_dialog(ui, UI_SEARCH_SELECTION, action == UI_ACTION_REPLACE_BRANCH, false);
            break;
        case UI_ACTION_FIND_PAGE:
        case UI_ACTION_REPLACE_PAGE:
            writeros_ui_search_dialog(ui, UI_SEARCH_PAGE, action == UI_ACTION_REPLACE_PAGE, false);
            break;
        case UI_ACTION_POWER:
            power_dialog(ui);
            break;
        default:
            break;
    }
}
