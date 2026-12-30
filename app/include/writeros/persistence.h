#ifndef WRITEROS_PERSISTENCE_H
#define WRITEROS_PERSISTENCE_H

#include "writeros/model.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WRITEROS_SAVE_STAGE_OPEN_TEMP = 0,
    WRITEROS_SAVE_STAGE_WRITE_TEMP,
    WRITEROS_SAVE_STAGE_FSYNC_TEMP,
    WRITEROS_SAVE_STAGE_BACKUP_OPEN,
    WRITEROS_SAVE_STAGE_BACKUP_WRITE,
    WRITEROS_SAVE_STAGE_BACKUP_FSYNC,
    WRITEROS_SAVE_STAGE_BACKUP_RENAME,
    WRITEROS_SAVE_STAGE_PRIMARY_RENAME,
    WRITEROS_SAVE_STAGE_DIRECTORY_FSYNC
} writeros_save_stage;

typedef int (*writeros_fault_fn)(writeros_save_stage stage, void *context);

int writeros_book_parse(const char *json,
                        size_t length,
                        writeros_book **out,
                        writeros_error *error);
int writeros_book_serialize(const writeros_book *book,
                            char **json,
                            size_t *length,
                            writeros_error *error);
int writeros_book_serialize_metadata(const writeros_book *book, char **json, size_t *length, writeros_error *error);
int writeros_book_load(const char *path,
                       writeros_book **out,
                       writeros_error *error);
int writeros_book_save(writeros_book *book,
                       const char *path,
                       writeros_error *error);
int writeros_book_recover_backup(const char *path,
                                 writeros_book **out,
                                 writeros_error *error);
bool writeros_book_has_valid_backup(const char *path);
int writeros_seed_if_absent(const char *destination,
                            const char *sample,
                            writeros_error *error);

int writeros_book_validate(const writeros_book *book, writeros_error *error);
void writeros_set_persistence_fault_injector(writeros_fault_fn fault, void *context);

#ifdef __cplusplus
}
#endif

#endif

