#ifndef WRITEROS_UI_INTERNAL_H
#define WRITEROS_UI_INTERNAL_H

#include "writeros/ui.h"
#include "writeros/document.h"
#include "writeros/projects.h"
#include "writeros/replace.h"
#include "writeros/settings.h"
#include "writeros/clipboard.h"
#include "page_writer.h"
#include "session.h"

#include <lvgl/lvgl.h>

#define WRITEROS_ACCENT 0x427762U

typedef enum {
    UI_ACTION_SAVE = 0,
    UI_ACTION_RELOAD,
    UI_ACTION_EXIT,
    UI_ACTION_ADD_SECTION,
    UI_ACTION_ADD_CHAPTER,
    UI_ACTION_ADD_PAGE,
    UI_ACTION_RENAME,
    UI_ACTION_SYNOPSIS,
    UI_ACTION_MOVE_UP,
    UI_ACTION_MOVE_DOWN,
    UI_ACTION_SCROLL_TOP,
    UI_ACTION_SCROLL_BOTTOM,
    UI_ACTION_DELETE,
    UI_ACTION_UNDO,
    UI_ACTION_REDO,
    UI_ACTION_TEXT_UNDO,
    UI_ACTION_TEXT_REDO,
    UI_ACTION_CUT,
    UI_ACTION_COPY,
    UI_ACTION_PASTE,
    UI_ACTION_PREVIEW,
    UI_ACTION_EDITOR_FONT,
    UI_ACTION_CHECK_PAGES,
    UI_ACTION_UNICODE,
    UI_ACTION_EXPAND,
    UI_ACTION_COLLAPSE,
    UI_ACTION_EXPAND_ALL,
    UI_ACTION_COLLAPSE_ALL,
    UI_ACTION_ABOUT,
    UI_ACTION_OPEN_PROJECT,
    UI_ACTION_CLOSE_BOOK,
    UI_ACTION_NEW_PROJECT,
    UI_ACTION_TEMPLATE_PROJECT,
    UI_ACTION_RENAME_PROJECT,
    UI_ACTION_ARCHIVE_PROJECT,
    UI_ACTION_EXPORT_MARKDOWN,
    UI_ACTION_EXPORT_HTML,
    UI_ACTION_EXPORT_WORD,
    UI_ACTION_EXPORT_ZIP,
    UI_ACTION_IMPORT_PAGE,
    UI_ACTION_IMPORT_BOOK,
    UI_ACTION_SNAPSHOT,
    UI_ACTION_HISTORY,
    UI_ACTION_SEARCH,
    UI_ACTION_REPLACE,
    UI_ACTION_REGEX,
    UI_ACTION_FIND_BRANCH,
    UI_ACTION_REPLACE_BRANCH,
    UI_ACTION_FIND_PAGE,
    UI_ACTION_REPLACE_PAGE,
    UI_ACTION_TIMER_SETTINGS,
    UI_ACTION_TIMER_START,
    UI_ACTION_TIMER_PAUSE,
    UI_ACTION_TIMER_STOP,
    UI_ACTION_POWER,
    UI_ACTION_CONSOLE,
    UI_ACTION_CONSOLE_SHORTCUT,
    UI_ACTION_WIFI,
    UI_ACTION_BOOK_SHARING,
    UI_ACTION_COLOURS,
    UI_ACTION_MARKDOWN_MENU,
    UI_ACTION_MD_BOLD,
    UI_ACTION_MD_ITALIC,
    UI_ACTION_MD_CODE,
    UI_ACTION_MD_LINK,
    UI_ACTION_MD_HEADING,
    UI_ACTION_MD_SUBHEADING,
    UI_ACTION_MD_QUOTE,
    UI_ACTION_MD_BULLETS,
    UI_ACTION_MD_NUMBERED,
    UI_ACTION_MD_CODE_BLOCK
} ui_action;

