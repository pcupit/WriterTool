#include "writeros/settings.h"
#include "core_internal.h"

#include <cJSON.h>
#include <stdlib.h>
#include <string.h>

static const char *const font_names[] = {"dejavu-sans", "literata", "source-serif-4"};

void writeros_settings_defaults(writeros_settings *settings)
{
    *settings = (writeros_settings){ .focus_minutes = 25U, .break_minutes = 5U,
                                    .font = WRITEROS_FONT_DEJAVU, .font_size = 18U, .shell_shortcut = 12U };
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
        settings->font_size = read_integer(root, "editorFontSize", WRITEROS_FONT_MIN_SIZE, WRITEROS_FONT_MAX_SIZE, settings->font_size);
        uint32_t shortcut = read_integer(root, "shellShortcut", 9, 12, settings->shell_shortcut);
        if(shortcut != 10U) settings->shell_shortcut = shortcut;
        const cJSON *font = cJSON_GetObjectItemCaseSensitive(root, "editorFont");
        if(cJSON_IsString(font)) {
            for(size_t index = 0U; index < WRITEROS_FONT_COUNT; ++index) {
                if(strcmp(font->valuestring, font_names[index]) == 0) settings->font = (writeros_font_family)index;
            }
        }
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
       cJSON_AddNumberToObject(root, "shellShortcut", settings->shell_shortcut) == NULL) {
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
