#include "writeros/platform.h"

#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <dirent.h>

static int read_number(const char *path)
{
    FILE *file = fopen(path, "r");
    int number = -1;
    if(file != NULL) {
        if(fscanf(file, "%d", &number) != 1) number = -1;
        (void)fclose(file);
    }
    return number;
}

static bool read_line(const char *path, char *text, int size)
{
    FILE *file = fopen(path, "r");
    if(file == NULL) return false;
    bool result = fgets(text, size, file) != NULL;
    (void)fclose(file);
    if(result) text[strcspn(text, "\r\n")] = '\0';
    return result;
}
#endif

void writeros_power_battery(char *message, size_t size)
{
#ifdef __linux__
    static const char base[] = "/sys/class/power_supply";
    DIR *directory = opendir(base);
    if(directory != NULL) {
        struct dirent *entry;
        while((entry = readdir(directory)) != NULL) {
            char path[400];
            char type[32];
            char status[32] = "";
            (void)snprintf(path, sizeof(path), "%s/%s/type", base, entry->d_name);
            if(!read_line(path, type, (int)sizeof(type)) || strcmp(type, "Battery") != 0) continue;
            (void)snprintf(path, sizeof(path), "%s/%s/capacity", base, entry->d_name);
            int capacity = read_number(path);
            if(capacity < 0 || capacity > 100) continue;
            (void)snprintf(path, sizeof(path), "%s/%s/status", base, entry->d_name);
            (void)read_line(path, status, (int)sizeof(status));
            (void)snprintf(message, size, "Battery %d%% %s", capacity, status);
            (void)closedir(directory);
            return;
        }
        (void)closedir(directory);
    }
#endif
    (void)snprintf(message, size, "Battery status unavailable");
}

int writeros_power_brightness(int change)
{
#ifdef __linux__
    static const char base[] = "/sys/class/backlight";
    DIR *directory = opendir(base);
    if(directory == NULL) return -1;
    struct dirent *entry;
    while((entry = readdir(directory)) != NULL) {
        char path[400];
        (void)snprintf(path, sizeof(path), "%s/%s/max_brightness", base, entry->d_name);
        int maximum = read_number(path);
        if(maximum <= 0) continue;
        (void)snprintf(path, sizeof(path), "%s/%s/brightness", base, entry->d_name);
        int current = read_number(path);
        if(current < 0 || current > maximum) continue;
        if(change != 0) {
            int64_t value = (int64_t)current + (int64_t)change * (maximum >= 10 ? maximum / 10 : 1);
            if(value < 1) value = 1;
            if(value > maximum) value = maximum;
            FILE *file = fopen(path, "w");
            if(file == NULL) continue;
            bool success = fprintf(file, "%d\n", (int)value) >= 0;
            if(fclose(file) != 0 || !success) continue;
            current = (int)value;
        }
        (void)closedir(directory);
        return (int)(((int64_t)current * 100) / maximum);
    }
    (void)closedir(directory);
#else
    (void)change;
#endif
    return -1;
}
