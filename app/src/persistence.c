#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "core_internal.h"
#include "writeros/document.h"
#include "writeros/persistence.h"

#if defined(__has_include)
#  if __has_include(<cjson/cJSON.h>)
#    include <cjson/cJSON.h>
#  else
#    include <cJSON.h>
#  endif
#else
#  include <cJSON.h>
#endif

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#define writeros_close _close
#define writeros_fsync _commit
#define writeros_getpid _getpid
#define writeros_open _open
#define writeros_read _read
#define writeros_unlink _unlink
#define writeros_write _write
#ifndef O_BINARY
#define O_BINARY _O_BINARY
#endif
#ifndef S_ISREG
#define S_ISREG(mode) (((mode) & _S_IFMT) == _S_IFREG)
#endif
#else
#include <sys/types.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/fs.h>
#include <sys/syscall.h>
#endif
#define writeros_close close
#define writeros_fsync fsync
#define writeros_getpid getpid
#define writeros_open open
#define writeros_read read
#define writeros_unlink unlink
#define writeros_write write
#ifndef O_BINARY
#define O_BINARY 0
#endif
#endif

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} text_builder;

static writeros_fault_fn persistence_fault;
static void *persistence_fault_context;

static int parse_node(const cJSON *json,
                      writeros_node *parent,
                      unsigned int version,
                      size_t depth,
                      size_t *node_count,
                      const char *path,
                      writeros_node **out,
                      writeros_error *error);
static int read_regular_file(const char *path, char **bytes, size_t *length, writeros_error *error);
static int atomic_write(const char *path,
                        const char *bytes,
                        size_t length,
                        bool backup,
                        bool verify,
                        writeros_error *error);
static int backup_path_for(const char *path, char *output, size_t size, writeros_error *error);

void writeros_set_persistence_fault_injector(writeros_fault_fn fault, void *context)
{
    persistence_fault = fault;
    persistence_fault_context = context;
}

static int inject(writeros_save_stage stage, const char *path, writeros_error *error)
{
    if(persistence_fault != NULL && persistence_fault(stage, persistence_fault_context) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, EIO,
                           "Injected persistence failure at stage %d", (int)stage);
        errno = EIO;
        return -1;
    }
    return 0;
}

static const cJSON *required_item(const cJSON *object,
                                  const char *name,
                                  const char *path,
                                  writeros_error *error)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    if(item == NULL) {
        char property_path[256];
        (void)snprintf(property_path, sizeof(property_path), "%s.%s", path, name);
        writeros_error_set(error, WRITEROS_ERROR_MISSING_PROPERTY, property_path, 0,
                           "Required property is missing");
    }
    return item;
}

static int check_properties(const cJSON *object,
                            const char *const *properties,
                            size_t property_count,
                            size_t required_count,
                            const char *path,
                            writeros_error *error)
{
    bool *seen;
    const cJSON *item;

    if(!cJSON_IsObject(object)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, path, 0, "Expected a JSON object");
        return -1;
    }
    seen = calloc(property_count, sizeof(*seen));
    if(seen == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno,
                           "Unable to validate JSON object properties");
        return -1;
    }
    cJSON_ArrayForEach(item, object) {
        size_t index;
        bool found = false;
        for(index = 0U; index < property_count; ++index) {
            if(item->string != NULL && strcmp(item->string, properties[index]) == 0) {
                if(seen[index]) {
                    char property_path[256];
                    (void)snprintf(property_path, sizeof(property_path), "%s.%s", path, properties[index]);
                    writeros_error_set(error, WRITEROS_ERROR_UNKNOWN_PROPERTY, property_path, 0,
                                       "Property occurs more than once");
                    free(seen);
                    return -1;
                }
                seen[index] = true;
                found = true;
                break;
            }
        }
        if(!found) {
            char property_path[256];
            (void)snprintf(property_path, sizeof(property_path), "%s.%s", path,
                           item->string != NULL ? item->string : "<unnamed>");
            writeros_error_set(error, WRITEROS_ERROR_UNKNOWN_PROPERTY, property_path, 0,
                               "Unknown property is not permitted");
            free(seen);
            return -1;
        }
    }
    for(size_t index = 0U; index < required_count; ++index) {
        if(!seen[index]) {
            char property_path[256];
            (void)snprintf(property_path, sizeof(property_path), "%s.%s", path, properties[index]);
            writeros_error_set(error, WRITEROS_ERROR_MISSING_PROPERTY, property_path, 0,
                               "Required property is missing");
            free(seen);
            return -1;
        }
    }
    free(seen);
    return 0;
}

static const char *required_string(const cJSON *object,
                                   const char *name,
                                   const char *path,
                                   writeros_error *error)
{
    const cJSON *item = required_item(object, name, path, error);
    if(item == NULL) return NULL;
    if(!cJSON_IsString(item) || item->valuestring == NULL) {
        char property_path[256];
        (void)snprintf(property_path, sizeof(property_path), "%s.%s", path, name);
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, property_path, 0,
                           "Expected a JSON string");
        return NULL;
    }
    return item->valuestring;
}

static bool contains_escaped_nul(const char *json, size_t length)
{
    if(length < 6U) return false;
    for(size_t index = 0U; index + 5U < length; ++index) {
        if(json[index] == '\\' && (json[index + 1U] == 'u' || json[index + 1U] == 'U') &&
           json[index + 2U] == '0' && json[index + 3U] == '0' &&
           json[index + 4U] == '0' && json[index + 5U] == '0') return true;
    }
    return false;
}

static const char *legacy_name(writeros_node_type type, const char *title)
{
    const char *prefix = type == WRITEROS_NODE_PAGE ? "Page" :
                         type == WRITEROS_NODE_CHAPTER ? "Chapter" : "Section";
    size_t length = strlen(prefix);
    if(strncmp(title, prefix, length) != 0 || title[length] != ' ') return title;
    const char *number = title + length + 1U;
    const char *end = number + strspn(number, "0123456789");
    if(end == number) return title;
    if(type != WRITEROS_NODE_PAGE) {
        const char separator[] = " — ";
        if(strncmp(end, separator, sizeof(separator) - 1U) == 0 && end[sizeof(separator) - 1U] != '\0')
            return end + sizeof(separator) - 1U;
        return *end == '\0' ? number : title;
    }
    for(unsigned int index = 0; index < 2U; ++index) {
        if(strncmp(end, ", ", 2U) != 0) return title;
        number = end + 2U;
        end = number + strspn(number, "0123456789");
        if(end == number) return title;
    }
    return *end == '\0' ? "" : title;
}

