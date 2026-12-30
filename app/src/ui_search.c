#include "ui_internal.h"
#include "writeros/replace.h"
#include "core_internal.h"

#include <stdlib.h>
#include <string.h>

struct ui_replace_state {
    writeros_ui *ui;
    lv_obj_t *panel;
    lv_obj_t *scope_label;
    lv_obj_t *query;
    lv_obj_t *replace_option;
    lv_obj_t *regex_option;
    lv_obj_t *whole_book;
    lv_obj_t *replacement;
    lv_obj_t *find_button;
    lv_obj_t *review_button;
    lv_obj_t *all_button;
    lv_obj_t *message;
    lv_timer_t *bulk_timer;
    writeros_replace *engine;
    const writeros_node **pages;
    char *text;
    writeros_match match;
    size_t pages_count;
    size_t page;
    size_t offset;
    size_t changed;
    bool after_empty;
    ui_search_scope scope;
    const writeros_node *selected;
};

void writeros_ui_replace_close(writeros_ui *ui)
{
    struct ui_replace_state *state = ui->replace;
    if(state == NULL) return;
    ui->replace = NULL;
    if(state->bulk_timer != NULL) lv_timer_delete(state->bulk_timer);
    if(state->changed > 0U && ui->editor != NULL) {
        int32_t cursor = (int32_t)lv_textarea_get_cursor_pos(ui->editor);
        writeros_ui_page_dispose(ui);
        writeros_ui_detail_rebuild(ui);
        if(ui->editor != NULL) lv_textarea_set_cursor_pos(ui->editor, cursor);
    }
    if(state->scope == UI_SEARCH_PAGE && ui->editor != NULL && ui->preview == NULL) lv_group_focus_obj(ui->editor);
    writeros_replace_destroy(state->engine);
    free(state->text);
    free(state->pages);
    free(state);
}

static void collect_pages(struct ui_replace_state *state, const writeros_node *node)
{
    if(node->type == WRITEROS_NODE_PAGE) state->pages[state->pages_count++] = node;
    for(size_t index = 0U; index < node->child_count; ++index) collect_pages(state, node->children[index]);
}

static void close_event(lv_event_t *event)
{
    writeros_ui_close_modal(lv_event_get_user_data(event));
}

static lv_obj_t *add_button(struct ui_replace_state *state, lv_obj_t *row, const char *text, lv_event_cb_t callback)
{
    lv_obj_t *button = writeros_ui_modal_button(row, text);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, state->ui);
    lv_group_add_obj(state->ui->overlay_group, button);
    return button;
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

static lv_obj_t *label(lv_obj_t *parent, const char *text)
{
    lv_obj_t *result = lv_label_create(parent);
    lv_obj_set_width(result, LV_PCT(100));
    lv_label_set_text(result, text);
    return result;
}

static void finish(struct ui_replace_state *state, const char *error)
{
    writeros_ui *ui = state->ui;
    char message[440];
    (void)snprintf(message, sizeof(message), "%zu replacement%s made%s%s", state->changed,
                   state->changed == 1U ? "" : "s", error == NULL ? "" : ". ", error == NULL ? "" : error);
    writeros_ui_close_modal(ui);
    writeros_ui_status(ui, message, error != NULL);
}

static int read_page(struct ui_replace_state *state, size_t index, char **text, writeros_error *error)
{
    *text = writeros_string_duplicate(state->pages[index]->text);
    if(*text != NULL) return 0;
    writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "text", 0, "Unable to copy page text");
    return -1;
}

