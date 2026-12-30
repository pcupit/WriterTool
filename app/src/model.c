#include "core_internal.h"
#include "writeros/document.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <sys/random.h>
#include <unistd.h>
#endif

static writeros_entropy_fn entropy_provider;
static void *entropy_context;

static int system_entropy(void *buffer, size_t length, void *context);
static bool node_belongs_to_book(const writeros_book *book, const writeros_node *needle);
static int sibling_location(writeros_book *book,
                            writeros_node *node,
                            writeros_node ****children,
                            size_t **count,
                            size_t **capacity,
                            size_t *index);

void writeros_error_clear(writeros_error *error)
{
    if(error != NULL) {
        memset(error, 0, sizeof(*error));
        error->code = WRITEROS_OK;
    }
}

void writeros_error_set(writeros_error *error,
                        writeros_error_code code,
                        const char *path,
                        int system_errno,
                        const char *format,
                        ...)
{
    va_list arguments;

    if(error == NULL) return;
    writeros_error_clear(error);
    error->code = code;
    error->system_errno = system_errno;
    if(path != NULL) (void)snprintf(error->path, sizeof(error->path), "%s", path);
    if(format != NULL) {
        va_start(arguments, format);
        (void)vsnprintf(error->message, sizeof(error->message), format, arguments);
        va_end(arguments);
    }
}

const char *writeros_error_code_name(writeros_error_code code)
{
    static const char *const names[] = {
        "ok", "invalid-argument", "out-of-memory", "entropy", "parse",
        "invalid-format", "unsupported-version", "missing-property",
        "unknown-property", "invalid-uuid", "duplicate-id",
        "duplicate-content-path", "invalid-title", "invalid-utf8",
        "invalid-nesting", "unsafe-path", "depth-limit", "node-limit",
        "file-too-large", "io", "not-found", "not-allowed", "boundary",
        "durability", "backup-unavailable"
    };
    const size_t count = sizeof(names) / sizeof(names[0]);
    if((size_t)code >= count) return "unknown";
    return names[(size_t)code];
}

const char *writeros_node_type_name(writeros_node_type type)
{
    switch(type) {
        case WRITEROS_NODE_SECTION: return "section";
        case WRITEROS_NODE_CHAPTER: return "chapter";
        case WRITEROS_NODE_PAGE: return "page";
        default: return "invalid";
    }
}

char *writeros_string_duplicate(const char *value)
{
    size_t length;
    char *copy;

    if(value == NULL) return NULL;
    length = strlen(value);
    copy = malloc(length + 1U);
    if(copy != NULL) memcpy(copy, value, length + 1U);
    return copy;
}

int writeros_utf8_decode(const unsigned char *text, size_t remaining, uint32_t *scalar, size_t *used)
{
    uint32_t value;
    size_t length;
    uint32_t minimum;

    if(remaining == 0U || text[0] == 0U) return -1;
    if(text[0] < 0x80U) {
        *scalar = text[0];
        *used = 1U;
        return 0;
    }
    if((text[0] & 0xe0U) == 0xc0U) {
        value = text[0] & 0x1fU;
        length = 2U;
        minimum = 0x80U;
    }
    else if((text[0] & 0xf0U) == 0xe0U) {
        value = text[0] & 0x0fU;
        length = 3U;
        minimum = 0x800U;
    }
    else if((text[0] & 0xf8U) == 0xf0U) {
        value = text[0] & 0x07U;
        length = 4U;
        minimum = 0x10000U;
    }
    else return -1;
    if(remaining < length) return -1;
    for(size_t index = 1U; index < length; ++index) {
        if((text[index] & 0xc0U) != 0x80U) return -1;
        value = (value << 6U) | (text[index] & 0x3fU);
    }
    if(value < minimum || value > 0x10ffffU || (value >= 0xd800U && value <= 0xdfffU)) return -1;
    *scalar = value;
    *used = length;
    return 0;
}