static int parse_node(const cJSON *json,
                      writeros_node *parent,
                      unsigned int version,
                      size_t depth,
                      size_t *node_count,
                      const char *path,
                      writeros_node **out,
                      writeros_error *error)
{
    static const char *const container_properties[] = {"id", "type", "title", "children", "synopsis"};
    static const char *const page_properties[] = {"id", "type", "title", "text", "children", "synopsis"};
    static const char *const legacy_page_properties[] = {"id", "type", "title", "contentFile", "children", "synopsis"};
    const char *id;
    const char *type_text;
    const char *title;
    const char *content_file = NULL;
    const char *text = NULL;
    const char *synopsis = NULL;
    const cJSON *children_json;
    writeros_node_type type;
    writeros_node *node = NULL;
    bool outer_whitespace;

    *out = NULL;
    if(depth > WRITEROS_MAX_DEPTH) {
        writeros_error_set(error, WRITEROS_ERROR_DEPTH_LIMIT, path, 0,
                           "Node depth exceeds %u", WRITEROS_MAX_DEPTH);
        return -1;
    }
    if(++(*node_count) > WRITEROS_MAX_NODES) {
        writeros_error_set(error, WRITEROS_ERROR_NODE_LIMIT, path, 0,
                           "Book contains more than %u nodes", WRITEROS_MAX_NODES);
        return -1;
    }
    if(!cJSON_IsObject(json)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, path, 0, "Expected a node object");
        return -1;
    }
    type_text = required_string(json, "type", path, error);
    if(type_text == NULL) return -1;
    if(strcmp(type_text, "section") == 0) type = WRITEROS_NODE_SECTION;
    else if(strcmp(type_text, "chapter") == 0) type = WRITEROS_NODE_CHAPTER;
    else if(strcmp(type_text, "page") == 0) type = WRITEROS_NODE_PAGE;
    else {
        char property_path[256];
        (void)snprintf(property_path, sizeof(property_path), "%s.type", path);
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, property_path, 0,
                           "Unknown node type: %s", type_text);
        return -1;
    }
    if(check_properties(json, type == WRITEROS_NODE_PAGE ?
                        (version < WRITEROS_BOOK_VERSION ? legacy_page_properties : page_properties) : container_properties,
                        type == WRITEROS_NODE_PAGE && version != 2U ? 6U : 5U,
                        type == WRITEROS_NODE_PAGE ? 5U : 4U, path, error) != 0) return -1;
    id = required_string(json, "id", path, error);
    title = required_string(json, "title", path, error);
    children_json = required_item(json, "children", path, error);
    if(id == NULL || title == NULL || children_json == NULL) return -1;
    if(!writeros_uuid_is_canonical_v4(id)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UUID, path, 0, "Invalid Organizer UUID");
        return -1;
    }
    if(type == WRITEROS_NODE_PAGE && version < WRITEROS_BOOK_VERSION) {
        content_file = required_string(json, "contentFile", path, error);
        if(content_file == NULL) return -1;
    }
    else if(type == WRITEROS_NODE_PAGE) {
        text = required_string(json, "text", path, error);
        if(text == NULL) return -1;
    }
    if(cJSON_GetObjectItemCaseSensitive(json, "synopsis") != NULL) {
        synopsis = required_string(json, "synopsis", path, error);
        if(synopsis == NULL || writeros_synopsis_check(synopsis, path, error) != 0) return -1;
    }
    if(!cJSON_IsArray(children_json)) {
        char property_path[256];
        (void)snprintf(property_path, sizeof(property_path), "%s.children", path);
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, property_path, 0,
                           "Expected a JSON array");
        return -1;
    }
    if((version == 2U || *title != '\0') &&
       writeros_title_check(title, NULL, &outer_whitespace, error, path) != 0) return -1;
    (void)outer_whitespace;
    node = calloc(1U, sizeof(*node));
    if(node == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate node");
        return -1;
    }
    (void)snprintf(node->id, sizeof(node->id), "%s", id);
    node->type = type;
    node->title = writeros_string_duplicate(version == 2U ? legacy_name(type, title) : title);
    node->synopsis = synopsis != NULL ? writeros_string_duplicate(synopsis) : NULL;
    node->content_file = content_file != NULL ? writeros_string_duplicate(content_file) : NULL;
    node->text = text != NULL ? writeros_string_duplicate(text) : NULL;
    node->parent = parent;
    if(node->title == NULL || (content_file != NULL && node->content_file == NULL) ||
       (text != NULL && node->text == NULL) ||
       (synopsis != NULL && node->synopsis == NULL)) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate node strings");
        goto failure;
    }
    if(type == WRITEROS_NODE_PAGE && cJSON_GetArraySize(children_json) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, path, 0, "Pages cannot contain children");
        goto failure;
    }
    {
        const cJSON *child;
        size_t index = 0U;
        cJSON_ArrayForEach(child, children_json) {
            char child_path[256];
            writeros_node *parsed_child = NULL;
            (void)snprintf(child_path, sizeof(child_path), "%s.children[%zu]", path, index);
            if(parse_node(child, node, version, depth + 1U, node_count, child_path, &parsed_child, error) != 0) goto failure;
            if(type == WRITEROS_NODE_CHAPTER && parsed_child->type != WRITEROS_NODE_PAGE) {
                writeros_node_destroy(parsed_child);
                writeros_error_set(error, WRITEROS_ERROR_INVALID_NESTING, child_path, 0,
                                   "Chapters may contain pages only");
                goto failure;
            }
            if(writeros_append_node(&node->children, &node->child_count, &node->child_capacity,
                                    parsed_child, node, error) != 0) {
                writeros_node_destroy(parsed_child);
                goto failure;
            }
            ++index;
        }
    }
    *out = node;
    return 0;

failure:
    writeros_node_destroy(node);
    return -1;
}

static int parse_editor(const cJSON *project, writeros_book *book, writeros_error *error)
{
    static const char *const properties[] = {"pageId", "cursor"};
    const cJSON *editor = cJSON_GetObjectItemCaseSensitive(project, "editor");
    if(editor == NULL) return 0;
    if(check_properties(editor, properties, 2U, 2U, "project.editor", error) != 0) return -1;
    const char *page_id = required_string(editor, "pageId", "project.editor", error);
    if(page_id == NULL) return -1;
    const cJSON *cursor = cJSON_GetObjectItemCaseSensitive(editor, "cursor");
    if(!writeros_uuid_is_canonical_v4(page_id) || !cJSON_IsNumber(cursor) ||
       !(cursor->valuedouble >= 0.0 && cursor->valuedouble <= (double)WRITEROS_MAX_PAGE_BYTES) ||
       (double)(uint32_t)cursor->valuedouble != cursor->valuedouble) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "project.editor", 0, "Invalid saved editor position");
        return -1;
    }
    (void)snprintf(book->open_page_id, sizeof(book->open_page_id), "%s", page_id);
    book->cursor = (uint32_t)cursor->valuedouble;
    return 0;
}

