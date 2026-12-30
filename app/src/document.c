#include "core_internal.h"
#include "writeros/document.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <dirent.h>
#endif

enum { PAGE_PATH_SIZE = 1152 };

int writeros_document_count(const char *text, size_t *words, size_t *characters)
{
    size_t length = strlen(text);
    size_t word_count = 0U;
    size_t character_count = 0U;
    bool in_word = false;
    if(length > WRITEROS_MAX_PAGE_BYTES) return -1;
    for(size_t offset = 0U; offset < length;) {
        uint32_t scalar;
        size_t used;
        bool word;
        if(writeros_utf8_decode((const unsigned char *)text + offset, length - offset, &scalar, &used) != 0) return -1;
        if(scalar < 32U && scalar != '\t' && scalar != '\n' && scalar != '\r') return -1;
        word = !writeros_unicode_is_whitespace(scalar);
        if(word && !in_word) ++word_count;
        in_word = word;
        ++character_count;
        offset += used;
    }
    if(words != NULL) *words = word_count;
    if(characters != NULL) *characters = character_count;
    return 0;
}

static int paths_for(const char *book_path, const char *content_file, bool create, char *page, char *draft,
                     writeros_error *error)
{
    char directory[1024];
    if(writeros_content_path_check(content_file, "contentFile", error) != 0 ||
       writeros_pages_directory(book_path, directory, sizeof(directory), create, error) != 0) return -1;
    (void)snprintf(page, PAGE_PATH_SIZE, "%s/%s", directory, content_file + 6U);
    (void)snprintf(draft, PAGE_PATH_SIZE, "%s/%s.draft", directory, content_file + 6U);
    return 0;
}

static int read_page(const char *path, char **text, writeros_error *error)
{
    size_t length;
    if(writeros_file_read(path, WRITEROS_MAX_PAGE_BYTES, text, &length, error) != 0) {
        if(error->code != WRITEROS_ERROR_NOT_FOUND) return -1;
        writeros_error_clear(error);
        return 0;
    }
    if(strlen(*text) != length || writeros_document_count(*text, NULL, NULL) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UTF8, path, 0, "Page contains invalid UTF-8 or control bytes");
        free(*text);
        *text = NULL;
        return -1;
    }
    return 0;
}

int writeros_document_load(const char *book_path, const char *content_file, char **text,
                           bool *recovered, writeros_error *error)
{
    char page_path[PAGE_PATH_SIZE];
    char draft_path[PAGE_PATH_SIZE];
    char *page = NULL;
    char *draft = NULL;
    writeros_error local_error;
    if(error == NULL) error = &local_error;
    *text = NULL;
    *recovered = false;
    if(paths_for(book_path, content_file, false, page_path, draft_path, error) != 0) {
        if(error->code != WRITEROS_ERROR_NOT_FOUND) return -1;
    }
    else if(read_page(page_path, &page, error) != 0 || read_page(draft_path, &draft, error) != 0) {
        free(page);
        return -1;
    }
    if(draft != NULL && (page == NULL || strcmp(draft, page) != 0)) {
        *recovered = true;
        free(page);
        page = draft;
    }
    else free(draft);
    if(page == NULL) page = writeros_string_duplicate("");
    if(page == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, content_file, errno, "Unable to allocate page buffer");
        return -1;
    }
    *text = page;
    writeros_error_clear(error);
    return 0;
}

int writeros_document_journal(const char *book_path, const char *content_file, const char *text,
                              writeros_error *error)
{
    char page[PAGE_PATH_SIZE];
    char draft[PAGE_PATH_SIZE];
    if(writeros_document_count(text, NULL, NULL) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, content_file, 0, "Page must be UTF-8 and at most 64 KiB");
        return -1;
    }
    if(paths_for(book_path, content_file, true, page, draft, error) != 0) return -1;
    return writeros_file_write(draft, text, strlen(text), true, error);
}

