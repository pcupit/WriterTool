#include "ui_internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SAVE_MAX_DELAY_MS = 2400, SAVE_DELAY_MS = 1400,
       SAVE_RETRY_MS = 5000, EDIT_GROUP_MS = 700 };
extern const lv_font_t writeros_editor_18;

static char *copy_text(const char *text)
{
    size_t size = strlen(text) + 1U;
    char *copy = malloc(size);
    if(copy != NULL) memcpy(copy, text, size);
    return copy;
}

void writeros_ui_history_clear(ui_history *history)
{
    while(history->count > 0U) free(history->text[--history->count]);
}

void writeros_ui_history_push(ui_history *history, char *text, uint32_t cursor)
{
    if(history->count == UI_HISTORY_LIMIT) {
        free(history->text[0]);
        memmove(history->text, history->text + 1, (UI_HISTORY_LIMIT - 1U) * sizeof(*history->text));
        memmove(history->cursor, history->cursor + 1, (UI_HISTORY_LIMIT - 1U) * sizeof(*history->cursor));
        --history->count;
    }
    history->text[history->count] = text;
    history->cursor[history->count++] = cursor;
}

void writeros_ui_page_dispose(writeros_ui *ui)
{
    writeros_ui_page_wait(ui);
    free(ui->page_text);
    ui->page_text = NULL;
    ui->editor = NULL;
    ui->markdown_button = NULL;
    ui->editing_text = false;
    ui->preview = NULL;
    ui->page_count = NULL;
    ui->page_id[0] = '\0';
    ui->page_cursor = 0U;
    ui->selection_anchor = UINT32_MAX;
    ui->page_dirty = false;
    ui->last_save_failure = 0U;
    ui->grouping_edit = false;
}

static void page_write_error(writeros_ui *ui, const char *destination, const writeros_error *error)
{
    char message[448];
    (void)snprintf(message, sizeof(message), "%s: %s", destination, error->message);
    (void)fprintf(stderr, "writeros: %s at %s (errno %d)\n", message, error->path, error->system_errno);
    writeros_ui_status(ui, message, true);
    writeros_ui_update_save_state(ui, true);
}

static bool apply_page_write(writeros_ui *ui, const writeros_page_write_result *result)
{
    if(ui->book == NULL) return false;
    if(result->storage_revision != 0U) ui->book->storage_revision = result->storage_revision;
    if(result->save_failed) {
        ui->last_save_failure = lv_tick_get();
        if(result->save_error.code == WRITEROS_ERROR_NOT_ALLOWED) {
            ui->read_only_before_conflict = ui->read_only;
            ui->external_book_change = true;
            ui->read_only = true;
            if(ui->editor != NULL) lv_obj_add_state(ui->editor, LV_STATE_DISABLED);
        }
        page_write_error(ui, "Book save", &result->save_error);
        return false;
    }
    ui->book->legacy_storage = false;
    char *modified = copy_text(result->modified_utc);
    if(modified != NULL) {
        free(ui->book->modified_utc);
        ui->book->modified_utc = modified;
    }
    if(result->request.structure_revision == ui->structure_revision) ui->book->dirty = false;
    if(result->request.page && result->request.page_revision == ui->page_revision) {
        writeros_session_checkpoint(ui->session, ui->page_id, false);
        ui->page_dirty = false;
    }
    ui->last_save_failure = 0U;
    writeros_ui_update_save_state(ui, false);
    if(!ui->book->dirty && !ui->page_dirty) writeros_ui_status(ui, "Book autosaved", false);
    return true;
}

static void collect_page_write(writeros_ui *ui, bool wait)
{
    writeros_page_write_result result;
    if(ui->page_write_pending && writeros_page_writer_take(ui->page_writer, wait, &result)) {
        ui->page_write_pending = false;
        (void)apply_page_write(ui, &result);
    }
}

void writeros_ui_page_wait(writeros_ui *ui)
{
    collect_page_write(ui, true);
}

static bool write_book(writeros_ui *ui)
{
    writeros_page_write request = {
        .structure_revision = ui->structure_revision,
        .page_revision = ui->page_revision,
        .storage_revision = ui->book->storage_revision,
        .page = ui->page_dirty
    };
    writeros_error error;
    if(request.page) {
        writeros_node *page = writeros_book_find(ui->book, ui->page_id);
        if(writeros_page_set_text(page, ui->page_text, &error) != 0) {
            page_write_error(ui, "Book save", &error);
            return false;
        }
        memcpy(ui->book->open_page_id, ui->page_id, sizeof(ui->page_id));
        ui->book->cursor = ui->editor == NULL ? ui->page_cursor : lv_textarea_get_cursor_pos(ui->editor);
    }
    char *snapshot = writeros_ui_structure_snapshot(ui);
    if(snapshot == NULL) return false;
    if(ui->page_writer == NULL) {
        writeros_page_write_result result;
        writeros_page_write_now(request, ui->book_path, snapshot, &result);
        free(snapshot);
        return apply_page_write(ui, &result);
    }
    ui->page_write_pending = writeros_page_writer_submit(ui->page_writer, request, ui->book_path, snapshot);
    if(!ui->page_write_pending) {
        free(snapshot);
        ui->last_save_failure = lv_tick_get();
        writeros_ui_status(ui, "Unable to queue book save · retry with Ctrl+S", true);
        writeros_ui_update_save_state(ui, true);
    }
    return ui->page_write_pending;
}

