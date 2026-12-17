#include "writeros/clipboard.h"
#include "writeros/document.h"
#include "core_internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct clipboard_item {
    char id[WRITEROS_UUID_STRING_SIZE];
    unsigned int number;
    writeros_node_type type;
    char *title;
    char *synopsis;
    char *text;
    struct clipboard_item *children;
    size_t child_count;
} clipboard_item;

struct writeros_clipboard {
    char book_id[WRITEROS_UUID_STRING_SIZE];
    clipboard_item *items;
    size_t count;
    size_t node_count;
    bool cut;
};

static int allocation_error(writeros_error *error)
{
    writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "clipboard", errno, "Unable to allocate Organizer clipboard");
    return -1;
}

static int capture_item(clipboard_item *item, const writeros_node *node, const char *path, bool cut,
                        writeros_error *error)
{
    memcpy(item->id, node->id, sizeof(item->id));
    item->number = node->number;
    item->type = node->type;
    if(cut) return 0;
    item->title = writeros_string_duplicate(node->title);
    if(node->synopsis != NULL) item->synopsis = writeros_string_duplicate(node->synopsis);
    if(item->title == NULL || (node->synopsis != NULL && item->synopsis == NULL)) return allocation_error(error);
    if(node->type == WRITEROS_NODE_PAGE) {
        bool recovered;
        return writeros_document_load(path, node->content_file, &item->text, &recovered, error);
    }
    if(node->child_count == 0U) return 0;
    item->children = calloc(node->child_count, sizeof(*item->children));
    if(item->children == NULL) return allocation_error(error);
    item->child_count = node->child_count;
    for(size_t index = 0U; index < item->child_count; ++index) {
        if(capture_item(&item->children[index], node->children[index], path, false, error) != 0) return -1;
    }
    return 0;
}

static void free_items(clipboard_item *items, size_t count)
{
    for(size_t index = 0U; index < count; ++index) {
        free_items(items[index].children, items[index].child_count);
        free(items[index].title);
        free(items[index].synopsis);
        free(items[index].text);
    }
    free(items);
}

void writeros_clipboard_destroy(writeros_clipboard *clipboard)
{
    if(clipboard == NULL) return;
    free_items(clipboard->items, clipboard->count);
    free(clipboard);
}

static int by_number(const void *left, const void *right)
{
    const clipboard_item *a = left;
    const clipboard_item *b = right;
    return (a->number > b->number) - (a->number < b->number);
}

writeros_clipboard *writeros_clipboard_capture(const writeros_book *book, const char *book_path,
                                               writeros_node *const *items, size_t count, bool cut,
                                               writeros_error *error)
{
    if(book == NULL || items == NULL || book_path == NULL || count == 0U || count > WRITEROS_MAX_NODES) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "clipboard", 0, "Select items in the Organizer");
        return NULL;
    }
    writeros_clipboard *clipboard = calloc(1U, sizeof(*clipboard));
    if(clipboard == NULL) {
        (void)allocation_error(error);
        return NULL;
    }
    clipboard->items = calloc(count, sizeof(*clipboard->items));
    if(clipboard->items == NULL) {
        (void)allocation_error(error);
        goto failure;
    }
    clipboard->count = count;
    clipboard->cut = cut;
    memcpy(clipboard->book_id, book->id, sizeof(clipboard->book_id));
    for(size_t index = 0U; index < count; ++index) {
        const writeros_node *node = items[index];
        if(node == NULL || writeros_book_find_const(book, node->id) != node || node->type != items[0]->type) {
            writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, "clipboard", 0, "Select items of one type in the same book");
            goto failure;
        }
        if(capture_item(&clipboard->items[index], node, book_path, cut, error) != 0) goto failure;
        clipboard->node_count += 1U + writeros_node_descendant_count(node);
    }
    qsort(clipboard->items, count, sizeof(*clipboard->items), by_number);
    for(size_t index = 1U; index < count; ++index) {
        if(clipboard->items[index - 1U].number == clipboard->items[index].number) {
            writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "clipboard", 0, "Duplicate selection");
            goto failure;
        }
    }
    writeros_error_clear(error);
    return clipboard;

failure:
    writeros_clipboard_destroy(clipboard);
    return NULL;
}

bool writeros_clipboard_can_paste(const writeros_clipboard *clipboard, const writeros_book *book,
                                  const writeros_node *destination)
{
    if(clipboard == NULL || book == NULL || destination == NULL ||
       writeros_book_find_const(book, destination->id) != destination) return false;
    writeros_node_type type = clipboard->items[0].type;
    if(type == WRITEROS_NODE_SECTION ? destination->type != WRITEROS_NODE_SECTION :
       !writeros_can_contain(destination, type)) return false;
    if(!clipboard->cut) return clipboard->node_count <= WRITEROS_MAX_NODES - writeros_book_node_count(book);
    if(strcmp(clipboard->book_id, book->id) != 0) return false;
    for(size_t index = 0U; index < clipboard->count; ++index) {
        const writeros_node *node = writeros_book_find_const(book, clipboard->items[index].id);
        if(node == NULL || node->type != type || node == destination) return false;
    }
    return true;
}

typedef struct {
    const writeros_book *book;
    const char *book_path;
    char pages[1024];
    writeros_node **created;
    size_t created_count;
} paste_copy;

