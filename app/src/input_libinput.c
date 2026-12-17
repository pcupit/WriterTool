#include "writeros/platform.h"

#include <lvgl/lvgl.h>
#include <libinput.h>
#include <libudev.h>
#include <linux/input-event-codes.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    uint32_t code;
    uint32_t key;
    lv_indev_state_t state;
} keyboard_event;

typedef struct {
    struct udev *udev;
    struct libinput *libinput;
    lv_display_t *display;
    lv_indev_t *pointer;
    lv_indev_t *keyboard;
    lv_obj_t *cursor;
    lv_timer_t *repeat;
    uint32_t repeat_code;
    lv_point_t point;
    double x;
    double y;
    double scroll;
    lv_indev_state_t pointer_state;
    keyboard_event key_event;
    uint32_t modifiers;
    bool caps_lock;
    writeros_key_callback callback;
    writeros_context_callback context_callback;
    void *callback_context;
    unsigned int pointers;
} input_state;

static input_state input;

static int open_restricted(const char *path, int flags, void *user_data)
{
    int descriptor;
    (void)user_data;
    do descriptor = open(path, flags | O_CLOEXEC | O_NONBLOCK);
    while(descriptor < 0 && errno == EINTR);
    return descriptor < 0 ? -errno : descriptor;
}

static void close_restricted(int descriptor, void *user_data)
{
    (void)user_data;
    (void)close(descriptor);
}

static const struct libinput_interface interface = {
    .open_restricted = open_restricted,
    .close_restricted = close_restricted
};

static void pointer_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point = input.point;
    data->state = input.pointer_state;
}

static void keyboard_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->key = input.key_event.key;
    data->state = input.key_event.state;
}

static void send_key(uint32_t key, bool pressed)
{
    if(key == 0U) return;
    input.key_event.key = key;
    input.key_event.state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    lv_indev_read(input.keyboard);
}

static void release_key(void)
{
    if(input.key_event.state == LV_INDEV_STATE_PRESSED) send_key(input.key_event.key, false);
}

static writeros_key map_writeros_key(uint32_t code)
{
    switch(code) {
        case KEY_TAB: return WRITEROS_KEY_TAB;
        case KEY_ENTER: case KEY_KPENTER: return WRITEROS_KEY_ENTER;
        case KEY_ESC: return WRITEROS_KEY_ESCAPE;
        case KEY_SPACE: return WRITEROS_KEY_SPACE;
        case KEY_UP: return WRITEROS_KEY_UP;
        case KEY_DOWN: return WRITEROS_KEY_DOWN;
        case KEY_LEFT: return WRITEROS_KEY_LEFT;
        case KEY_RIGHT: return WRITEROS_KEY_RIGHT;
        case KEY_HOME: return WRITEROS_KEY_HOME;
        case KEY_END: return WRITEROS_KEY_END;
        case KEY_PAGEUP: return WRITEROS_KEY_PAGE_UP;
        case KEY_PAGEDOWN: return WRITEROS_KEY_PAGE_DOWN;
        case KEY_DELETE: return WRITEROS_KEY_DELETE;
        case KEY_F2: return WRITEROS_KEY_F2;
        case KEY_S: return WRITEROS_KEY_S;
        case KEY_R: return WRITEROS_KEY_R;
        case KEY_Q: return WRITEROS_KEY_Q;
        case KEY_C: return WRITEROS_KEY_C;
        case KEY_P: return WRITEROS_KEY_P;
        case KEY_A: return WRITEROS_KEY_A;
        case KEY_V: return WRITEROS_KEY_V;
        case KEY_X: return WRITEROS_KEY_X;
        case KEY_Z: return WRITEROS_KEY_Z;
        case KEY_Y: return WRITEROS_KEY_Y;
        case KEY_U: return WRITEROS_KEY_U;
        case KEY_M: return WRITEROS_KEY_M;
        case KEY_BACKSPACE: return WRITEROS_KEY_BACKSPACE;
        case KEY_F4: return WRITEROS_KEY_F4;
        case KEY_F5: return WRITEROS_KEY_F5;
        case KEY_F6: return WRITEROS_KEY_F6;
        case KEY_F8: return WRITEROS_KEY_F8;
        case KEY_F9: return WRITEROS_KEY_F9;
        case KEY_F11: return WRITEROS_KEY_F11;
        case KEY_F12: return WRITEROS_KEY_F12;
        case KEY_O: return WRITEROS_KEY_O;
        case KEY_N: return WRITEROS_KEY_N;
        case KEY_F: return WRITEROS_KEY_F;
        case KEY_W: return WRITEROS_KEY_W;
        case KEY_MENU: case KEY_COMPOSE: return WRITEROS_KEY_CONTEXT;
        case KEY_F10: return WRITEROS_KEY_F10;
        case KEY_POWER: return WRITEROS_KEY_POWER;
        case KEY_LEFTALT: case KEY_RIGHTALT: return WRITEROS_KEY_ALT;
        default: return WRITEROS_KEY_NONE;
    }
}

