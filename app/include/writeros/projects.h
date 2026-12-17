#ifndef WRITEROS_PROJECTS_H
#define WRITEROS_PROJECTS_H

#include "writeros/model.h"

#define WRITEROS_PROJECT_PATH 960U
#define WRITEROS_BOOK_FOLDER 256U
#define WRITEROS_BOOKS_DIRECTORY "Books"

typedef struct {
    char id[WRITEROS_BOOK_FOLDER];
    char book_id[WRITEROS_UUID_STRING_SIZE];
    char modified[40];
    char *title;
    bool archived;
} writeros_project_entry;

int writeros_project_directory(const char *data, const char *name, bool create,
                               char path[WRITEROS_PROJECT_PATH], writeros_error *error);
int writeros_project_path(const char *directory, const char *id,
                          char path[WRITEROS_PROJECT_PATH], writeros_error *error);
int writeros_projects_list(const char *directory, writeros_project_entry **entries,
                           size_t *count, writeros_error *error);
void writeros_projects_free(writeros_project_entry *entries, size_t count);
int writeros_project_copy(const char *directory, const char *source_path, const writeros_book *source,
                          char path[WRITEROS_PROJECT_PATH], writeros_error *error);
int writeros_project_archive(const char *book_path, bool archived, writeros_error *error);
int writeros_book_folder_rename(const char *path, const char *title, writeros_error *error);
int writeros_book_snapshots(const char *path, bool create, char folder[WRITEROS_PROJECT_PATH], writeros_error *error);
int writeros_snapshot_save(const char *path, const writeros_book *book, writeros_error *error);
int writeros_snapshot_restore(const char *path, const char *snapshot, const writeros_book *current,
                              writeros_book **restored, writeros_error *error);
int writeros_seed_fixture(const char *data, const char *manifest, writeros_error *error);
/* A null book path records a closed library. Startup then returns no active book. */
int writeros_project_remember(const char *data, const char *book_path, writeros_error *error);
int writeros_project_start(const char *data, const char *sample, bool writable,
                           char path[WRITEROS_PROJECT_PATH], writeros_book **book, writeros_error *error);

#endif
