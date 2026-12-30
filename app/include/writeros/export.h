#ifndef WRITEROS_EXPORT_H
#define WRITEROS_EXPORT_H

#include "writeros/replace.h"
#include <stdio.h>

int writeros_export_book(const writeros_book *book, const char *book_path, const char *destination,
                         bool html, writeros_error *error);
int writeros_export_text(const writeros_book *book, const char *book_path, FILE *output,
                         bool html, writeros_error *error);
int writeros_import_markdown(const char *path, char **text, writeros_error *error);
int writeros_import_markdown_book(const char *path, writeros_book **out, writeros_error *error);

typedef bool (*writeros_search_fn)(const writeros_node *node, void *context);
int writeros_search_book(const writeros_book *book, const char *book_path, const char *query,
                         writeros_search_fn found, void *context, writeros_error *error);
int writeros_search_scope(const writeros_book *book, const writeros_node *scope, const char *book_path,
                          const char *query, writeros_replace *pattern, writeros_search_fn found,
                          void *context, writeros_error *error);

#endif