static uint32_t map_lvgl_key(writeros_key key)
{
    switch(key) {
        case WRITEROS_KEY_TAB: return (input.modifiers & WRITEROS_MOD_SHIFT) != 0U ? LV_KEY_PREV : LV_KEY_NEXT;
        case WRITEROS_KEY_ENTER: return LV_KEY_ENTER;
        case WRITEROS_KEY_ESCAPE: return LV_KEY_ESC;
        case WRITEROS_KEY_SPACE: return (uint32_t)' ';
        case WRITEROS_KEY_UP: return LV_KEY_UP;
        case WRITEROS_KEY_DOWN: return LV_KEY_DOWN;
        case WRITEROS_KEY_LEFT: return LV_KEY_LEFT;
        case WRITEROS_KEY_RIGHT: return LV_KEY_RIGHT;
        case WRITEROS_KEY_HOME: return LV_KEY_HOME;
        case WRITEROS_KEY_END: return LV_KEY_END;
        case WRITEROS_KEY_DELETE: return LV_KEY_DEL;
        default: return 0U;
    }
}

static uint32_t map_text_key(uint32_t code)
{
    bool shift = (input.modifiers & WRITEROS_MOD_SHIFT) != 0U;
    bool upper = shift != input.caps_lock;
    switch(code) {
        case KEY_A: return (uint32_t)(upper ? 'A' : 'a');
        case KEY_B: return (uint32_t)(upper ? 'B' : 'b');
        case KEY_C: return (uint32_t)(upper ? 'C' : 'c');
        case KEY_D: return (uint32_t)(upper ? 'D' : 'd');
        case KEY_E: return (uint32_t)(upper ? 'E' : 'e');
        case KEY_F: return (uint32_t)(upper ? 'F' : 'f');
        case KEY_G: return (uint32_t)(upper ? 'G' : 'g');
        case KEY_H: return (uint32_t)(upper ? 'H' : 'h');
        case KEY_I: return (uint32_t)(upper ? 'I' : 'i');
        case KEY_J: return (uint32_t)(upper ? 'J' : 'j');
        case KEY_K: return (uint32_t)(upper ? 'K' : 'k');
        case KEY_L: return (uint32_t)(upper ? 'L' : 'l');
        case KEY_M: return (uint32_t)(upper ? 'M' : 'm');
        case KEY_N: return (uint32_t)(upper ? 'N' : 'n');
        case KEY_O: return (uint32_t)(upper ? 'O' : 'o');
        case KEY_P: return (uint32_t)(upper ? 'P' : 'p');
        case KEY_Q: return (uint32_t)(upper ? 'Q' : 'q');
        case KEY_R: return (uint32_t)(upper ? 'R' : 'r');
        case KEY_S: return (uint32_t)(upper ? 'S' : 's');
        case KEY_T: return (uint32_t)(upper ? 'T' : 't');
        case KEY_U: return (uint32_t)(upper ? 'U' : 'u');
        case KEY_V: return (uint32_t)(upper ? 'V' : 'v');
        case KEY_W: return (uint32_t)(upper ? 'W' : 'w');
        case KEY_X: return (uint32_t)(upper ? 'X' : 'x');
        case KEY_Y: return (uint32_t)(upper ? 'Y' : 'y');
        case KEY_Z: return (uint32_t)(upper ? 'Z' : 'z');
        case KEY_1: return (uint32_t)(shift ? '!' : '1');
        case KEY_2: return (uint32_t)(shift ? '@' : '2');
        case KEY_3: return (uint32_t)(shift ? '#' : '3');
        case KEY_4: return (uint32_t)(shift ? '$' : '4');
        case KEY_5: return (uint32_t)(shift ? '%' : '5');
        case KEY_6: return (uint32_t)(shift ? '^' : '6');
        case KEY_7: return (uint32_t)(shift ? '&' : '7');
        case KEY_8: return (uint32_t)(shift ? '*' : '8');
        case KEY_9: return (uint32_t)(shift ? '(' : '9');
        case KEY_0: return (uint32_t)(shift ? ')' : '0');
        case KEY_MINUS: return (uint32_t)(shift ? '_' : '-');
        case KEY_EQUAL: return (uint32_t)(shift ? '+' : '=');
        case KEY_LEFTBRACE: return (uint32_t)(shift ? '{' : '[');
        case KEY_RIGHTBRACE: return (uint32_t)(shift ? '}' : ']');
        case KEY_BACKSLASH: return (uint32_t)(shift ? '|' : '\\');
        case KEY_SEMICOLON: return (uint32_t)(shift ? ':' : ';');
        case KEY_APOSTROPHE: return (uint32_t)(shift ? '"' : '\'');
        case KEY_GRAVE: return (uint32_t)(shift ? '~' : '`');
        case KEY_COMMA: return (uint32_t)(shift ? '<' : ',');
        case KEY_DOT: return (uint32_t)(shift ? '>' : '.');
        case KEY_SLASH: return (uint32_t)(shift ? '?' : '/');
        case KEY_SPACE: return (uint32_t)' ';
        case KEY_BACKSPACE: return LV_KEY_BACKSPACE;
        default: return 0U;
    }
}