typedef enum { UI_SEARCH_BOOK, UI_SEARCH_SELECTION, UI_SEARCH_PAGE } ui_search_scope;
typedef enum { UI_TIMER_STOPPED, UI_TIMER_FOCUS, UI_TIMER_BREAK } ui_timer_phase;

typedef struct {
    lv_obj_t *object;
    lv_obj_t *title;
    writeros_node *node;
    size_t depth;
    bool marked;
    bool edited;
} ui_row;

typedef struct {
    struct writeros_ui *ui;
    ui_action action;
} ui_action_binding;

enum { UI_HISTORY_LIMIT = 12 };

typedef struct {
    char *text[UI_HISTORY_LIMIT];
    uint32_t cursor[UI_HISTORY_LIMIT];
    size_t count;
} ui_history;

struct writeros_ui {
    writeros_book *book;
    char *book_path;
    char *data_root;
    bool library_writable;
    lv_obj_t *project_name;
    writeros_project_entry *project_entries;
    size_t project_entry_count;
    size_t project_selection;
    char selected_project_id[WRITEROS_BOOK_FOLDER];
    char find_text[4097];
    writeros_project_entry *snapshot_entries;
    size_t snapshot_entry_count;
    char pending_value[WRITEROS_PROJECT_PATH];
    writeros_node *selection;
    bool exit_requested;
    bool console_available;
    bool console_requested;
    writeros_network_fn network_request;
    bool internal_sharing;
    lv_obj_t *wired_icon;
    lv_obj_t *wifi_icon;
    lv_timer_t *network_timer;
    bool external_book_change;
    bool read_only_before_conflict;
    uint32_t shell_shortcut;
    bool read_only;
    bool rebuilding_rows;
    lv_group_t *group;
    lv_group_t *overlay_group;
    lv_indev_t *keyboard;
    lv_obj_t *screen;
    lv_obj_t *top_bar;
    lv_obj_t *toolbar;
    lv_obj_t *navigation[3];
    lv_obj_t *pomodoro_buttons[3];
    lv_obj_t *menu_backdrop;
    lv_obj_t *menu_anchor;
    lv_obj_t *menu_popup;
    lv_obj_t *organizer;
    lv_obj_t *organizer_rows;
    lv_obj_t *detail;
    lv_obj_t *detail_title;
    lv_obj_t *detail_parents;
    lv_obj_t *page_summary;
    lv_obj_t *page_summary_text;
    lv_obj_t *editor;
    lv_obj_t *markdown_button;
    lv_obj_t *preview;
    lv_obj_t *page_count;
    lv_timer_t *autosave;
    writeros_page_writer *page_writer;
    writeros_session *session;
    char page_id[WRITEROS_UUID_STRING_SIZE];
    char *page_text;
    char *clipboard;
    writeros_clipboard *organizer_clipboard;
    bool organizer_clipboard_cut;
    bool editing_text;
    bool batch_selecting;
    size_t range_anchor;
    size_t marked_count;
    uint32_t modifiers;
    writeros_font_family editor_family;
    writeros_colours colours;
    uint32_t editor_size;
    lv_font_t *editor_font;
    void *editor_font_bytes;
    uint32_t selection_anchor;
    uint32_t page_cursor;
    uint32_t last_edit;
    uint32_t page_dirty_since;
    uint32_t last_save_failure;
    uint64_t page_revision;
    uint64_t structure_revision;
    uint32_t last_structure_edit;
    bool page_write_pending;
    bool page_dirty;
    bool grouping_edit;
    bool changing_editor;
    bool restoring_editor;
    bool save_failed;
    ui_history tree_undo;
    ui_history tree_redo;
    lv_obj_t *status;
    lv_obj_t *pomodoro_label;
    lv_timer_t *pomodoro_timer;
    uint32_t pomodoro_focus;
    uint32_t pomodoro_interval;
    uint32_t pomodoro_last_tick;
    uint32_t pomodoro_remaining;
    ui_timer_phase pomodoro_phase;
    bool pomodoro_paused;
    int bell_process;
    lv_obj_t *save_state;
    lv_obj_t *modal;
    lv_obj_t *modal_input;
    struct ui_replace_state *replace;
    ui_action modal_action;
    ui_row *rows;
    size_t row_count;
    char **expanded;
    size_t expanded_count;
    size_t expanded_capacity;
    ui_action_binding action_bindings[32];
    size_t action_binding_count;
};