int writeros_book_parse(const char *json,
                        size_t length,
                        writeros_book **out,
                        writeros_error *error)
{
    static const char *const top_properties[] = {"format", "version", "project"};
    static const char *const project_properties[] = {"id", "title", "createdUtc", "modifiedUtc", "children", "editor"};
    char *terminated = NULL;
    cJSON *root = NULL;
    const cJSON *project_json;
    const cJSON *version_json;
    const cJSON *children_json;
    const char *format;
    const char *id;
    const char *title;
    const char *created;
    const char *modified;
    writeros_book *book = NULL;
    size_t node_count = 0U;
    int result = -1;

    if(out != NULL) *out = NULL;
    writeros_error_clear(error);
    if(json == NULL || out == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "$", 0, "JSON input or output is missing");
        return -1;
    }
    if(length > WRITEROS_MAX_JSON_SIZE) {
        writeros_error_set(error, WRITEROS_ERROR_FILE_TOO_LARGE, "$", 0,
                           "Book JSON exceeds %u bytes", WRITEROS_MAX_JSON_SIZE);
        return -1;
    }
    if(memchr(json, '\0', length) != NULL || contains_escaped_nul(json, length)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UTF8, "$", 0,
                           "Book JSON contains an embedded NUL");
        return -1;
    }
    terminated = malloc(length + 1U);
    if(terminated == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "$", errno, "Unable to allocate JSON buffer");
        return -1;
    }
    memcpy(terminated, json, length);
    terminated[length] = '\0';
    root = cJSON_ParseWithLengthOpts(terminated, length + 1U, NULL, 1);
    if(root == NULL) {
        const char *position = cJSON_GetErrorPtr();
        size_t offset = position != NULL && position >= terminated ? (size_t)(position - terminated) : 0U;
        writeros_error_set(error, WRITEROS_ERROR_PARSE, "$", 0,
                           "Malformed JSON near byte %zu", offset);
        goto cleanup;
    }
    if(check_properties(root, top_properties, 3U, 3U, "$", error) != 0) goto cleanup;
    format = required_string(root, "format", "$", error);
    if(format == NULL) goto cleanup;
    if(strcmp(format, "writeros-book") != 0) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "format", 0,
                           "Unsupported format: %s", format);
        goto cleanup;
    }
    version_json = required_item(root, "version", "$", error);
    if(version_json == NULL || !cJSON_IsNumber(version_json) ||
       (version_json->valuedouble != (double)WRITEROS_BOOK_VERSION &&
        version_json->valuedouble != 3.0 && version_json->valuedouble != 2.0)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSUPPORTED_VERSION, "version", 0,
                           "WriterOS expects book format version %u", WRITEROS_BOOK_VERSION);
        goto cleanup;
    }
    project_json = required_item(root, "project", "$", error);
    if(project_json == NULL || check_properties(project_json, project_properties, 6U, 5U, "project", error) != 0) goto cleanup;
    id = required_string(project_json, "id", "project", error);
    title = required_string(project_json, "title", "project", error);
    created = required_string(project_json, "createdUtc", "project", error);
    modified = required_string(project_json, "modifiedUtc", "project", error);
    children_json = required_item(project_json, "children", "project", error);
    if(id == NULL || title == NULL || created == NULL || modified == NULL || children_json == NULL) goto cleanup;
    if(!writeros_uuid_is_canonical_v4(id)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UUID, "project.id", 0, "Invalid book UUID");
        goto cleanup;
    }
    if(!cJSON_IsArray(children_json)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "project.children", 0,
                           "Expected a JSON array");
        goto cleanup;
    }
    if(writeros_title_check(title, NULL, NULL, error, "project.title") != 0) goto cleanup;
    book = calloc(1U, sizeof(*book));
    if(book == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "project", errno, "Unable to allocate book");
        goto cleanup;
    }
    (void)snprintf(book->id, sizeof(book->id), "%s", id);
    book->version = WRITEROS_BOOK_VERSION;
    book->legacy_storage = version_json->valueint < (int)WRITEROS_BOOK_VERSION;
    book->title = writeros_string_duplicate(title);
    book->created_utc = writeros_string_duplicate(created);
    book->modified_utc = writeros_string_duplicate(modified);
    if(book->title == NULL || book->created_utc == NULL || book->modified_utc == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "project", errno,
                           "Unable to allocate book strings");
        goto cleanup;
    }
    if(parse_editor(project_json, book, error) != 0) goto cleanup;
    {
        const cJSON *child;
        size_t index = 0U;
        cJSON_ArrayForEach(child, children_json) {
            char path[128];
            writeros_node *node = NULL;
            (void)snprintf(path, sizeof(path), "project.children[%zu]", index);
            if(parse_node(child, NULL, (unsigned int)version_json->valueint,
                          1U, &node_count, path, &node, error) != 0) goto cleanup;
            if(writeros_append_node(&book->children, &book->child_count, &book->child_capacity,
                                    node, NULL, error) != 0) {
                writeros_node_destroy(node);
                goto cleanup;
            }
            ++index;
        }
    }
    book->dirty = false;
    if(writeros_book_validate(book, error) != 0) goto cleanup;
    writeros_node_numbers_refresh(book);
    *out = book;
    book = NULL;
    writeros_error_clear(error);
    result = 0;

cleanup:
    writeros_book_destroy(book);
    cJSON_Delete(root);
    free(terminated);
    return result;
}

static int builder_reserve(text_builder *builder, size_t additional, writeros_error *error)
{
    size_t required;
    size_t next;
    char *resized;
    if(additional > SIZE_MAX - builder->length - 1U) {
        writeros_error_set(error, WRITEROS_ERROR_FILE_TOO_LARGE, "$", 0, "Serialized JSON is too large");
        return -1;
    }
    required = builder->length + additional + 1U;
    if(required <= builder->capacity) return 0;
    next = builder->capacity == 0U ? 1024U : builder->capacity;
    while(next < required) {
        if(next > WRITEROS_MAX_JSON_SIZE / 2U) next = WRITEROS_MAX_JSON_SIZE + 1U;
        else next *= 2U;
        if(next > WRITEROS_MAX_JSON_SIZE + 1U) break;
    }
    if(required > WRITEROS_MAX_JSON_SIZE + 1U || next > WRITEROS_MAX_JSON_SIZE + 1U) {
        writeros_error_set(error, WRITEROS_ERROR_FILE_TOO_LARGE, "$", 0,
                           "Serialized JSON exceeds %u bytes", WRITEROS_MAX_JSON_SIZE);
        return -1;
    }
    resized = realloc(builder->data, next);
    if(resized == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "$", errno,
                           "Unable to allocate serialized JSON");
        return -1;
    }
    builder->data = resized;
    builder->capacity = next;
    return 0;
}

static int builder_append_bytes(text_builder *builder, const char *text, size_t length, writeros_error *error)
{
    if(builder_reserve(builder, length, error) != 0) return -1;
    memcpy(builder->data + builder->length, text, length);
    builder->length += length;
    builder->data[builder->length] = '\0';
    return 0;
}

static int builder_append(text_builder *builder, const char *text, writeros_error *error)
{
    return builder_append_bytes(builder, text, strlen(text), error);
}

