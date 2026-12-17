#ifndef WRITEROS_REPLACE_H
#define WRITEROS_REPLACE_H

#include "writeros/model.h"

typedef struct writeros_replace writeros_replace;

typedef struct {
    size_t start;
    size_t end;
} writeros_match;

writeros_replace *writeros_replace_create(const char *query, const char *replacement, bool regex, writeros_error *error);
void writeros_replace_destroy(writeros_replace *replace);
int writeros_replace_find(writeros_replace *replace, const char *text, size_t offset, bool after_empty,
                          writeros_match *match, writeros_error *error);
int writeros_replace_text(writeros_replace *replace, const char *text, bool all, char **output,
                          size_t *changed, writeros_error *error);

#endif