void writeros_theme_setup(lv_display_t *display);
extern lv_font_t writeros_font_14;
extern lv_font_t writeros_font_18;
extern lv_font_t writeros_font_24;
void writeros_style_panel(lv_obj_t *object);
void writeros_style_focusable(lv_obj_t *object);
void writeros_style_primary(lv_obj_t *object);
void writeros_style_danger(lv_obj_t *object);
void writeros_ui_apply_colours(writeros_ui *ui, const writeros_colours *colours);
void writeros_ui_editor_colours(writeros_ui *ui);
void writeros_ui_organizer_colours(writeros_ui *ui);
void writeros_ui_colours_dialog(writeros_ui *ui);
void writeros_ui_open_markdown_menu(writeros_ui *ui, int32_t x, int32_t y);
void writeros_ui_markdown_format(writeros_ui *ui, ui_action action);

void writeros_ui_render(writeros_ui *ui);
void writeros_ui_organizer_rebuild(writeros_ui *ui);
void writeros_ui_organizer_refresh_selection(writeros_ui *ui);
void writeros_ui_organizer_note_edit(writeros_ui *ui, const writeros_node *page);
void writeros_ui_organizer_edge(writeros_ui *ui, bool top);
void writeros_ui_organizer_clear_batch(writeros_ui *ui);
void writeros_ui_organizer_select_row(writeros_ui *ui, size_t index, uint32_t modifiers);
bool writeros_ui_organizer_clipboard_enabled(writeros_ui *ui, ui_action action);
void writeros_ui_organizer_clipboard_action(writeros_ui *ui, ui_action action);
void writeros_ui_attach_scrollbar(lv_obj_t *target, lv_obj_t *content);
void writeros_ui_detail_rebuild(writeros_ui *ui);
void writeros_ui_page_dispose(writeros_ui *ui);
void writeros_ui_page_wait(writeros_ui *ui);
bool writeros_ui_page_flush(writeros_ui *ui);
bool writeros_ui_editor_key(writeros_ui *ui, writeros_key key, uint32_t modifiers);
bool writeros_ui_text_history_enabled(const writeros_ui *ui, bool redo);
void writeros_ui_text_history(writeros_ui *ui, bool redo);
void writeros_ui_record_text_edit(writeros_ui *ui, const writeros_node *page, const char *before, const char *after,
                                  uint32_t before_cursor, uint32_t after_cursor, bool join);
bool writeros_ui_text_clipboard_enabled(writeros_ui *ui, ui_action action);
void writeros_ui_text_clipboard_action(writeros_ui *ui, ui_action action);
const lv_font_t *writeros_ui_editor_font(const writeros_ui *ui);
bool writeros_ui_set_editor_font(writeros_ui *ui, writeros_font_family family, uint32_t size, bool save);
void writeros_ui_editor_font_dialog(writeros_ui *ui);
bool writeros_ui_save_preferences(writeros_ui *ui, uint32_t focus, uint32_t interval,
                                  writeros_font_family family, uint32_t size);