bool writeros_ui_page_flush(writeros_ui *ui)
{
    writeros_ui_page_wait(ui);
    if(ui->external_book_change || !ui->page_dirty) return true;
    if(!write_book(ui)) return false;
    writeros_ui_page_wait(ui);
    return !ui->page_dirty;
}

void writeros_ui_page_timer(lv_timer_t *timer)
{
    writeros_ui *ui = lv_timer_get_user_data(timer);
    writeros_ui_bell_reap(ui);
    collect_page_write(ui, false);
    if(ui->page_write_pending || ui->read_only || ui->book == NULL ||
       (ui->last_save_failure != 0U && lv_tick_elaps(ui->last_save_failure) < SAVE_RETRY_MS)) return;
    bool page_due = ui->page_dirty && (lv_tick_elaps(ui->last_edit) >= SAVE_DELAY_MS ||
                                      lv_tick_elaps(ui->page_dirty_since) >= SAVE_MAX_DELAY_MS);
    bool structure_due = ui->modal == NULL && ui->book->dirty &&
                         lv_tick_elaps(ui->last_structure_edit) >= SAVE_DELAY_MS;
    if(page_due || structure_due) (void)write_book(ui);
}

static void update_count(writeros_ui *ui)
{
    size_t words = 0U;
    size_t characters = 0U;
    char count[96];
    (void)writeros_document_count(ui->page_text, &words, &characters);
    (void)snprintf(count, sizeof(count), "%zu words · %zu characters", words, characters);
    lv_label_set_text(ui->page_count, count);
}

static void page_changed(writeros_ui *ui)
{
    ++ui->page_revision;
    if(!ui->page_dirty) ui->page_dirty_since = lv_tick_get();
    ui->page_dirty = true;
    ui->last_edit = lv_tick_get();
    update_count(ui);
    writeros_ui_update_save_state(ui, ui->save_failed);
}

static bool text_range(writeros_ui *ui, uint32_t *start, uint32_t *end)
{
    lv_obj_t *label = lv_textarea_get_label(ui->editor);
    *start = lv_label_get_text_selection_start(label);
    *end = lv_label_get_text_selection_end(label);
    if(*start == LV_LABEL_TEXT_SELECTION_OFF || *end == LV_LABEL_TEXT_SELECTION_OFF || *start == *end) return false;
    if(*start > *end) {
        uint32_t saved = *start;
        *start = *end;
        *end = saved;
    }
    return true;
}

static size_t byte_at(const char *text, uint32_t position)
{
    size_t offset = 0U;
    while(text[offset] != '\0' && position > 0U) {
        do ++offset;
        while(((unsigned char)text[offset] & 0xc0U) == 0x80U);
        --position;
    }
    return offset;
}

static void set_editor_text(writeros_ui *ui, const char *text, uint32_t position)
{
    ui->changing_editor = true;
    lv_textarea_set_text(ui->editor, text);
    lv_textarea_set_cursor_pos(ui->editor, (int32_t)position);
    lv_textarea_clear_selection(ui->editor);
    ui->changing_editor = false;
    ui->page_cursor = position;
    ui->selection_anchor = UINT32_MAX;
}

void writeros_ui_record_text_edit(writeros_ui *ui, const writeros_node *page, const char *before, const char *after,
                                  uint32_t before_cursor, uint32_t after_cursor, bool join)
{
    if(strcmp(before, after) == 0) return;
    bool marked = writeros_session_edited(ui->session, page->id);
    if(writeros_session_record(ui->session, page->id, before, after, before_cursor, after_cursor, join)) {
        if(!marked) writeros_ui_organizer_note_edit(ui, page);
    }
    else writeros_ui_status(ui, "Unable to record text undo history", true);
}

static void accept_text(writeros_ui *ui, char *text, uint32_t before, uint32_t after, bool group)
{
    writeros_ui_record_text_edit(ui, ui->selection, ui->page_text, text, before, after,
                                group && ui->grouping_edit && lv_tick_elaps(ui->last_edit) < EDIT_GROUP_MS);
    free(ui->page_text);
    ui->page_text = text;
    ui->page_cursor = after;
    ui->grouping_edit = group;
    page_changed(ui);
}

