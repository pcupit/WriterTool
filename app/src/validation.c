#include "core_internal.h"
#include "writeros/document.h"
#include "writeros/document.h"
#include "writeros/persistence.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const writeros_node **pointers;
    size_t pointer_count;
    size_t pointer_capacity;
    const char **ids;
    size_t id_count;
    size_t id_capacity;
    const char **content_paths;
    size_t content_count;
    size_t content_capacity;
    size_t node_count;
} validation_context;

#define VALIDATION_HASH_CAPACITY 32768U

int writeros_synopsis_check(const char *text, const char *path, writeros_error *error)
{
    size_t characters;
    if(text != NULL && writeros_document_count(text, NULL, &characters) == 0 &&
       characters <= WRITEROS_MAX_SYNOPSIS_SCALARS) return 0;
    writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, path, 0,
                       "Summary must be UTF-8 and at most %u characters", WRITEROS_MAX_SYNOPSIS_SCALARS);
    return -1;
}

static int validate_node(const writeros_node *node,
                         const writeros_node *expected_parent,
                         size_t depth,
                         const char *path,
                         validation_context *context,
                         writeros_error *error);

static size_t string_hash(const char *value)
{
    size_t hash = (size_t)1469598103934665603ULL;
    while(*value != '\0') {
        hash ^= (unsigned char)*value++;
        hash *= (size_t)1099511628211ULL;
    }
    return hash;
}

static int remember_pointer(validation_context *context,
                            const writeros_node *node,
                            const char *path,
                            writeros_error *error)
{
    size_t slot;
    if(context->pointer_capacity == 0U) {
        context->pointers = calloc(VALIDATION_HASH_CAPACITY, sizeof(*context->pointers));
        if(context->pointers == NULL) {
            writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno,
                               "Unable to allocate validation pointer index");
            return -1;
        }
        context->pointer_capacity = VALIDATION_HASH_CAPACITY;
    }
    slot = (((size_t)(uintptr_t)node) >> 4U) & (context->pointer_capacity - 1U);
    for(size_t probe = 0U; probe < context->pointer_capacity; ++probe) {
        if(context->pointers[slot] == node) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0,
                               "The model is not an owned tree (node reference repeats)");
            return -1;
        }
        if(context->pointers[slot] == NULL) {
            context->pointers[slot] = node;
            ++context->pointer_count;
            return 0;
        }
        slot = (slot + 1U) & (context->pointer_capacity - 1U);
    }
    writeros_error_set(error, WRITEROS_ERROR_NODE_LIMIT, path, 0, "Validation pointer index is full");
    return -1;
}

static int remember_string(const char ***values,
                           size_t *count,
                           size_t *capacity,
                           const char *value,
                           writeros_error_code duplicate_code,
                           const char *path,
                           const char *description,
                           writeros_error *error)
{
    size_t slot;
    if(*capacity == 0U) {
        *values = calloc(VALIDATION_HASH_CAPACITY, sizeof(**values));
        if(*values == NULL) {
            writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno,
                               "Unable to allocate validation string index");
            return -1;
        }
        *capacity = VALIDATION_HASH_CAPACITY;
    }
    slot = string_hash(value) & (*capacity - 1U);
    for(size_t probe = 0U; probe < *capacity; ++probe) {
        if((*values)[slot] != NULL && strcmp((*values)[slot], value) == 0) {
            writeros_error_set(error, duplicate_code, path, 0, "Duplicate %s: %s", description, value);
            return -1;
        }
        if((*values)[slot] == NULL) {
            (*values)[slot] = value;
            ++(*count);
            return 0;
        }
        slot = (slot + 1U) & (*capacity - 1U);
    }
    writeros_error_set(error, WRITEROS_ERROR_NODE_LIMIT, path, 0, "Validation string index is full");
    return -1;
}

static bool timestamp_is_reasonable(const char *value)
{
    size_t length;
    if(value == NULL) return false;
    length = strlen(value);
    if(length < 20U || value[4] != '-' || value[7] != '-' ||
       (value[10] != 'T' && value[10] != 't') || value[13] != ':' || value[16] != ':') return false;
    for(size_t index = 0U; index < 19U; ++index) {
        if(index == 4U || index == 7U || index == 10U || index == 13U || index == 16U) continue;
        if(!isdigit((unsigned char)value[index])) return false;
    }
    return value[length - 1U] == 'Z' || value[length - 1U] == 'z' ||
           strchr(value + 19U, '+') != NULL || strchr(value + 19U, '-') != NULL;
}

int writeros_content_path_check(const char *value, const char *path, writeros_error *error)
{
    char uuid[WRITEROS_UUID_STRING_SIZE];
    if(value == NULL || strlen(value) != 45U || strncmp(value, "pages/", 6U) != 0 ||
       strcmp(value + 42U, ".md") != 0) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0,
                           "Page contentFile must be pages/<uuidv4>.md");
        return -1;
    }
    memcpy(uuid, value + 6U, 36U);
    uuid[36] = '\0';
    if(!writeros_uuid_is_canonical_v4(uuid)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0,
                           "Page contentFile contains a non-canonical UUID");
        return -1;
    }
    return 0;
}