int writeros_document_save(const char *book_path, const char *content_file, const char *text,
                           writeros_error *error)
{
    char page[PAGE_PATH_SIZE];
    char draft[PAGE_PATH_SIZE];
    if(writeros_document_count(text, NULL, NULL) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, content_file, 0, "Page must be UTF-8 and at most 64 KiB");
        return -1;
    }
    if(paths_for(book_path, content_file, true, page, draft, error) != 0 ||
       writeros_file_write(page, text, strlen(text), true, error) != 0) return -1;
    return writeros_file_remove(draft, error);
}

int writeros_document_discard_draft(const char *book_path, const char *content_file, writeros_error *error)
{
    char path[PAGE_PATH_SIZE];
    char draft[PAGE_PATH_SIZE];
    if(paths_for(book_path, content_file, false, path, draft, error) != 0) {
        return error->code == WRITEROS_ERROR_NOT_FOUND ? 0 : -1;
    }
    return writeros_file_remove(draft, error);
}

typedef struct {
    const char *name;
    bool found;
} page_entry;

static void collect_pages(const writeros_node *node, page_entry *entries, size_t *count)
{
    if(node->type == WRITEROS_NODE_PAGE && node->content_file != NULL) {
        entries[(*count)++].name = node->content_file + 6U;
    }
    for(size_t index = 0U; index < node->child_count; ++index) collect_pages(node->children[index], entries, count);
}

static int compare_pages(const void *left, const void *right)
{
    return strcmp(((const page_entry *)left)->name, ((const page_entry *)right)->name);
}

static void check_entry(const char *name, page_entry *entries, size_t count, size_t *orphaned)
{
    char path[64];
    page_entry key = {.name = name, .found = false};
    page_entry *match;
    bool draft = strlen(name) == 45U && strcmp(name + 39U, ".draft") == 0;
    if(!draft && strlen(name) != 39U) return;
    (void)snprintf(path, sizeof(path), "pages/%.39s", name);
    if(writeros_content_path_check(path, "contentFile", NULL) != 0) return;
    key.name = path + 6U;
    match = bsearch(&key, entries, count, sizeof(*entries), compare_pages);
    if(match == NULL) ++*orphaned;
    else if(!draft) match->found = true;
}

int writeros_document_check(const char *book_path, const writeros_book *book,
                            size_t *missing, size_t *orphaned, writeros_error *error)
{
    char directory[1024];
    size_t count = 0U;
    size_t capacity = writeros_book_node_count(book);
    page_entry *entries = calloc(capacity + 1U, sizeof(*entries));
    int result = 0;
    writeros_error local_error;
    if(error == NULL) error = &local_error;
    *missing = 0U;
    *orphaned = 0U;
    if(entries == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, book_path, errno, "Unable to check page files");
        return -1;
    }
    for(size_t index = 0U; index < book->child_count; ++index) collect_pages(book->children[index], entries, &count);
    qsort(entries, count, sizeof(*entries), compare_pages);
    if(writeros_pages_directory(book_path, directory, sizeof(directory), false, error) != 0) {
        result = error->code == WRITEROS_ERROR_NOT_FOUND ? 0 : -1;
    }
    else {
#ifdef _WIN32
        char pattern[1040];
        struct _finddata_t entry;
        (void)snprintf(pattern, sizeof(pattern), "%s/*", directory);
        intptr_t listing = _findfirst(pattern, &entry);
        if(listing != -1) {
            do {
                if((entry.attrib & _A_SUBDIR) == 0U) check_entry(entry.name, entries, count, orphaned);
            } while(_findnext(listing, &entry) == 0);
            (void)_findclose(listing);
        }
        else if(errno != ENOENT) result = -1;
#else
        DIR *listing = opendir(directory);
        if(listing == NULL) result = -1;
        else {
            struct dirent *entry;
            errno = 0;
            while((entry = readdir(listing)) != NULL) check_entry(entry->d_name, entries, count, orphaned);
            if(errno != 0) result = -1;
            (void)closedir(listing);
        }
#endif
        if(result != 0) writeros_error_set(error, WRITEROS_ERROR_IO, directory, errno, "Unable to list page files");
    }
    for(size_t index = 0U; index < count; ++index) if(!entries[index].found) ++*missing;
    free(entries);
    if(result == 0) writeros_error_clear(error);
    return result;
}
