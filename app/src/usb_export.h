#ifndef WRITEROS_USB_EXPORT_H
#define WRITEROS_USB_EXPORT_H

#include "writeros/projects.h"
#include <sys/stat.h>

#define WRITEROS_USB_ROOT "/run/writeros-usb"
#define WRITEROS_USB_EJECT "/run/writeros-usb-eject"
#define WRITEROS_ARCHIVE_NAME 256U

typedef enum {
    WRITEROS_EXPORT_MARKDOWN,
    WRITEROS_EXPORT_HTML,
    WRITEROS_EXPORT_WORD,
    WRITEROS_EXPORT_ZIP
} writeros_export_format;

typedef struct {
    char name[WRITEROS_ARCHIVE_NAME];
    struct stat identity;
} writeros_export_target;

bool writeros_export_filename(const char *name, writeros_export_format format);
int writeros_export_to_fd(const writeros_book *book, const char *path, int output,
                          writeros_export_format format, writeros_error *error);
int writeros_export_to_directory(const writeros_book *book, const char *book_path, int directory,
                                 writeros_export_format format, const writeros_export_target *replace,
                                 char name[WRITEROS_ARCHIVE_NAME], writeros_error *error);
int writeros_import_zip_book(const char *path, writeros_book **out, writeros_error *error);

#endif
