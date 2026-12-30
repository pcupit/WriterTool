#include "writeros/settings.h"
#include "core_internal.h"

#include <cJSON.h>
#include <stdlib.h>
#include <string.h>

static const char *const font_names[] = {"dejavu-sans", "literata", "source-serif-4"};
static const char *const colour_names[] = {
    "menuBackground", "menuText", "organizerBackground", "organizerText", "editorBackground", "editorText"
};
static const writeros_colour_preset builtin_presets[WRITEROS_BUILTIN_PRESETS] = {
    {"WriterOS defaults", {{0xebe8e1, 0x222522, 0xebe8e1, 0x222522, 0xffffff, 0x222522}}},
    {"Warm paper", {{0x402c21, 0xffe9ca, 0xedd6b7, 0x342117, 0xfff1d5, 0x32241a}}},
    {"Night", {{0x232738, 0xdde6ff, 0x282f40, 0xe1e9fa, 0x1c202b, 0xf0e9da}}}
};

const writeros_colour_preset *writeros_builtin_preset(size_t index)
{
    return index >= 1U && index <= WRITEROS_BUILTIN_PRESETS ? &builtin_presets[index - 1U] : NULL;
}

const char *writeros_preset_name(const writeros_settings *settings, size_t index)
{
    if(index == 0U) return "Current colours";
    const writeros_colour_preset *builtin = writeros_builtin_preset(index);
    if(builtin != NULL) return builtin->name;
    index -= WRITEROS_BUILTIN_PRESETS + 1U;
    return index < settings->custom_preset_count ? settings->custom_presets[index].name : NULL;
}

size_t writeros_find_preset(const writeros_settings *settings, const char *name)
{
    for(size_t index = 1U; index <= WRITEROS_BUILTIN_PRESETS + settings->custom_preset_count; ++index) {
        if(strcmp(name, writeros_preset_name(settings, index)) == 0) return index;
    }
    return 0U;
}

bool writeros_valid_preset_name(const char *name)
{
    size_t length = strlen(name);
    if(length == 0U || length >= WRITEROS_PRESET_NAME || name[0] == ' ' || name[length - 1U] == ' ' ||
       strcmp(name, "Current colours") == 0) return false;
    for(size_t index = 0U; index < length; ++index) {
        unsigned char character = (unsigned char)name[index];
        if(character < 32U || character == 127U) return false;
    }
    return true;
}

void writeros_settings_defaults(writeros_settings *settings)
{
    *settings = (writeros_settings){ .focus_minutes = 25U, .break_minutes = 5U,
                                    .font = WRITEROS_FONT_DEJAVU, .font_size = 18U, .shell_shortcut = 12U,
                                    .splash_seconds = WRITEROS_SPLASH_DEFAULT_SECONDS,
                                    .colours = builtin_presets[0].colours };
    for(size_t index = 0U; index < WRITEROS_BUILTIN_PRESETS; ++index) {
        settings->builtin_colours[index] = builtin_presets[index].colours;
    }
}

bool writeros_colour_parse(const char *text, uint32_t *rgb)
{
    static const char digits[] = "0123456789abcdefABCDEF";
    if(*text == '#') ++text;
    if(strlen(text) != 6U) return false;
    uint32_t value = 0U;
    for(size_t index = 0U; index < 6U; ++index) {
        const char *digit = strchr(digits, text[index]);
        if(digit == NULL) return false;
        uint32_t nibble = (uint32_t)(digit - digits);
        value = (value << 4U) | (nibble >= 16U ? nibble - 6U : nibble);
    }
    *rgb = value;
    return true;
}

static void read_colours(const cJSON *object, writeros_colours *colours)
{
    for(size_t index = 0U; index < WRITEROS_COLOUR_COUNT; ++index) {
        const cJSON *colour = cJSON_GetObjectItemCaseSensitive(object, colour_names[index]);
        if(cJSON_IsString(colour)) (void)writeros_colour_parse(colour->valuestring, &colours->rgb[index]);
    }
}

