#ifndef WRITEROS_CONSOLE_CLIENT_H
#define WRITEROS_CONSOLE_CLIENT_H

#include <stdbool.h>
#include "writeros/projects.h"

typedef struct {
    int fd;
    int book;
    char manifest[WRITEROS_PROJECT_PATH];
} writeros_book_watch;

int writeros_console_descriptor(void);
char writeros_console_switch(int fd);
bool writeros_network_request(char action, const char *ssid, const char *password);
writeros_book_watch writeros_console_watch(const char *book_path);
bool writeros_console_changed(writeros_book_watch *watch);

#endif