bool writeros_unicode_is_whitespace(uint32_t scalar)
{
    return (scalar >= 0x09U && scalar <= 0x0dU) || scalar == 0x20U ||
           scalar == 0x85U || scalar == 0xa0U || scalar == 0x1680U ||
           (scalar >= 0x2000U && scalar <= 0x200aU) || scalar == 0x2028U ||
           scalar == 0x2029U || scalar == 0x202fU || scalar == 0x205fU ||
           scalar == 0x3000U;
}

int writeros_title_check(const char *title,
                         size_t *scalar_count,
                         bool *has_outer_whitespace,
                         writeros_error *error,
                         const char *path)
{
    const unsigned char *bytes = (const unsigned char *)title;
    size_t length;
    size_t offset = 0U;
    size_t count = 0U;
    bool any_non_whitespace = false;
    bool first_whitespace = false;
    bool last_whitespace = false;

    if(title == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_TITLE, path, 0, "Title is missing");
        return -1;
    }
    length = strlen(title);
    while(offset < length) {
        uint32_t scalar;
        size_t used;
        bool whitespace;
        if(writeros_utf8_decode(bytes + offset, length - offset, &scalar, &used) != 0) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_UTF8, path, 0,
                               "Title contains invalid UTF-8 at byte %zu", offset);
            return -1;
        }
        whitespace = writeros_unicode_is_whitespace(scalar);
        if(count == 0U) first_whitespace = whitespace;
        last_whitespace = whitespace;
        if(!whitespace) any_non_whitespace = true;
        ++count;
        if(count > WRITEROS_MAX_TITLE_SCALARS) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_TITLE, path, 0,
                               "Title exceeds %u Unicode scalar values", WRITEROS_MAX_TITLE_SCALARS);
            return -1;
        }
        offset += used;
    }
    if(!any_non_whitespace) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_TITLE, path, 0,
                           "Title must not be empty or whitespace-only");
        return -1;
    }
    if(scalar_count != NULL) *scalar_count = count;
    if(has_outer_whitespace != NULL) *has_outer_whitespace = first_whitespace || last_whitespace;
    return 0;
}

char *writeros_title_trim_copy(const char *title, writeros_error *error, const char *path)
{
    const unsigned char *bytes = (const unsigned char *)title;
    size_t length;
    size_t offset = 0U;
    size_t start = 0U;
    size_t end = 0U;
    bool found = false;
    char *copy;

    if(writeros_title_check(title, NULL, NULL, error, path) != 0) return NULL;
    length = strlen(title);
    while(offset < length) {
        uint32_t scalar;
        size_t used;
        (void)writeros_utf8_decode(bytes + offset, length - offset, &scalar, &used);
        if(!writeros_unicode_is_whitespace(scalar)) {
            if(!found) start = offset;
            found = true;
            end = offset + used;
        }
        offset += used;
    }
    copy = malloc((end - start) + 1U);
    if(copy == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate title");
        return NULL;
    }
    memcpy(copy, title + start, end - start);
    copy[end - start] = '\0';
    return copy;
}

char *writeros_now_utc(writeros_error *error)
{
    time_t now = time(NULL);
    struct tm value;
    char text[32];

    if(now == (time_t)-1) {
        writeros_error_set(error, WRITEROS_ERROR_IO, "time", errno, "Unable to read the system clock");
        return NULL;
    }
#ifdef _WIN32
    if(gmtime_s(&value, &now) != 0) {
#else
    if(gmtime_r(&now, &value) == NULL) {
#endif
        writeros_error_set(error, WRITEROS_ERROR_IO, "time", errno, "Unable to convert the system clock");
        return NULL;
    }
    if(strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &value) == 0U) {
        writeros_error_set(error, WRITEROS_ERROR_IO, "time", 0, "Unable to format the system clock");
        return NULL;
    }
    return writeros_string_duplicate(text);
}

void writeros_set_entropy_provider(writeros_entropy_fn provider, void *context)
{
    entropy_provider = provider;
    entropy_context = context;
}