static bool replace_range(writeros_ui *ui, uint32_t first, uint32_t last, const char *text, uint32_t after)
{
    uint32_t cursor = lv_textarea_get_cursor_pos(ui->editor);
    size_t inserted = strlen(text);
    if(first == last && inserted == 0U) return false;
    size_t prefix = byte_at(ui->page_text, first);
    size_t suffix = byte_at(ui->page_text, last);
    size_t length = prefix + inserted + strlen(ui->page_text + suffix);
    if(length > WRITEROS_MAX_PAGE_BYTES) {
        writeros_ui_status(ui, "This page has reached the 64 KiB limit", true);
        return false;
    }
    char *updated = malloc(length + 1U);
    if(updated == NULL) {
        writeros_ui_status(ui, "Unable to allocate page text", true);
        return false;
    }
    memcpy(updated, ui->page_text, prefix);
    memcpy(updated + prefix, text, inserted);
    memcpy(updated + prefix + inserted, ui->page_text + suffix, length - prefix - inserted + 1U);
    set_editor_text(ui, updated, after);
    accept_text(ui, updated, cursor, after, false);
    return true;
}

void writeros_ui_page_insert(writeros_ui *ui, const char *text)
{
    size_t characters;
    uint32_t first, last;
    if(ui->editor == NULL || ui->read_only || writeros_document_count(text, NULL, &characters) != 0) return;
    if(!text_range(ui, &first, &last)) first = last = lv_textarea_get_cursor_pos(ui->editor);
    (void)replace_range(ui, first, last, text, first + (uint32_t)characters);
}

static uint32_t character_at_byte(const char *text, size_t offset)
{
    uint32_t position = 0U;
    for(size_t index = 0U; index < offset; ++index) {
        if(((unsigned char)text[index] & 0xc0U) != 0x80U) ++position;
    }
    return position;
}

static size_t backtick_fence(const char *text, size_t length, size_t minimum)
{
    size_t fence = minimum, run = 0;
    for(size_t index = 0U; index < length; ++index) {
        run = text[index] == '`' ? run + 1U : 0U;
        if(run >= fence) fence = run + 1U;
    }
    return fence;
}

static char *markdown_inline(ui_action action, const char *text, size_t length, size_t *opening)
{
    const char *before = action == UI_ACTION_MD_BOLD ? "**" : action == UI_ACTION_MD_ITALIC ? "*" : "[";
    const char *after = action == UI_ACTION_MD_LINK ? "](url)" : before;
    if(action == UI_ACTION_MD_CODE) {
        size_t fence = backtick_fence(text, length, 1U);
        bool pad = length != 0U && (text[0] == '`' || text[length - 1U] == '`' ||
                                  (text[0] == ' ' && text[length - 1U] == ' '));
        *opening = fence + (pad ? 1U : 0U);
        char *code = malloc(length + *opening * 2U + 1U);
        if(code == NULL) return NULL;
        memset(code, '`', fence);
        if(pad) code[fence] = ' ';
        memcpy(code + *opening, text, length);
        if(pad) code[*opening + length] = ' ';
        memset(code + *opening + length + (pad ? 1U : 0U), '`', fence);
        code[length + *opening * 2U] = '\0';
        return code;
    }
    *opening = strlen(before);
    size_t closing = strlen(after);
    char *updated = malloc(*opening + length + closing + 1U);
    if(updated == NULL) return NULL;
    memcpy(updated, before, *opening);
    memcpy(updated + *opening, text, length);
    memcpy(updated + *opening + length, after, closing + 1U);
    return updated;
}

static char *markdown_lines(ui_action action, const char *text, size_t length, size_t *opening)
{
    if(action == UI_ACTION_MD_CODE_BLOCK) {
        size_t fence = backtick_fence(text, length, 3U);
        *opening = fence + 1U;
        char *updated = malloc(length + *opening * 2U + 1U);
        if(updated == NULL) return NULL;
        memset(updated, '`', fence);
        updated[fence] = '\n';
        memcpy(updated + *opening, text, length);
        updated[*opening + length] = '\n';
        memset(updated + *opening + length + 1U, '`', fence);
        updated[length + *opening * 2U] = '\0';
        return updated;
    }
    static const char *const prefixes[] = {"# ", "## ", "> ", "- ", "1. "};
    const char *prefix = prefixes[action - UI_ACTION_MD_HEADING];
    *opening = strlen(prefix);
    size_t lines = 1U;
    for(size_t index = 0U; index < length; ++index) if(text[index] == '\n') ++lines;
    char *updated = malloc(length + *opening * lines + 1U);
    if(updated == NULL) return NULL;
    char *write = updated;
    for(size_t index = 0U; index < lines; ++index) {
        const char *newline = memchr(text, '\n', length);
        size_t span = newline == NULL ? length : (size_t)(newline - text) + 1U;
        memcpy(write, prefix, *opening);
        write += *opening;
        memcpy(write, text, span);
        write += span;
        text += span;
        length -= span;
    }
    *write = '\0';
    return updated;
}

