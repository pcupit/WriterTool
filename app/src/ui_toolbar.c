#include "ui_internal.h"

#include <string.h>

static void enable_button(lv_obj_t *button, bool enabled)
{
    if(enabled) lv_obj_remove_state(button, LV_STATE_DISABLED);
    else lv_obj_add_state(button, LV_STATE_DISABLED);
}

/* M13-03: The toolbar reads the same per-book history as the original controls. */
void writeros_ui_refresh_navigation(writeros_ui *ui)
{
    static const int directions[] = {-1, 1, 0};
    for(size_t index = 0U; index < sizeof(directions) / sizeof(directions[0]); ++index) {
        size_t position;
        writeros_node *node = ui->selection;
        enable_button(ui->navigation[index], writeros_session_navigation(ui->session, ui->book, directions[index],
                                                                        &position, &node));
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

/* M13-04: Menu commands, shortcuts and toolbar buttons share one timer. */
void writeros_ui_refresh_pomodoro_buttons(writeros_ui *ui)
{
    bool running = ui->book != NULL && ui->pomodoro_phase != UI_TIMER_STOPPED;
    enable_button(ui->pomodoro_buttons[0], ui->book != NULL && !running);
    enable_button(ui->pomodoro_buttons[1], running);
    enable_button(ui->pomodoro_buttons[2], running);
    const char *caption = ui->pomodoro_paused ? "Resume" : "Pause";
    lv_obj_t *label = lv_obj_get_child(ui->pomodoro_buttons[1], 0);
    if(strcmp(lv_label_get_text(label), caption) != 0) lv_label_set_text(label, caption);
}

static void pomodoro_event(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    lv_obj_t *button = lv_event_get_current_target_obj(event);
    ui_action action = button == ui->pomodoro_buttons[0] ? UI_ACTION_TIMER_START :
                       button == ui->pomodoro_buttons[1] ? UI_ACTION_TIMER_PAUSE : UI_ACTION_TIMER_STOP;
    writeros_ui_activate(ui, action);

    /* Mouse use of the timer leaves the page editor ready for the next keystroke. */
    lv_indev_t *device = lv_indev_active();
    if(ui->editing_text && ui->editor != NULL && device != NULL && lv_indev_get_type(device) == LV_INDEV_TYPE_POINTER) {
        lv_group_focus_obj(ui->editor);
    }
}

/* M13-05: Give each group a compact caption and a visible rounded border. */
static lv_obj_t *toolbar_group(lv_obj_t *toolbar, const char *caption)
{
    lv_obj_t *group = lv_obj_create(toolbar);
    lv_obj_remove_style_all(group);
    lv_obj_set_size(group, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(group, false);
    lv_obj_set_clickable(group, false);
    lv_obj_set_style_border_width(group, 1, 0);
    lv_obj_set_style_border_color(group, lv_color_hex(0xb7b3aa), 0);
    lv_obj_set_style_radius(group, 8, 0);
    lv_obj_set_style_pad_hor(group, 6, 0);
    lv_obj_set_style_pad_ver(group, 2, 0);
    lv_obj_set_style_pad_row(group, 2, 0);
    lv_obj_set_flex_flow(group, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *label = lv_label_create(group);
    lv_label_set_text(label, caption);
    lv_obj_set_style_text_font(label, &writeros_font_14, 0);

    lv_obj_t *buttons = lv_obj_create(group);
    lv_obj_remove_style_all(buttons);
    lv_obj_set_size(buttons, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(buttons, false);
    lv_obj_set_clickable(buttons, false);
    lv_obj_set_style_pad_column(buttons, 4, 0);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    return buttons;
}

static lv_obj_t *toolbar_button(writeros_ui *ui, lv_obj_t *row, const char *caption, int32_t width,
                                lv_event_cb_t callback)
{
    lv_obj_t *button = lv_button_create(row);
    lv_obj_set_size(button, width, 27);
    lv_obj_set_style_radius(button, 4, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xf9f7f1), 0);
    lv_obj_set_style_text_color(button, lv_color_hex(0x222522), 0);
    lv_obj_set_style_text_color(button, lv_color_hex(0x626861), LV_STATE_DISABLED);
    writeros_style_focusable(button);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, caption);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->group, button);
    return button;
}

void writeros_ui_toolbar_setup(writeros_ui *ui)
{
    ui->toolbar = lv_obj_create(ui->screen);
    writeros_style_panel(ui->toolbar);
    lv_obj_set_size(ui->toolbar, LV_PCT(100), 61);
    lv_obj_set_scrollable(ui->toolbar, false);
    lv_obj_set_clickable(ui->toolbar, false);
    lv_obj_set_style_pad_all(ui->toolbar, 4, 0);
    lv_obj_set_style_pad_left(ui->toolbar, 8, 0);
    lv_obj_set_style_pad_column(ui->toolbar, 8, 0);
    lv_obj_set_flex_flow(ui->toolbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui->toolbar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *navigation = toolbar_group(ui->toolbar, "Navigation");
    ui->navigation[0] = toolbar_button(ui, navigation, "Prev", 52, navigation_event);
    ui->navigation[1] = toolbar_button(ui, navigation, "Next", 52, navigation_event);
    ui->navigation[2] = toolbar_button(ui, navigation, "Curr", 52, navigation_event);

    lv_obj_t *pomodoro = toolbar_group(ui->toolbar, "Pomodoro");
    ui->pomodoro_buttons[0] = toolbar_button(ui, pomodoro, "Start", 58, pomodoro_event);
    ui->pomodoro_buttons[1] = toolbar_button(ui, pomodoro, "Pause", 76, pomodoro_event);
    ui->pomodoro_buttons[2] = toolbar_button(ui, pomodoro, "Stop", 58, pomodoro_event);
}
