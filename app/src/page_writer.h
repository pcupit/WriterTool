#ifndef WRITEROS_PAGE_WRITER_H
#define WRITEROS_PAGE_WRITER_H

#include "writeros/document.h"

typedef struct writeros_page_writer writeros_page_writer;

typedef struct {
    uint64_t structure_revision;
    uint64_t page_revision;
    uint64_t storage_revision;
    bool page;
} writeros_page_write;

typedef struct {
    writeros_page_write request;
    bool save_failed;
    writeros_error save_error;
    uint64_t storage_revision;
    char modified_utc[40];
} writeros_page_write_result;

writeros_page_writer *writeros_page_writer_create(void);
void writeros_page_writer_destroy(writeros_page_writer *writer);
bool writeros_page_writer_submit(writeros_page_writer *writer, writeros_page_write request,
                                 const char *book_path, char *snapshot);
bool writeros_page_writer_take(writeros_page_writer *writer, bool wait, writeros_page_write_result *result);
void writeros_page_write_now(writeros_page_write request, const char *book_path, const char *snapshot, writeros_page_write_result *result);

#endif