static int builder_format(text_builder *builder, writeros_error *error, const char *format, ...)
{
    va_list arguments;
    va_list copy;
    int needed;
    va_start(arguments, format);
    va_copy(copy, arguments);
    needed = vsnprintf(NULL, 0U, format, copy);
    va_end(copy);
    if(needed < 0 || builder_reserve(builder, (size_t)needed, error) != 0) {
        va_end(arguments);
        return -1;
    }
    (void)vsnprintf(builder->data + builder->length, builder->capacity - builder->length, format, arguments);
    va_end(arguments);
    builder->length += (size_t)needed;
    return 0;
}

static int builder_indent(text_builder *builder, size_t indent, writeros_error *error)
{
    for(size_t index = 0U; index < indent; ++index) {
        if(builder_append(builder, "  ", error) != 0) return -1;
    }
    return 0;
}

static int builder_string(text_builder *builder, const char *value, writeros_error *error)
{
    static const char hex[] = "0123456789abcdef";
    if(builder_append(builder, "\"", error) != 0) return -1;
    const unsigned char *cursor = (const unsigned char *)value;
    while(*cursor != 0U) {
        const unsigned char *start = cursor;
        while(*cursor >= 0x20U && *cursor != '"' && *cursor != '\\') ++cursor;
        if(cursor != start &&
           builder_append_bytes(builder, (const char *)start, (size_t)(cursor - start), error) != 0) return -1;
        if(*cursor == 0U) break;
        char escaped[7];
        if(*cursor == '"' || *cursor == '\\') {
            escaped[0] = '\\';
            escaped[1] = (char)*cursor;
            escaped[2] = '\0';
            if(builder_append(builder, escaped, error) != 0) return -1;
        }
        else if(*cursor == '\b' || *cursor == '\f' || *cursor == '\n' || *cursor == '\r' || *cursor == '\t') {
            char code = *cursor == '\b' ? 'b' : *cursor == '\f' ? 'f' : *cursor == '\n' ? 'n' :
                        *cursor == '\r' ? 'r' : 't';
            escaped[0] = '\\';
            escaped[1] = code;
            escaped[2] = '\0';
            if(builder_append(builder, escaped, error) != 0) return -1;
        }
        else {
            escaped[0] = '\\'; escaped[1] = 'u'; escaped[2] = '0'; escaped[3] = '0';
            escaped[4] = hex[*cursor >> 4U]; escaped[5] = hex[*cursor & 0x0fU]; escaped[6] = '\0';
            if(builder_append(builder, escaped, error) != 0) return -1;
        }
        ++cursor;
    }
    return builder_append(builder, "\"", error);
}

static int append_property(text_builder *builder,
                           size_t indent,
                           const char *name,
                           const char *value,
                           bool comma,
                           writeros_error *error)
{
    if(builder_indent(builder, indent, error) != 0 ||
       builder_format(builder, error, "\"%s\": ", name) != 0 ||
       builder_string(builder, value, error) != 0 ||
       builder_append(builder, comma ? ",\n" : "\n", error) != 0) return -1;
    return 0;
}

static int append_node_json(text_builder *builder, const writeros_node *node, size_t indent, bool metadata,
                            writeros_error *error)
{
    if(metadata && node->type == WRITEROS_NODE_PAGE) {
        return builder_indent(builder, indent, error) == 0 &&
               builder_format(builder, error,
                              "{\"id\":\"%s\",\"type\":\"page\",\"title\":\"\",\"text\":\"\",\"children\":[]}",
                              node->id) == 0 ? 0 : -1;
    }
    if(builder_indent(builder, indent, error) != 0 || builder_append(builder, "{\n", error) != 0) return -1;
    if(append_property(builder, indent + 1U, "id", node->id, true, error) != 0 ||
       append_property(builder, indent + 1U, "type", writeros_node_type_name(node->type), true, error) != 0 ||
       append_property(builder, indent + 1U, "title", node->title, true, error) != 0) return -1;
    if(node->type == WRITEROS_NODE_PAGE) {
        if(node->text == NULL) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, node->id, 0,
                               "Load the legacy page content before saving this book");
            return -1;
        }
        if(append_property(builder, indent + 1U, "text", node->text, true, error) != 0) return -1;
    }
    if(node->synopsis != NULL &&
       append_property(builder, indent + 1U, "synopsis", node->synopsis, true, error) != 0) return -1;
    if(builder_indent(builder, indent + 1U, error) != 0 || builder_append(builder, "\"children\": ", error) != 0) return -1;
    if(node->child_count == 0U) {
        if(builder_append(builder, "[]\n", error) != 0) return -1;
    }
    else {
        if(builder_append(builder, "[\n", error) != 0) return -1;
        for(size_t index = 0U; index < node->child_count; ++index) {
            if(append_node_json(builder, node->children[index], indent + 2U, metadata, error) != 0) return -1;
            if(builder_append(builder, index + 1U < node->child_count ? ",\n" : "\n", error) != 0) return -1;
        }
        if(builder_indent(builder, indent + 1U, error) != 0 || builder_append(builder, "]\n", error) != 0) return -1;
    }
    return builder_indent(builder, indent, error) == 0 && builder_append(builder, "}", error) == 0 ? 0 : -1;
}

static int serialize_book(const writeros_book *book, bool metadata, char **json, size_t *length,
                          writeros_error *error)
{
    text_builder builder = {0};
    if(json != NULL) *json = NULL;
    if(length != NULL) *length = 0U;
    if(book == NULL || json == NULL || length == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "$", 0,
                           "Book or serialization output is missing");
        return -1;
    }
    if(writeros_book_validate(book, error) != 0) return -1;
    if(builder_format(&builder, error, "{\n  \"format\": \"writeros-book\",\n  \"version\": %u,\n  \"project\": {\n",
                      book->version) != 0 ||
       append_property(&builder, 2U, "id", book->id, true, error) != 0 ||
       append_property(&builder, 2U, "title", book->title, true, error) != 0 ||
       append_property(&builder, 2U, "createdUtc", book->created_utc, true, error) != 0 ||
       append_property(&builder, 2U, "modifiedUtc", book->modified_utc, true, error) != 0) goto failure;
    if(book->open_page_id[0] != '\0' &&
       builder_format(&builder, error, "    \"editor\": {\"pageId\": \"%s\", \"cursor\": %u},\n",
                      book->open_page_id, (unsigned int)book->cursor) != 0) goto failure;
    if(builder_append(&builder, "    \"children\": ", error) != 0) goto failure;
    if(book->child_count == 0U) {
        if(builder_append(&builder, "[]\n", error) != 0) goto failure;
    }
    else {
        if(builder_append(&builder, "[\n", error) != 0) goto failure;
        for(size_t index = 0U; index < book->child_count; ++index) {
            if(append_node_json(&builder, book->children[index], 3U, metadata, error) != 0 ||
               builder_append(&builder, index + 1U < book->child_count ? ",\n" : "\n", error) != 0) goto failure;
        }
        if(builder_append(&builder, "    ]\n", error) != 0) goto failure;
    }
    if(builder_append(&builder, "  }\n}\n", error) != 0) goto failure;
    *json = builder.data;
    *length = builder.length;
    writeros_error_clear(error);
    return 0;

