#include "ui_internal.h"

#include <stdlib.h>

static size_t visible_count_node(const writeros_ui *ui, const writeros_node *node)
{
    size_t count = 1U;
    if(writeros_ui_is_expanded(ui, node)) {
        for(size_t index = 0U; index < node->child_count; ++index) count += visible_count_node(ui, node->children[index]);
    }
    return count;
}

static void record_pointer_visit(writeros_ui *ui, const writeros_node *node)
{
    lv_indev_t *device = lv_indev_active();
    if(ui->selection == node && device != NULL && lv_indev_get_type(device) == LV_INDEV_TYPE_POINTER) {
        (void)writeros_session_visit(ui->session, node->id);
        writeros_ui_refresh_navigation(ui);
    }
}

static void disclosure_event(lv_event_t *event)
{
    ui_row *row = lv_event_get_user_data(event);
    writeros_ui *ui = lv_obj_get_user_data(row->object);
    if(ui->rebuilding_rows || row->node->type == WRITEROS_NODE_PAGE) return;
    writeros_ui_select(ui, row->node);
    if(ui->selection != row->node) return;
    record_pointer_visit(ui, row->node);
    writeros_ui_set_expanded(ui, row->node, !writeros_ui_is_expanded(ui, row->node));
    writeros_ui_render(ui);
}

static void row_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if(code != LV_EVENT_CLICKED && code != LV_EVENT_FOCUSED && code != LV_EVENT_DOUBLE_CLICKED) return;
    ui_row *row = lv_event_get_user_data(event);
    writeros_ui *ui = lv_obj_get_user_data(row->object);
    if(ui->rebuilding_rows) return;
    if(code == LV_EVENT_CLICKED) {
        writeros_ui_organizer_select_row(ui, (size_t)(row - ui->rows), ui->modifiers);
        record_pointer_visit(ui, row->node);
    }
    else if(code == LV_EVENT_FOCUSED) {
        lv_indev_t *device = lv_indev_active();
        if(device != NULL && lv_indev_get_type(device) == LV_INDEV_TYPE_POINTER) return;
        if(ui->selection != row->node || ui->editing_text) writeros_ui_select(ui, row->node);
    }
    else if((ui->modifiers & (WRITEROS_MOD_SHIFT | WRITEROS_MOD_CTRL)) == 0U && row->node->type != WRITEROS_NODE_PAGE) {
        writeros_ui_select(ui, row->node);
        if(ui->selection != row->node) return;
        writeros_ui_set_expanded(ui, row->node, !writeros_ui_is_expanded(ui, row->node));
        writeros_ui_render(ui);
    }
}

static bool contains_edited_page(const writeros_ui *ui, const writeros_node *node)
{
    if(node->type == WRITEROS_NODE_PAGE) return writeros_session_edited(ui->session, node->id);
    for(size_t index = 0U; index < node->child_count; ++index) {
        if(contains_edited_page(ui, node->children[index])) return true;
    }
    return false;
}

static void color_title(const writeros_ui *ui, ui_row *row, bool selected)
{
    bool dark = lv_color_brightness(lv_color_hex(ui->colours.rgb[WRITEROS_ORGANIZER_BACKGROUND])) < 110U;
    lv_color_t color = row->edited ? lv_color_hex(selected || dark ? 0xabef9a : 0x146334) :
                                    lv_color_hex(selected ? 0xffffff : ui->colours.rgb[WRITEROS_ORGANIZER_TEXT]);
    lv_obj_set_style_text_color(row->title, color, 0);
}

static void row_colours(writeros_ui *ui, ui_row *row, bool highlight)
{
    lv_color_t foreground = lv_color_hex(ui->colours.rgb[WRITEROS_ORGANIZER_TEXT]);
    lv_color_t background = lv_color_hex(ui->colours.rgb[WRITEROS_ORGANIZER_BACKGROUND]);
    color_title(ui, row, highlight);
    lv_obj_set_style_text_color(lv_obj_get_child(row->object, 0),
                                highlight ? lv_color_hex(0xffffff) : foreground, 0);
    lv_obj_set_style_bg_color(row->object, lv_color_mix(foreground, background, 26U), LV_STATE_HOVERED);
}