static void show_match(struct ui_replace_state *state)
{
    const char *text = state->text;
    writeros_match match = state->match;
    size_t length = strlen(text);
    size_t first = match.start > 65U ? match.start - 65U : 0U;
    while(((unsigned char)text[first] & 0xc0U) == 0x80U) ++first;
    size_t middle = match.end - match.start > 115U ? match.start + 115U : match.end;
    while(((unsigned char)text[middle] & 0xc0U) == 0x80U) --middle;
    size_t last = length - match.end > 65U ? match.end + 65U : length;
    while(((unsigned char)text[last] & 0xc0U) == 0x80U) --last;
    char snippet[320];
    (void)snprintf(snippet, sizeof(snippet), "%s%.*s[%.*s%s]%.*s%s", first == 0U ? "" : "...",
                   (int)(match.start - first), text + first, (int)(middle - match.start), text + match.start,
                   middle == match.end ? "" : "...", (int)(last - match.end), text + match.end,
                   last == length ? "" : "...");
    char name[WRITEROS_NODE_LABEL_SIZE];
    writeros_node_label(state->pages[state->page], name);
    lv_label_set_text_fmt(state->message, "%s\n\n%s\n\n%zu replacements made", name, snippet, state->changed);
}

static void next_match(struct ui_replace_state *state)
{
    writeros_error error;
    while(state->page < state->pages_count) {
        if(state->text == NULL && read_page(state, state->page, &state->text, &error) != 0) {
            finish(state, error.message);
            return;
        }
        int result = writeros_replace_find(state->engine, state->text, state->offset, state->after_empty,
                                           &state->match, &error);
        if(result < 0) finish(state, error.message);
        else if(result > 0) show_match(state);
        else {
            free(state->text);
            state->text = NULL;
            state->offset = 0U;
            state->after_empty = false;
            ++state->page;
            continue;
        }
        return;
    }
    finish(state, NULL);
}

static int save_replacement(writeros_ui *ui, const writeros_node *page, const char *before,
                            const char *after, writeros_error *error)
{
    if(strcmp(before, after) == 0) return 0;
    writeros_node *updated = writeros_book_find(ui->book, page->id);
    if(writeros_page_set_text(updated, after, error) != 0) return -1;
    writeros_ui_record_text_edit(ui, page, before, after, 0U, 0U, false);
    ui->book->dirty = true;
    ++ui->structure_revision;
    ui->last_structure_edit = lv_tick_get();
    writeros_ui_update_save_state(ui, false);
    return 0;
}

static void review_choice(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    struct ui_replace_state *state = ui->replace;
    state->after_empty = state->match.start == state->match.end;
    state->offset = state->match.end;
    if(lv_obj_get_user_data(lv_event_get_current_target_obj(event)) != NULL) {
        writeros_error error;
        char *updated;
        size_t count;
        if(writeros_replace_text(state->engine, state->text, false, &updated, &count, &error) != 0) {
            writeros_ui_status(ui, error.message, true);
            return;
        }
        if(save_replacement(ui, state->pages[state->page], state->text, updated, &error) != 0) {
            free(updated);
            finish(state, error.message);
            return;
        }
        state->offset = strlen(updated) - (strlen(state->text) - state->match.end);
        free(state->text);
        state->text = updated;
        state->changed += count;
    }
    next_match(state);
}

static int replace_page(struct ui_replace_state *state, size_t index, bool save, size_t *total, writeros_error *error)
{
    char *text;
    char *updated;
    size_t changed;
    if(read_page(state, index, &text, error) != 0) return -1;
    int result = writeros_replace_text(state->engine, text, true, &updated, &changed, error);
    if(result == 0 && save) {
        result = save_replacement(state->ui, state->pages[index], text, updated, error);
    }
    if(result == 0) *total += changed;
    free(text);
    free(updated);
    return result;
}

static void bulk_tick(lv_timer_t *timer)
{
    struct ui_replace_state *state = lv_timer_get_user_data(timer);
    writeros_error error;
    if(state->page == state->pages_count) {
        finish(state, NULL);
        return;
    }
    if(replace_page(state, state->page, true, &state->changed, &error) != 0) {
        finish(state, error.message);
        return;
    }
    ++state->page;
    lv_label_set_text_fmt(state->message, "%zu of %zu pages checked\n%zu replacements made",
                          state->page, state->pages_count, state->changed);
}

static void apply_all(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    struct ui_replace_state *state = ui->replace;
    lv_obj_clean(state->panel);
    state->message = label(state->panel, "Replacing page text");
    lv_group_focus_obj(add_button(state, button_row(state->panel), "Stop", close_event));
    state->bulk_timer = lv_timer_create(bulk_tick, 10U, state);
    if(state->bulk_timer == NULL) finish(state, "Unable to start Replace All");
}