failure:
    free(builder.data);
    return -1;
}

int writeros_book_serialize(const writeros_book *book, char **json, size_t *length, writeros_error *error)
{
    return serialize_book(book, false, json, length, error);
}

int writeros_book_serialize_metadata(const writeros_book *book, char **json, size_t *length, writeros_error *error)
{
    return serialize_book(book, true, json, length, error);
}

static int split_path(const char *path,
                      char *directory,
                      size_t directory_size,
                      char *base,
                      size_t base_size,
                      writeros_error *error)
{
    const char *slash;
#ifdef _WIN32
    const char *backslash = strrchr(path, '\\');
#else
    const char *backslash = NULL;
#endif
    slash = strrchr(path, '/');
    if(backslash != NULL && (slash == NULL || backslash > slash)) slash = backslash;
    if(slash == NULL) {
        if(strlen(path) + 1U > base_size || directory_size < 2U) goto too_long;
        (void)snprintf(directory, directory_size, ".");
        (void)snprintf(base, base_size, "%s", path);
    }
    else {
        size_t directory_length = slash == path ? 1U : (size_t)(slash - path);
        if(directory_length + 1U > directory_size || strlen(slash + 1) + 1U > base_size) goto too_long;
        memcpy(directory, path, directory_length);
        directory[directory_length] = '\0';
        (void)snprintf(base, base_size, "%s", slash + 1);
    }
    if(base[0] == '\0') {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, path, 0, "Destination filename is empty");
        return -1;
    }
    return 0;

too_long:
    writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, path, ENAMETOOLONG,
                       "Destination path is too long");
    return -1;
}

static int reject_symlink(const char *path, writeros_error *error)
{
#ifdef _WIN32
    DWORD attributes = GetFileAttributesA(path);
    if(attributes == INVALID_FILE_ATTRIBUTES) {
        if(GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) return 0;
        writeros_error_set(error, WRITEROS_ERROR_IO, path, (int)GetLastError(),
                           "Unable to inspect destination");
        return -1;
    }
    if((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0,
                           "Symbolic-link/reparse destinations are not allowed");
        return -1;
    }
#else
    struct stat status;
    if(lstat(path, &status) != 0) {
        if(errno == ENOENT) return 0;
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to inspect destination: %s", strerror(errno));
        return -1;
    }
    if(S_ISLNK(status.st_mode)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0,
                           "Symbolic-link destinations are not allowed");
        return -1;
    }
#endif
    return 0;
}

static int write_all(int descriptor,
                     const char *bytes,
                     size_t length,
                     writeros_save_stage stage,
                     const char *path,
                     writeros_error *error)
{
    size_t offset = 0U;
    if(inject(stage, path, error) != 0) return -1;
    while(offset < length) {
#ifdef _WIN32
        unsigned int request = length - offset > (size_t)UINT_MAX ? UINT_MAX : (unsigned int)(length - offset);
        int written = writeros_write(descriptor, bytes + offset, request);
#else
        ssize_t written = writeros_write(descriptor, bytes + offset, length - offset);
#endif
        if(written < 0) {
            if(errno == EINTR) continue;
            writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Write failed: %s", strerror(errno));
            return -1;
        }
        if(written == 0) {
            writeros_error_set(error, WRITEROS_ERROR_IO, path, EIO, "Write made no progress");
            return -1;
        }
        offset += (size_t)written;
    }
    return 0;
}

static int replace_file(const char *temporary, const char *destination, writeros_error *error)
{
#ifdef _WIN32
    if(!MoveFileExA(temporary, destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        writeros_error_set(error, WRITEROS_ERROR_IO, destination, (int)GetLastError(),
                           "Atomic replacement failed");
        return -1;
    }
#else
    if(rename(temporary, destination) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, destination, errno,
                           "Atomic replacement failed: %s", strerror(errno));
        return -1;
    }
#endif
    return 0;
}

static int fsync_directory(const char *directory, const char *path, bool inject_fault, writeros_error *error)
{
#ifdef _WIN32
    (void)directory;
    (void)path;
    (void)inject_fault;
    (void)error;
    return 0;
#else
    int descriptor;
    if(inject_fault && inject(WRITEROS_SAVE_STAGE_DIRECTORY_FSYNC, path, error) != 0) return -1;
    descriptor = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if(descriptor < 0) {
        writeros_error_set(error, WRITEROS_ERROR_DURABILITY, path, errno,
                           "Unable to open containing directory for fsync: %s", strerror(errno));
        return -1;
    }
    if(fsync(descriptor) != 0) {
        int saved_errno = errno;
        close(descriptor);
        writeros_error_set(error, WRITEROS_ERROR_DURABILITY, path, saved_errno,
                           "Directory fsync failed after rename: %s", strerror(saved_errno));
        return -1;
    }
    (void)close(descriptor);
    return 0;
#endif
}

static int atomic_write(const char *path,
                        const char *bytes,
                        size_t length,
                        bool backup,
                        bool verify,
                        writeros_error *error)
{
    char directory[1024];
    char base[512];
    char temporary[1800];
    char random_id[WRITEROS_UUID_STRING_SIZE];
    int descriptor = -1;
    int result = -1;
#ifdef __linux__
    int filesystem = -1;
#endif
    bool renamed = false;
    writeros_save_stage open_stage = backup ? WRITEROS_SAVE_STAGE_BACKUP_OPEN : WRITEROS_SAVE_STAGE_OPEN_TEMP;
    writeros_save_stage write_stage = backup ? WRITEROS_SAVE_STAGE_BACKUP_WRITE : WRITEROS_SAVE_STAGE_WRITE_TEMP;
    writeros_save_stage sync_stage = backup ? WRITEROS_SAVE_STAGE_BACKUP_FSYNC : WRITEROS_SAVE_STAGE_FSYNC_TEMP;
    writeros_save_stage rename_stage = backup ? WRITEROS_SAVE_STAGE_BACKUP_RENAME : WRITEROS_SAVE_STAGE_PRIMARY_RENAME;

    if(split_path(path, directory, sizeof(directory), base, sizeof(base), error) != 0 ||
       reject_symlink(path, error) != 0 || writeros_uuid_generate(random_id, error) != 0) return -1;
    if(snprintf(temporary, sizeof(temporary), "%s%c.%s.tmp.%ld.%s", directory,
#ifdef _WIN32
                '\\',
#else
                '/',
#endif
                base, (long)writeros_getpid(), random_id) < 0 || strlen(temporary) + 1U >= sizeof(temporary)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, path, ENAMETOOLONG,
                           "Temporary path is too long");
        return -1;
    }
    if(inject(open_stage, path, error) != 0) return -1;
#ifdef _WIN32
    descriptor = writeros_open(temporary, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
                               _S_IREAD | _S_IWRITE);
#else
    descriptor = writeros_open(temporary, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW | O_BINARY, 0600);
#endif
    if(descriptor < 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno,
                           "Unable to create same-directory temporary file: %s", strerror(errno));
        return -1;
    }