void writeros_ui_organizer_colours(writeros_ui *ui)
{
    for(size_t index = 0; index < ui->row_count; ++index) {
        ui_row *row = &ui->rows[index];
        row_colours(ui, row, ui->batch_selecting ? row->marked : row->node == ui->selection);
    }
}

void writeros_ui_organizer_note_edit(writeros_ui *ui, const writeros_node *page)
{
    for(size_t index = 0U; index < ui->row_count; ++index) {
        ui_row *row = &ui->rows[index];
        for(const writeros_node *node = page; node != NULL && !row->edited; node = node->parent) {
            if(row->node == node) {
                row->edited = true;
                color_title(ui, row, ui->batch_selecting ? row->marked : row->node == ui->selection);
            }
        }
    }
}

static void add_row(writeros_ui *ui, writeros_node *node, size_t depth)
{
    ui_row *binding = &ui->rows[ui->row_count++];
    lv_obj_t *row = lv_button_create(ui->organizer_rows);
    lv_obj_t *disclosure = lv_button_create(row);
    lv_obj_t *glyph = lv_label_create(disclosure);
    lv_obj_t *title = lv_label_create(row);
    char display_name[WRITEROS_NODE_LABEL_SIZE];
    binding->object = row;
    binding->title = title;
    binding->node = node;
    binding->depth = depth;
    binding->edited = contains_edited_page(ui, node);
    lv_obj_set_user_data(row, ui);
    lv_obj_set_size(row, LV_PCT(100), 34);
    lv_obj_set_style_pad_left(row, (int32_t)(depth * 20U), 0);
    lv_obj_set_style_pad_right(row, 4, 0);
    lv_obj_set_style_pad_top(row, 2, 0);
    lv_obj_set_style_pad_bottom(row, 2, 0);
    lv_obj_set_style_pad_column(row, 2, 0);
    lv_obj_set_style_radius(row, 2, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_set_layout(row, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_HOVERED);
    lv_obj_set_style_bg_color(row, lv_color_hex(WRITEROS_ACCENT), LV_STATE_USER_1);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_USER_1);
    lv_obj_set_style_text_color(row, lv_color_hex(0xffffff), LV_STATE_USER_1);
    writeros_style_focusable(row);
    lv_obj_set_scroll_on_focus(row, true);
    lv_obj_add_event_cb(row, row_event, LV_EVENT_ALL, binding);
    lv_group_add_obj(ui->group, row);

    lv_obj_set_size(disclosure, 28, 28);
    lv_obj_set_style_bg_opa(disclosure, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(disclosure, 0, 0);
    lv_obj_set_style_pad_all(disclosure, 0, 0);
    lv_label_set_text(glyph, node->type == WRITEROS_NODE_PAGE ? " " :
                      writeros_ui_is_expanded(ui, node) ? LV_SYMBOL_DOWN : LV_SYMBOL_RIGHT);
    lv_obj_center(glyph);
    lv_obj_add_event_cb(disclosure, disclosure_event, LV_EVENT_CLICKED, binding);

    writeros_node_label(node, display_name);
    lv_label_set_text(title, display_name);
    lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(title, 23);
    lv_obj_set_flex_grow(title, 1);
}

static void add_tree(writeros_ui *ui, writeros_node *node, size_t depth)
{
    add_row(ui, node, depth);
    if(writeros_ui_is_expanded(ui, node)) {
        for(size_t index = 0U; index < node->child_count; ++index) add_tree(ui, node->children[index], depth + 1U);
    }
}

void writeros_ui_organizer_rebuild(writeros_ui *ui)
{
    size_t visible = 0U;
    lv_obj_t *header;
    writeros_ui_organizer_clear_batch(ui);
    ui->rebuilding_rows = true;
    lv_obj_clean(ui->organizer_rows);
    free(ui->rows);
    ui->rows = NULL;
    ui->row_count = 0U;
    if(ui->book == NULL) {
        ui->rebuilding_rows = false;
        return;
    }
    header = lv_label_create(ui->organizer_rows);
    lv_label_set_text(header, "Organizer");
    lv_obj_set_style_text_font(header, &writeros_font_18, 0);
    lv_obj_set_style_pad_bottom(header, 8, 0);
    for(size_t index = 0U; index < ui->book->child_count; ++index) visible += visible_count_node(ui, ui->book->children[index]);
    if(visible == 0U) {
        lv_obj_t *empty = lv_label_create(ui->organizer_rows);
        lv_label_set_text(empty, "No structure yet\nUse Structure to add an item");
        ui->rebuilding_rows = false;
        return;
    }
    ui->rows = calloc(visible, sizeof(*ui->rows));
    if(ui->rows == NULL) {
        writeros_ui_status(ui, "Unable to render Organizer rows", true);
        ui->rebuilding_rows = false;
        return;
    }
    for(size_t index = 0U; index < ui->book->child_count; ++index) add_tree(ui, ui->book->children[index], 0U);
    ui->rebuilding_rows = false;
    writeros_ui_organizer_refresh_selection(ui);
}

void writeros_ui_organizer_refresh_selection(writeros_ui *ui)
{
    for(size_t index = 0U; index < ui->row_count; ++index) {
        ui_row *row = &ui->rows[index];
        bool active = row->node == ui->selection;
        bool highlight = ui->batch_selecting ? row->marked : active;
        row_colours(ui, row, highlight);
        if(highlight) lv_obj_add_state(row->object, LV_STATE_USER_1);
        else lv_obj_remove_state(row->object, LV_STATE_USER_1);
        if(active) lv_obj_scroll_to_view_recursive(row->object, LV_ANIM_OFF);
    }
}

void writeros_ui_organizer_clear_batch(writeros_ui *ui)
{
    if(ui->batch_selecting) {
        for(size_t index = 0U; index < ui->row_count; ++index) ui->rows[index].marked = false;
    }
    ui->batch_selecting = false;
    ui->marked_count = 0U;
    ui->range_anchor = SIZE_MAX;
}

void writeros_ui_organizer_select_row(writeros_ui *ui, size_t index, uint32_t modifiers)
{
    if(index >= ui->row_count) return;
    writeros_node *previous = ui->selection;
    writeros_node *node = ui->rows[index].node;
    bool shift = (modifiers & WRITEROS_MOD_SHIFT) != 0U;
    bool toggle = (modifiers & WRITEROS_MOD_CTRL) != 0U;
    if((!shift && !toggle) || previous == NULL || previous->type != node->type) {
        writeros_ui_select(ui, node);
        return;
    }
    if(!writeros_ui_focus_node(ui, node)) return;
    size_t anchor = ui->range_anchor;
    if(anchor == SIZE_MAX) {
        anchor = 0U;
        while(anchor < ui->row_count && ui->rows[anchor].node != previous) ++anchor;
        if(anchor == ui->row_count) anchor = index;
    }
    if(shift) {
        size_t first = anchor < index ? anchor : index;
        size_t last = anchor > index ? anchor : index;
        ui->marked_count = 0U;
        for(size_t candidate = 0U; candidate < ui->row_count; ++candidate) {
            ui_row *row = &ui->rows[candidate];
            row->marked = candidate >= first && candidate <= last && row->node->type == node->type;
            if(row->marked) ++ui->marked_count;
        }
    }
    else {
        if(!ui->batch_selecting) {
            ui->rows[anchor].marked = true;
            ui->marked_count = 1U;
        }
        ui_row *row = &ui->rows[index];
        if(row->marked) --ui->marked_count;
        else ++ui->marked_count;
        row->marked = !row->marked;
        anchor = index;
    }
    ui->batch_selecting = true;
    ui->range_anchor = anchor;
    writeros_ui_organizer_refresh_selection(ui);
    writeros_ui_refresh_navigation(ui);
}

bool writeros_ui_organizer_clipboard_enabled(writeros_ui *ui, ui_action action)
{
    if(ui->book == NULL || (ui->read_only && action != UI_ACTION_COPY)) return false;
    if(action == UI_ACTION_PASTE) return writeros_clipboard_can_paste(ui->organizer_clipboard, ui->book, ui->selection);
    return ui->batch_selecting ? ui->marked_count > 0U : ui->selection != NULL;
}

void writeros_ui_organizer_clipboard_action(writeros_ui *ui, ui_action action)
{
    if(!writeros_ui_organizer_clipboard_enabled(ui, action) || !writeros_ui_page_flush(ui)) return;
    writeros_error error;
    if(action == UI_ACTION_PASTE) {
        /* M13-02: Cut keeps the original IDs and text; Paste makes the move one undoable edit. */
        char *snapshot = writeros_ui_structure_snapshot(ui);
        if(snapshot == NULL) return;
        writeros_node *first;
        if(writeros_clipboard_paste(ui->organizer_clipboard, ui->book, ui->book_path, ui->selection, &first, &error) != 0) {
            free(snapshot);
            writeros_ui_show_error(ui, &error);
            return;
        }
        if(ui->organizer_clipboard_cut) {
            writeros_clipboard_destroy(ui->organizer_clipboard);
            ui->organizer_clipboard = NULL;
        }
        writeros_ui_structure_record(ui, snapshot);
        ui->selection = first;
        for(writeros_node *parent = first->parent; parent != NULL; parent = parent->parent) {
            writeros_ui_set_expanded(ui, parent, true);
        }
        writeros_ui_render(ui);
        for(size_t index = 0U; index < ui->row_count; ++index) {
            if(ui->rows[index].node == first) lv_group_focus_obj(ui->rows[index].object);
        }
        writeros_ui_status(ui, "Pasted Organizer items", false);
        return;
    }

    size_t count = ui->batch_selecting ? ui->marked_count : 1U;
    writeros_node **items = calloc(count, sizeof(*items));
    if(items == NULL) {
        writeros_ui_status(ui, "Unable to allocate Organizer selection", true);
        return;
    }
    if(ui->batch_selecting) {
        size_t next = 0U;
        for(size_t index = 0U; index < ui->row_count; ++index) {
            if(ui->rows[index].marked) items[next++] = ui->rows[index].node;
        }
    }
    else items[0] = ui->selection;
    bool cut = action == UI_ACTION_CUT;
    writeros_clipboard *clipboard = writeros_clipboard_capture(ui->book, ui->book_path, items, count, cut, &error);
    free(items);
    if(clipboard == NULL) {
        writeros_ui_show_error(ui, &error);
        return;
    }
    writeros_clipboard_destroy(ui->organizer_clipboard);
    ui->organizer_clipboard = clipboard;
    ui->organizer_clipboard_cut = cut;
    writeros_ui_status(ui, cut ? "Select a destination and paste to move" : "Copied Organizer items", false);
}

void writeros_ui_organizer_edge(writeros_ui *ui, bool top)
{
    if(ui->book->child_count == 0U) return;
    writeros_node *node = ui->book->children[top ? 0U : ui->book->child_count - 1U];
    if(!top) {
        while(node->child_count > 0U) {
            writeros_ui_set_expanded(ui, node, true);
            node = node->children[node->child_count - 1U];
        }
        writeros_ui_organizer_rebuild(ui);
    }
    writeros_ui_select(ui, node);
    if(ui->selection != node) return;
    for(size_t index = 0U; index < ui->row_count; ++index) {
        if(ui->rows[index].node == node) {
            lv_group_focus_obj(ui->rows[index].object);
            break;
        }
    }
    if(top) lv_obj_scroll_to_y(ui->organizer, 0, LV_ANIM_OFF);
    else lv_obj_scroll_by_bounded(ui->organizer, 0, -lv_obj_get_scroll_bottom(ui->organizer), LV_ANIM_OFF);
}