static void update_modifier(uint32_t code, bool pressed)
{
    uint32_t flag = 0U;
    if(code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT) flag = WRITEROS_MOD_SHIFT;
    else if(code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL) flag = WRITEROS_MOD_CTRL;
    else if(code == KEY_LEFTALT || code == KEY_RIGHTALT) flag = WRITEROS_MOD_ALT;
    if(flag == 0U) return;
    if(pressed) input.modifiers |= flag;
    else input.modifiers &= ~flag;
}

static void dispatch_key_press(uint32_t code)
{
    writeros_key key = map_writeros_key(code);
    uint32_t lvgl_key = map_lvgl_key(key);
    if(lvgl_key == 0U && (input.modifiers & (WRITEROS_MOD_CTRL | WRITEROS_MOD_ALT)) == 0U) {
        lvgl_key = map_text_key(code);
    }
    if(key == WRITEROS_KEY_NONE && lvgl_key == 0U) return;
    /* LVGL keypad input tracks one held key, including across focus changes. */
    release_key();
    if(input.callback != NULL && key != WRITEROS_KEY_NONE &&
       input.callback(key, true, input.modifiers, input.callback_context)) return;
    input.key_event.code = code;
    send_key(lvgl_key, true);
}

static void stop_repeat(void)
{
    input.repeat_code = 0U;
    if(input.repeat != NULL) lv_timer_pause(input.repeat);
}

static void repeat_press(lv_timer_t *timer)
{
    if((input.modifiers & (WRITEROS_MOD_CTRL | WRITEROS_MOD_ALT)) != 0U) {
        stop_repeat();
        return;
    }
    lv_timer_set_period(timer, 36);
    dispatch_key_press(input.repeat_code);
}

static bool key_repeats(uint32_t code)
{
    writeros_key key = map_writeros_key(code);
    return map_text_key(code) != 0U || key == WRITEROS_KEY_DELETE ||
           (key >= WRITEROS_KEY_UP && key <= WRITEROS_KEY_PAGE_DOWN);
}