static bool checked(lv_obj_t *control)
{
    return control != NULL && lv_obj_has_state(control, LV_STATE_CHECKED);
}

static const writeros_node *selected_scope(const struct ui_replace_state *state)
{
    return checked(state->whole_book) ? NULL : state->selected;
}

static void start_replace(struct ui_replace_state *state, bool bulk, writeros_replace *engine)
{
    writeros_ui *ui = state->ui;
    writeros_error error;
    if(!writeros_ui_page_flush(ui)) {
        writeros_replace_destroy(engine);
        lv_label_set_text(state->message, "Save the open page before replacing text.");
        return;
    }
    writeros_replace_destroy(state->engine);
    state->engine = engine;
    if(state->pages == NULL) state->pages = calloc(writeros_book_node_count(ui->book) + 1U, sizeof(*state->pages));
    if(state->pages == NULL) {
        lv_label_set_text(state->message, "Unable to prepare replacements");
        return;
    }
    const writeros_node *scope = selected_scope(state);
    state->pages_count = 0U;
    if(scope != NULL) collect_pages(state, scope);
    else for(size_t index = 0U; index < ui->book->child_count; ++index) collect_pages(state, ui->book->children[index]);

    size_t matches = 0U;
    if(bulk) {
        for(size_t index = 0U; index < state->pages_count; ++index) {
            if(replace_page(state, index, false, &matches, &error) != 0) {
                lv_label_set_text(state->message, error.message);
                return;
            }
        }
        if(matches == 0U) {
            lv_label_set_text(state->message, "No matches in page text");
            return;
        }
    }
    lv_obj_clean(state->panel);
    if(bulk) {
        lv_obj_t *message = label(state->panel, "");
        lv_label_set_text_fmt(message, "Replace %zu %s %s?", matches, matches == 1U ? "match" : "matches",
                              scope == NULL ? "across the book" :
                              scope->type == WRITEROS_NODE_PAGE ? "on this page" : "in the selected branch");
        lv_obj_t *row = button_row(state->panel);
        lv_group_focus_obj(add_button(state, row, "Cancel", close_event));
        (void)add_button(state, row, "Replace All", apply_all);
    }
    else {
        (void)label(state->panel, "Review matches");
        state->message = label(state->panel, "");
        lv_obj_t *row = button_row(state->panel);
        (void)add_button(state, row, "Done", close_event);
        lv_group_focus_obj(add_button(state, row, "Skip", review_choice));
        lv_obj_set_user_data(add_button(state, row, "Replace", review_choice), state);
        next_match(state);
    }
}

static void submit_search(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    struct ui_replace_state *state = ui->replace;
    bool replace = checked(state->replace_option) && !ui->read_only;
    bool regex = checked(state->regex_option);
    const char *query = lv_textarea_get_text(state->query);
    if(*query == '\0') {
        lv_label_set_text(state->message, "Enter the text to find");
        return;
    }
    const writeros_node *scope = selected_scope(state);
    bool on_page = state->scope == UI_SEARCH_PAGE && scope != NULL;
    writeros_replace *engine = NULL;
    if(replace || regex || on_page) {
        writeros_error error;
        engine = writeros_replace_create(query, replace ? lv_textarea_get_text(state->replacement) : "", regex, &error);
        if(engine == NULL) {
            lv_label_set_text(state->message, error.message);
            return;
        }
    }
    (void)snprintf(ui->find_text, sizeof(ui->find_text), "%s", query);
    if(replace) {
        start_replace(state, lv_event_get_current_target_obj(event) == state->all_button, engine);
        return;
    }
    if(on_page) writeros_ui_find_in_page(ui, engine);
    else writeros_ui_search_results(ui, scope, engine);
    writeros_replace_destroy(engine);
}

static lv_obj_t *text_field(struct ui_replace_state *state, const char *caption)
{
    lv_obj_t *input = lv_textarea_create(state->panel);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 1024U);
    lv_textarea_set_placeholder_text(input, caption);
    lv_obj_set_width(input, LV_PCT(100));
    lv_group_add_obj(state->ui->overlay_group, input);
    return input;
}

