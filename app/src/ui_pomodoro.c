#include "ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef WRITEROS_APPLIANCE
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

enum { MINUTE_MS = 60000 };

void writeros_ui_bell_reap(writeros_ui *ui)
{
#ifdef WRITEROS_APPLIANCE
    if(ui->bell_process > 0 && waitpid(ui->bell_process, NULL, WNOHANG) != 0) ui->bell_process = 0;
#else
    (void)ui;
#endif
}

static void ring_bell(writeros_ui *ui)
{
#ifdef WRITEROS_APPLIANCE
    char command[] = "/usr/libexec/writeros-bell";
    char *arguments[] = { command, NULL };
    pid_t child;
    writeros_ui_bell_reap(ui);
    if(ui->bell_process == 0 && posix_spawn(&child, command, NULL, NULL, arguments, environ) == 0) {
        ui->bell_process = child;
    }
#else
    (void)ui;
#endif
}

static void update_label(writeros_ui *ui)
{
    bool running = ui->book != NULL && ui->pomodoro_phase != UI_TIMER_STOPPED;
    lv_obj_set_hidden(ui->pomodoro_label, !running);
    if(!running) return;
    unsigned int seconds = (ui->pomodoro_remaining + 999U) / 1000U;
    char text[48];
    (void)snprintf(text, sizeof(text), "%s%s %02u:%02u", ui->pomodoro_paused ? "Paused · " : "",
                   ui->pomodoro_phase == UI_TIMER_FOCUS ? "Focus" : "Break", seconds / 60U, seconds % 60U);
    if(strcmp(lv_label_get_text(ui->pomodoro_label), text) != 0) lv_label_set_text(ui->pomodoro_label, text);
}

void writeros_ui_pomodoro_stop(writeros_ui *ui)
{
    if(ui->pomodoro_timer != NULL) lv_timer_delete(ui->pomodoro_timer);
    ui->pomodoro_timer = NULL;
    ui->pomodoro_phase = UI_TIMER_STOPPED;
    ui->pomodoro_paused = false;
    update_label(ui);
    writeros_ui_refresh_pomodoro_buttons(ui);
}

static void advance(writeros_ui *ui)
{
    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - ui->pomodoro_last_tick;
    ui->pomodoro_last_tick = now;
    if(elapsed < ui->pomodoro_remaining) {
        ui->pomodoro_remaining -= elapsed;
        return;
    }
    ring_bell(ui);
    if(ui->pomodoro_phase == UI_TIMER_BREAK) writeros_ui_pomodoro_stop(ui);
    else {
        ui->pomodoro_phase = UI_TIMER_BREAK;
        ui->pomodoro_remaining = ui->pomodoro_interval * MINUTE_MS;
    }
}

static void timer_tick(lv_timer_t *timer)
{
    writeros_ui *ui = lv_timer_get_user_data(timer);
    writeros_ui_bell_reap(ui);
    advance(ui);
    update_label(ui);
}

void writeros_ui_pomodoro_setup(writeros_ui *ui, lv_obj_t *status_bar)
{
    ui->pomodoro_focus = 25U;
    ui->pomodoro_interval = 5U;
    ui->pomodoro_label = lv_label_create(status_bar);
    lv_obj_set_style_text_color(ui->pomodoro_label, lv_color_hex(WRITEROS_ACCENT), 0);
    update_label(ui);
}

static lv_obj_t *minutes_field(writeros_ui *ui, lv_obj_t *panel, const char *caption, uint32_t minutes)
{
    lv_obj_t *label = lv_label_create(panel);
    lv_label_set_text(label, caption);
    lv_obj_t *input = lv_textarea_create(panel);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 3U);
    lv_textarea_set_accepted_chars(input, "0123456789");
    char text[12];
    (void)snprintf(text, sizeof(text), "%u", (unsigned int)minutes);
    lv_textarea_set_text(input, text);
    lv_obj_set_width(input, LV_PCT(100));
    lv_group_add_obj(ui->overlay_group, input);
    return input;
}