static void clamp_pointer(void)
{
    int32_t width = lv_display_get_horizontal_resolution(input.display);
    int32_t height = lv_display_get_vertical_resolution(input.display);
    if(input.x < 0.0) input.x = 0.0;
    if(input.y < 0.0) input.y = 0.0;
    if(input.x >= width) input.x = width - 1;
    if(input.y >= height) input.y = height - 1;
    input.point.x = (int32_t)input.x;
    input.point.y = (int32_t)input.y;
}

static void scroll_under_pointer(int32_t pixels)
{
    lv_point_t point = input.point;
    lv_obj_t *object = lv_indev_search_obj(lv_display_get_layer_top(input.display), &point);
    if(object == NULL) object = lv_indev_search_obj(lv_display_get_screen_active(input.display), &point);
    for(; object != NULL; object = lv_obj_get_parent(object)) {
        if(lv_obj_is_scrollable(object) && (lv_obj_get_scroll_dir(object) & LV_DIR_VER) != 0 &&
           ((pixels < 0 && lv_obj_get_scroll_top(object) > 0) ||
            (pixels > 0 && lv_obj_get_scroll_bottom(object) > 0))) {
            lv_obj_scroll_by_bounded(object, 0, -pixels, LV_ANIM_OFF);
            return;
        }
    }
}

static void handle_device_event(struct libinput_event *event, bool added)
{
    struct libinput_device *device = libinput_event_get_device(event);
    bool pointer = libinput_device_has_capability(device, LIBINPUT_DEVICE_CAP_POINTER) != 0 ||
                   libinput_device_has_capability(device, LIBINPUT_DEVICE_CAP_TOUCH) != 0;
    bool keyboard = libinput_device_has_capability(device, LIBINPUT_DEVICE_CAP_KEYBOARD) != 0;
    if(added) {
        if(pointer) {
            ++input.pointers;
            lv_obj_set_hidden(input.cursor, false);
        }
        if(libinput_device_config_tap_get_finger_count(device) > 0) {
            (void)libinput_device_config_tap_set_enabled(device, LIBINPUT_CONFIG_TAP_ENABLED);
        }
        (void)fprintf(stderr, "writeros: input added: %s%s%s\n", libinput_device_get_name(device),
                      pointer ? " pointer" : "", keyboard ? " keyboard" : "");
    }
    else {
        if(keyboard) {
            stop_repeat();
            release_key();
        }
        if(pointer && input.pointers > 0U && --input.pointers == 0U) {
            input.pointer_state = LV_INDEV_STATE_RELEASED;
            lv_indev_read(input.pointer);
            lv_obj_set_hidden(input.cursor, true);
        }
        (void)fprintf(stderr, "writeros: input removed: %s\n", libinput_device_get_name(device));
    }
}