static int system_entropy(void *buffer, size_t length, void *context)
{
    (void)context;
#ifdef _WIN32
    if(length > (size_t)ULONG_MAX) return -1;
    return BCryptGenRandom(NULL, buffer, (ULONG)length, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0 ? 0 : -1;
#else
    unsigned char *cursor = buffer;
    while(length > 0U) {
        ssize_t received = getrandom(cursor, length, 0);
        if(received < 0) {
            if(errno == EINTR) continue;
            return -1;
        }
        if(received == 0) return -1;
        cursor += (size_t)received;
        length -= (size_t)received;
    }
    return 0;
#endif
}

bool writeros_uuid_is_canonical_v4(const char *uuid)
{
    static const size_t hyphens[] = {8U, 13U, 18U, 23U};
    if(uuid == NULL || strlen(uuid) != 36U) return false;
    for(size_t index = 0U; index < 36U; ++index) {
        bool hyphen = false;
        for(size_t item = 0U; item < sizeof(hyphens) / sizeof(hyphens[0]); ++item) {
            if(index == hyphens[item]) hyphen = true;
        }
        if(hyphen) {
            if(uuid[index] != '-') return false;
        }
        else if(!((uuid[index] >= '0' && uuid[index] <= '9') ||
                  (uuid[index] >= 'a' && uuid[index] <= 'f'))) return false;
    }
    return uuid[14] == '4' && strchr("89ab", uuid[19]) != NULL;
}

int writeros_uuid_generate(char out[WRITEROS_UUID_STRING_SIZE], writeros_error *error)
{
    unsigned char bytes[16];
    writeros_entropy_fn provider = entropy_provider != NULL ? entropy_provider : system_entropy;
    if(out == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "uuid", 0, "UUID output is missing");
        return -1;
    }
    if(provider(bytes, sizeof(bytes), entropy_context) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_ENTROPY, "uuid", errno,
                           "The operating system random source failed");
        return -1;
    }
    bytes[6] = (unsigned char)((bytes[6] & 0x0fU) | 0x40U);
    bytes[8] = (unsigned char)((bytes[8] & 0x3fU) | 0x80U);
    (void)snprintf(out, WRITEROS_UUID_STRING_SIZE,
                   "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                   bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
                   bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
    return 0;
}

writeros_book *writeros_book_create(const char *title, writeros_error *error)
{
    writeros_book *book = calloc(1U, sizeof(*book));
    if(book == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "project", errno, "Unable to allocate book");
        return NULL;
    }
    if(writeros_uuid_generate(book->id, error) != 0) goto failure;
    book->title = writeros_title_trim_copy(title, error, "project.title");
    if(book->title == NULL) goto failure;
    book->version = WRITEROS_BOOK_VERSION;
    book->created_utc = writeros_now_utc(error);
    if(book->created_utc == NULL) goto failure;
    book->modified_utc = writeros_string_duplicate(book->created_utc);
    if(book->modified_utc == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "project.modifiedUtc", errno,
                           "Unable to allocate book timestamp");
        goto failure;
    }
    book->dirty = true;
    writeros_error_clear(error);
    return book;

failure:
    writeros_book_destroy(book);
    return NULL;
}

int writeros_book_set_title(writeros_book *book, const char *title, writeros_error *error)
{
    char *trimmed = writeros_title_trim_copy(title, error, "project.title");
    if(trimmed == NULL) return -1;
    free(book->title);
    book->title = trimmed;
    book->dirty = true;
    writeros_error_clear(error);
    return 0;
}

void writeros_node_destroy(writeros_node *node)
{
    if(node == NULL) return;
    for(size_t index = 0U; index < node->child_count; ++index) writeros_node_destroy(node->children[index]);
    free(node->children);
    free(node->title);
    free(node->synopsis);
    free(node->content_file);
    free(node->text);
    free(node);
}

void writeros_node_prefix(const writeros_node *node, char prefix[32])
{
    static const char *const types[] = { "Section", "Chapter", "Page" };
    (void)snprintf(prefix, 32U, "%s %u", types[node->type], node->number);
}

void writeros_node_label(const writeros_node *node, char label[WRITEROS_NODE_LABEL_SIZE])
{
    char prefix[32];
    writeros_node_prefix(node, prefix);
    (void)snprintf(label, WRITEROS_NODE_LABEL_SIZE, "%s%s%s", prefix,
                   node->title[0] == '\0' ? "" : " — ", node->title);
}