static void settings_apply(lv_event_t *event)
{
    writeros_ui *ui = lv_event_get_user_data(event);
    lv_obj_t *interval = lv_obj_get_user_data(lv_event_get_current_target_obj(event));
    unsigned long focus_minutes = strtoul(lv_textarea_get_text(ui->modal_input), NULL, 10);
    unsigned long interval_minutes = strtoul(lv_textarea_get_text(interval), NULL, 10);
    if(focus_minutes < 1U || focus_minutes > WRITEROS_TIMER_MAX_MINUTES ||
       interval_minutes < 1U || interval_minutes > WRITEROS_TIMER_MAX_MINUTES) {
        writeros_ui_status(ui, "Enter 1–999 minutes for each Pomodoro duration", true);
        return;
    }
    if(!writeros_ui_save_preferences(ui, (uint32_t)focus_minutes, (uint32_t)interval_minutes,
                                     ui->editor_family, ui->editor_size)) return;
    ui->pomodoro_focus = (uint32_t)focus_minutes;
    ui->pomodoro_interval = (uint32_t)interval_minutes;
    writeros_ui_close_modal(ui);
    writeros_ui_status(ui, "Pomodoro durations set", false);
}

static void settings_cancel(lv_event_t *event)
{
    writeros_ui_close_modal(lv_event_get_user_data(event));
}

static void settings_dialog(writeros_ui *ui)
{
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Pomodoro durations");
    ui->modal_action = UI_ACTION_TIMER_SETTINGS;
    ui->modal_input = minutes_field(ui, panel, "Focus (minutes)", ui->pomodoro_focus);
    lv_obj_t *interval = minutes_field(ui, panel, "Break interval (minutes)", ui->pomodoro_interval);
    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(row, 8, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_t *cancel = writeros_ui_modal_button(row, "Cancel");
    lv_obj_add_event_cb(cancel, settings_cancel, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, cancel);
    lv_obj_t *apply = writeros_ui_modal_button(row, "Apply");
    writeros_style_primary(apply);
    lv_obj_set_user_data(apply, interval);
    lv_obj_add_event_cb(apply, settings_apply, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, apply);
    lv_group_focus_obj(ui->modal_input);
}

void writeros_ui_pomodoro_action(writeros_ui *ui, ui_action action)
{
    if(ui->book == NULL) return;
    if(action == UI_ACTION_TIMER_SETTINGS) {
        settings_dialog(ui);
        return;
    }
    if(action == UI_ACTION_TIMER_STOP) {
        writeros_ui_pomodoro_stop(ui);
        return;
    }
    else if(action == UI_ACTION_TIMER_START && ui->pomodoro_phase == UI_TIMER_STOPPED) {
        ui->pomodoro_timer = lv_timer_create(timer_tick, 200U, ui);
        if(ui->pomodoro_timer == NULL) {
            writeros_ui_status(ui, "Unable to start Pomodoro", true);
            return;
        }
        ui->pomodoro_phase = UI_TIMER_FOCUS;
        ui->pomodoro_remaining = ui->pomodoro_focus * MINUTE_MS;
        ui->pomodoro_last_tick = lv_tick_get();
    }
    else if(action == UI_ACTION_TIMER_PAUSE && ui->pomodoro_timer != NULL) {
        if(ui->pomodoro_paused) {
            ui->pomodoro_last_tick = lv_tick_get();
            lv_timer_resume(ui->pomodoro_timer);
        }
        else {
            advance(ui);
            if(ui->pomodoro_timer == NULL) return;
            lv_timer_pause(ui->pomodoro_timer);
        }
        ui->pomodoro_paused = !ui->pomodoro_paused;
    }
    update_label(ui);
    writeros_ui_refresh_pomodoro_buttons(ui);
}