static bool write_colours(cJSON *root, const char *key, const writeros_colours *colours)
{
    cJSON *object = cJSON_AddObjectToObject(root, key);
    if(object == NULL) return false;
    for(size_t index = 0U; index < WRITEROS_COLOUR_COUNT; ++index) {
        char hex[8];
        (void)snprintf(hex, sizeof(hex), "#%06x", (unsigned int)(colours->rgb[index] & 0xffffffU));
        if(cJSON_AddStringToObject(object, colour_names[index], hex) == NULL) return false;
    }
    return true;
}

static void read_presets(const cJSON *root, writeros_settings *settings)
{
    const cJSON *presets = cJSON_GetObjectItemCaseSensitive(root, "colourPresets");
    for(size_t index = 0U; index < WRITEROS_BUILTIN_PRESETS; ++index) {
        read_colours(cJSON_GetObjectItemCaseSensitive(presets, builtin_presets[index].name),
                     &settings->builtin_colours[index]);
    }
    const cJSON *custom = cJSON_GetObjectItemCaseSensitive(root, "customColourPresets");
    const cJSON *entry;
    if(cJSON_IsObject(custom)) {
        cJSON_ArrayForEach(entry, custom) {
            if(settings->custom_preset_count == WRITEROS_CUSTOM_PRESETS) break;
            if(!cJSON_IsObject(entry) || !writeros_valid_preset_name(entry->string) ||
               writeros_find_preset(settings, entry->string) != 0U) continue;
            writeros_colour_preset *preset = &settings->custom_presets[settings->custom_preset_count++];
            (void)snprintf(preset->name, sizeof(preset->name), "%s", entry->string);
            preset->colours = builtin_presets[0].colours;
            read_colours(entry, &preset->colours);
        }
    }
    const cJSON *selected = cJSON_GetObjectItemCaseSensitive(root, "colourPreset");
    if(cJSON_IsString(selected)) settings->colour_preset = writeros_find_preset(settings, selected->valuestring);
}

static bool write_presets(cJSON *root, const writeros_settings *settings)
{
    cJSON *builtin = cJSON_AddObjectToObject(root, "colourPresets");
    cJSON *custom = cJSON_AddObjectToObject(root, "customColourPresets");
    if(builtin == NULL || custom == NULL) return false;
    for(size_t index = 0U; index < WRITEROS_BUILTIN_PRESETS; ++index) {
        const writeros_colours *colours = &settings->builtin_colours[index];
        if(memcmp(colours->rgb, builtin_presets[index].colours.rgb, sizeof(colours->rgb)) != 0 &&
           !write_colours(builtin, builtin_presets[index].name, colours)) return false;
    }
    for(size_t index = 0U; index < settings->custom_preset_count; ++index) {
        const writeros_colour_preset *preset = &settings->custom_presets[index];
        if(!write_colours(custom, preset->name, &preset->colours)) return false;
    }
    const char *name = writeros_preset_name(settings, settings->colour_preset);
    return settings->colour_preset == 0U || name == NULL || cJSON_AddStringToObject(root, "colourPreset", name) != NULL;
}

static int settings_path(const char *data, const char *file, char path[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    int length = snprintf(path, WRITEROS_PROJECT_PATH, "%s/%s", data, file);
    if(length >= 0 && (size_t)length < WRITEROS_PROJECT_PATH) return 0;
    writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, data, 0, "Settings path is too long");
    return -1;
}

static uint32_t read_integer(const cJSON *root, const char *key, int minimum, int maximum, uint32_t fallback)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, key);
    if(cJSON_IsNumber(item) && item->valueint >= minimum && item->valueint <= maximum &&
       item->valuedouble == item->valueint) return (uint32_t)item->valueint;
    return fallback;
}