static int validate_node(const writeros_node *node,
                         const writeros_node *expected_parent,
                         size_t depth,
                         const char *path,
                         validation_context *context,
                         writeros_error *error)
{
    char child_path[256];
    char property_path[256];

    if(node == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0, "Node pointer is null");
        return -1;
    }
    if(depth > WRITEROS_MAX_DEPTH) {
        writeros_error_set(error, WRITEROS_ERROR_DEPTH_LIMIT, path, 0,
                           "Node depth exceeds %u", WRITEROS_MAX_DEPTH);
        return -1;
    }
    if(++context->node_count > WRITEROS_MAX_NODES) {
        writeros_error_set(error, WRITEROS_ERROR_NODE_LIMIT, path, 0,
                           "Book contains more than %u nodes", WRITEROS_MAX_NODES);
        return -1;
    }
    if(remember_pointer(context, node, path, error) != 0) return -1;
    if(node->parent != expected_parent) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0,
                           "Runtime parent pointer does not match ownership");
        return -1;
    }
    (void)snprintf(property_path, sizeof(property_path), "%s.id", path);
    if(!writeros_uuid_is_canonical_v4(node->id)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UUID, property_path, 0,
                           "Node ID is not a canonical lowercase UUIDv4");
        return -1;
    }
    if(remember_string(&context->ids, &context->id_count, &context->id_capacity, node->id,
                       WRITEROS_ERROR_DUPLICATE_ID, property_path, "ID", error) != 0) return -1;
    (void)snprintf(property_path, sizeof(property_path), "%s.title", path);
    if((node->title == NULL || *node->title != '\0') &&
       writeros_title_check(node->title, NULL, NULL, error, property_path) != 0) return -1;
    if(node->type < WRITEROS_NODE_SECTION || node->type > WRITEROS_NODE_PAGE) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0, "Node type is invalid");
        return -1;
    }
    if(!writeros_can_contain(expected_parent, node->type)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0,
                           "Books use the hierarchy Section, Chapter, Page");
        return -1;
    }
    if(node->type == WRITEROS_NODE_PAGE) {
        if(node->content_file != NULL) {
            (void)snprintf(property_path, sizeof(property_path), "%s.contentFile", path);
            if(node->text != NULL || writeros_content_path_check(node->content_file, property_path, error) != 0 ||
               remember_string(&context->content_paths, &context->content_count,
                               &context->content_capacity, node->content_file,
                               WRITEROS_ERROR_DUPLICATE_CONTENT_PATH, property_path,
                               "content path", error) != 0) return -1;
        }
        else if(node->text == NULL || writeros_document_count(node->text, NULL, NULL) != 0) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, path, 0,
                               "Page text must be UTF-8 and at most 64 KiB");
            return -1;
        }
        if(node->child_count != 0U) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0,
                               "Pages cannot contain child nodes");
            return -1;
        }
    }
    else if(node->content_file != NULL || node->text != NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0,
                           "Only pages may contain text");
        return -1;
    }
    if(node->synopsis != NULL && writeros_synopsis_check(node->synopsis, path, error) != 0) return -1;
    if(node->child_count > node->child_capacity ||
       (node->child_count > 0U && node->children == NULL)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0,
                           "Node child storage is inconsistent");
        return -1;
    }
    for(size_t index = 0U; index < node->child_count; ++index) {
        if(node->type == WRITEROS_NODE_CHAPTER && node->children[index] != NULL &&
           node->children[index]->type != WRITEROS_NODE_PAGE) {
            (void)snprintf(child_path, sizeof(child_path), "%s.children[%zu]", path, index);
            writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, child_path, 0,
                               "Chapters may contain pages only");
            return -1;
        }
        (void)snprintf(child_path, sizeof(child_path), "%s.children[%zu]", path, index);
        if(validate_node(node->children[index], node, depth + 1U, child_path, context, error) != 0) return -1;
    }
    return 0;
}

int writeros_book_validate(const writeros_book *book, writeros_error *error)
{
    validation_context context = {0};
    int result = -1;

    writeros_error_clear(error);
    if(book == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "project", 0, "Book is missing");
        return -1;
    }
    if(book->version != WRITEROS_BOOK_VERSION) {
        writeros_error_set(error, WRITEROS_ERROR_UNSUPPORTED_VERSION, "version", 0, "Unsupported book format version");
        return -1;
    }
    if(!writeros_uuid_is_canonical_v4(book->id)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UUID, "project.id", 0,
                           "Book ID is not a canonical lowercase UUIDv4");
        goto cleanup;
    }
    if(remember_string(&context.ids, &context.id_count, &context.id_capacity, book->id,
                       WRITEROS_ERROR_DUPLICATE_ID, "project.id", "ID", error) != 0) goto cleanup;
    if(writeros_title_check(book->title, NULL, NULL, error, "project.title") != 0) goto cleanup;
    if(!timestamp_is_reasonable(book->created_utc)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "project.createdUtc", 0,
                           "createdUtc is not an RFC 3339 date-time");
        goto cleanup;
    }
    if(!timestamp_is_reasonable(book->modified_utc)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "project.modifiedUtc", 0,
                           "modifiedUtc is not an RFC 3339 date-time");
        goto cleanup;
    }
    if((book->open_page_id[0] == '\0' && book->cursor != 0U) ||
       (book->open_page_id[0] != '\0' && !writeros_uuid_is_canonical_v4(book->open_page_id)) ||
       book->cursor > WRITEROS_MAX_PAGE_BYTES) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "project.editor", 0, "Invalid saved editor position");
        goto cleanup;
    }
    if(book->child_count > book->child_capacity ||
       (book->child_count > 0U && book->children == NULL)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, "project.children", 0,
                           "Book child storage is inconsistent");
        goto cleanup;
    }
    for(size_t index = 0U; index < book->child_count; ++index) {
        char path[128];
        (void)snprintf(path, sizeof(path), "project.children[%zu]", index);
        if(validate_node(book->children[index], NULL, 1U, path, &context, error) != 0) goto cleanup;
    }
    result = 0;
    writeros_error_clear(error);

cleanup:
    free(context.pointers);
    free(context.ids);
    free(context.content_paths);
    return result;
}

