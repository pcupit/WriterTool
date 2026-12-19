#include "ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { DRAFT_DELAY_MS = 400, DRAFT_MAX_DELAY_MS = 2000, SAVE_DELAY_MS = 1400,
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
    ui->editing_text = false;
    ui->preview = NULL;
    ui->page_count = NULL;
    ui->page_file[0] = '\0';
    ui->page_cursor = 0U;
    ui->selection_anchor = UINT32_MAX;
    ui->page_dirty = false;
    ui->page_recovered = false;
    ui->journal_pending = false;
    ui->draft_failed = false;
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
    if(result->request.structure) {
        if(ui->book == NULL) return false;
        if(result->save_failed) {
            ui->last_structure_failure = lv_tick_get();
            page_write_error(ui, "Book autosave", &result->save_error);
            return false;
        }
        ui->last_structure_failure = 0U;
        char *modified = copy_text(result->modified_utc);
        if(modified != NULL) {
            free(ui->book->modified_utc);
            ui->book->modified_utc = modified;
        }
        if(result->request.revision == ui->structure_revision) ui->book->dirty = false;
        writeros_ui_update_save_state(ui, ui->last_save_failure != 0U || ui->draft_failed);
        if(!ui->book->dirty && !ui->page_dirty) writeros_ui_status(ui, "Book autosaved", false);
        return true;
    }
    /* New edits made during a write still need their own checkpoint and save. */
    if(result->request.revision != ui->page_revision) return false;
    if(result->request.checkpoint) {
        ui->draft_failed = result->draft_failed;
        if(result->draft_failed) page_write_error(ui, "Recovery draft", &result->draft_error);
        else ui->journal_pending = false;
    }
    if(!result->request.commit) return !ui->draft_failed;
    if(result->save_failed) {
        ui->draft_failed = false;
        ui->last_save_failure = lv_tick_get();
        page_write_error(ui, "Page save", &result->save_error);
        return false;
    }
    if(ui->selection != NULL) writeros_session_checkpoint(ui->session, ui->selection->id, false);
    ui->page_dirty = false;
    ui->page_recovered = false;
    ui->journal_pending = false;
    ui->draft_failed = false;
    ui->last_save_failure = 0U;
    writeros_ui_update_save_state(ui, ui->last_structure_failure != 0U);
    writeros_ui_status(ui, "Page saved", false);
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

static bool write_page(writeros_ui *ui, bool commit)
{
    writeros_page_write request = {.revision = ui->page_revision,
                                   .checkpoint = ui->journal_pending && !ui->draft_failed,
                                   .commit = commit};
    if(ui->page_writer == NULL) {
        writeros_page_write_result result;
        writeros_page_write_now(request, ui->book_path, ui->page_file, ui->page_text, &result);
        return apply_page_write(ui, &result);
    }
    ui->page_write_pending = writeros_page_writer_submit(ui->page_writer, request, ui->book_path,
                                                        ui->page_file, ui->page_text);
    if(!ui->page_write_pending) {
        ui->last_save_failure = lv_tick_get();
        writeros_ui_status(ui, "Unable to queue page save · retry with Ctrl+S", true);
        writeros_ui_update_save_state(ui, true);
    }
    return ui->page_write_pending;
}

bool writeros_ui_page_flush(writeros_ui *ui, bool commit_recovered)
{
    writeros_ui_page_wait(ui);
    if(ui->external_book_change) return true;
    if(!ui->page_dirty || (ui->page_recovered && !commit_recovered)) return true;
    if(!write_page(ui, true)) return false;
    writeros_ui_page_wait(ui);
    return !ui->page_dirty;
}

