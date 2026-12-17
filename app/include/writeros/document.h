#ifndef WRITEROS_DOCUMENT_H
#define WRITEROS_DOCUMENT_H

#include "writeros/model.h"

#define WRITEROS_MAX_PAGE_BYTES (64U * 1024U)

int writeros_document_load(const char *book_path, const char *content_file, char **text,
                           bool *recovered, writeros_error *error);
int writeros_document_journal(const char *book_path, const char *content_file, const char *text,
                              writeros_error *error);
int writeros_document_save(const char *book_path, const char *content_file, const char *text,
                           writeros_error *error);
int writeros_document_discard_draft(const char *book_path, const char *content_file, writeros_error *error);
int writeros_document_count(const char *text, size_t *words, size_t *characters);
int writeros_document_check(const char *book_path, const writeros_book *book,
                            size_t *missing, size_t *orphaned, writeros_error *error);

#endif
