#ifndef WRITEROS_PLATFORM_H
#define WRITEROS_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct _lv_display_t lv_display_t;
typedef struct _lv_indev_t lv_indev_t;

typedef enum {
    WRITEROS_KEY_NONE = 0,
    WRITEROS_KEY_TAB,
    WRITEROS_KEY_ENTER,
    WRITEROS_KEY_ESCAPE,
    WRITEROS_KEY_SPACE,
    WRITEROS_KEY_UP,
    WRITEROS_KEY_DOWN,
    WRITEROS_KEY_LEFT,
    WRITEROS_KEY_RIGHT,
    WRITEROS_KEY_HOME,
    WRITEROS_KEY_END,
    WRITEROS_KEY_PAGE_UP,
    WRITEROS_KEY_PAGE_DOWN,
    WRITEROS_KEY_DELETE,
    WRITEROS_KEY_F2,
    WRITEROS_KEY_S,
    WRITEROS_KEY_R,
    WRITEROS_KEY_Q,
    WRITEROS_KEY_C,
    WRITEROS_KEY_P,
    WRITEROS_KEY_A,
    WRITEROS_KEY_V,
    WRITEROS_KEY_X,
    WRITEROS_KEY_Z,
    WRITEROS_KEY_Y,
    WRITEROS_KEY_U,
    WRITEROS_KEY_M,
    WRITEROS_KEY_BACKSPACE,
    WRITEROS_KEY_F4,
    WRITEROS_KEY_F5,
    WRITEROS_KEY_F6,
    WRITEROS_KEY_F8,
    WRITEROS_KEY_ALT,
    WRITEROS_KEY_O,
    WRITEROS_KEY_N,
    WRITEROS_KEY_F,
    WRITEROS_KEY_W,
    WRITEROS_KEY_CONTEXT,
    WRITEROS_KEY_F10,
    WRITEROS_KEY_F9,
    WRITEROS_KEY_F11,
    WRITEROS_KEY_F12,
    WRITEROS_KEY_POWER
} writeros_key;

enum {
    WRITEROS_MOD_SHIFT = 1U << 0,
    WRITEROS_MOD_CTRL = 1U << 1,
    WRITEROS_MOD_ALT = 1U << 2
};

typedef bool (*writeros_key_callback)(writeros_key key,
                                      bool pressed,
                                      uint32_t modifiers,
                                      void *context);
typedef void (*writeros_context_callback)(int32_t x, int32_t y, void *context);

lv_display_t *writeros_display_create(void);
bool writeros_display_suspend(lv_display_t *display);
bool writeros_display_resume(lv_display_t *display);
int writeros_input_create(lv_display_t *display,
                          writeros_key_callback callback,
                          writeros_context_callback context_callback,
                          void *context,
                          lv_indev_t **pointer,
                          lv_indev_t **keyboard);
int writeros_input_fd(void);
bool writeros_input_has_pointer(void);
void writeros_input_dispatch(void);
void writeros_input_suspend(void);
bool writeros_input_resume(void);
void writeros_input_destroy(void);
void writeros_power_battery(char *message, size_t size);
int writeros_power_brightness(int change);

#endif