void writeros_ui_page_timer(lv_timer_t *timer)
{
    writeros_ui *ui = lv_timer_get_user_data(timer);
    writeros_ui_bell_reap(ui);
    collect_page_write(ui, false);
    uint32_t elapsed = lv_tick_elaps(ui->last_edit);
    if(ui->page_write_pending || ui->read_only || ui->book == NULL) return;
    if(ui->page_dirty && !ui->page_recovered &&
       (ui->last_save_failure == 0U || lv_tick_elaps(ui->last_save_failure) >= SAVE_RETRY_MS)) {
        if(elapsed >= SAVE_DELAY_MS) {
            (void)write_page(ui, true);
            return;
        }
        if(ui->journal_pending && !ui->draft_failed &&
           (elapsed >= DRAFT_DELAY_MS || lv_tick_elaps(ui->journal_started) >= DRAFT_MAX_DELAY_MS)) {
            (void)write_page(ui, false);
            return;
        }
    }
    if(ui->modal != NULL || !ui->book->dirty || lv_tick_elaps(ui->last_structure_edit) < SAVE_DELAY_MS ||
       (ui->last_structure_failure != 0U && lv_tick_elaps(ui->last_structure_failure) < SAVE_RETRY_MS)) return;
    char *snapshot = writeros_ui_structure_snapshot(ui);
    if(snapshot != NULL) {
        writeros_page_write request = {.revision = ui->structure_revision, .structure = true};
        if(ui->page_writer == NULL) {
            writeros_page_write_result result;
            writeros_page_write_now(request, ui->book_path, "", snapshot, &result);
            (void)apply_page_write(ui, &result);
            free(snapshot);
            return;
        }
        ui->page_write_pending = writeros_page_writer_submit(ui->page_writer, request, ui->book_path, "", snapshot);
        free(snapshot);
        if(ui->page_write_pending) return;
        writeros_ui_status(ui, "Unable to queue book autosave", true);
    }
    ui->last_structure_failure = lv_tick_get();
    writeros_ui_update_save_state(ui, true);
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
    ui->page_dirty = true;
    if(!ui->journal_pending) ui->journal_started = lv_tick_get();
    ui->journal_pending = true;
    ui->page_recovered = false;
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

void writeros_ui_page_insert(writeros_ui *ui, const char *text)
{
    uint32_t cursor;
    uint32_t first;
    uint32_t last;
    size_t characters;
    size_t prefix;
    size_t suffix;
    size_t inserted = strlen(text);
    size_t length;
    char *updated;
    if(ui->editor == NULL || ui->read_only || writeros_document_count(text, NULL, &characters) != 0) return;
    cursor = lv_textarea_get_cursor_pos(ui->editor);
    if(!text_range(ui, &first, &last)) first = last = cursor;
    if(first == last && inserted == 0U) return;
    prefix = byte_at(ui->page_text, first);
    suffix = byte_at(ui->page_text, last);
    length = prefix + inserted + strlen(ui->page_text + suffix);
    if(length > WRITEROS_MAX_PAGE_BYTES) {
        writeros_ui_status(ui, "This page has reached the 64 KiB limit", true);
        return;
    }
    updated = malloc(length + 1U);
    if(updated == NULL) {
        writeros_ui_status(ui, "Unable to allocate page text", true);
        return;
    }
    memcpy(updated, ui->page_text, prefix);
    memcpy(updated + prefix, text, inserted);
    memcpy(updated + prefix + inserted, ui->page_text + suffix, length - prefix - inserted + 1U);
    set_editor_text(ui, updated, first + (uint32_t)characters);
    accept_text(ui, updated, cursor, first + (uint32_t)characters, false);
}

static uint32_t character_at_byte(const char *text, size_t offset)
{
    uint32_t position = 0U;
    for(size_t index = 0U; index < offset; ++index) {
        if(((unsigned char)text[index] & 0xc0U) != 0x80U) ++position;
    }
    return position;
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
    free(text);
    bool rebuilding = ui->rebuilding_rows;
    ui->rebuilding_rows = true;
    lv_obj_set_hidden(ui->editor, true);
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
    writeros_error error;
    writeros_node *node = ui->selection;
    if(node != NULL && node->type == WRITEROS_NODE_PAGE && strcmp(node->content_file, ui->page_file) == 0) {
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
    ui->detail_title = lv_label_create(ui->detail);
    lv_obj_set_style_text_font(ui->detail_title, &writeros_font_24, 0);
    lv_obj_set_width(ui->detail_title, LV_PCT(100));
    if(page) {
        lv_obj_set_height(ui->detail_title, 34);
        lv_label_set_long_mode(ui->detail_title, LV_LABEL_LONG_MODE_DOTS);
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
    else if(node != NULL) {
        char name[WRITEROS_NODE_LABEL_SIZE];
        writeros_node_label(node, name);
        lv_label_set_text(ui->detail_title, name);
    }
    else lv_label_set_text(ui->detail_title, ui->book != NULL ?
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
    if(writeros_document_load(ui->book_path, node->content_file, &ui->page_text, &ui->page_recovered, &error) != 0) {
        lv_obj_t *label = lv_label_create(ui->detail);
        lv_obj_set_width(label, LV_PCT(100));
        lv_label_set_text(label, error.message);
        writeros_ui_show_error(ui, &error);
        return;
    }
    uint32_t recovered_cursor = 0U;
    char *recovered = ui->read_only ? NULL : writeros_session_recover(ui->session, node->id, ui->page_text,
                                                                     &recovered_cursor);
    if(recovered != NULL) {
        free(ui->page_text);
        ui->page_text = recovered;
        ui->page_recovered = false;
    }
    (void)snprintf(ui->page_file, sizeof(ui->page_file), "%s", node->content_file);
    ui->editor = lv_textarea_create(ui->detail);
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
    if(ui->page_recovered) {
        ui->page_dirty = true;
        writeros_ui_status(ui, ui->read_only ? "Recovered page draft · data is read-only" :
                           "Recovered page draft · Ctrl+S saves it", false);
    }
    if(recovered != NULL) {
        page_changed(ui);
        writeros_ui_status(ui, "Recovered text from this boot session", false);
    }
    writeros_ui_update_save_state(ui, ui->save_failed);
}
