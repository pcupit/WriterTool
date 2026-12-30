#ifndef WRITEROS_MODEL_H
#define WRITEROS_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WRITEROS_UUID_STRING_SIZE 37U
#define WRITEROS_MAX_NODES 10000U
#define WRITEROS_MAX_DEPTH 16U
#define WRITEROS_MAX_TITLE_SCALARS 200U
#define WRITEROS_MAX_SYNOPSIS_SCALARS 1024U
#define WRITEROS_MAX_JSON_SIZE (64U * 1024U * 1024U)
#define WRITEROS_BOOK_VERSION 4U
#define WRITEROS_NODE_LABEL_SIZE (WRITEROS_MAX_TITLE_SCALARS * 4U + 32U)

typedef enum {
    WRITEROS_NODE_SECTION = 0,
    WRITEROS_NODE_CHAPTER,
    WRITEROS_NODE_PAGE
} writeros_node_type;

typedef enum {
    WRITEROS_OK = 0,
    WRITEROS_ERROR_INVALID_ARGUMENT,
    WRITEROS_ERROR_OUT_OF_MEMORY,
    WRITEROS_ERROR_ENTROPY,
    WRITEROS_ERROR_PARSE,
    WRITEROS_ERROR_INVALID_FORMAT,
    WRITEROS_ERROR_UNSUPPORTED_VERSION,
    WRITEROS_ERROR_MISSING_PROPERTY,
    WRITEROS_ERROR_UNKNOWN_PROPERTY,
    WRITEROS_ERROR_INVALID_UUID,
    WRITEROS_ERROR_DUPLICATE_ID,
    WRITEROS_ERROR_DUPLICATE_CONTENT_PATH,
    WRITEROS_ERROR_INVALID_TITLE,
    WRITEROS_ERROR_INVALID_UTF8,
    WRITEROS_ERROR_INVALID_NESTING,
    WRITEROS_ERROR_UNSAFE_PATH,
    WRITEROS_ERROR_DEPTH_LIMIT,
    WRITEROS_ERROR_NODE_LIMIT,
    WRITEROS_ERROR_FILE_TOO_LARGE,
    WRITEROS_ERROR_IO,
    WRITEROS_ERROR_NOT_FOUND,
    WRITEROS_ERROR_NOT_ALLOWED,
    WRITEROS_ERROR_BOUNDARY,
    WRITEROS_ERROR_DURABILITY,
    WRITEROS_ERROR_BACKUP_UNAVAILABLE
} writeros_error_code;

typedef struct {
    writeros_error_code code;
    char path[256];
    char message[384];
    int system_errno;
} writeros_error;

typedef struct writeros_node {
    char id[WRITEROS_UUID_STRING_SIZE];
    writeros_node_type type;
    char *title;
    unsigned int number;
    char *synopsis;
    char *text;
    /* Present only while reading a version 2 or 3 manifest. */
    char *content_file;
    struct writeros_node **children;
    size_t child_count;
    size_t child_capacity;
    struct writeros_node *parent;
} writeros_node;

typedef struct {
    char id[WRITEROS_UUID_STRING_SIZE];
    unsigned int version;
    char *title;
    char *created_utc;
    char *modified_utc;
    char open_page_id[WRITEROS_UUID_STRING_SIZE];
    uint32_t cursor;
    writeros_node **children;
    size_t child_count;
    size_t child_capacity;
    bool dirty;
    bool legacy_storage;
    uint64_t storage_revision;
} writeros_book;

typedef int (*writeros_entropy_fn)(void *buffer, size_t length, void *context);

void writeros_error_clear(writeros_error *error);
const char *writeros_error_code_name(writeros_error_code code);
const char *writeros_node_type_name(writeros_node_type type);
void writeros_node_prefix(const writeros_node *node, char prefix[32]);
void writeros_node_label(const writeros_node *node, char label[WRITEROS_NODE_LABEL_SIZE]);

writeros_book *writeros_book_create(const char *title, writeros_error *error);
int writeros_book_set_title(writeros_book *book, const char *title, writeros_error *error);
void writeros_book_destroy(writeros_book *book);
void writeros_node_destroy(writeros_node *node);
int writeros_page_set_text(writeros_node *page, const char *text, writeros_error *error);

bool writeros_uuid_is_canonical_v4(const char *uuid);
int writeros_uuid_generate(char out[WRITEROS_UUID_STRING_SIZE], writeros_error *error);
void writeros_set_entropy_provider(writeros_entropy_fn provider, void *context);

writeros_node *writeros_book_find(writeros_book *book, const char *id);
const writeros_node *writeros_book_find_const(const writeros_book *book, const char *id);
size_t writeros_book_node_count(const writeros_book *book);
size_t writeros_node_descendant_count(const writeros_node *node);

int writeros_book_add(writeros_book *book,
                      writeros_node *selection,
                      writeros_node_type type,
                      const char *title,
                      writeros_node **created,
                      writeros_error *error);
int writeros_book_rename(writeros_book *book,
                         writeros_node *node,
                         const char *title,
                         writeros_error *error);
int writeros_book_set_synopsis(writeros_book *book, writeros_node *node, const char *text,
                               writeros_error *error);
int writeros_book_move(writeros_book *book,
                       writeros_node *node,
                       int direction,
                       writeros_error *error);
int writeros_book_reparent(writeros_book *book, writeros_node *node,
                           writeros_node *destination, writeros_error *error);
int writeros_book_delete(writeros_book *book,
                         writeros_node *node,
                         writeros_node **new_selection,
                         writeros_error *error);

bool writeros_can_add(const writeros_book *book,
                      const writeros_node *selection,
                      writeros_node_type type);
bool writeros_can_move(const writeros_book *book,
                       const writeros_node *node,
                       int direction);

#ifdef __cplusplus
}
#endif

#endif