static void handle_event(struct libinput_event *event)
{
    enum libinput_event_type type = libinput_event_get_type(event);
    int32_t width = lv_display_get_horizontal_resolution(input.display);
    int32_t height = lv_display_get_vertical_resolution(input.display);
    switch(type) {
        case LIBINPUT_EVENT_DEVICE_ADDED:
            handle_device_event(event, true);
            break;
        case LIBINPUT_EVENT_DEVICE_REMOVED:
            handle_device_event(event, false);
            break;
        case LIBINPUT_EVENT_POINTER_MOTION: {
            struct libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
            input.x += libinput_event_pointer_get_dx(pointer);
            input.y += libinput_event_pointer_get_dy(pointer);
            clamp_pointer();
            lv_indev_read(input.pointer);
            break;
        }
        case LIBINPUT_EVENT_POINTER_MOTION_ABSOLUTE: {
            struct libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
            input.x = libinput_event_pointer_get_absolute_x_transformed(pointer, (uint32_t)width);
            input.y = libinput_event_pointer_get_absolute_y_transformed(pointer, (uint32_t)height);
            clamp_pointer();
            lv_indev_read(input.pointer);
            break;
        }
        case LIBINPUT_EVENT_POINTER_SCROLL_WHEEL:
        case LIBINPUT_EVENT_POINTER_SCROLL_FINGER:
        case LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS: {
            struct libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
            enum libinput_pointer_axis axis = LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL;
            int32_t pixels;
            if(!libinput_event_pointer_has_axis(pointer, axis)) break;
            input.scroll += type == LIBINPUT_EVENT_POINTER_SCROLL_WHEEL ?
                            libinput_event_pointer_get_scroll_value_v120(pointer, axis) * 0.4 :
                            libinput_event_pointer_get_scroll_value(pointer, axis);
            if(input.scroll < -480.0) input.scroll = -480.0;
            if(input.scroll > 480.0) input.scroll = 480.0;
            pixels = (int32_t)input.scroll;
            if(pixels != 0) {
                input.scroll -= pixels;
                scroll_under_pointer(pixels);
            }
            break;
        }
        case LIBINPUT_EVENT_POINTER_BUTTON: {
            struct libinput_event_pointer *pointer = libinput_event_get_pointer_event(event);
            uint32_t button = libinput_event_pointer_get_button(pointer);
            bool pressed = libinput_event_pointer_get_button_state(pointer) == LIBINPUT_BUTTON_STATE_PRESSED;
            if(button == BTN_LEFT) {
                input.pointer_state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
                lv_indev_read(input.pointer);
            }
            else if(button == BTN_RIGHT && pressed && input.context_callback != NULL) {
                input.context_callback(input.point.x, input.point.y, input.callback_context);
            }
            break;
        }
        case LIBINPUT_EVENT_TOUCH_DOWN:
        case LIBINPUT_EVENT_TOUCH_MOTION: {
            struct libinput_event_touch *touch = libinput_event_get_touch_event(event);
            input.x = libinput_event_touch_get_x_transformed(touch, (uint32_t)width);
            input.y = libinput_event_touch_get_y_transformed(touch, (uint32_t)height);
            input.pointer_state = LV_INDEV_STATE_PRESSED;
            clamp_pointer();
            lv_indev_read(input.pointer);
            break;
        }
        case LIBINPUT_EVENT_TOUCH_UP:
        case LIBINPUT_EVENT_TOUCH_CANCEL:
            input.pointer_state = LV_INDEV_STATE_RELEASED;
            lv_indev_read(input.pointer);
            break;
        case LIBINPUT_EVENT_KEYBOARD_KEY: {
            struct libinput_event_keyboard *keyboard = libinput_event_get_keyboard_event(event);
            uint32_t code = libinput_event_keyboard_get_key(keyboard);
            bool pressed = libinput_event_keyboard_get_key_state(keyboard) == LIBINPUT_KEY_STATE_PRESSED;
            uint32_t seat_count = libinput_event_keyboard_get_seat_key_count(keyboard);
            if(seat_count != (pressed ? 1U : 0U)) break;
            update_modifier(code, pressed);
            if(input.callback != NULL && (code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL ||
               code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT || code == KEY_LEFTALT || code == KEY_RIGHTALT)) {
                (void)input.callback(WRITEROS_KEY_NONE, pressed, input.modifiers, input.callback_context);
            }
            if(code == KEY_CAPSLOCK && pressed) input.caps_lock = !input.caps_lock;
            if(!pressed) {
                if(input.repeat_code == code) stop_repeat();
                if(input.key_event.code == code) release_key();
                break;
            }
            if(map_writeros_key(code) == WRITEROS_KEY_NONE && map_text_key(code) == 0U) break;
            stop_repeat();
            dispatch_key_press(code);
            if(input.repeat != NULL && key_repeats(code) && (input.modifiers & (WRITEROS_MOD_CTRL | WRITEROS_MOD_ALT)) == 0U) {
                input.repeat_code = code;
                lv_timer_set_period(input.repeat, 420);
                lv_timer_reset(input.repeat);
                lv_timer_resume(input.repeat);
            }
            break;
        }
        default:
            break;
    }
}