void writeros_node_numbers_refresh(writeros_book *book)
{
    unsigned int chapters = 0U;
    unsigned int pages = 0U;
    for(size_t s = 0U; s < book->child_count; ++s) {
        writeros_node *section = book->children[s];
        section->number = (unsigned int)s + 1U;
        for(size_t c = 0U; c < section->child_count; ++c) {
            writeros_node *chapter = section->children[c];
            chapter->number = ++chapters;
            for(size_t p = 0U; p < chapter->child_count; ++p) {
                chapter->children[p]->number = ++pages;
            }
        }
    }
}

void writeros_book_destroy(writeros_book *book)
{
    if(book == NULL) return;
    for(size_t index = 0U; index < book->child_count; ++index) writeros_node_destroy(book->children[index]);
    free(book->children);
    free(book->title);
    free(book->created_utc);
    free(book->modified_utc);
    free(book);
}

static char *copy_node_name(const char *title, writeros_error *error, const char *path)
{
    if(title != NULL && *title != '\0') return writeros_title_trim_copy(title, error, path);
    char *name = writeros_string_duplicate("");
    if(name == NULL) writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate item name");
    return name;
}

writeros_node *writeros_node_create_known(writeros_node_type type,
                                          const char *id,
                                          const char *title,
                                          const char *content_file,
                                          writeros_error *error,
                                          const char *path)
{
    writeros_node *node = calloc(1U, sizeof(*node));
    if(node == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate node");
        return NULL;
    }
    if(id != NULL) (void)snprintf(node->id, sizeof(node->id), "%s", id);
    else if(writeros_uuid_generate(node->id, error) != 0) goto failure;
    node->type = type;
    node->title = copy_node_name(title, error, path);
    if(node->title == NULL) goto failure;
    if(content_file != NULL) {
        node->content_file = writeros_string_duplicate(content_file);
        if(node->content_file == NULL) {
            writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate content path");
            goto failure;
        }
    }
    else if(type == WRITEROS_NODE_PAGE && writeros_page_set_text(node, "", error) != 0) goto failure;
    return node;

failure:
    writeros_node_destroy(node);
    return NULL;
}

int writeros_page_set_text(writeros_node *page, const char *text, writeros_error *error)
{
    if(page == NULL || page->type != WRITEROS_NODE_PAGE || text == NULL ||
       writeros_document_count(text, NULL, NULL) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "text", 0,
                           "Page text must be UTF-8 and at most 64 KiB");
        return -1;
    }
    char *copy = writeros_string_duplicate(text);
    if(copy == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "text", errno, "Unable to copy page text");
        return -1;
    }
    free(page->text);
    page->text = copy;
    return 0;
}

int writeros_reserve_nodes(writeros_node ***items, size_t *capacity, size_t required, writeros_error *error)
{
    size_t next;
    writeros_node **resized;
    if(required <= *capacity) return 0;
    next = *capacity == 0U ? 4U : *capacity;
    while(next < required) {
        if(next > SIZE_MAX / 2U) {
            writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "children", 0, "Child array is too large");
            return -1;
        }
        next *= 2U;
    }
    resized = realloc(*items, next * sizeof(*resized));
    if(resized == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "children", errno, "Unable to grow child array");
        return -1;
    }
    *items = resized;
    *capacity = next;
    return 0;
}

int writeros_append_node(writeros_node ***children,
                         size_t *count,
                         size_t *capacity,
                         writeros_node *node,
                         writeros_node *parent,
                         writeros_error *error)
{
    if(writeros_reserve_nodes(children, capacity, *count + 1U, error) != 0) return -1;
    (*children)[*count] = node;
    ++(*count);
    node->parent = parent;
    return 0;
}

static const writeros_node *find_in_node(const writeros_node *node, const char *id)
{
    if(strcmp(node->id, id) == 0) return node;
    for(size_t index = 0U; index < node->child_count; ++index) {
        const writeros_node *found = find_in_node(node->children[index], id);
        if(found != NULL) return found;
    }
    return NULL;
}