void writeros_ui_markdown_format(writeros_ui *ui, ui_action action)
{
    if(ui->editor == NULL || ui->preview != NULL || ui->read_only) return;
    uint32_t first, last;
    bool selected = text_range(ui, &first, &last);
    if(!selected) first = last = lv_textarea_get_cursor_pos(ui->editor);
    size_t begin = byte_at(ui->page_text, first);
    size_t end = byte_at(ui->page_text, last);
    size_t opening;
    char *formatted;
    if(action >= UI_ACTION_MD_HEADING) {
        /* Block tags belong at the beginning of each touched logical line. */
        if(end > begin && ui->page_text[end - 1U] == '\n') --end;
        while(begin > 0U && ui->page_text[begin - 1U] != '\n') --begin;
        while(ui->page_text[end] != '\0' && ui->page_text[end] != '\n') ++end;
        first = character_at_byte(ui->page_text, begin);
        last = character_at_byte(ui->page_text, end);
        formatted = markdown_lines(action, ui->page_text + begin, end - begin, &opening);
    }
    else formatted = markdown_inline(action, ui->page_text + begin, end - begin, &opening);
    if(formatted == NULL) {
        writeros_ui_status(ui, "Unable to format the selection", true);
        return;
    }
    size_t characters;
    if(writeros_document_count(formatted, NULL, &characters) != 0) {
        writeros_ui_status(ui, "This page has reached the 64 KiB limit", true);
        free(formatted);
        return;
    }
    lv_group_focus_obj(ui->editor);
    uint32_t after = first + (uint32_t)((selected || (action >= UI_ACTION_MD_HEADING && begin != end)) ?
                                      characters : opening);
    bool select_link = action == UI_ACTION_MD_LINK && selected;
    if(select_link) after = last + 6U;
    if(replace_range(ui, first, last, formatted, after) && select_link) {
        lv_obj_t *label = lv_textarea_get_label(ui->editor);
        ui->selection_anchor = after - 3U;
        lv_label_set_text_selection_start(label, after - 3U);
        lv_label_set_text_selection_end(label, after);
        lv_obj_invalidate(label);
    }
    free(formatted);
}

static void markdown_button(lv_event_t *event)
{
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_current_target_obj(event), &area);
    writeros_ui_open_markdown_menu(lv_event_get_user_data(event), area.x2 - 214, area.y2 + 1);
}

static void select_word(writeros_ui *ui)
{
    lv_indev_t *device = lv_indev_active();
    if(device == NULL || lv_indev_get_type(device) != LV_INDEV_TYPE_POINTER) return;
    lv_obj_t *label = lv_textarea_get_label(ui->editor);
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(device, &point);
    lv_obj_get_coords(label, &area);
    point.x -= area.x1;
    point.y -= area.y1;
    if(!lv_label_is_char_under_pos(label, &point)) return;
    size_t clicked = byte_at(ui->page_text, lv_label_get_letter_on(label, &point, true));
    writeros_error error;
    writeros_replace *words = writeros_replace_create("[\\p{L}\\p{M}\\p{N}_]+(?:['’-][\\p{L}\\p{M}\\p{N}_]+)*",
                                                      "", true, &error);
    if(words == NULL) return;
    writeros_match match;
    size_t offset = 0U;
    while(writeros_replace_find(words, ui->page_text, offset, false, &match, &error) == 1 && match.start <= clicked) {
        if(clicked < match.end) {
            uint32_t start = character_at_byte(ui->page_text, match.start);
            uint32_t end = character_at_byte(ui->page_text, match.end);
            lv_textarea_set_cursor_pos(ui->editor, (int32_t)end);
            ui->selection_anchor = start;
            ui->page_cursor = end;
            lv_label_set_text_selection_start(label, start);
            lv_label_set_text_selection_end(label, end);
            lv_obj_invalidate(label);
            break;
        }
        offset = match.end;
    }
    writeros_replace_destroy(words);
}