#ifdef __linux__
    if(verify) {
        filesystem = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if(filesystem < 0) {
            writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to check the data filesystem: %s",
                               strerror(errno));
            goto cleanup;
        }
    }
#endif
    if(write_all(descriptor, bytes, length, write_stage, path, error) != 0) goto cleanup;
    if(inject(sync_stage, path, error) != 0) goto cleanup;
    if(writeros_fsync(descriptor) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno,
                           "Temporary file fsync failed: %s", strerror(errno));
        goto cleanup;
    }
    if(writeros_close(descriptor) != 0) {
        descriptor = -1;
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno,
                           "Temporary file close failed: %s", strerror(errno));
        goto cleanup;
    }
    descriptor = -1;
    if(inject(rename_stage, path, error) != 0 || replace_file(temporary, path, error) != 0) goto cleanup;
    renamed = true;
    if(fsync_directory(directory, path, !backup, error) != 0) goto cleanup;
    if(verify) {
        char *readback;
        size_t readback_length;
#ifdef __linux__
        if(syncfs(filesystem) != 0) {
            writeros_error_set(error, WRITEROS_ERROR_DURABILITY, path, errno,
                               "Data filesystem flush failed: %s", strerror(errno));
            goto cleanup;
        }
#endif
        if(writeros_file_read(path, length, &readback, &readback_length, error) != 0) goto cleanup;
        bool matches = readback_length == length && memcmp(bytes, readback, length) == 0;
        free(readback);
        if(!matches) {
            writeros_error_set(error, WRITEROS_ERROR_DURABILITY, path, EIO, "Saved bytes failed verification");
            goto cleanup;
        }
    }
    writeros_error_clear(error);
    result = 0;

cleanup:
#ifdef __linux__
    if(filesystem >= 0) (void)close(filesystem);
#endif
    if(descriptor >= 0) (void)writeros_close(descriptor);
    if(!renamed) (void)writeros_unlink(temporary);
    return result;
}

int writeros_file_read(const char *path, size_t limit, char **bytes, size_t *length, writeros_error *error)
{
    struct stat status;
    int descriptor = -1;
    char *buffer = NULL;
    size_t offset = 0U;
    *bytes = NULL;
    *length = 0U;
    if(reject_symlink(path, error) != 0) return -1;
    if(stat(path, &status) != 0) {
        writeros_error_set(error, errno == ENOENT ? WRITEROS_ERROR_NOT_FOUND : WRITEROS_ERROR_IO,
                           path, errno, "Unable to inspect file: %s", strerror(errno));
        return -1;
    }
    if(!S_ISREG(status.st_mode)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0, "Path is not a regular file");
        return -1;
    }
    if(status.st_size < 0 || (uint64_t)status.st_size > limit) {
        writeros_error_set(error, WRITEROS_ERROR_FILE_TOO_LARGE, path, 0,
                           "File exceeds %zu bytes", limit);
        return -1;
    }
    buffer = malloc((size_t)status.st_size + 1U);
    if(buffer == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate file buffer");
        return -1;
    }
#ifdef _WIN32
    descriptor = writeros_open(path, _O_RDONLY | _O_BINARY);
#else
    descriptor = writeros_open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_BINARY);
#endif
    if(descriptor < 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to open file: %s", strerror(errno));
        goto failure;
    }
    while(offset < (size_t)status.st_size) {
#ifdef _WIN32
        unsigned int request = (size_t)status.st_size - offset > (size_t)UINT_MAX ?
                               UINT_MAX : (unsigned int)((size_t)status.st_size - offset);
        int received = writeros_read(descriptor, buffer + offset, request);
#else
        ssize_t received = writeros_read(descriptor, buffer + offset, (size_t)status.st_size - offset);
#endif
        if(received < 0) {
            if(errno == EINTR) continue;
            writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Read failed: %s", strerror(errno));
            goto failure;
        }
        if(received == 0) {
            writeros_error_set(error, WRITEROS_ERROR_IO, path, EIO, "File changed during read");
            goto failure;
        }
        offset += (size_t)received;
    }
    buffer[offset] = '\0';
    (void)writeros_close(descriptor);
    *bytes = buffer;
    *length = offset;
    writeros_error_clear(error);
    return 0;

failure:
    if(descriptor >= 0) (void)writeros_close(descriptor);
    free(buffer);
    return -1;
}

static int read_regular_file(const char *path, char **bytes, size_t *length, writeros_error *error)
{
    return writeros_file_read(path, WRITEROS_MAX_JSON_SIZE, bytes, length, error);
}

int writeros_file_write(const char *path, const char *bytes, size_t length, bool verify, writeros_error *error)
{
    return atomic_write(path, bytes, length, false, verify, error);
}

#ifdef __linux__
/* Files in a private project directory are flushed together before publication. */
int writeros_file_write_staged(const char *path, const char *bytes, size_t length, writeros_error *error)
{
    if(inject(WRITEROS_SAVE_STAGE_OPEN_TEMP, path, error) != 0) return -1;
    int descriptor = open(path, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
    if(descriptor < 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to stage page: %s", strerror(errno));
        return -1;
    }
    int result = write_all(descriptor, bytes, length, WRITEROS_SAVE_STAGE_WRITE_TEMP, path, error);
    if(close(descriptor) != 0 && result == 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to close staged page: %s", strerror(errno));
        result = -1;
    }
    if(result != 0) (void)unlink(path);
    return result;
}
#endif

int writeros_file_remove(const char *path, writeros_error *error)
{
    char directory[1024];
    char base[512];
    if(split_path(path, directory, sizeof(directory), base, sizeof(base), error) != 0) return -1;
    if(writeros_unlink(path) != 0 && errno != ENOENT) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to clear saved draft: %s", strerror(errno));
        return -1;
    }
    return fsync_directory(directory, path, false, error);
}

int writeros_publish_new(const char *temporary, const char *path, writeros_error *error)
{
    char directory[1024];
    char name[512];
    if(split_path(path, directory, sizeof(directory), name, sizeof(name), error) != 0 ||
       reject_symlink(directory, error) != 0) return -1;
#ifdef _WIN32
    if(!MoveFileExA(temporary, path, MOVEFILE_WRITE_THROUGH)) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, (int)GetLastError(), "Unable to publish without overwriting");
        return -1;
    }
#elif defined(__linux__)
    if(syscall(SYS_renameat2, AT_FDCWD, temporary, AT_FDCWD, path, RENAME_NOREPLACE) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to publish without overwriting: %s",
                           strerror(errno));
        return -1;
    }
#else
    struct stat status;
    if(lstat(path, &status) == 0 || errno != ENOENT || rename(temporary, path) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to publish without overwriting");
        return -1;
    }
#endif
    return fsync_directory(directory, path, false, error);
}