const writeros_node *writeros_book_find_const(const writeros_book *book, const char *id)
{
    if(book == NULL || id == NULL) return NULL;
    for(size_t index = 0U; index < book->child_count; ++index) {
        const writeros_node *found = find_in_node(book->children[index], id);
        if(found != NULL) return found;
    }
    return NULL;
}

writeros_node *writeros_book_find(writeros_book *book, const char *id)
{
    return (writeros_node *)writeros_book_find_const(book, id);
}

static size_t node_count(const writeros_node *node)
{
    size_t count = 1U;
    for(size_t index = 0U; index < node->child_count; ++index) count += node_count(node->children[index]);
    return count;
}

size_t writeros_book_node_count(const writeros_book *book)
{
    size_t count = 0U;
    if(book == NULL) return 0U;
    for(size_t index = 0U; index < book->child_count; ++index) count += node_count(book->children[index]);
    return count;
}

size_t writeros_node_descendant_count(const writeros_node *node)
{
    return node == NULL ? 0U : node_count(node) - 1U;
}

static bool node_belongs_to_book(const writeros_book *book, const writeros_node *needle)
{
    if(book == NULL || needle == NULL) return false;
    return writeros_book_find_const(book, needle->id) == needle;
}

bool writeros_can_contain(const writeros_node *parent, writeros_node_type child)
{
    if(parent == NULL) return child == WRITEROS_NODE_SECTION;
    return (parent->type == WRITEROS_NODE_SECTION && child == WRITEROS_NODE_CHAPTER) ||
           (parent->type == WRITEROS_NODE_CHAPTER && child == WRITEROS_NODE_PAGE);
}

bool writeros_can_add(const writeros_book *book,
                      const writeros_node *selection,
                      writeros_node_type type)
{
    if(book == NULL || type < WRITEROS_NODE_SECTION || type > WRITEROS_NODE_PAGE) return false;
    if(selection != NULL && !node_belongs_to_book(book, selection)) return false;
    return type == WRITEROS_NODE_SECTION || writeros_can_contain(selection, type);
}

int writeros_book_add(writeros_book *book,
                      writeros_node *selection,
                      writeros_node_type type,
                      const char *title,
                      writeros_node **created,
                      writeros_error *error)
{
    writeros_node *parent = NULL;
    writeros_node ***children;
    size_t *count;
    size_t *capacity;
    writeros_node *node;

    if(created != NULL) *created = NULL;
    if(book == NULL || !writeros_can_add(book, selection, type)) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, "selection", 0,
                           "A %s cannot be added at the current selection", writeros_node_type_name(type));
        return -1;
    }
    if(writeros_book_node_count(book) >= WRITEROS_MAX_NODES) {
        writeros_error_set(error, WRITEROS_ERROR_NODE_LIMIT, "project.children", 0,
                           "The book already contains %u nodes", WRITEROS_MAX_NODES);
        return -1;
    }
    node = writeros_node_create_known(type, NULL, title, NULL, error, "title");
    if(node == NULL) return -1;

    size_t section_index = book->child_count;
    if(type == WRITEROS_NODE_SECTION) {
        if(selection != NULL && selection->type == WRITEROS_NODE_CHAPTER) {
            for(size_t i = 0U; i < book->child_count; ++i) {
                if(book->children[i] == selection->parent) {
                    section_index = i;
                    break;
                }
            }
        }
        selection = NULL;
    }
    if(selection == NULL) {
        children = &book->children;
        count = &book->child_count;
        capacity = &book->child_capacity;
    }
    else {
        parent = selection;
        children = &selection->children;
        count = &selection->child_count;
        capacity = &selection->child_capacity;
    }
    if(writeros_append_node(children, count, capacity, node, parent, error) != 0) {
        writeros_node_destroy(node);
        return -1;
    }
    if(type == WRITEROS_NODE_SECTION && section_index + 1U < *count) {
        memmove(*children + section_index + 1U, *children + section_index,
                (*count - section_index - 1U) * sizeof(**children));
        (*children)[section_index] = node;
    }
    writeros_node_numbers_refresh(book);
    book->dirty = true;
    if(created != NULL) *created = node;
    writeros_error_clear(error);
    return 0;
}