static void textarea_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    if(code == LV_EVENT_FOCUSED && !ui->rebuilding_rows) ui->editing_text = true;
    if(ui->changing_editor || ui->read_only) return;
    if(code == LV_EVENT_DOUBLE_CLICKED) {
        select_word(ui);
        return;
    }
    if(code == LV_EVENT_KEY) {
        uint32_t key = *(const uint32_t *)lv_event_get_param(event);
        uint32_t first;
        uint32_t last;
        ui->page_cursor = lv_textarea_get_cursor_pos(ui->editor);
        if(((key >= 32U && key <= 126U) || key == LV_KEY_ENTER ||
            key == LV_KEY_DEL || key == LV_KEY_BACKSPACE) && text_range(ui, &first, &last)) {
            char text[2] = {0, 0};
            if(key != LV_KEY_DEL && key != LV_KEY_BACKSPACE) text[0] = (char)key;
            lv_event_stop_processing(event);
            writeros_ui_page_insert(ui, text);
        }
    }
    else if(code == LV_EVENT_VALUE_CHANGED) {
        const char *text = lv_textarea_get_text(ui->editor);
        char *copy;
        if(strcmp(ui->page_text, text) == 0) return;
        copy = writeros_document_count(text, NULL, NULL) == 0 ? copy_text(text) : NULL;
        if(copy == NULL) {
            set_editor_text(ui, ui->page_text, ui->page_cursor);
            writeros_ui_status(ui, "Unable to insert text · page limit is 64 KiB", true);
            return;
        }
        accept_text(ui, copy, ui->page_cursor, lv_textarea_get_cursor_pos(ui->editor), true);
        ui->selection_anchor = UINT32_MAX;
    }
    else if(code == LV_EVENT_PRESSED) {
        lv_group_focus_obj(ui->editor);
        ui->grouping_edit = false;
        ui->selection_anchor = UINT32_MAX;
    }
}

bool writeros_ui_text_history_enabled(const writeros_ui *ui, bool redo)
{
    writeros_session_step step;
    return ui->book != NULL && !ui->read_only && writeros_session_step_at(ui->session, ui->book, redo, &step);
}

void writeros_ui_text_history(writeros_ui *ui, bool redo)
{
    writeros_session_step step;
    if(ui->book == NULL || ui->read_only || !writeros_session_step_at(ui->session, ui->book, redo, &step)) return;
    writeros_node *node = writeros_book_find(ui->book, step.page);
    if(ui->selection != node && !writeros_ui_reveal_node(ui, node)) return;
    if(ui->editor == NULL) return;
    uint32_t before = lv_textarea_get_cursor_pos(ui->editor);
    uint32_t after;
    char *text = writeros_session_apply(ui->session, step, ui->page_text, &after);
    if(text == NULL) {
        writeros_ui_status(ui, "This page differs from its text history · undo or redo canceled", true);
        return;
    }
    if(!writeros_session_complete(ui->session, step, ui->page_text, text, before, after)) {
        free(text);
        writeros_ui_status(ui, "Unable to record undo or redo", true);
        return;
    }
    free(ui->page_text);
    ui->page_text = text;
    if(ui->preview != NULL) writeros_ui_toggle_preview(ui);
    set_editor_text(ui, ui->page_text, after);
    ui->grouping_edit = false;
    page_changed(ui);
    lv_group_focus_obj(ui->editor);
    writeros_ui_refresh_navigation(ui);
}

static bool cursor_key(writeros_ui *ui, writeros_key key, bool extend)
{
    lv_obj_t *label = lv_textarea_get_label(ui->editor);
    uint32_t before = lv_textarea_get_cursor_pos(ui->editor);
    uint32_t after;
    if(key != WRITEROS_KEY_LEFT && key != WRITEROS_KEY_RIGHT && key != WRITEROS_KEY_UP &&
       key != WRITEROS_KEY_DOWN && key != WRITEROS_KEY_HOME && key != WRITEROS_KEY_END &&
       key != WRITEROS_KEY_PAGE_UP && key != WRITEROS_KEY_PAGE_DOWN) return false;
    if(key == WRITEROS_KEY_LEFT) lv_textarea_cursor_left(ui->editor);
    else if(key == WRITEROS_KEY_RIGHT) lv_textarea_cursor_right(ui->editor);
    else if(key == WRITEROS_KEY_UP) lv_textarea_cursor_up(ui->editor);
    else if(key == WRITEROS_KEY_DOWN) lv_textarea_cursor_down(ui->editor);
    else {
        lv_obj_update_layout(ui->editor);
        lv_point_t position;
        lv_label_get_letter_pos(label, before, &position);
        const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
        int32_t line = lv_font_get_line_height(font);
        position.y += line / 2;
        int32_t scroll = -1;
        if(key == WRITEROS_KEY_HOME) position.x = 0;
        else if(key == WRITEROS_KEY_END) position.x = lv_obj_get_width(label) + 1;
        else {
            int32_t page = LV_MAX(line, lv_obj_get_content_height(ui->editor) - line);
            int32_t delta = key == WRITEROS_KEY_PAGE_UP ? -page : page;
            int32_t current = lv_obj_get_scroll_y(ui->editor);
            scroll = LV_CLAMP(0, current + delta, LV_MAX(0, current + lv_obj_get_scroll_bottom(ui->editor)));
            position.y += delta;
        }
        lv_textarea_set_cursor_pos(ui->editor, (int32_t)lv_label_get_letter_on(label, &position, false));
        if(scroll >= 0) lv_obj_scroll_to_y(ui->editor, scroll, LV_ANIM_OFF);
    }
    after = lv_textarea_get_cursor_pos(ui->editor);
    ui->grouping_edit = false;
    if(extend) {
        uint32_t anchor;
        if(ui->selection_anchor == UINT32_MAX) ui->selection_anchor = before;
        anchor = ui->selection_anchor;
        lv_label_set_text_selection_start(label, anchor < after ? anchor : after);
        lv_label_set_text_selection_end(label, anchor < after ? after : anchor);
        lv_obj_invalidate(label);
    }
    else {
        ui->selection_anchor = UINT32_MAX;
        lv_textarea_clear_selection(ui->editor);
    }
    return true;
}