int writeros_file_stream_new(const char *path, writeros_stream_fn write, void *context, writeros_error *error)
{
    char directory[1024];
    char name[512];
    char temporary[1100];
    char id[WRITEROS_UUID_STRING_SIZE];
    if(split_path(path, directory, sizeof(directory), name, sizeof(name), error) != 0 ||
       reject_symlink(directory, error) != 0 || writeros_uuid_generate(id, error) != 0) return -1;
    (void)snprintf(temporary, sizeof(temporary), "%s/.tmp-%s", directory, id);
#ifdef _WIN32
    int descriptor = writeros_open(temporary, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
    FILE *stream = descriptor >= 0 ? _fdopen(descriptor, "wb") : NULL;
#else
    int descriptor = writeros_open(temporary, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
    FILE *stream = descriptor >= 0 ? fdopen(descriptor, "wb") : NULL;
#endif
    if(stream == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to create temporary export: %s", strerror(errno));
        if(descriptor >= 0) {
            (void)writeros_close(descriptor);
            (void)writeros_unlink(temporary);
        }
        return -1;
    }
    int status = write(stream, context, error);
    if(status == 0 && (fflush(stream) != 0 || writeros_fsync(descriptor) != 0)) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to sync temporary export: %s", strerror(errno));
        status = -1;
    }
    if(fclose(stream) != 0 && status == 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to close temporary export: %s", strerror(errno));
        status = -1;
    }
    if(status == 0) status = writeros_publish_new(temporary, path, error);
    if(status != 0) (void)writeros_unlink(temporary);
    return status;
}

int writeros_directory(const char *path, bool create, bool exclusive, writeros_error *error)
{
    char parent[1024];
    char name[512];
    struct stat status;
    if(reject_symlink(path, error) != 0) return -1;
    if(stat(path, &status) != 0 && errno == ENOENT && create) {
        if(split_path(path, parent, sizeof(parent), name, sizeof(name), error) != 0 ||
           reject_symlink(parent, error) != 0) return -1;
#ifdef _WIN32
        int result = _mkdir(path);
#else
        int result = mkdir(path, 0700);
#endif
        if(result == 0) return fsync_directory(parent, path, false, error);
        if(errno != EEXIST || exclusive) {
            writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to create directory: %s", strerror(errno));
            return -1;
        }
    }
    if(reject_symlink(path, error) != 0) return -1;
    if(stat(path, &status) != 0) {
        writeros_error_set(error, errno == ENOENT ? WRITEROS_ERROR_NOT_FOUND : WRITEROS_ERROR_IO,
                           path, errno, "Unable to inspect directory: %s", strerror(errno));
        return -1;
    }
#ifdef _WIN32
    bool directory = (status.st_mode & _S_IFMT) == _S_IFDIR;
#else
    bool directory = S_ISDIR(status.st_mode);
#endif
    if(!directory || exclusive) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0,
                           directory ? "Directory already exists" : "Path is not a directory");
        return -1;
    }
    writeros_error_clear(error);
    return 0;
}

int writeros_pages_directory(const char *book_path, char *path, size_t size, bool create, writeros_error *error)
{
    char parent[1024];
    char name[512];
    struct stat status;
    int length;
    if(split_path(book_path, parent, sizeof(parent), name, sizeof(name), error) != 0) return -1;
    length = snprintf(path, size, "%s/pages", parent);
    if(length < 0 || (size_t)length >= size) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, book_path, ENAMETOOLONG, "Pages path is too long");
        return -1;
    }
    if(reject_symlink(parent, error) != 0 || reject_symlink(path, error) != 0) return -1;
    if(stat(path, &status) != 0 && errno == ENOENT && create) {
#ifdef _WIN32
        int result = _mkdir(path);
#else
        int result = mkdir(path, 0700);
#endif
        if(result == 0 && fsync_directory(parent, path, false, error) != 0) return -1;
        if(result != 0 && errno != EEXIST) {
            writeros_error_set(error, WRITEROS_ERROR_IO, path, errno, "Unable to create pages directory: %s", strerror(errno));
            return -1;
        }
    }
    if(reject_symlink(path, error) != 0) return -1;
    if(stat(path, &status) != 0) {
        writeros_error_set(error, errno == ENOENT ? WRITEROS_ERROR_NOT_FOUND : WRITEROS_ERROR_IO,
                           path, errno, "Unable to inspect pages directory: %s", strerror(errno));
        return -1;
    }
#ifdef _WIN32
    if((status.st_mode & _S_IFMT) != _S_IFDIR) {
#else
    if(!S_ISDIR(status.st_mode)) {
#endif
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0, "Pages path is not a directory");
        return -1;
    }
    writeros_error_clear(error);
    return 0;
}

/* Compare with the exact file loaded or last committed by this process. */
static uint64_t storage_revision(const char *bytes, size_t length)
{
    uint64_t revision = UINT64_C(14695981039346656037);
    for(size_t index = 0U; index < length; ++index) {
        revision ^= (unsigned char)bytes[index];
        revision *= UINT64_C(1099511628211);
    }
    return revision == 0U ? 1U : revision;
}

static int load_legacy_pages(writeros_node *node, const char *path, writeros_error *error)
{
    if(node->content_file != NULL) {
        bool recovered;
        if(writeros_document_load(path, node->content_file, &node->text, &recovered, error) != 0) return -1;
        free(node->content_file);
        node->content_file = NULL;
    }
    for(size_t index = 0U; index < node->child_count; ++index) {
        if(load_legacy_pages(node->children[index], path, error) != 0) return -1;
    }
    return 0;
}

static int open_book_bytes(const char *path, const char *bytes, size_t length,
                           writeros_book **out, writeros_error *error)
{
    writeros_book *book = NULL;
    if(writeros_book_parse(bytes, length, &book, error) != 0) return -1;
    if(book->legacy_storage) {
        for(size_t index = 0U; index < book->child_count; ++index) {
            if(load_legacy_pages(book->children[index], path, error) != 0) {
                writeros_book_destroy(book);
                return -1;
            }
        }
        book->dirty = true;
    }
    book->storage_revision = storage_revision(bytes, length);
    *out = book;
    return 0;
}

int writeros_book_load(const char *path, writeros_book **out, writeros_error *error)
{
    char *bytes;
    size_t length;
    int result;
    if(out != NULL) *out = NULL;
    if(path == NULL || out == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "path", 0,
                           "Book path or output is missing");
        return -1;
    }
    if(read_regular_file(path, &bytes, &length, error) != 0) return -1;
    result = open_book_bytes(path, bytes, length, out, error);
    free(bytes);
    return result;
}

static int backup_path_for(const char *path, char *output, size_t size, writeros_error *error)
{
    char directory[1024];
    char base[512];
    int result;
    if(split_path(path, directory, sizeof(directory), base, sizeof(base), error) != 0) return -1;
    result = snprintf(output, size, "%s%c.%s.bak", directory,
#ifdef _WIN32
                      '\\',
#else
                      '/',
#endif
                      base);
    if(result < 0 || (size_t)result >= size) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, path, ENAMETOOLONG,
                           "Backup path is too long");
        return -1;
    }
    return 0;
}