int writeros_book_rename(writeros_book *book,
                         writeros_node *node,
                         const char *title,
                         writeros_error *error)
{
    char *trimmed;
    if(book == NULL || !node_belongs_to_book(book, node)) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_FOUND, "selection", 0, "Selection is not in the book");
        return -1;
    }
    trimmed = copy_node_name(title, error, "title");
    if(trimmed == NULL) return -1;
    if(strcmp(trimmed, node->title) != 0) {
        free(node->title);
        node->title = trimmed;
        book->dirty = true;
    }
    else free(trimmed);
    writeros_error_clear(error);
    return 0;
}

int writeros_book_set_synopsis(writeros_book *book, writeros_node *node, const char *text,
                               writeros_error *error)
{
    if(!node_belongs_to_book(book, node)) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, "synopsis", 0, "Select a section, chapter, or page");
        return -1;
    }
    if(writeros_synopsis_check(text, "synopsis", error) != 0) return -1;
    if(strcmp(node->synopsis != NULL ? node->synopsis : "", text) != 0) {
        char *copy = *text != '\0' ? writeros_string_duplicate(text) : NULL;
        if(*text != '\0' && copy == NULL) {
            writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "synopsis", errno, "Unable to allocate summary text");
            return -1;
        }
        free(node->synopsis);
        node->synopsis = copy;
        book->dirty = true;
    }
    writeros_error_clear(error);
    return 0;
}

static int sibling_location(writeros_book *book,
                            writeros_node *node,
                            writeros_node ****children,
                            size_t **count,
                            size_t **capacity,
                            size_t *index)
{
    writeros_node **items;
    size_t item_count;
    if(node->parent != NULL) {
        items = node->parent->children;
        *children = &node->parent->children;
        *count = &node->parent->child_count;
        *capacity = &node->parent->child_capacity;
        item_count = node->parent->child_count;
    }
    else {
        items = book->children;
        *children = &book->children;
        *count = &book->child_count;
        *capacity = &book->child_capacity;
        item_count = book->child_count;
    }
    for(size_t current = 0U; current < item_count; ++current) {
        if(items[current] == node) {
            *index = current;
            return 0;
        }
    }
    return -1;
}

static writeros_node *neighbor(const writeros_book *book, const writeros_node *node, int direction)
{
    writeros_node *const *items = node->parent != NULL ? node->parent->children : book->children;
    size_t count = node->parent != NULL ? node->parent->child_count : book->child_count;
    for(size_t index = 0U; index < count; ++index) {
        if(items[index] == node) {
            if(direction < 0) return index > 0U ? items[index - 1U] : NULL;
            return index + 1U < count ? items[index + 1U] : NULL;
        }
    }
    return NULL;
}

static writeros_node *adjacent_parent(const writeros_book *book, const writeros_node *node, int direction)
{
    if(node->parent == NULL) return NULL;
    writeros_node *parent = neighbor(book, node->parent, direction);
    if(parent != NULL || node->type != WRITEROS_NODE_PAGE) return parent;

    writeros_node *section = node->parent->parent;
    while(section != NULL && (section = neighbor(book, section, direction)) != NULL) {
        if(section->child_count > 0U) {
            return section->children[direction < 0 ? section->child_count - 1U : 0U];
        }
    }
    return NULL;
}

static int reparent_at(writeros_book *book, writeros_node *node, writeros_node *destination,
                       bool first, writeros_error *error);

bool writeros_can_move(const writeros_book *book, const writeros_node *node, int direction)
{
    return (direction == -1 || direction == 1) && node_belongs_to_book(book, node) &&
           (neighbor(book, node, direction) != NULL || adjacent_parent(book, node, direction) != NULL);
}

