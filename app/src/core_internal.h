#ifndef WRITEROS_CORE_INTERNAL_H
#define WRITEROS_CORE_INTERNAL_H

#include "writeros/model.h"

#include <stdarg.h>
#include <stdio.h>

void writeros_error_set(writeros_error *error,
                        writeros_error_code code,
                        const char *path,
                        int system_errno,
                        const char *format,
                        ...);

int writeros_title_check(const char *title,
                         size_t *scalar_count,
                         bool *has_outer_whitespace,
                         writeros_error *error,
                         const char *path);
char *writeros_title_trim_copy(const char *title,
                               writeros_error *error,
                               const char *path);
char *writeros_string_duplicate(const char *value);
char *writeros_now_utc(writeros_error *error);
bool writeros_can_contain(const writeros_node *parent, writeros_node_type child);
int writeros_utf8_decode(const unsigned char *text, size_t remaining, uint32_t *scalar, size_t *used);
bool writeros_unicode_is_whitespace(uint32_t scalar);
int writeros_file_read(const char *path, size_t limit, char **bytes, size_t *length, writeros_error *error);
int writeros_file_write(const char *path, const char *bytes, size_t length, bool verify, writeros_error *error);
#ifdef __linux__
int writeros_file_write_staged(const char *path, const char *bytes, size_t length, writeros_error *error);
#endif
int writeros_file_remove(const char *path, writeros_error *error);
int writeros_directory(const char *path, bool create, bool exclusive, writeros_error *error);
int writeros_publish_new(const char *temporary, const char *path, writeros_error *error);
typedef int (*writeros_stream_fn)(FILE *stream, void *context, writeros_error *error);
int writeros_file_stream_new(const char *path, writeros_stream_fn write, void *context, writeros_error *error);
int writeros_pages_directory(const char *book_path, char *path, size_t size, bool create, writeros_error *error);
int writeros_content_path_check(const char *value, const char *path, writeros_error *error);
int writeros_synopsis_check(const char *text, const char *path, writeros_error *error);

writeros_node *writeros_node_create_known(writeros_node_type type,
                                          const char *id,
                                          const char *title,
                                          const char *content_file,
                                          writeros_error *error,
                                          const char *path);
void writeros_node_numbers_refresh(writeros_book *book);
int writeros_reserve_nodes(writeros_node ***items, size_t *capacity, size_t required, writeros_error *error);
int writeros_append_node(writeros_node ***children,
                         size_t *count,
                         size_t *capacity,
                         writeros_node *node,
                         writeros_node *parent,
                         writeros_error *error);

#endif