static int write_page(FILE *stream, void *context, writeros_error *error)
{
    const char *text = context;
    size_t length = strlen(text);
    if(fwrite(text, 1U, length, stream) == length) return 0;
    writeros_error_set(error, WRITEROS_ERROR_IO, "clipboard", errno, "Unable to write copied page");
    return -1;
}

static int copy_item(paste_copy *copy, const clipboard_item *item, writeros_node **out, writeros_error *error)
{
    writeros_node *node = writeros_node_create_known(item->type, NULL, item->title, NULL, error, "clipboard");
    if(node == NULL) return -1;
    *out = node;
    for(size_t index = 0U; index < copy->created_count; ++index) {
        if(strcmp(copy->created[index]->id, node->id) == 0) goto duplicate;
    }
    if(writeros_book_find_const(copy->book, node->id) != NULL) goto duplicate;
    copy->created[copy->created_count++] = node;
    if(item->synopsis != NULL) {
        node->synopsis = writeros_string_duplicate(item->synopsis);
        if(node->synopsis == NULL) return allocation_error(error);
    }
    if(item->type == WRITEROS_NODE_PAGE) {
        char relative[64], path[1152];
        if(copy->pages[0] == '\0' && writeros_pages_directory(copy->book_path, copy->pages, sizeof(copy->pages), true, error) != 0) return -1;
        (void)snprintf(relative, sizeof(relative), "pages/%s.md", node->id);
        char *content = writeros_string_duplicate(relative);
        if(content == NULL) return allocation_error(error);
        (void)snprintf(path, sizeof(path), "%s/%s", copy->pages, content + 6U);
        if(writeros_file_stream_new(path, write_page, item->text, error) != 0) {
            free(content);
            return -1;
        }
        node->content_file = content;
    }
    if(writeros_reserve_nodes(&node->children, &node->child_capacity, item->child_count, error) != 0) return -1;
    for(size_t index = 0U; index < item->child_count; ++index) {
        node->children[index] = NULL;
        ++node->child_count;
        if(copy_item(copy, &item->children[index], &node->children[index], error) != 0) return -1;
        node->children[index]->parent = node;
    }
    return 0;

duplicate:
    writeros_error_set(error, WRITEROS_ERROR_DUPLICATE_ID, "clipboard", 0, "A copied item could not get a unique ID");
    return -1;
}

static size_t item_index(writeros_node *const *items, const writeros_node *node)
{
    size_t index = 0U;
    while(items[index] != node) ++index;
    return index;
}

static void detach(writeros_book *book, writeros_node *node)
{
    writeros_node *parent = node->parent;
    writeros_node **items = parent != NULL ? parent->children : book->children;
    size_t *count = parent != NULL ? &parent->child_count : &book->child_count;
    size_t index = item_index(items, node);
    --(*count);
    memmove(items + index, items + index + 1U, (*count - index) * sizeof(*items));
}

int writeros_clipboard_paste(const writeros_clipboard *clipboard, writeros_book *book, const char *book_path,
                             writeros_node *destination, writeros_node **first, writeros_error *error)
{
    if(first != NULL) *first = NULL;
    if(book_path == NULL || !writeros_clipboard_can_paste(clipboard, book, destination)) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, "clipboard", 0, "Select a valid destination for these items");
        return -1;
    }
    bool at_root = clipboard->items[0].type == WRITEROS_NODE_SECTION;
    writeros_node *parent = at_root ? NULL : destination;
    writeros_node ***target = at_root ? &book->children : &parent->children;
    size_t *count = at_root ? &book->child_count : &parent->child_count;
    size_t *capacity = at_root ? &book->child_capacity : &parent->child_capacity;
    if(writeros_reserve_nodes(target, capacity, *count + clipboard->count, error) != 0) return -1;

    writeros_node **items = calloc(clipboard->count, sizeof(*items));
    if(items == NULL) return allocation_error(error);
    paste_copy copy = { .book = book, .book_path = book_path };
    if(clipboard->cut) {
        for(size_t index = 0U; index < clipboard->count; ++index) items[index] = writeros_book_find(book, clipboard->items[index].id);
        for(size_t index = 0U; index < clipboard->count; ++index) detach(book, items[index]);
    }
    else {
        copy.created = calloc(clipboard->node_count, sizeof(*copy.created));
        if(copy.created == NULL) {
            free(items);
            return allocation_error(error);
        }
        for(size_t index = 0U; index < clipboard->count; ++index) {
            if(copy_item(&copy, &clipboard->items[index], &items[index], error) != 0) goto rollback;
        }
    }

    size_t offset = at_root ? item_index(*target, destination) + 1U : *count;
    memmove(*target + offset + clipboard->count, *target + offset, (*count - offset) * sizeof(**target));
    memcpy(*target + offset, items, clipboard->count * sizeof(*items));
    *count += clipboard->count;
    for(size_t index = 0U; index < clipboard->count; ++index) items[index]->parent = parent;
    if(first != NULL) *first = items[0];
    free(copy.created);
    free(items);
    writeros_node_numbers_refresh(book);
    book->dirty = true;
    writeros_error_clear(error);
    return 0;

rollback:
    for(size_t index = 0U; index < copy.created_count; ++index) {
        const char *file = copy.created[index]->content_file;
        if(file == NULL) continue;
        char path[1152];
        (void)snprintf(path, sizeof(path), "%s/%s", copy.pages, file + 6U);
        (void)writeros_file_remove(path, NULL);
    }
    for(size_t index = 0U; index < clipboard->count; ++index) writeros_node_destroy(items[index]);
    free(copy.created);
    free(items);
    return -1;
}