int writeros_book_move(writeros_book *book, writeros_node *node, int direction, writeros_error *error)
{
    writeros_node ***children;
    size_t *count;
    size_t *capacity;
    size_t index;
    size_t destination;
    writeros_node *temporary;
    if((direction != -1 && direction != 1) || !node_belongs_to_book(book, node)) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "selection", 0, "Select an item in this book");
        return -1;
    }
    if(neighbor(book, node, direction) == NULL) {
        writeros_node *parent = adjacent_parent(book, node, direction);
        if(parent != NULL) return reparent_at(book, node, parent, direction > 0, error);
        writeros_error_set(error, WRITEROS_ERROR_BOUNDARY, "selection", 0,
                           "The selected item cannot move %s", direction < 0 ? "up" : "down");
        return -1;
    }
    if(sibling_location(book, node, &children, &count, &capacity, &index) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_FOUND, "selection", 0, "Selection is not in the book");
        return -1;
    }
    (void)count;
    (void)capacity;
    destination = direction < 0 ? index - 1U : index + 1U;
    temporary = (*children)[destination];
    (*children)[destination] = (*children)[index];
    (*children)[index] = temporary;
    writeros_node_numbers_refresh(book);
    book->dirty = true;
    writeros_error_clear(error);
    return 0;
}

static int reparent_at(writeros_book *book, writeros_node *node, writeros_node *destination,
                       bool first, writeros_error *error)
{
    writeros_node ***source;
    size_t *source_count;
    size_t *source_capacity;
    size_t source_index;
    writeros_node ***target;
    size_t *target_count;
    size_t *target_capacity;
    if(!node_belongs_to_book(book, node) ||
       (destination != NULL && !node_belongs_to_book(book, destination)) ||
       sibling_location(book, node, &source, &source_count, &source_capacity, &source_index) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_FOUND, "selection", 0, "Select an item in this book");
        return -1;
    }
    if(node->parent == destination || !writeros_can_contain(destination, node->type)) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, "selection", 0, "Choose a different eligible parent");
        return -1;
    }
    target = destination != NULL ? &destination->children : &book->children;
    target_count = destination != NULL ? &destination->child_count : &book->child_count;
    target_capacity = destination != NULL ? &destination->child_capacity : &book->child_capacity;
    if(writeros_reserve_nodes(target, target_capacity, *target_count + 1U, error) != 0) return -1;
    memmove(*source + source_index, *source + source_index + 1U,
            (*source_count - source_index - 1U) * sizeof(**source));
    --*source_count;
    if(first && *target_count > 0U) memmove(*target + 1U, *target, *target_count * sizeof(**target));
    (*target)[first ? 0U : *target_count] = node;
    ++*target_count;
    node->parent = destination;
    writeros_node_numbers_refresh(book);
    book->dirty = true;
    writeros_error_clear(error);
    return 0;
}

int writeros_book_reparent(writeros_book *book, writeros_node *node,
                           writeros_node *destination, writeros_error *error)
{
    return reparent_at(book, node, destination, false, error);
}

int writeros_book_delete(writeros_book *book,
                         writeros_node *node,
                         writeros_node **new_selection,
                         writeros_error *error)
{
    writeros_node ***children;
    size_t *count;
    size_t *capacity;
    size_t index;
    writeros_node *replacement;
    if(new_selection != NULL) *new_selection = NULL;
    if(book == NULL || node == NULL || !node_belongs_to_book(book, node) ||
       sibling_location(book, node, &children, &count, &capacity, &index) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_FOUND, "selection", 0, "Selection is not in the book");
        return -1;
    }
    (void)capacity;
    if(index + 1U < *count) replacement = (*children)[index + 1U];
    else if(index > 0U) replacement = (*children)[index - 1U];
    else replacement = node->parent;
    if(index + 1U < *count) {
        memmove(*children + index, *children + index + 1U,
                (*count - index - 1U) * sizeof(**children));
    }
    --(*count);
    writeros_node_destroy(node);
    writeros_node_numbers_refresh(book);
    book->dirty = true;
    if(new_selection != NULL) *new_selection = replacement;
    writeros_error_clear(error);
    return 0;
}

