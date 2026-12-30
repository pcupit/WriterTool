#include "ui_internal.h"
#include "writeros/persistence.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

static unsigned frames;

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    (void)area;
    (void)pixels;
    ++frames;
    lv_display_flush_ready(display);
}

#define CHECK(condition) do { \
    if(!(condition)) { \
        (void)fprintf(stderr, "UI smoke check failed at line %d: %s\n", __LINE__, #condition); \
        return -1; \
    } \
} while(0)

static int fail_first_replace(writeros_save_stage stage, void *context)
{
    bool *failed = context;
    if(stage != WRITEROS_SAVE_STAGE_PRIMARY_RENAME || *failed) return 0;
    *failed = true;
    return -1;
}

typedef struct {
    mtx_t lock;
    cnd_t changed;
    bool entered;
    bool released;
} slow_disk;

static int delay_first_sync(writeros_save_stage stage, void *context)
{
    slow_disk *disk = context;
    if(stage != WRITEROS_SAVE_STAGE_FSYNC_TEMP) return 0;
    struct timespec deadline;
    (void)timespec_get(&deadline, TIME_UTC);
    deadline.tv_sec += 5;
    (void)mtx_lock(&disk->lock);
    disk->entered = true;
    (void)cnd_signal(&disk->changed);
    while(!disk->released && cnd_timedwait(&disk->changed, &disk->lock, &deadline) == thrd_success) {}
    bool released = disk->released;
    (void)mtx_unlock(&disk->lock);
    return released ? 0 : -1;
}

static int verify_background_save(writeros_ui *ui, const char *book, const char *page_id)
{
    slow_disk disk = {0};
    writeros_error error;
    writeros_book *saved = NULL;
    CHECK(ui->page_writer != NULL);
    CHECK(mtx_init(&disk.lock, mtx_plain) == thrd_success && cnd_init(&disk.changed) == thrd_success);
    writeros_ui_page_insert(ui, " draft");
    lv_tick_inc(1600U);
    writeros_set_persistence_fault_injector(delay_first_sync, &disk);
    writeros_ui_page_timer(ui->autosave);
    CHECK(ui->page_write_pending);

    struct timespec deadline;
    (void)timespec_get(&deadline, TIME_UTC);
    deadline.tv_sec += 5;
    (void)mtx_lock(&disk.lock);
    while(!disk.entered && cnd_timedwait(&disk.changed, &disk.lock, &deadline) == thrd_success) {}
    bool entered = disk.entered;
    (void)mtx_unlock(&disk.lock);
    CHECK(entered);

    writeros_ui_page_insert(ui, " latest");
    writeros_ui_page_timer(ui->autosave);
    CHECK(ui->page_dirty && ui->page_write_pending && strcmp(ui->page_text, "café draft latest") == 0);
    (void)mtx_lock(&disk.lock);
    disk.released = true;
    (void)cnd_signal(&disk.changed);
    (void)mtx_unlock(&disk.lock);
    writeros_ui_page_wait(ui);
    writeros_set_persistence_fault_injector(NULL, NULL);
    cnd_destroy(&disk.changed);
    mtx_destroy(&disk.lock);

    CHECK(ui->page_dirty && !ui->page_write_pending);
    CHECK(writeros_book_load(book, &saved, &error) == 0);
    CHECK(strcmp(writeros_book_find_const(saved, page_id)->text, "café draft") == 0);
    writeros_book_destroy(saved);
    CHECK(writeros_ui_page_flush(ui));
    CHECK(writeros_book_load(book, &saved, &error) == 0);
    CHECK(strcmp(writeros_book_find_const(saved, page_id)->text, "café draft latest") == 0);
    writeros_book_destroy(saved);
    return 0;
}

/* M13-06: Check both labels' glyphs, separation, and common shortcut inset. */
static int verify_menu_glyphs(lv_obj_t *menu)
{
    int32_t right_edge = -1;
    lv_obj_update_layout(menu);
    for(uint32_t row = 0U; row < lv_obj_get_child_count(menu); ++row) {
        lv_obj_t *item = lv_obj_get_child(menu, (int32_t)row);
        for(uint32_t field = 0U; field < lv_obj_get_child_count(item); ++field) {
            lv_obj_t *label = lv_obj_get_child(item, (int32_t)field);
            const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
            const unsigned char *text = (const unsigned char *)lv_label_get_text(label);
            for(; *text != '\0'; ++text) {
                lv_font_glyph_dsc_t glyph;
                CHECK(*text < 128U && lv_font_get_glyph_dsc(font, &glyph, *text, 0U) && !glyph.is_placeholder);
            }
        }
        if(lv_obj_get_child_count(item) == 2U) {
            lv_area_t bounds, name, shortcut;
            lv_obj_get_content_coords(item, &bounds);
            lv_obj_get_coords(lv_obj_get_child(item, 0), &name);
            lv_obj_get_coords(lv_obj_get_child(item, 1), &shortcut);
            if(right_edge < 0) right_edge = shortcut.x2;
            if(shortcut.x2 != right_edge || shortcut.x2 != bounds.x2 - 4 || name.x2 >= shortcut.x1) {
                (void)fprintf(stderr, "Menu geometry: %s ends at %d, %s spans %d–%d, content ends at %d\n",
                              lv_label_get_text(lv_obj_get_child(item, 0)), (int)name.x2,
                              lv_label_get_text(lv_obj_get_child(item, 1)), (int)shortcut.x1, (int)shortcut.x2,
                              (int)bounds.x2);
            }
            CHECK(shortcut.x2 == right_edge && shortcut.x2 == bounds.x2 - 4 && name.x2 < shortcut.x1);
        }
    }
    return 0;
}