bool writeros_ui_text_clipboard_enabled(writeros_ui *ui, ui_action action)
{
    uint32_t first, last;
    if(ui->editor == NULL || ui->preview != NULL || (action != UI_ACTION_COPY && ui->read_only)) return false;
    if(action == UI_ACTION_PASTE) return ui->clipboard != NULL;
    return text_range(ui, &first, &last);
}

void writeros_ui_text_clipboard_action(writeros_ui *ui, ui_action action)
{
    if(!writeros_ui_text_clipboard_enabled(ui, action)) return;
    lv_group_focus_obj(ui->editor);
    if(action == UI_ACTION_PASTE) {
        writeros_ui_page_insert(ui, ui->clipboard);
        return;
    }
    uint32_t first, last;
    if(!text_range(ui, &first, &last)) return;
    size_t start = byte_at(ui->page_text, first);
    size_t length = byte_at(ui->page_text, last) - start;
    char *copy = malloc(length + 1U);
    if(copy == NULL) {
        writeros_ui_status(ui, "Unable to allocate text clipboard", true);
        return;
    }
    memcpy(copy, ui->page_text + start, length);
    copy[length] = '\0';
    free(ui->clipboard);
    ui->clipboard = copy;
    if(action == UI_ACTION_CUT) writeros_ui_page_insert(ui, "");
}

bool writeros_ui_editor_key(writeros_ui *ui, writeros_key key, uint32_t modifiers)
{
    if((modifiers & WRITEROS_MOD_CTRL) == 0U) {
        if(key == WRITEROS_KEY_ESCAPE) {
            for(size_t index = 0U; index < ui->row_count; ++index) {
                if(ui->rows[index].node == ui->selection) lv_group_focus_obj(ui->rows[index].object);
            }
            return true;
        }
        return cursor_key(ui, key, (modifiers & WRITEROS_MOD_SHIFT) != 0U);
    }
    if(key == WRITEROS_KEY_Z || key == WRITEROS_KEY_Y) {
        writeros_ui_text_history(ui, key == WRITEROS_KEY_Y || (modifiers & WRITEROS_MOD_SHIFT) != 0U);
        return true;
    }
    if(key == WRITEROS_KEY_U && (modifiers & WRITEROS_MOD_SHIFT) != 0U) {
        writeros_ui_text_dialog(ui, UI_ACTION_UNICODE);
        return true;
    }
    if(key == WRITEROS_KEY_C && (modifiers & WRITEROS_MOD_SHIFT) != 0U) return false;
    if(key == WRITEROS_KEY_A) {
        lv_obj_t *label = lv_textarea_get_label(ui->editor);
        lv_textarea_set_cursor_pos(ui->editor, LV_TEXTAREA_CURSOR_LAST);
        ui->selection_anchor = 0U;
        lv_label_set_text_selection_start(label, 0U);
        lv_label_set_text_selection_end(label, lv_textarea_get_cursor_pos(ui->editor));
        lv_obj_invalidate(label);
        return true;
    }
    if(key == WRITEROS_KEY_C || key == WRITEROS_KEY_X || key == WRITEROS_KEY_V) {
        writeros_ui_text_clipboard_action(ui, key == WRITEROS_KEY_X ? UI_ACTION_CUT :
                                         key == WRITEROS_KEY_C ? UI_ACTION_COPY : UI_ACTION_PASTE);
        return true;
    }
    return false;
}

