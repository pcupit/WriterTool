#include "ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    writeros_ui *ui;
    lv_obj_t *label;
    lv_obj_t *toggle;
    lv_timer_t *timer;
    bool active;
    uint32_t requested_at;
} sharing_dialog;

static void read_sharing_status(sharing_dialog *dialog)
{
    char message[512] = "Use Ethernet or configure Wi-Fi to connect to your local network.";
    FILE *file = fopen("/run/writeros-network/status", "rb");
    dialog->active = false;
    bool changing = false;
    if(file != NULL) {
        char state[8];
        if(fgets(state, sizeof(state), file) != NULL) {
            dialog->active = state[0] == '1' || state[0] == '2';
            changing = state[0] == '2';
            size_t length = fread(message, 1U, sizeof(message) - 1U, file);
            message[length] = '\0';
        }
        (void)fclose(file);
    }
    if(strcmp(lv_label_get_text(dialog->label), message) != 0) lv_label_set_text(dialog->label, message);
    lv_obj_t *caption = lv_obj_get_child(dialog->toggle, 0);
    const char *action = dialog->active ? "Stop sharing" : "Start sharing";
    if(strcmp(lv_label_get_text(caption), action) != 0) lv_label_set_text(caption, action);
    if(changing) lv_label_set_text(caption, "Cancel sharing");
    lv_obj_remove_state(dialog->toggle, LV_STATE_DISABLED);
}

static void poll_sharing(lv_timer_t *timer)
{
    sharing_dialog *dialog = lv_timer_get_user_data(timer);
    if(dialog->requested_at == 0U || lv_tick_elaps(dialog->requested_at) >= 800U) read_sharing_status(dialog);
}

static void toggle_sharing(lv_event_t *event)
{
    sharing_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui *ui = dialog->ui;
    bool start = !dialog->active;
    if(start && ui->book != NULL && (ui->external_book_change || !writeros_ui_save_current(ui))) {
        lv_label_set_text(dialog->label, "Save the book successfully before sharing it.");
        dialog->requested_at = lv_tick_get();
        return;
    }
    if(ui->network_request(start ? 'H' : 'T', NULL, NULL)) {
        lv_label_set_text(dialog->label, start ? "Starting network sharing..." : "Stopping network sharing...");
        lv_obj_add_state(dialog->toggle, LV_STATE_DISABLED);
    }
    else lv_label_set_text(dialog->label, "Unable to change network sharing.");
    dialog->requested_at = lv_tick_get();
}

static void close_sharing(lv_event_t *event)
{
    writeros_ui_close_modal(lv_event_get_user_data(event));
}

static void delete_sharing(lv_event_t *event)
{
    sharing_dialog *dialog = lv_event_get_user_data(event);
    if(dialog->timer != NULL) lv_timer_delete(dialog->timer);
    free(dialog);
}