static int verify_toolbar(writeros_ui *ui)
{
    /* M13-05: Both labeled outlines fit between the menu bar and the book. */
    lv_obj_update_layout(ui->screen);
    lv_area_t menu, toolbar, organizer;
    lv_obj_get_coords(ui->top_bar, &menu);
    lv_obj_get_coords(ui->toolbar, &toolbar);
    lv_obj_get_coords(ui->organizer, &organizer);
    CHECK(!lv_obj_is_hidden(ui->toolbar) && toolbar.y1 > menu.y2 && toolbar.y2 < organizer.y1);
    CHECK(lv_obj_get_child_count(ui->toolbar) == 2U);
    const char *captions[] = {"Navigation", "Pomodoro"};
    const char *buttons[][3] = {{"Prev", "Next", "Curr"}, {"Start", "Pause", "Stop"}};
    for(int32_t index = 0; index < 2; ++index) {
        lv_obj_t *group = lv_obj_get_child(ui->toolbar, index);
        lv_area_t outline;
        lv_obj_get_coords(group, &outline);
        CHECK(outline.x1 >= toolbar.x1 && outline.x2 <= toolbar.x2 && outline.y1 >= toolbar.y1 && outline.y2 <= toolbar.y2);
        CHECK(lv_obj_get_style_border_width(group, LV_PART_MAIN) > 0 && lv_obj_get_style_radius(group, LV_PART_MAIN) > 0);
        CHECK(strcmp(lv_label_get_text(lv_obj_get_child(group, 0)), captions[index]) == 0);
        lv_obj_t *row = lv_obj_get_child(group, 1);
        CHECK(lv_obj_get_child_count(row) == 3U);
        for(int32_t button = 0; button < 3; ++button) {
            lv_obj_t *object = lv_obj_get_child(row, button);
            CHECK(object == (index == 0 ? ui->navigation[button] : ui->pomodoro_buttons[button]));
            CHECK(strcmp(lv_label_get_text(lv_obj_get_child(object, 0)), buttons[index][button]) == 0);
        }
    }

    /* M13-03: Exercise the controls on three levels of the actual book. */
    writeros_node *section = ui->book->children[0];
    writeros_node *chapter = section->children[0];
    writeros_node *page = chapter->children[0];
    CHECK(lv_obj_has_state(ui->navigation[0], LV_STATE_DISABLED));
    CHECK(writeros_session_visit(ui->session, section->id));
    CHECK(writeros_session_visit(ui->session, chapter->id));
    CHECK(writeros_session_visit(ui->session, page->id));
    writeros_ui_select(ui, page);
    CHECK(ui->editor != NULL && lv_obj_has_state(ui->navigation[1], LV_STATE_DISABLED));
    lv_group_focus_obj(ui->navigation[0]);
    CHECK(!writeros_ui_handle_key(WRITEROS_KEY_ENTER, true, 0U, ui));
    CHECK(lv_group_get_focused(ui->group) == ui->navigation[0]);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_SPACE, true, 0U, ui) && ui->selection == chapter);
    (void)lv_obj_send_event(ui->navigation[0], LV_EVENT_CLICKED, NULL);
    CHECK(ui->selection == section && lv_obj_has_state(ui->navigation[0], LV_STATE_DISABLED));
    (void)lv_obj_send_event(ui->navigation[1], LV_EVENT_CLICKED, NULL);
    CHECK(ui->selection == chapter);
    (void)lv_obj_send_event(ui->navigation[2], LV_EVENT_CLICKED, NULL);
    CHECK(ui->selection == page && lv_obj_has_state(ui->navigation[1], LV_STATE_DISABLED));
    return 0;
}