void writeros_ui_toggle_preview(writeros_ui *ui)
{
    lv_obj_t *label;
    char *text;
    size_t length;
    size_t offset = 0U;
    if(ui->editor == NULL) return;
    if(ui->preview != NULL) {
        lv_obj_delete(ui->preview);
        ui->preview = NULL;
        lv_obj_set_hidden(ui->editor, false);
        lv_obj_set_hidden(ui->markdown_button, false);
        lv_group_focus_obj(ui->editor);
        return;
    }
    length = strlen(ui->page_text);
    text = malloc(length + 1U);
    if(text == NULL) return;
    for(const char *line = ui->page_text; *line != '\0';) {
        const char *end = strchr(line, '\n');
        const char *content = line;
        const char *heading = line;
        if(end == NULL) end = line + strlen(line);
        while(heading < end && heading - line < 6 && *heading == '#') ++heading;
        if(heading > line && heading < end && *heading == ' ') content = heading + 1;
        if(end - content >= 2 && (*content == '-' || *content == '>') && content[1] == ' ') {
            text[offset++] = ' ';
            ++content;
        }
        size_t span = (size_t)(end - content);
        memcpy(text + offset, content, span);
        offset += span;
        if(*end == '\n') text[offset++] = *end++;
        line = end;
    }
    text[offset] = '\0';
    ui->preview = lv_obj_create(ui->detail);
    lv_obj_set_width(ui->preview, LV_PCT(100));
    lv_obj_set_flex_grow(ui->preview, 1);
    label = lv_label_create(ui->preview);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_font(label, writeros_ui_editor_font(ui), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(label, text);
    writeros_ui_editor_colours(ui);
    free(text);
    bool rebuilding = ui->rebuilding_rows;
    ui->rebuilding_rows = true;
    lv_obj_set_hidden(ui->editor, true);
    lv_obj_set_hidden(ui->markdown_button, true);
    ui->rebuilding_rows = rebuilding;
    ui->editing_text = false;
    writeros_ui_status(ui, "Preview · F4 returns to editing", false);
}

static void page_heading(writeros_ui *ui, const writeros_node *page)
{
    char section[WRITEROS_NODE_LABEL_SIZE], chapter[WRITEROS_NODE_LABEL_SIZE], name[WRITEROS_NODE_LABEL_SIZE];
    writeros_node_label(page->parent->parent, section);
    writeros_node_label(page->parent, chapter);
    writeros_node_label(page, name);
    lv_label_set_text_fmt(ui->detail_parents, "%s / %s", section, chapter);
    lv_label_set_text(ui->detail_title, name);
    bool show = page->synopsis != NULL && *page->synopsis != '\0';
    lv_obj_set_hidden(ui->page_summary, !show);
    lv_label_set_text(ui->page_summary_text, show ? page->synopsis : "");
}

void writeros_ui_detail_rebuild(writeros_ui *ui)
{
    writeros_node *node = ui->selection;
    if(node != NULL && node->type == WRITEROS_NODE_PAGE && strcmp(node->id, ui->page_id) == 0) {
        page_heading(ui, node);
        return;
    }
    writeros_ui_page_dispose(ui);
    /* Removing a focused editor can temporarily focus another Organizer row.
       That focus event must not replace the selection being displayed. */
    bool rebuilding = ui->rebuilding_rows;
    ui->rebuilding_rows = true;
    lv_obj_clean(ui->detail);
    ui->rebuilding_rows = rebuilding;
    lv_obj_set_style_pad_all(ui->detail, 24, 0);
    lv_obj_set_style_pad_row(ui->detail, 8, 0);
    lv_obj_set_flex_flow(ui->detail, LV_FLEX_FLOW_COLUMN);
    bool page = node != NULL && node->type == WRITEROS_NODE_PAGE;
    if(page) {
        ui->detail_parents = lv_label_create(ui->detail);
        lv_obj_set_width(ui->detail_parents, LV_PCT(100));
        lv_obj_set_height(ui->detail_parents, 24);
        lv_label_set_long_mode(ui->detail_parents, LV_LABEL_LONG_MODE_DOTS);
    }
    lv_obj_t *heading = ui->detail;
    if(page) {
        heading = lv_obj_create(ui->detail);
        lv_obj_remove_style_all(heading);
        lv_obj_set_size(heading, LV_PCT(100), 34);
        lv_obj_set_flex_flow(heading, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(heading, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    }
    ui->detail_title = lv_label_create(heading);
    lv_obj_set_style_text_font(ui->detail_title, &writeros_font_24, 0);
    if(page) {
        lv_obj_set_flex_grow(ui->detail_title, 1);
        lv_label_set_long_mode(ui->detail_title, LV_LABEL_LONG_MODE_DOTS);
        ui->markdown_button = writeros_ui_modal_button(heading, "Markdown");
        lv_obj_set_size(ui->markdown_button, 108, 30);
        lv_obj_add_event_cb(ui->markdown_button, markdown_button, LV_EVENT_CLICKED, ui);
        if(ui->read_only) lv_obj_add_state(ui->markdown_button, LV_STATE_DISABLED);
        ui->page_summary = lv_obj_create(ui->detail);
        lv_obj_remove_style_all(ui->page_summary);
        lv_obj_set_size(ui->page_summary, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_max_height(ui->page_summary, 104, 0);
        lv_obj_set_scroll_dir(ui->page_summary, LV_DIR_VER);
        ui->page_summary_text = lv_label_create(ui->page_summary);
        lv_obj_set_width(ui->page_summary_text, LV_PCT(100));
        lv_obj_set_style_text_font(ui->page_summary_text, &writeros_editor_18, 0);
        page_heading(ui, node);
    }
    else lv_obj_set_width(ui->detail_title, LV_PCT(100));
    if(!page && node != NULL) {
        char name[WRITEROS_NODE_LABEL_SIZE];
        writeros_node_label(node, name);
        lv_label_set_text(ui->detail_title, name);
    }
    else if(!page) lv_label_set_text(ui->detail_title, ui->book != NULL ?
                                    "Choose a page from the Organizer" : "Open a book from the Book menu");
    if(node == NULL) return;
    if(!page) {
        lv_obj_t *label = lv_label_create(ui->detail);
        char description[128];
        (void)snprintf(description, sizeof(description), "%s · %zu items", writeros_node_type_name(node->type),
                       writeros_node_descendant_count(node));
        lv_label_set_text(label, description);
        if(node->synopsis != NULL && node->synopsis[0] != '\0') {
            extern const lv_font_t writeros_editor_18;
            lv_obj_t *synopsis = lv_label_create(ui->detail);
            lv_obj_set_style_text_font(synopsis, &writeros_editor_18, 0);
            lv_obj_set_width(synopsis, LV_PCT(100));
            lv_label_set_text(synopsis, node->synopsis);
        }
        return;
    }
    ui->page_text = copy_text(node->text);
    if(ui->page_text == NULL) {
        writeros_ui_status(ui, "Unable to allocate the page editor", true);
        return;
    }
    uint32_t recovered_cursor = 0U;
    char *recovered = ui->read_only ? NULL : writeros_session_recover(ui->session, node->id, ui->page_text,
                                                                     &recovered_cursor);
    if(recovered != NULL) {
        free(ui->page_text);
        ui->page_text = recovered;
    }
    (void)snprintf(ui->page_id, sizeof(ui->page_id), "%s", node->id);
    ui->editor = lv_textarea_create(ui->detail);
    writeros_ui_editor_colours(ui);
    writeros_style_focusable(ui->editor);
    lv_obj_set_style_text_font(ui->editor, writeros_ui_editor_font(ui), 0);
    lv_obj_set_width(ui->editor, LV_PCT(100));
    lv_obj_set_flex_grow(ui->editor, 1);
    lv_obj_set_style_pad_right(ui->editor, 22, 0);
    writeros_ui_attach_scrollbar(ui->editor, lv_textarea_get_label(ui->editor));
    lv_textarea_set_text_selection(ui->editor, true);
    lv_textarea_set_placeholder_text(ui->editor, "Write here");
    lv_textarea_set_text(ui->editor, ui->page_text);
    ui->page_count = lv_label_create(ui->detail);
    update_count(ui);
    lv_obj_update_layout(ui->editor);
    lv_textarea_set_cursor_pos(ui->editor, recovered != NULL ? (int32_t)recovered_cursor :
                               (ui->restoring_editor ? (int32_t)ui->book->cursor : 0));
    ui->page_cursor = lv_textarea_get_cursor_pos(ui->editor);
    if(ui->page_cursor == 0U) lv_obj_scroll_to_y(ui->editor, 0, LV_ANIM_OFF);
    lv_obj_add_event_cb(ui->editor, textarea_event, LV_EVENT_VALUE_CHANGED, ui);
    lv_obj_add_event_cb(ui->editor, textarea_event, LV_EVENT_KEY | LV_EVENT_PREPROCESS, ui);
    lv_obj_add_event_cb(ui->editor, textarea_event, LV_EVENT_PRESSED, ui);
    lv_obj_add_event_cb(ui->editor, textarea_event, LV_EVENT_DOUBLE_CLICKED, ui);
    lv_obj_add_event_cb(ui->editor, textarea_event, LV_EVENT_FOCUSED, ui);
    lv_group_add_obj(ui->group, ui->editor);
    if(ui->read_only) lv_obj_add_state(ui->editor, LV_STATE_DISABLED);
    if(recovered != NULL) {
        page_changed(ui);
        writeros_ui_status(ui, "Recovered text from this boot session", false);
    }
    writeros_ui_update_save_state(ui, ui->save_failed);
}
