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
enum { WRITEROS_SPLASH_DEFAULT_SECONDS = 10, WRITEROS_SPLASH_MIN_SECONDS = 1, WRITEROS_SPLASH_MAX_SECONDS = 60 };

enum {
    WRITEROS_MENU_BACKGROUND, WRITEROS_MENU_TEXT,
    WRITEROS_ORGANIZER_BACKGROUND, WRITEROS_ORGANIZER_TEXT,
    WRITEROS_EDITOR_BACKGROUND, WRITEROS_EDITOR_TEXT,
    WRITEROS_COLOUR_COUNT
};

typedef struct {
    uint32_t rgb[WRITEROS_COLOUR_COUNT];
} writeros_colours;

enum { WRITEROS_BUILTIN_PRESETS = 3, WRITEROS_CUSTOM_PRESETS = 16, WRITEROS_PRESET_NAME = 41 };

typedef struct {
    char name[WRITEROS_PRESET_NAME];
    writeros_colours colours;
} writeros_colour_preset;

typedef struct {
    char active_book[WRITEROS_BOOK_FOLDER];
    bool library_open;
    uint32_t focus_minutes;
    uint32_t break_minutes;
    writeros_font_family font;
    uint32_t font_size;
    uint32_t shell_shortcut;
    uint32_t splash_seconds;
    writeros_colours colours;
    size_t colour_preset;
    writeros_colours builtin_colours[WRITEROS_BUILTIN_PRESETS];
    writeros_colour_preset custom_presets[WRITEROS_CUSTOM_PRESETS];
    size_t custom_preset_count;
} writeros_settings;

bool writeros_colour_parse(const char *text, uint32_t *rgb);
const writeros_colour_preset *writeros_builtin_preset(size_t index);
const char *writeros_preset_name(const writeros_settings *settings, size_t index);
size_t writeros_find_preset(const writeros_settings *settings, const char *name);
bool writeros_valid_preset_name(const char *name);
void writeros_settings_defaults(writeros_settings *settings);
int writeros_settings_load(const char *data, bool migrate, writeros_settings *settings, writeros_error *error);
int writeros_settings_save(const char *data, const writeros_settings *settings, writeros_error *error);

#endif