static int verify_project_library(const char *test_directory)
{
    writeros_error error;
    char id[WRITEROS_UUID_STRING_SIZE];
    char data[WRITEROS_PROJECT_PATH];
    char library[WRITEROS_PROJECT_PATH];
    char path[WRITEROS_PROJECT_PATH];
    CHECK(writeros_uuid_generate(id, &error) == 0);
    CHECK(writeros_project_directory(test_directory, id, true, data, &error) == 0);
    CHECK(writeros_project_directory(data, WRITEROS_BOOKS_DIRECTORY, true, library, &error) == 0);
    for(unsigned int index = 0U; index < 20U; ++index) {
        char title[24];
        (void)snprintf(title, sizeof(title), "Project %02u", index);
        writeros_book *book = writeros_book_create(title, &error);
        CHECK(book != NULL && writeros_project_copy(library, NULL, book, path, &error) == 0);
        writeros_book_destroy(book);
    }
    writeros_ui *ui = writeros_ui_create(NULL, "");
    CHECK(ui != NULL);
    CHECK(lv_obj_is_hidden(ui->toolbar));
    writeros_ui_set_data_root(ui, data, true);
    CHECK(ui->modal == NULL && ui->project_entry_count == 20U);
    lv_obj_t *selected_label = lv_obj_get_child(lv_obj_get_child(ui->organizer_rows, 1), 0);
    lv_obj_t *other_label = lv_obj_get_child(lv_obj_get_child(ui->organizer_rows, 2), 0);
    CHECK(lv_color_eq(lv_obj_get_style_text_color(selected_label, LV_PART_MAIN), lv_color_hex(0xffffff)));
    CHECK(lv_color_eq(lv_obj_get_style_text_color(other_label, LV_PART_MAIN), lv_color_hex(0x222522)));
    writeros_ui_open_menu(ui, lv_obj_get_child(ui->top_bar, 4), "View");
    CHECK(lv_obj_get_child_count(ui->menu_popup) == 1U);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 0), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal != NULL);
    lv_obj_t *colour_panel = lv_obj_get_child(ui->modal, 0);
    lv_obj_t *form = lv_obj_get_child(colour_panel, 1);
    lv_obj_t *setup = lv_obj_get_child(form, 0);
    lv_obj_t *preset = lv_obj_get_child(setup, 0);
    lv_dropdown_set_selected(preset, 3U);
    (void)lv_obj_send_event(preset, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *hex_button = lv_obj_get_child(lv_obj_get_child(form, 2), 1);
    (void)lv_obj_send_event(hex_button, LV_EVENT_CLICKED, NULL);
    lv_obj_t *picker = lv_obj_get_child(colour_panel, 2);
    CHECK(lv_obj_is_hidden(form) && !lv_obj_is_hidden(picker));
    lv_obj_t *red = lv_obj_get_child(lv_obj_get_child(picker, 1), 1);
    lv_slider_set_value(red, 68, LV_ANIM_OFF);
    (void)lv_obj_send_event(red, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *hex = lv_obj_get_child(lv_obj_get_child(picker, 0), 1);
    CHECK(strcmp(lv_textarea_get_text(hex), "#442738") == 0);
    (void)lv_obj_send_event(lv_obj_get_child(lv_obj_get_child(picker, 4), 0), LV_EVENT_CLICKED, NULL);
    CHECK(!lv_obj_is_hidden(form) && lv_obj_is_hidden(picker));
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(hex_button, 0)), "#442738") == 0);
    lv_obj_t *new_setup = lv_obj_get_child(form, 5);
    lv_textarea_set_text(lv_obj_get_child(new_setup, 0), "Evening");
    (void)lv_obj_send_event(lv_obj_get_child(new_setup, 1), LV_EVENT_CLICKED, NULL);
    CHECK(lv_dropdown_get_selected(preset) == 4U);
    lv_obj_t *save_colours = lv_obj_get_child(lv_obj_get_child(form, 7), 0);
    (void)lv_obj_send_event(save_colours, LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal == NULL && ui->colours.rgb[WRITEROS_MENU_BACKGROUND] == 0x442738U);
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(ui->top_bar, LV_PART_MAIN), lv_color_hex(0x442738)));
    CHECK(lv_color_eq(lv_obj_get_style_bg_color(ui->organizer, LV_PART_MAIN), lv_color_hex(0x282f40)));
    writeros_settings colours_saved;
    CHECK(writeros_settings_load(data, false, &colours_saved, &error) == 0);
    CHECK(colours_saved.colours.rgb[WRITEROS_EDITOR_TEXT] == 0xf0e9daU);
    CHECK(colours_saved.custom_preset_count == 1U && colours_saved.colour_preset == 4U);
    CHECK(strcmp(colours_saved.custom_presets[0].name, "Evening") == 0);

    colours_saved.builtin_colours[2].rgb[WRITEROS_MENU_BACKGROUND] = 0x334455U;
    CHECK(writeros_settings_save(data, &colours_saved, &error) == 0);
    writeros_ui_colours_dialog(ui);
    form = lv_obj_get_child(lv_obj_get_child(ui->modal, 0), 1);
    setup = lv_obj_get_child(form, 0);
    preset = lv_obj_get_child(setup, 0);
    lv_dropdown_set_selected(preset, 3U);
    (void)lv_obj_send_event(preset, LV_EVENT_VALUE_CHANGED, NULL);
    hex_button = lv_obj_get_child(lv_obj_get_child(form, 2), 1);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(hex_button, 0)), "#334455") == 0);
    (void)lv_obj_send_event(lv_obj_get_child(setup, 1), LV_EVENT_CLICKED, NULL);
    (void)lv_obj_send_event(lv_obj_get_child(lv_obj_get_child(form, 7), 0), LV_EVENT_CLICKED, NULL);
    CHECK(writeros_settings_load(data, false, &colours_saved, &error) == 0);
    CHECK(colours_saved.colour_preset == 3U && colours_saved.custom_preset_count == 1U);
    CHECK(colours_saved.builtin_colours[2].rgb[WRITEROS_MENU_BACKGROUND] == 0x232738U);
    lv_obj_t *structure = lv_obj_get_child(ui->top_bar, 2);
    lv_obj_t *edit = lv_obj_get_child(ui->top_bar, 1);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(structure, 0)), "Book") == 0);
    CHECK(lv_obj_is_hidden(edit));
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_O, true, WRITEROS_MOD_CTRL, ui));
    CHECK(ui->menu_anchor == structure);
    CHECK(lv_obj_get_child_count(ui->menu_popup) == 4U);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(ui->menu_popup, 3), 0)),
                 "Import book") == 0);
    CHECK(verify_menu_glyphs(ui->menu_popup) == 0);
    writeros_ui_close_menu(ui);

    for(size_t index = 0U; index < 20U; ++index) {
        CHECK(writeros_ui_handle_key(WRITEROS_KEY_DOWN, true, WRITEROS_MOD_CTRL, ui));
    }
    CHECK(ui->project_selection == 19U && lv_obj_get_scroll_y(ui->organizer) > 0);
    lv_area_t target;
    lv_obj_get_coords(writeros_ui_library_row(ui, 18U), &target);
    writeros_ui_handle_context(target.x1 + 5, target.y1 + 5, ui);
    CHECK(ui->menu_popup != NULL);
    CHECK(strcmp(ui->project_entries[ui->project_selection].title, "Project 18") == 0);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 0), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal_input != NULL);
    lv_textarea_set_text(ui->modal_input, "First Book");
    (void)lv_obj_send_event(ui->modal_input, LV_EVENT_READY, NULL);
    CHECK(ui->modal == NULL && ui->project_selection == 0U);
    CHECK(strcmp(ui->project_entries[0].title, "First Book") == 0);
    CHECK(strcmp(ui->project_entries[0].id, "First Book") == 0);
    writeros_ui_activate(ui, UI_ACTION_OPEN_PROJECT);
    CHECK(ui->book != NULL && strcmp(ui->book->title, "First Book") == 0);
    CHECK(!lv_obj_is_hidden(ui->toolbar));
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(structure, 0)), "Structure") == 0);
    CHECK(!lv_obj_is_hidden(edit));

    const char *menus[] = {"File", "Edit", "Structure", "Search", "View", "Pomodoro", "Tools", "Help"};
    for(size_t index = 0U; index < sizeof(menus) / sizeof(menus[0]); ++index) {
        writeros_ui_open_menu(ui, lv_obj_get_child(ui->top_bar, (int32_t)index), menus[index]);
        CHECK(verify_menu_glyphs(ui->menu_popup) == 0);
        if(index == 0U) {
#ifdef __linux__
            CHECK(lv_obj_get_child_count(ui->menu_popup) == 10U);
#else
            CHECK(lv_obj_get_child_count(ui->menu_popup) == 6U);
#endif
            lv_obj_t *close = lv_obj_get_child(ui->menu_popup, -2);
            CHECK(strcmp(lv_label_get_text(lv_obj_get_child(close, 0)), "Close Book") == 0);
            CHECK(strcmp(lv_label_get_text(lv_obj_get_child(close, 1)), "Ctrl+W") == 0);
        }
        else if(strcmp(menus[index], "Pomodoro") == 0) {
            const char *keys[] = {"F5", "F6", "F8"};
            for(int32_t row = 0; row < 3; ++row) {
                lv_obj_t *item = lv_obj_get_child(ui->menu_popup, row + 1);
                CHECK(strcmp(lv_label_get_text(lv_obj_get_child(item, 1)), keys[row]) == 0);
            }
        }
    }
    writeros_ui_close_menu(ui);
    CHECK(writeros_book_add(ui->book, NULL, WRITEROS_NODE_SECTION, "Saved from close dialog", NULL, &error) == 0);
    writeros_ui_pomodoro_action(ui, UI_ACTION_TIMER_START);
    CHECK(ui->pomodoro_phase == UI_TIMER_FOCUS);
    writeros_ui_activate(ui, UI_ACTION_CLOSE_BOOK);
    CHECK(ui->modal != NULL);
    lv_obj_t *confirm = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(ui->modal, 0), 2), 2);
    (void)lv_obj_send_event(confirm, LV_EVENT_CLICKED, NULL);
    (void)lv_timer_handler();
    CHECK(ui->book == NULL && ui->modal == NULL && ui->project_selection == 0U);
    CHECK(lv_obj_is_hidden(ui->toolbar));
    CHECK(ui->pomodoro_timer == NULL && lv_obj_is_hidden(ui->pomodoro_label));
    CHECK(lv_obj_is_hidden(lv_obj_get_child(ui->top_bar, 5)));
    (void)writeros_ui_handle_key(WRITEROS_KEY_F5, true, 0U, ui);
    CHECK(ui->pomodoro_phase == UI_TIMER_STOPPED);
    writeros_ui_destroy(ui);
    return 0;
}