/* M15-01: The dialog sends fixed commands to the existing privileged broker. */
void writeros_ui_sharing_dialog(writeros_ui *ui)
{
    sharing_dialog *dialog = calloc(1U, sizeof(*dialog));
    if(dialog == NULL) return;
    dialog->ui = ui;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Network sharing");
    lv_obj_add_event_cb(panel, delete_sharing, LV_EVENT_DELETE, dialog);
    dialog->label = lv_label_create(panel);
    lv_obj_set_width(dialog->label, LV_PCT(100));
    lv_label_set_long_mode(dialog->label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_t *hint = lv_label_create(panel);
    lv_obj_set_width(hint, LV_PCT(100));
    lv_label_set_text(hint, "Books and Exports are read-only. Copy files into Incoming, then use Book → Import book.");
    dialog->toggle = writeros_ui_modal_button(panel, "Start sharing");
    writeros_style_primary(dialog->toggle);
    lv_obj_add_event_cb(dialog->toggle, toggle_sharing, LV_EVENT_CLICKED, dialog);
    lv_group_add_obj(ui->overlay_group, dialog->toggle);
    lv_obj_t *close = writeros_ui_modal_button(panel, "Close");
    lv_obj_add_event_cb(close, close_sharing, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, close);
    lv_group_focus_obj(close);
    read_sharing_status(dialog);
    dialog->timer = lv_timer_create(poll_sharing, 250U, dialog);
}

typedef struct {
    writeros_ui *ui;
    lv_obj_t *name;
    lv_obj_t *password;
    lv_obj_t *status;
    lv_timer_t *timer;
} wifi_dialog;

static void read_wifi(char name[40], char message[256])
{
    name[0] = '\0';
    (void)snprintf(message, 256U, "Wi-Fi status is unavailable.");
    FILE *state = fopen("/run/writeros-network/wifi", "rb");
    if(state == NULL) return;
    char enabled[8];
    if(fgets(enabled, sizeof(enabled), state) != NULL && fgets(name, 40, state) != NULL) {
        name[strcspn(name, "\r\n")] = '\0';
        if(fgets(message, 256, state) == NULL) (void)snprintf(message, 256U, "Wi-Fi status is unavailable.");
    }
    (void)fclose(state);
}

static void wifi_poll(lv_timer_t *timer)
{
    wifi_dialog *dialog = lv_timer_get_user_data(timer);
    char name[40], message[256];
    read_wifi(name, message);
    if(strcmp(lv_label_get_text(dialog->status), message) != 0) lv_label_set_text(dialog->status, message);
}

static void wifi_apply(lv_event_t *event)
{
    wifi_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui *ui = dialog->ui;
    bool disable = lv_obj_get_user_data(lv_event_get_current_target_obj(event)) != NULL;
    const char *name = lv_textarea_get_text(dialog->name);
    const char *password = lv_textarea_get_text(dialog->password);
    char saved[40], message[256];
    read_wifi(saved, message);
    char request = disable ? 'D' : (*password == '\0' && strcmp(saved, name) == 0) ? 'E' : 'C';
    if(ui->network_request(request, name, password)) {
        writeros_ui_close_modal(ui);
        writeros_ui_status(ui, disable ? "Wi-Fi disabled" : "Wi-Fi settings saved. Connecting...", false);
    }
    else {
        writeros_ui_status(ui, "Could not apply Wi-Fi settings. Use a network name and an 8–63 character password.", true);
    }
}

static void delete_wifi(lv_event_t *event)
{
    wifi_dialog *dialog = lv_event_get_user_data(event);
    if(dialog->timer != NULL) lv_timer_delete(dialog->timer);
    free(dialog);
}

static lv_obj_t *wifi_field(writeros_ui *ui, lv_obj_t *panel, const char *label, bool secret)
{
    lv_obj_t *caption = lv_label_create(panel);
    lv_label_set_text(caption, label);
    lv_obj_t *field = lv_textarea_create(panel);
    lv_obj_set_width(field, LV_PCT(100));
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_max_length(field, secret ? 63U : 32U);
    lv_textarea_set_password_mode(field, secret);
    if(secret) lv_textarea_set_password_show_time(field, 0);
    lv_group_add_obj(ui->overlay_group, field);
    return field;
}

void writeros_ui_wifi_dialog(writeros_ui *ui)
{
    wifi_dialog *dialog = calloc(1U, sizeof(*dialog));
    if(dialog == NULL) return;
    dialog->ui = ui;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Wi-Fi settings");
    lv_obj_add_event_cb(panel, delete_wifi, LV_EVENT_DELETE, dialog);
    dialog->status = lv_label_create(panel);
    lv_obj_set_width(dialog->status, LV_PCT(100));
    char name[40], message[256];
    read_wifi(name, message);
    lv_label_set_text(dialog->status, message);
    dialog->name = wifi_field(ui, panel, "Network name (SSID)", false);
    lv_textarea_set_text(dialog->name, name);
    dialog->password = wifi_field(ui, panel, "Password", true);
    lv_textarea_set_placeholder_text(dialog->password, "Blank keeps the password for the saved network");
    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(row, 6, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_t *connect = writeros_ui_modal_button(row, "Save and connect");
    writeros_style_primary(connect);
    lv_obj_add_event_cb(connect, wifi_apply, LV_EVENT_CLICKED, dialog);
    lv_group_add_obj(ui->overlay_group, connect);
    lv_obj_t *disable = writeros_ui_modal_button(row, "Disable Wi-Fi");
    lv_obj_set_user_data(disable, dialog);
    lv_obj_add_event_cb(disable, wifi_apply, LV_EVENT_CLICKED, dialog);
    lv_group_add_obj(ui->overlay_group, disable);
    lv_obj_t *close = writeros_ui_modal_button(row, "Close");
    lv_obj_add_event_cb(close, close_sharing, LV_EVENT_CLICKED, ui);
    lv_group_add_obj(ui->overlay_group, close);
    lv_group_focus_obj(dialog->name);
    dialog->timer = lv_timer_create(wifi_poll, 500U, dialog);
}

static void icon_line(lv_obj_t *icon, const lv_point_precise_t *points, uint32_t count)
{
    lv_obj_t *line = lv_line_create(icon);
    lv_line_set_points(line, points, count);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
}

static lv_obj_t *connection_icon(lv_obj_t *parent, bool wifi)
{
    static const lv_point_precise_t wifi_outer[] = {{1, 7}, {5, 4}, {10, 3}, {15, 4}, {19, 7}};
    static const lv_point_precise_t wifi_inner[] = {{4, 11}, {7, 9}, {10, 8}, {13, 9}, {16, 11}};
    static const lv_point_precise_t wifi_dot[] = {{9, 15}, {11, 15}};
    static const lv_point_precise_t wired_port[] = {{2, 4}, {18, 4}, {18, 12}, {14, 12},
                                                   {14, 16}, {6, 16}, {6, 12}, {2, 12}, {2, 4}};
    static const lv_point_precise_t wired_pins[] = {{6, 8}, {14, 8}};
    lv_obj_t *icon = lv_obj_create(parent);
    lv_obj_remove_style_all(icon);
    lv_obj_set_size(icon, 21, 20);
    lv_obj_set_scrollable(icon, false);
    if(wifi) {
        icon_line(icon, wifi_outer, 5);
        icon_line(icon, wifi_inner, 5);
        icon_line(icon, wifi_dot, 2);
    }
    else {
        icon_line(icon, wired_port, 9);
        icon_line(icon, wired_pins, 2);
    }
    return icon;
}

static void colour_icon(const writeros_ui *ui, lv_obj_t *icon, bool online)
{
    bool dark = lv_color_brightness(lv_color_hex(ui->colours.rgb[WRITEROS_MENU_BACKGROUND])) < 110U;
    lv_color_t colour = lv_color_hex(online ? (dark ? 0x9bdfa9 : 0x207046) : (dark ? 0xa5adb6 : 0x6d726d));
    for(uint32_t item = 0U; item < lv_obj_get_child_count(icon); ++item) {
        lv_obj_t *line = lv_obj_get_child(icon, (int32_t)item);
        if(!lv_color_eq(lv_obj_get_style_line_color(line, 0), colour)) lv_obj_set_style_line_color(line, colour, 0);
    }
}

static void network_poll(lv_timer_t *timer)
{
    writeros_ui *ui = lv_timer_get_user_data(timer);
    char links[8] = "";
    FILE *file = fopen("/run/writeros-network/links", "rb");
    if(file != NULL) {
        if(fgets(links, sizeof(links), file) == NULL) links[0] = '\0';
        (void)fclose(file);
    }
    colour_icon(ui, ui->wired_icon, links[0] == '1');
    colour_icon(ui, ui->wifi_icon, links[1] == '1');
}

void writeros_ui_enable_network(writeros_ui *ui, writeros_network_fn request, bool internal)
{
    ui->network_request = request;
    ui->internal_sharing = internal;
    ui->wired_icon = connection_icon(ui->top_bar, false);
    ui->wifi_icon = connection_icon(ui->top_bar, true);
    colour_icon(ui, ui->wired_icon, false);
    colour_icon(ui, ui->wifi_icon, false);
    ui->network_timer = lv_timer_create(network_poll, 700U, ui);
}
