#ifndef WRITEROS_SETTINGS_H
#define WRITEROS_SETTINGS_H

#include "writeros/projects.h"

typedef enum {
    WRITEROS_FONT_DEJAVU = 0,
    WRITEROS_FONT_LITERATA,
    WRITEROS_FONT_SOURCE_SERIF,
    WRITEROS_FONT_COUNT
} writeros_font_family;

enum { WRITEROS_TIMER_MAX_MINUTES = 999, WRITEROS_FONT_MIN_SIZE = 12, WRITEROS_FONT_MAX_SIZE = 36 };

typedef struct {
    char active_book[WRITEROS_BOOK_FOLDER];
    bool library_open;
    uint32_t focus_minutes;
    uint32_t break_minutes;
    writeros_font_family font;
    uint32_t font_size;
    uint32_t shell_shortcut;
} writeros_settings;

void writeros_settings_defaults(writeros_settings *settings);
int writeros_settings_load(const char *data, bool migrate, writeros_settings *settings, writeros_error *error);
int writeros_settings_save(const char *data, const writeros_settings *settings, writeros_error *error);

#endif