static int verify_ui(const char *sample, const char *test_directory, int32_t width, int32_t height)
{
    writeros_error error;
    writeros_book *book = NULL;
    writeros_node *chapter;
    writeros_node *page;
    writeros_ui *ui;
    lv_display_t *display;
    unsigned previous_frames = frames;
    char test_book[1200];
    size_t raster_size = (size_t)width * (size_t)height * 4U;
    void *raster = malloc(raster_size);

    (void)snprintf(test_book, sizeof(test_book), "%s/book.json", test_directory);
    (void)remove(test_book);
    CHECK(raster != NULL && writeros_seed_if_absent(test_book, sample, &error) == 0);
    CHECK(writeros_book_load(test_book, &book, &error) == 0);
    display = lv_display_create(width, height);
    CHECK(display != NULL);
    lv_display_set_flush_cb(display, flush);
    lv_display_set_buffers(display, raster, NULL, (uint32_t)raster_size, LV_DISPLAY_RENDER_MODE_FULL);
    ui = writeros_ui_create(book, test_book);
    CHECK(ui != NULL && ui->row_count > 2U);
    lv_refr_now(display);
    CHECK(frames > previous_frames);
    CHECK(lv_obj_get_width(ui->organizer) == (width > 1280 ? 320 : 280));
    const char *labels[] = {"File", "Edit", "Structure", "Search", "View", "Pomodoro", "Tools", "Help"};
    for(int32_t index = 0; index < 8; ++index) {
        lv_obj_t *button = lv_obj_get_child(ui->top_bar, index);
        CHECK(strcmp(lv_label_get_text(lv_obj_get_child(button, 0)), labels[index]) == 0);
    }
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_ALT, true, WRITEROS_MOD_ALT, ui));
    CHECK(ui->menu_popup != NULL && lv_group_get_focused(ui->overlay_group) != NULL);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_RIGHT, true, WRITEROS_MOD_ALT, ui));
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(ui->menu_anchor, 0)), "Edit") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_ESCAPE, true, 0, ui) && ui->menu_popup == NULL);
    CHECK(verify_toolbar(ui) == 0);

    /* M13-02: Organizer moves are available through the clipboard. */
    writeros_ui_open_menu(ui, lv_obj_get_child(ui->top_bar, 2), "Structure");
    for(uint32_t row = 0U; row < lv_obj_get_child_count(ui->menu_popup); ++row) {
        lv_obj_t *item = lv_obj_get_child(ui->menu_popup, (int32_t)row);
        CHECK(strstr(lv_label_get_text(lv_obj_get_child(item, 0)), "marked item") == NULL);
        if(lv_obj_get_child_count(item) == 2U) CHECK(strcmp(lv_label_get_text(lv_obj_get_child(item, 1)), "Ctrl+M") != 0);
    }
    writeros_ui_close_menu(ui);

    chapter = book->children[0]->children[0];
    writeros_ui_select(ui, chapter);
    writeros_ui_activate(ui, UI_ACTION_ADD_PAGE);
    CHECK(ui->modal_input != NULL);
    lv_textarea_set_text(ui->modal_input, "First sight");
    (void)lv_obj_send_event(ui->modal_input, LV_EVENT_READY, NULL);
    CHECK(ui->modal == NULL && chapter->child_count == 3U);
    page = chapter->children[2];
    CHECK(ui->selection == page && page->number == 3U && strcmp(page->title, "First sight") == 0);
    CHECK(strstr(lv_label_get_text(ui->detail_parents), chapter->title) != NULL);
    CHECK(strstr(lv_label_get_text(ui->detail_title), page->title) != NULL);
    CHECK(ui->editor != NULL);
    writeros_ui_activate(ui, UI_ACTION_SYNOPSIS);
    CHECK(ui->modal_input != NULL);
    lv_textarea_set_text(ui->modal_input, "A short page summary");
    lv_group_focus_next(ui->overlay_group);
    lv_group_focus_next(ui->overlay_group);
    (void)lv_obj_send_event(lv_group_get_focused(ui->overlay_group), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal == NULL && strcmp(lv_label_get_text(ui->page_summary_text), "A short page summary") == 0);
    CHECK(!ui->page_dirty && book->dirty);
    lv_tick_inc(1600U);
    writeros_ui_page_timer(ui->autosave);
    writeros_ui_page_wait(ui);
    CHECK(!book->dirty);
    writeros_book *auto_saved = NULL;
    CHECK(writeros_book_load(test_book, &auto_saved, &error) == 0);
    const writeros_node *auto_page = writeros_book_find_const(auto_saved, page->id);
    CHECK(auto_page != NULL && strcmp(auto_page->synopsis, "A short page summary") == 0);
    writeros_book_destroy(auto_saved);
    lv_group_focus_obj(ui->editor);
    lv_obj_update_layout(ui->organizer);
    for(size_t index = 0U; index < ui->row_count; ++index) {
        if(ui->rows[index].node != chapter) continue;
        lv_area_t row;
        lv_obj_get_coords(ui->rows[index].object, &row);
        writeros_ui_handle_context(row.x1 + 60, row.y1 + 10, ui);
        break;
    }
    CHECK(ui->selection == chapter && ui->menu_popup != NULL && ui->editor == NULL);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(ui->menu_popup, 1), 0)), "Rename") == 0);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(ui->menu_popup, 2), 0)), "Cut") == 0);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(ui->menu_popup, 3), 0)), "Copy") == 0);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(ui->menu_popup, 4), 0)), "Paste") == 0);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 6), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal_input != NULL && ui->replace != NULL);
    lv_obj_t *search_panel = lv_obj_get_child(ui->modal, 0);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(search_panel, 1)), "Search the selected item and its children") == 0);
    CHECK(!lv_obj_is_hidden(lv_obj_get_child(search_panel, 6)));
    writeros_ui_close_modal(ui);
    writeros_ui_close_menu(ui);
    writeros_ui_select(ui, page);
    CHECK(ui->editor != NULL);
    lv_obj_update_layout(ui->screen);
    lv_area_t editor_area;
    lv_obj_get_coords(ui->editor, &editor_area);
    writeros_ui_handle_context(editor_area.x1 + 15, editor_area.y1 + 15, ui);
    CHECK(ui->menu_popup != NULL && lv_obj_get_child_count(ui->menu_popup) == 3U);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 0), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal_input != NULL && ui->replace != NULL);
    search_panel = lv_obj_get_child(ui->modal, 0);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(search_panel, 1)), "Find in Page") == 0);
    CHECK(lv_obj_is_hidden(lv_obj_get_child(search_panel, 6)));
    writeros_ui_close_modal(ui);

    /* M13-04: Toolbar controls and the F-key commands operate on one timer. */
    ui->pomodoro_focus = 1U;
    ui->pomodoro_interval = 2U;
    CHECK(lv_obj_has_state(ui->pomodoro_buttons[1], LV_STATE_DISABLED));
    CHECK(lv_obj_has_state(ui->pomodoro_buttons[2], LV_STATE_DISABLED));
    (void)lv_obj_send_event(ui->pomodoro_buttons[0], LV_EVENT_CLICKED, NULL);
    CHECK(strcmp(lv_label_get_text(ui->pomodoro_label), "Focus 01:00") == 0);
    CHECK(lv_obj_has_state(ui->pomodoro_buttons[0], LV_STATE_DISABLED));
    lv_tick_inc(1000U);
    (void)lv_obj_send_event(ui->pomodoro_buttons[1], LV_EVENT_CLICKED, NULL);
    CHECK(ui->pomodoro_paused && strstr(lv_label_get_text(ui->pomodoro_label), "00:59") != NULL);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(ui->pomodoro_buttons[1], 0)), "Resume") == 0);
    lv_tick_inc(5000U);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_F6, true, 0U, ui));
    CHECK(!ui->pomodoro_paused && ui->pomodoro_remaining == 59000U);
    CHECK(strcmp(lv_label_get_text(lv_obj_get_child(ui->pomodoro_buttons[1], 0)), "Pause") == 0);
    lv_tick_inc(59000U);
    (void)lv_timer_handler();
    CHECK(strcmp(lv_label_get_text(ui->pomodoro_label), "Break 02:00") == 0);
    lv_tick_inc(120000U);
    (void)lv_timer_handler();
    CHECK(ui->pomodoro_phase == UI_TIMER_STOPPED && lv_obj_is_hidden(ui->pomodoro_label));
    CHECK(lv_obj_has_state(ui->pomodoro_buttons[2], LV_STATE_DISABLED));
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_F5, true, 0U, ui) && ui->pomodoro_phase == UI_TIMER_FOCUS);
    (void)lv_obj_send_event(ui->pomodoro_buttons[2], LV_EVENT_CLICKED, NULL);
    CHECK(ui->pomodoro_phase == UI_TIMER_STOPPED && lv_obj_is_hidden(ui->pomodoro_label));
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_F5, true, 0U, ui) && ui->pomodoro_phase == UI_TIMER_FOCUS);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_F8, true, 0U, ui) && lv_obj_is_hidden(ui->pomodoro_label));

    lv_group_focus_obj(ui->editor);
    (void)writeros_ui_handle_key(WRITEROS_KEY_SPACE, true, WRITEROS_MOD_CTRL, ui);
    CHECK(ui->editing_text && !ui->batch_selecting);
    writeros_ui_page_insert(ui, "café");
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "café") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_A, true, WRITEROS_MOD_CTRL, ui));
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_C, true, WRITEROS_MOD_CTRL, ui));
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_X, true, WRITEROS_MOD_CTRL, ui));
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_V, true, WRITEROS_MOD_CTRL, ui));
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "café") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_Z, true, WRITEROS_MOD_CTRL, ui));
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_Y, true, WRITEROS_MOD_CTRL, ui));
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "café") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_A, true, WRITEROS_MOD_CTRL, ui));
    lv_obj_t *edit = lv_obj_get_child(ui->top_bar, 1);
    lv_group_focus_obj(edit);
    writeros_ui_open_menu(ui, edit, "Edit");
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 2), LV_EVENT_CLICKED, NULL);
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "") == 0);
    writeros_ui_open_menu(ui, edit, "Edit");
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 4), LV_EVENT_CLICKED, NULL);
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "café") == 0);
    writeros_ui_select(ui, chapter);
    writeros_ui_open_menu(ui, edit, "Edit");
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 0), LV_EVENT_CLICKED, NULL);
    CHECK(ui->selection == page && strcmp(ui->page_text, "") == 0);
    writeros_ui_open_menu(ui, edit, "Edit");
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 1), LV_EVENT_CLICKED, NULL);
    CHECK(ui->selection == page && strcmp(ui->page_text, "café") == 0);
    for(size_t index = 0U; index < ui->row_count; ++index) {
        ui_row *visible = &ui->rows[index];
        CHECK(visible->edited == (visible->node == page || visible->node == chapter || visible->node == chapter->parent));
    }
    uint32_t cursor = lv_textarea_get_cursor_pos(ui->editor);
    CHECK(writeros_ui_set_editor_font(ui, WRITEROS_FONT_LITERATA, 23U, false));
    CHECK(ui->editor_font != NULL && lv_textarea_get_cursor_pos(ui->editor) == cursor);
    CHECK(writeros_ui_set_editor_font(ui, WRITEROS_FONT_SOURCE_SERIF, 28U, false));
    CHECK(strcmp(lv_textarea_get_text(ui->editor), "café") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_F4, true, 0U, ui) && ui->preview != NULL);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_F4, true, 0U, ui) && ui->preview == NULL);
    lv_refr_now(display);
    {
        bool failed = false;
        writeros_book *persisted = NULL;
        writeros_set_persistence_fault_injector(fail_first_replace, &failed);
        bool saved = writeros_ui_page_flush(ui);
        writeros_set_persistence_fault_injector(NULL, NULL);
        CHECK(failed && !saved && ui->page_dirty);
        CHECK(writeros_ui_page_flush(ui) && !ui->page_dirty);
        CHECK(writeros_book_load(test_book, &persisted, &error) == 0);
        CHECK(strcmp(writeros_book_find_const(persisted, page->id)->text, "café") == 0);
        writeros_book_destroy(persisted);
        CHECK(verify_background_save(ui, test_book, page->id) == 0);
        CHECK(writeros_ui_save_current(ui) && !book->dirty);
        lv_textarea_set_cursor_pos(ui->editor, 3);
        CHECK(writeros_ui_finish_book(ui, UI_ACTION_EXIT, false) && ui->exit_requested);
        ui->exit_requested = false;
        writeros_book *on_disk = NULL;
        CHECK(writeros_book_load(test_book, &on_disk, &error) == 0);
        CHECK(strcmp(on_disk->open_page_id, page->id) == 0 && on_disk->cursor == 3U);
        writeros_book_destroy(on_disk);
    }

    writeros_ui_activate(ui, UI_ACTION_RENAME);
    CHECK(ui->modal_input != NULL && strcmp(lv_textarea_get_text(ui->modal_input), "First sight") == 0);
    writeros_ui_close_modal(ui);
    writeros_ui_select(ui, chapter);
    writeros_ui_activate(ui, UI_ACTION_RENAME);
    CHECK(ui->modal_input != NULL);
    lv_textarea_set_text(ui->modal_input, "The Difficult Choice");
    (void)lv_obj_send_event(ui->modal_input, LV_EVENT_READY, NULL);
    CHECK(ui->modal == NULL && strcmp(chapter->title, "The Difficult Choice") == 0);
    writeros_ui_select(ui, page);
    writeros_ui_activate(ui, UI_ACTION_MOVE_UP);
    CHECK(chapter->children[1] == page);
    writeros_ui_activate(ui, UI_ACTION_MOVE_DOWN);
    CHECK(chapter->children[2] == page);

    writeros_ui_activate(ui, UI_ACTION_DELETE);
    CHECK(ui->modal != NULL);
    (void)lv_obj_send_event(lv_group_get_focused(ui->overlay_group), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal == NULL && chapter->child_count == 3U);
    writeros_ui_activate(ui, UI_ACTION_DELETE);
    lv_group_focus_next(ui->overlay_group);
    (void)lv_obj_send_event(lv_group_get_focused(ui->overlay_group), LV_EVENT_CLICKED, NULL);
    CHECK(ui->modal == NULL && chapter->child_count == 2U && book->dirty);

    writeros_ui_discard_dialog(ui, UI_ACTION_EXIT);
    lv_obj_update_layout(lv_layer_top());
    lv_obj_t *save_panel = lv_obj_get_child(ui->modal, 0);
    lv_obj_t *save_buttons = lv_obj_get_child(save_panel, 2);
    lv_area_t row;
    lv_obj_get_coords(save_buttons, &row);
    CHECK(lv_obj_get_child_count(save_buttons) == 3U);
    for(int32_t index = 0; index < 3; ++index) {
        lv_area_t button;
        lv_obj_get_coords(lv_obj_get_child(save_buttons, index), &button);
        CHECK(button.x1 >= row.x1 && button.x2 <= row.x2 && button.y1 >= row.y1 && button.y2 <= row.y2);
    }
    writeros_ui_close_modal(ui);

    writeros_node *first_page = chapter->children[0];
    writeros_node *second_page = chapter->children[1];
    writeros_ui_select(ui, first_page);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_DOWN, true, WRITEROS_MOD_SHIFT, ui));
    CHECK(ui->selection == second_page && ui->marked_count == 2U);
    writeros_ui_open_organizer_menu(ui, second_page, 35, 120);
    CHECK(ui->menu_popup != NULL && ui->marked_count == 2U);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 3), LV_EVENT_CLICKED, NULL);
    CHECK(ui->organizer_clipboard != NULL && !ui->organizer_clipboard_cut);
    writeros_ui_open_organizer_menu(ui, second_page, 35, 120);
    CHECK(ui->menu_popup != NULL && ui->marked_count == 2U);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 2), LV_EVENT_CLICKED, NULL);
    CHECK(chapter->child_count == 2U);
    writeros_ui_open_organizer_menu(ui, chapter->parent, 35, 120);
    CHECK(ui->menu_popup != NULL && lv_obj_has_state(lv_obj_get_child(ui->menu_popup, 4), LV_STATE_DISABLED));
    CHECK(ui->organizer_clipboard_cut && chapter->child_count == 2U);
    writeros_node *destination = book->children[0]->children[1];
    writeros_ui_open_organizer_menu(ui, destination, 35, 120);
    CHECK(ui->menu_popup != NULL);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 4), LV_EVENT_CLICKED, NULL);
    CHECK(chapter->child_count == 0U && destination->children[1] == first_page && destination->children[2] == second_page);

    writeros_ui_select(ui, first_page);
    CHECK(ui->editor != NULL);
    lv_group_focus_obj(ui->editor);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_A, true, WRITEROS_MOD_CTRL, ui));
    writeros_ui_page_insert(ui, "café");
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_A, true, WRITEROS_MOD_CTRL, ui));
    lv_obj_t *markdown = lv_obj_get_child(lv_obj_get_parent(ui->detail_title), 1);
    (void)lv_obj_send_event(markdown, LV_EVENT_CLICKED, NULL);
    CHECK(ui->menu_popup != NULL && strcmp(lv_label_get_text(lv_obj_get_child(
          lv_obj_get_child(ui->menu_popup, 0), 0)), "Bold") == 0);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 0), LV_EVENT_CLICKED, NULL);
    CHECK(strcmp(ui->page_text, "**café**") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_Z, true, WRITEROS_MOD_CTRL, ui));
    CHECK(strcmp(ui->page_text, "café") == 0);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_A, true, WRITEROS_MOD_CTRL, ui));
    writeros_ui_open_editor_menu(ui, 410, 300);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 2), LV_EVENT_CLICKED, NULL);
    CHECK(ui->menu_popup != NULL && lv_obj_get_child_count(ui->menu_popup) == 10U);
    (void)lv_obj_send_event(lv_obj_get_child(ui->menu_popup, 3), LV_EVENT_CLICKED, NULL);
    CHECK(strcmp(ui->page_text, "[café](url)") == 0);
    writeros_ui_page_insert(ui, "https://example.com");
    CHECK(strcmp(ui->page_text, "[café](https://example.com)") == 0);

    writeros_ui_set_read_only(ui, true);
    writeros_ui_activate(ui, UI_ACTION_DELETE);
    CHECK(ui->modal == NULL);
    writeros_error_clear(&error);
    (void)snprintf(error.message, sizeof(error.message), "Test load error");
    writeros_ui_recovery_dialog(ui, &error);
    CHECK(ui->modal != NULL && lv_group_get_focused(ui->overlay_group) != NULL);
    CHECK(writeros_ui_handle_key(WRITEROS_KEY_ESCAPE, true, 0, ui) && ui->modal == NULL);
    writeros_ui_destroy(ui);
    if(width == 1024) CHECK(verify_project_library(test_directory) == 0);
    lv_display_delete(display);
    free(raster);
    (void)printf("LVGL framebuffer and Organizer/dialog smoke test %dx%d: PASS\n", width, height);
    return 0;
}

int main(int argc, char **argv)
{
    static const int32_t sizes[][2] = {{1024, 600}, {1280, 720}, {1366, 768}, {1920, 1080}};
    if(argc != 3) return 2;
    lv_init();
    for(size_t index = 0; index < sizeof(sizes) / sizeof(sizes[0]); ++index) {
        if(verify_ui(argv[1], argv[2], sizes[index][0], sizes[index][1]) != 0) return 1;
    }
    lv_deinit();
    return 0;
}