static void checkbox_key(lv_event_t *event)
{
    if(lv_event_get_key(event) != (uint32_t)' ') return;
    lv_obj_t *box = lv_event_get_current_target_obj(event);
    if(checked(box)) lv_obj_remove_state(box, LV_STATE_CHECKED);
    else lv_obj_add_state(box, LV_STATE_CHECKED);
    (void)lv_obj_send_event(box, LV_EVENT_VALUE_CHANGED, NULL);
}

static lv_obj_t *checkbox(struct ui_replace_state *state, const char *caption, bool initial)
{
    lv_obj_t *box = lv_checkbox_create(state->panel);
    lv_checkbox_set_text(box, caption);
    if(initial) lv_obj_add_state(box, LV_STATE_CHECKED);
    writeros_style_focusable(box);
    lv_group_add_obj(state->ui->overlay_group, box);
    lv_obj_add_event_cb(box, checkbox_key, LV_EVENT_KEY, NULL);
    return box;
}

static void update_form(struct ui_replace_state *state)
{
    bool replace = checked(state->replace_option);
    const char *scope = selected_scope(state) == NULL ? "Find in Book" :
                        state->scope == UI_SEARCH_PAGE ? "Find in Page" : "Search the selected item and its children";
    lv_label_set_text(state->scope_label, scope);
    lv_obj_set_hidden(state->replacement, !replace);
    lv_obj_set_hidden(state->find_button, replace);
    lv_obj_set_hidden(state->review_button, !replace);
    lv_obj_set_hidden(state->all_button, !replace);
    lv_textarea_set_placeholder_text(state->replacement, checked(state->regex_option) ?
                                     "Replace with ($1 or ${name} for groups)" : "Replace with");
}

static void form_changed(lv_event_t *event)
{
    update_form(lv_event_get_user_data(event));
}

void writeros_ui_search_dialog(writeros_ui *ui, ui_search_scope scope, bool replace, bool regex)
{
    struct ui_replace_state *state = calloc(1U, sizeof(*state));
    if(state == NULL) {
        writeros_ui_status(ui, "Unable to prepare search", true);
        return;
    }
    state->panel = writeros_ui_modal_panel(ui, "Search");
    ui->replace = state;
    state->ui = ui;
    state->scope = scope;
    state->selected = scope == UI_SEARCH_BOOK ? NULL : ui->selection;
    state->scope_label = label(state->panel, "");
    state->query = text_field(state, "Text to find");
    ui->modal_input = state->query;
    lv_textarea_set_text(state->query, ui->find_text);
    lv_textarea_set_cursor_pos(state->query, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_event_cb(state->query, submit_search, LV_EVENT_READY, ui);
    if(state->selected != NULL) {
        state->whole_book = checkbox(state, "Find in Book", false);
        lv_obj_add_event_cb(state->whole_book, form_changed, LV_EVENT_VALUE_CHANGED, state);
    }
    state->regex_option = checkbox(state, "Regular expression (Perl)", regex);
    state->replace_option = checkbox(state, "Find and Replace", replace && !ui->read_only);
    if(ui->read_only) lv_obj_add_state(state->replace_option, LV_STATE_DISABLED);
    lv_obj_add_event_cb(state->regex_option, form_changed, LV_EVENT_VALUE_CHANGED, state);
    lv_obj_add_event_cb(state->replace_option, form_changed, LV_EVENT_VALUE_CHANGED, state);
    state->replacement = text_field(state, "Replace with");
    lv_obj_add_event_cb(state->replacement, submit_search, LV_EVENT_READY, ui);
    state->message = label(state->panel, "");
    lv_obj_t *row = button_row(state->panel);
    (void)add_button(state, row, "Cancel", close_event);
    state->find_button = add_button(state, row, "Find", submit_search);
    state->review_button = add_button(state, row, "Review Matches", submit_search);
    state->all_button = add_button(state, row, "Replace All", submit_search);
    update_form(state);
    lv_group_focus_obj(state->query);
}