static int save_conflict(const char *path, writeros_error *error)
{
    writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, path, 0,
                       "The book file changed outside WriterOS. Save stopped. Use Reload Book to open the external copy.");
    return -1;
}

int writeros_book_save(writeros_book *book, const char *path, writeros_error *error)
{
    char *json = NULL;
    size_t json_length = 0U;
    writeros_book *round_trip = NULL;
    writeros_book *existing = NULL;
    char *existing_bytes = NULL;
    size_t existing_length = 0U;
    char backup[1800];
    char *now = NULL;
    struct stat status;
    int result = -1;

    if(book == NULL || path == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "path", 0,
                           "Book or destination path is missing");
        return -1;
    }
    if(!book->dirty) {
        writeros_error_clear(error);
        return 0;
    }
    now = writeros_now_utc(error);
    if(now == NULL) return -1;
    free(book->modified_utc);
    book->modified_utc = now;
    if(writeros_book_serialize(book, &json, &json_length, error) != 0) goto cleanup;
    if(writeros_book_parse(json, json_length, &round_trip, error) != 0) goto cleanup;
    writeros_book_destroy(round_trip);
    round_trip = NULL;

    if(stat(path, &status) == 0) {
        if(read_regular_file(path, &existing_bytes, &existing_length, error) != 0) goto cleanup;
        if(book->storage_revision != 0U &&
           storage_revision(existing_bytes, existing_length) != book->storage_revision) {
            (void)save_conflict(path, error);
            goto cleanup;
        }
        if(writeros_book_parse(existing_bytes, existing_length, &existing, error) != 0) goto cleanup;
        if(existing->legacy_storage) {
            char legacy[1800];
            int used = snprintf(legacy, sizeof(legacy), "%s.legacy", path);
            if(used < 0 || (size_t)used >= sizeof(legacy)) {
                writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, path, ENAMETOOLONG, "Legacy backup path is too long");
                goto cleanup;
            }
            if(reject_symlink(legacy, error) != 0) goto cleanup;
            struct stat original;
            if(stat(legacy, &original) != 0 &&
               (errno != ENOENT || atomic_write(legacy, existing_bytes, existing_length, true, false, error) != 0)) goto cleanup;
        }
        writeros_book_destroy(existing);
        existing = NULL;
        if(backup_path_for(path, backup, sizeof(backup), error) != 0 ||
           atomic_write(backup, existing_bytes, existing_length, true, false, error) != 0) goto cleanup;
    }
    else if(errno != ENOENT) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno,
                           "Unable to inspect existing book: %s", strerror(errno));
        goto cleanup;
    }
    else if(book->storage_revision != 0U) {
        (void)save_conflict(path, error);
        goto cleanup;
    }
    if(atomic_write(path, json, json_length, false, true, error) != 0) {
        /* A directory fsync can fail after rename. Keep the new revision for a retry. */
        char *published = NULL;
        size_t published_length;
        if(read_regular_file(path, &published, &published_length, NULL) == 0 &&
           published_length == json_length && memcmp(published, json, json_length) == 0) {
            book->storage_revision = storage_revision(json, json_length);
        }
        free(published);
        goto cleanup;
    }
    book->dirty = false;
    book->legacy_storage = false;
    book->storage_revision = storage_revision(json, json_length);
    writeros_error_clear(error);
    result = 0;

cleanup:
    writeros_book_destroy(round_trip);
    writeros_book_destroy(existing);
    free(existing_bytes);
    free(json);
    return result;
}

int writeros_seed_if_absent(const char *destination,
                            const char *sample,
                            writeros_error *error)
{
    struct stat status;
    char *bytes = NULL;
    size_t length = 0U;
    writeros_book *validated = NULL;
    int result = -1;
    if(destination == NULL || sample == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "path", 0,
                           "Seed destination or sample path is missing");
        return -1;
    }
    if(stat(destination, &status) == 0) {
        writeros_error_clear(error);
        return 0;
    }
    if(errno != ENOENT) {
        writeros_error_set(error, WRITEROS_ERROR_IO, destination, errno,
                           "Unable to inspect seed destination: %s", strerror(errno));
        return -1;
    }
    if(read_regular_file(sample, &bytes, &length, error) != 0 ||
       writeros_book_parse(bytes, length, &validated, error) != 0) goto cleanup;
    if(atomic_write(destination, bytes, length, false, true, error) != 0) goto cleanup;
    result = 0;

cleanup:
    writeros_book_destroy(validated);
    free(bytes);
    return result;
}

static int preserve_corrupt_primary(const char *path, writeros_error *error)
{
    struct stat status;
    char preserved[1800];
    char random_id[WRITEROS_UUID_STRING_SIZE];
    if(stat(path, &status) != 0) {
        if(errno == ENOENT) return 0;
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno,
                           "Unable to inspect corrupt primary: %s", strerror(errno));
        return -1;
    }
    if(writeros_uuid_generate(random_id, error) != 0) return -1;
    if(snprintf(preserved, sizeof(preserved), "%s.corrupt.%s", path, random_id) < 0 ||
       strlen(preserved) + 1U >= sizeof(preserved)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, path, ENAMETOOLONG,
                           "Corrupt-file preservation path is too long");
        return -1;
    }
#ifdef _WIN32
    if(!CopyFileA(path, preserved, TRUE)) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, (int)GetLastError(),
                           "Unable to preserve the corrupt primary");
        return -1;
    }
#else
    if(link(path, preserved) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, path, errno,
                           "Unable to preserve the corrupt primary: %s", strerror(errno));
        return -1;
    }
#endif
    return 0;
}

bool writeros_book_has_valid_backup(const char *path)
{
    char backup[1800];
    writeros_book *book = NULL;
    writeros_error error;
    if(path == NULL || backup_path_for(path, backup, sizeof(backup), &error) != 0 ||
       writeros_book_load(backup, &book, &error) != 0) return false;
    writeros_book_destroy(book);
    return true;
}

int writeros_book_recover_backup(const char *path, writeros_book **out, writeros_error *error)
{
    char backup[1800];
    char *bytes = NULL;
    size_t length = 0U;
    writeros_book *book = NULL;
    int result = -1;
    if(out != NULL) *out = NULL;
    if(path == NULL || out == NULL || backup_path_for(path, backup, sizeof(backup), error) != 0) return -1;
    if(read_regular_file(backup, &bytes, &length, error) != 0) {
        if(error != NULL && error->code == WRITEROS_ERROR_NOT_FOUND) {
            writeros_error_set(error, WRITEROS_ERROR_BACKUP_UNAVAILABLE, backup, ENOENT,
                               "No last-known-good backup is available");
        }
        goto cleanup;
    }
    if(open_book_bytes(path, bytes, length, &book, error) != 0 ||
       preserve_corrupt_primary(path, error) != 0 ||
       atomic_write(path, bytes, length, false, true, error) != 0) goto cleanup;
    *out = book;
    book = NULL;
    result = 0;

cleanup:
    writeros_book_destroy(book);
    free(bytes);
    return result;
}