void writeros_ui_page_insert(writeros_ui *ui, const char *text);
void writeros_ui_toggle_preview(writeros_ui *ui);
void writeros_ui_page_timer(lv_timer_t *timer);
void writeros_ui_history_push(ui_history *history, char *text, uint32_t cursor);
void writeros_ui_history_clear(ui_history *history);
char *writeros_ui_structure_snapshot(writeros_ui *ui);
void writeros_ui_structure_record(writeros_ui *ui, char *snapshot);
void writeros_ui_status(writeros_ui *ui, const char *message, bool error);
void writeros_ui_update_save_state(writeros_ui *ui, bool failed);
void writeros_ui_select(writeros_ui *ui, writeros_node *node);
bool writeros_ui_focus_node(writeros_ui *ui, writeros_node *node);
bool writeros_ui_reveal_node(writeros_ui *ui, writeros_node *node);
void writeros_ui_session_book(writeros_ui *ui);
void writeros_ui_toolbar_setup(writeros_ui *ui);
void writeros_ui_refresh_navigation(writeros_ui *ui);
void writeros_ui_refresh_pomodoro_buttons(writeros_ui *ui);
bool writeros_ui_is_expanded(const writeros_ui *ui, const writeros_node *node);
void writeros_ui_set_expanded(writeros_ui *ui, const writeros_node *node, bool expanded);
void writeros_ui_set_all_expanded(writeros_ui *ui, bool expanded);

void writeros_ui_open_menu(writeros_ui *ui, lv_obj_t *anchor, const char *name);
void writeros_ui_open_organizer_menu(writeros_ui *ui, writeros_node *node, int32_t x, int32_t y);
void writeros_ui_open_editor_menu(writeros_ui *ui, int32_t x, int32_t y);
void writeros_ui_open_library_menu(writeros_ui *ui, size_t index, int32_t x, int32_t y);
void writeros_ui_close_menu(writeros_ui *ui);
void writeros_ui_activate(writeros_ui *ui, ui_action action);
bool writeros_ui_save_current(writeros_ui *ui);
bool writeros_ui_finish_book(writeros_ui *ui, ui_action action, bool discard);
bool writeros_ui_close_book(writeros_ui *ui);
void writeros_ui_project_action(writeros_ui *ui, ui_action action);
#ifdef __linux__
#include "usb_export.h"
void writeros_ui_export_dialog(writeros_ui *ui, writeros_export_format format);
#endif
void writeros_ui_search_dialog(writeros_ui *ui, ui_search_scope scope, bool replace, bool regex);
void writeros_ui_search_results(writeros_ui *ui, const writeros_node *scope, writeros_replace *pattern);
void writeros_ui_find_in_page(writeros_ui *ui, writeros_replace *pattern);
void writeros_ui_pomodoro_setup(writeros_ui *ui, lv_obj_t *status_bar);
void writeros_ui_pomodoro_action(writeros_ui *ui, ui_action action);
void writeros_ui_pomodoro_stop(writeros_ui *ui);
void writeros_ui_console_shortcut_dialog(writeros_ui *ui);
void writeros_ui_sharing_dialog(writeros_ui *ui);
void writeros_ui_wifi_dialog(writeros_ui *ui);
bool writeros_ui_console_key(writeros_ui *ui, writeros_key key, uint32_t modifiers);
void writeros_ui_bell_reap(writeros_ui *ui);
void writeros_ui_replace_close(writeros_ui *ui);
void writeros_ui_library_rebuild(writeros_ui *ui);
void writeros_ui_library_move(writeros_ui *ui, int delta);
bool writeros_ui_library_select(writeros_ui *ui, size_t index);
lv_obj_t *writeros_ui_library_row(writeros_ui *ui, size_t index);
lv_obj_t *writeros_ui_modal_panel(writeros_ui *ui, const char *title);
lv_obj_t *writeros_ui_modal_button(lv_obj_t *parent, const char *text);

void writeros_ui_text_dialog(writeros_ui *ui, ui_action action);
void writeros_ui_delete_dialog(writeros_ui *ui);
void writeros_ui_discard_dialog(writeros_ui *ui, ui_action action);
void writeros_ui_about_dialog(writeros_ui *ui);
void writeros_ui_close_modal(writeros_ui *ui);
void writeros_ui_reload_now(writeros_ui *ui);
void writeros_ui_adopt_book(writeros_ui *ui, writeros_book *replacement);
void writeros_ui_restore_book(writeros_ui *ui);
void writeros_ui_overlay_begin(writeros_ui *ui);
void writeros_ui_overlay_end(writeros_ui *ui);

#endif