int writeros_settings_load(const char *data, bool migrate, writeros_settings *settings, writeros_error *error)
{
    char path[WRITEROS_PROJECT_PATH];
    char *bytes;
    size_t length;
    writeros_settings_defaults(settings);
    if(settings_path(data, "settings.json", path, error) != 0) return -1;
    if(writeros_file_read(path, 16384U, &bytes, &length, error) == 0) {
        cJSON *root = cJSON_ParseWithLengthOpts(bytes, length + 1U, NULL, true);
        free(bytes);
        const cJSON *active = cJSON_GetObjectItemCaseSensitive(root, "activeBook");
        settings->library_open = cJSON_IsNull(active);
        if(cJSON_IsString(active) && strlen(active->valuestring) < sizeof(settings->active_book)) {
            (void)snprintf(settings->active_book, sizeof(settings->active_book), "%s", active->valuestring);
        }
        settings->focus_minutes = read_integer(root, "focusMinutes", 1, WRITEROS_TIMER_MAX_MINUTES, settings->focus_minutes);
        settings->break_minutes = read_integer(root, "breakMinutes", 1, WRITEROS_TIMER_MAX_MINUTES, settings->break_minutes);
        settings->splash_seconds = read_integer(root, "splashSeconds", WRITEROS_SPLASH_MIN_SECONDS,
                                                WRITEROS_SPLASH_MAX_SECONDS, settings->splash_seconds);
        settings->font_size = read_integer(root, "editorFontSize", WRITEROS_FONT_MIN_SIZE, WRITEROS_FONT_MAX_SIZE, settings->font_size);
        uint32_t shortcut = read_integer(root, "shellShortcut", 9, 12, settings->shell_shortcut);
        if(shortcut != 10U) settings->shell_shortcut = shortcut;
        const cJSON *font = cJSON_GetObjectItemCaseSensitive(root, "editorFont");
        if(cJSON_IsString(font)) {
            for(size_t index = 0U; index < WRITEROS_FONT_COUNT; ++index) {
                if(strcmp(font->valuestring, font_names[index]) == 0) settings->font = (writeros_font_family)index;
            }
        }
        read_colours(cJSON_GetObjectItemCaseSensitive(root, "colours"), &settings->colours);
        read_presets(root, settings);
        cJSON_Delete(root);
        return 0;
    }
    if(error->code != WRITEROS_ERROR_NOT_FOUND) return -1;
    if(settings_path(data, ".active-book", path, error) != 0) return -1;
    if(writeros_file_read(path, WRITEROS_BOOK_FOLDER - 1U, &bytes, &length, error) == 0) {
        if(length == 7U && memcmp(bytes, "closed\n", 7U) == 0) settings->library_open = true;
        else memcpy(settings->active_book, bytes, length + 1U);
        free(bytes);
    }
    else if(error->code != WRITEROS_ERROR_NOT_FOUND) return -1;
    if(migrate) return writeros_settings_save(data, settings, error);
    writeros_error_clear(error);
    return 0;
}

int writeros_settings_save(const char *data, const writeros_settings *settings, writeros_error *error)
{
    char path[WRITEROS_PROJECT_PATH];
    if(settings_path(data, "settings.json", path, error) != 0) return -1;
    cJSON *root = cJSON_CreateObject();
    if(root == NULL ||
       (settings->library_open && cJSON_AddNullToObject(root, "activeBook") == NULL) ||
       (!settings->library_open && settings->active_book[0] != '\0' &&
        cJSON_AddStringToObject(root, "activeBook", settings->active_book) == NULL) ||
       cJSON_AddNumberToObject(root, "focusMinutes", settings->focus_minutes) == NULL ||
       cJSON_AddNumberToObject(root, "breakMinutes", settings->break_minutes) == NULL ||
       cJSON_AddStringToObject(root, "editorFont", font_names[settings->font]) == NULL ||
       cJSON_AddNumberToObject(root, "editorFontSize", settings->font_size) == NULL ||
       cJSON_AddNumberToObject(root, "shellShortcut", settings->shell_shortcut) == NULL ||
       cJSON_AddNumberToObject(root, "splashSeconds", settings->splash_seconds) == NULL ||
       !write_colours(root, "colours", &settings->colours) || !write_presets(root, settings)) {
        cJSON_Delete(root);
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, 0, "Unable to encode settings");
        return -1;
    }
    char *json = cJSON_Print(root);
    cJSON_Delete(root);
    if(json == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, 0, "Unable to encode settings");
        return -1;
    }
    int result = writeros_file_write(path, json, strlen(json), true, error);
    cJSON_free(json);
    return result;
}