int writeros_input_create(lv_display_t *display,
                          writeros_key_callback callback,
                          writeros_context_callback context_callback,
                          void *context,
                          lv_indev_t **pointer,
                          lv_indev_t **keyboard)
{
    memset(&input, 0, sizeof(input));
    input.display = display;
    input.callback = callback;
    input.context_callback = context_callback;
    input.callback_context = context;
    input.x = lv_display_get_horizontal_resolution(display) / 2;
    input.y = lv_display_get_vertical_resolution(display) / 2;
    clamp_pointer();
    input.pointer_state = LV_INDEV_STATE_RELEASED;
    input.udev = udev_new();
    if(input.udev == NULL) return -1;
    input.libinput = libinput_udev_create_context(&interface, NULL, input.udev);
    if(input.libinput == NULL || libinput_udev_assign_seat(input.libinput, "seat0") != 0) {
        writeros_input_destroy();
        return -1;
    }
    input.pointer = lv_indev_create();
    input.keyboard = lv_indev_create();
    if(input.pointer == NULL || input.keyboard == NULL) {
        writeros_input_destroy();
        return -1;
    }
    lv_indev_set_type(input.pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input.pointer, pointer_read);
    lv_indev_set_mode(input.pointer, LV_INDEV_MODE_EVENT);
    lv_indev_set_type(input.keyboard, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(input.keyboard, keyboard_read);
    lv_indev_set_mode(input.keyboard, LV_INDEV_MODE_EVENT);
    input.repeat = lv_timer_create(repeat_press, 420, NULL);
    stop_repeat();
    static const lv_point_precise_t arrow[] = {{0, 0}, {12, 9}, {6, 10}, {3, 15}, {0, 0}};
    input.cursor = lv_line_create(lv_layer_sys());
    lv_line_set_points(input.cursor, arrow, (uint32_t)(sizeof(arrow) / sizeof(arrow[0])));
    lv_obj_set_style_line_color(input.cursor, lv_color_hex(0x111111), 0);
    lv_obj_set_style_line_width(input.cursor, 2, 0);
    lv_obj_set_hidden(input.cursor, true);
    lv_indev_set_cursor(input.pointer, input.cursor);
    if(libinput_dispatch(input.libinput) == 0) {
        struct libinput_event *event;
        while((event = libinput_get_event(input.libinput)) != NULL) {
            handle_event(event);
            libinput_event_destroy(event);
        }
    }
    if(pointer != NULL) *pointer = input.pointer;
    if(keyboard != NULL) *keyboard = input.keyboard;
    return 0;
}

int writeros_input_fd(void)
{
    return input.libinput != NULL ? libinput_get_fd(input.libinput) : -1;
}

bool writeros_input_has_pointer(void)
{
    return input.pointers != 0U;
}

void writeros_input_dispatch(void)
{
    struct libinput_event *event;
    if(input.libinput == NULL || libinput_dispatch(input.libinput) != 0) return;
    while((event = libinput_get_event(input.libinput)) != NULL) {
        handle_event(event);
        libinput_event_destroy(event);
    }
}

void writeros_input_destroy(void)
{
    if(input.repeat != NULL) lv_timer_delete(input.repeat);
    if(input.pointer != NULL) lv_indev_delete(input.pointer);
    if(input.keyboard != NULL) lv_indev_delete(input.keyboard);
    if(input.libinput != NULL) libinput_unref(input.libinput);
    if(input.udev != NULL) udev_unref(input.udev);
    memset(&input, 0, sizeof(input));
}

void writeros_input_suspend(void)
{
    if(input.libinput == NULL) return;
    stop_repeat();
    input.key_event.state = LV_INDEV_STATE_RELEASED;
    input.pointer_state = LV_INDEV_STATE_RELEASED;
    input.modifiers = 0U;
    if(input.callback != NULL) (void)input.callback(WRITEROS_KEY_NONE, false, 0U, input.callback_context);
    input.scroll = 0.0;
    lv_indev_reset(input.pointer, NULL);
    lv_indev_reset(input.keyboard, NULL);
    libinput_suspend(input.libinput);
    struct libinput_event *event;
    while((event = libinput_get_event(input.libinput)) != NULL) libinput_event_destroy(event);
    input.pointers = 0U;
    lv_obj_set_hidden(input.cursor, true);
}

bool writeros_input_resume(void)
{
    if(input.libinput == NULL) return false;
    if(libinput_resume(input.libinput) != 0) return false;
    writeros_input_dispatch();
    return true;
}

