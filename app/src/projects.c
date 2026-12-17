#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "writeros/projects.h"
#include "writeros/document.h"
#include "writeros/persistence.h"
#include "writeros/settings.h"
#include "core_internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define remove_directory _rmdir
#else
#include <dirent.h>
#include <unistd.h>
#ifdef __linux__
#include <fcntl.h>
#endif
#define remove_directory rmdir
#endif

static int join(char path[WRITEROS_PROJECT_PATH], const char *parent, const char *name, writeros_error *error)
{
    int length = snprintf(path, WRITEROS_PROJECT_PATH, "%s/%s", parent, name);
    if(length >= 0 && (size_t)length < WRITEROS_PROJECT_PATH) return 0;
    writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, parent, ENAMETOOLONG, "Book path is too long");
    return -1;
}

int writeros_project_directory(const char *data, const char *name, bool create,
                               char path[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    if(writeros_directory(data, false, false, error) != 0 || join(path, data, name, error) != 0) return -1;
    return writeros_directory(path, create, false, error);
}

static bool folder_component(const char *name)
{
    return name[0] != '\0' && name[0] != '.' && strlen(name) < WRITEROS_BOOK_FOLDER && strpbrk(name, "/\\:") == NULL;
}

int writeros_project_path(const char *directory, const char *id,
                          char path[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    char bundle[WRITEROS_PROJECT_PATH];
    if(!folder_component(id)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, directory, 0, "Invalid book folder name");
        return -1;
    }
    if(writeros_directory(directory, false, false, error) != 0 || join(bundle, directory, id, error) != 0 ||
       writeros_directory(bundle, false, false, error) != 0) return -1;
    return join(path, bundle, "book.json", error);
}

static int parent_folder(const char *path, char directory[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    const char *separator = strrchr(path, '/');
    if(separator == NULL || (size_t)(separator - path) >= WRITEROS_PROJECT_PATH) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, path, 0, "Book directory is missing");
        return -1;
    }
    size_t length = (size_t)(separator - path);
    memcpy(directory, path, length);
    directory[length] = '\0';
    return 0;
}

static int archive_path(const char *book_path, char path[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    char directory[WRITEROS_PROJECT_PATH];
    if(parent_folder(book_path, directory, error) != 0) return -1;
    return join(path, directory, ".archived", error);
}

int writeros_project_archive(const char *book_path, bool archived, writeros_error *error)
{
    char flag[WRITEROS_PROJECT_PATH];
    if(archive_path(book_path, flag, error) != 0) return -1;
    return archived ? writeros_file_write(flag, "archived\n", 9U, true, error) : writeros_file_remove(flag, error);
}

static int collect_entry(const char *directory, const char *name, writeros_project_entry **entries,
                         size_t *count, size_t *capacity, writeros_error *error)
{
    char path[WRITEROS_PROJECT_PATH];
    char flag[WRITEROS_PROJECT_PATH];
    char *bytes = NULL;
    size_t length = 0U;
    writeros_book *book = NULL;
    writeros_error ignored;
    if(writeros_project_path(directory, name, path, &ignored) != 0) return 0;
    if(writeros_book_load(path, &book, &ignored) != 0) {
        /* A folder published by another application may lack a manifest. */
        if(ignored.code == WRITEROS_ERROR_NOT_FOUND) return 0;
    }
    if(*count == *capacity) {
        size_t available = *capacity == 0U ? 16U : *capacity * 2U;
        writeros_project_entry *new_entries = realloc(*entries, available * sizeof(**entries));
        if(new_entries == NULL) {
            writeros_book_destroy(book);
            writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, directory, errno, "Unable to list books");
            return -1;
        }
        *entries = new_entries;
        *capacity = available;
    }
    writeros_project_entry *entry = &(*entries)[*count];
    memset(entry, 0, sizeof(*entry));
    (void)snprintf(entry->id, sizeof(entry->id), "%s", name);
    if(book != NULL) {
        (void)snprintf(entry->book_id, sizeof(entry->book_id), "%s", book->id);
        (void)snprintf(entry->modified, sizeof(entry->modified), "%s", book->modified_utc);
    }
    entry->title = writeros_string_duplicate(book != NULL ? book->title : name);
    writeros_book_destroy(book);
    if(entry->title == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, directory, errno, "Unable to copy book title");
        return -1;
    }
    if(archive_path(path, flag, &ignored) == 0 &&
       writeros_file_read(flag, 32U, &bytes, &length, &ignored) == 0) {
        entry->archived = length == 9U && memcmp(bytes, "archived\n", 9U) == 0;
        free(bytes);
    }
    ++*count;
    return 0;
}

static int by_title(const void *left, const void *right)
{
    const writeros_project_entry *a = left;
    const writeros_project_entry *b = right;
    int order = strcmp(a->title, b->title);
    return order != 0 ? order : strcmp(b->modified, a->modified);
}

void writeros_projects_free(writeros_project_entry *entries, size_t count)
{
    for(size_t index = 0; index < count; ++index) free(entries[index].title);
    free(entries);
}

int writeros_projects_list(const char *directory, writeros_project_entry **entries,
                           size_t *count, writeros_error *error)
{
    size_t capacity = 0U;
    int result = 0;
    *entries = NULL;
    *count = 0U;
    if(writeros_directory(directory, false, false, error) != 0) return -1;
#ifdef _WIN32
    char pattern[WRITEROS_PROJECT_PATH];
    struct _finddata_t entry;
    if(join(pattern, directory, "*", error) != 0) return -1;
    intptr_t listing = _findfirst(pattern, &entry);
    if(listing != -1) {
        do {
            if(collect_entry(directory, entry.name, entries, count, &capacity, error) != 0) {
                result = -1;
                break;
            }
        } while(_findnext(listing, &entry) == 0);
        (void)_findclose(listing);
    }
    else if(errno != ENOENT) result = -1;
#else
    DIR *listing = opendir(directory);
    if(listing == NULL) result = -1;
    else {
        for(;;) {
            errno = 0;
            struct dirent *entry = readdir(listing);
            if(entry == NULL) {
                if(errno != 0) result = -1;
                break;
            }
            if(collect_entry(directory, entry->d_name, entries, count, &capacity, error) != 0) {
                result = -1;
                break;
            }
        }
        (void)closedir(listing);
    }
#endif
    if(result == 0) {
        if(*count > 1U) qsort(*entries, *count, sizeof(**entries), by_title);
        return 0;
    }
    if(error != NULL && error->code == WRITEROS_OK) {
        writeros_error_set(error, WRITEROS_ERROR_IO, directory, errno, "Unable to list book directory");
    }
    writeros_projects_free(*entries, *count);
    *entries = NULL;
    *count = 0U;
    return -1;
}

static int copy_pages(writeros_node *node, const char *source, const char *destination, bool fresh,
                      writeros_error *error)
{
    if(node->type == WRITEROS_NODE_PAGE) {
        char *text;
        bool recovered;
        if(writeros_document_load(source, node->content_file, &text, &recovered, error) != 0) return -1;
        if(fresh) {
            char id[WRITEROS_UUID_STRING_SIZE];
            if(writeros_uuid_generate(id, error) != 0) {
                free(text);
                return -1;
            }
            memcpy(node->content_file + 6U, id, sizeof(id) - 1U);
        }
        int result = 0;
        if(text[0] != '\0') {
#ifdef __linux__
            char pages[WRITEROS_PROJECT_PATH];
            char path[WRITEROS_PROJECT_PATH];
            if(writeros_pages_directory(destination, pages, sizeof(pages), true, error) != 0 ||
               join(path, pages, node->content_file + sizeof("pages/") - 1U, error) != 0) result = -1;
            else result = writeros_file_write_staged(path, text, strlen(text), error);
#else
            result = writeros_document_save(destination, node->content_file, text, error);
#endif
        }
        free(text);
        return result;
    }
    for(size_t index = 0; index < node->child_count; ++index) {
        if(copy_pages(node->children[index], source, destination, fresh, error) != 0) return -1;
    }
    return 0;
}

static int copy_project_pages(const writeros_book *book, const char *source, const char *manifest,
                              const char *staging, bool fresh, writeros_error *error)
{
    int result = 0;
#ifdef __linux__
    int filesystem = open(staging, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if(filesystem < 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, staging, errno, "Unable to open staged book: %s", strerror(errno));
        return -1;
    }
#else
    (void)staging;
#endif
    for(size_t index = 0U; result == 0 && index < book->child_count; ++index) {
        result = copy_pages(book->children[index], source, manifest, fresh, error);
    }
#ifdef __linux__
    if(result == 0 && syncfs(filesystem) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_DURABILITY, staging, errno,
                           "Unable to flush staged book pages: %s", strerror(errno));
        result = -1;
    }
    (void)close(filesystem);
#endif
    return result;
}

static void remove_staged_pages(const writeros_node *node, const char *directory)
{
    if(node->type == WRITEROS_NODE_PAGE) {
        char page[WRITEROS_PROJECT_PATH];
        if(join(page, directory, node->content_file, NULL) == 0) (void)remove(page);
    }
    for(size_t index = 0; index < node->child_count; ++index) remove_staged_pages(node->children[index], directory);
}

/* Preserve title spelling where NTFS and Windows Explorer permit it. */
static void book_folder(const char *title, char name[WRITEROS_BOOK_FOLDER])
{
    size_t used = 0U;
    for(; title[used] != '\0' && used < 240U; ++used) {
        unsigned char byte = (unsigned char)title[used];
        name[used] = byte < 32U || strchr("<>:\"/\\|?*", (int)byte) != NULL ? '_' : (char)byte;
    }
    while(((unsigned char)title[used] & 0xc0U) == 0x80U) --used;
    while(used > 0U && (name[used - 1U] == ' ' || name[used - 1U] == '.')) --used;
    name[used] = '\0';
    if(used == 0U) (void)snprintf(name, WRITEROS_BOOK_FOLDER, "Book");
    if(name[0] == '.') name[0] = '_';
    char stem[9] = {0};
    size_t length = strcspn(name, ".");
    if(length >= sizeof(stem)) return;
    for(size_t i = 0U; i < length; ++i) stem[i] = name[i] >= 'a' && name[i] <= 'z' ? (char)(name[i] - 32) : name[i];
    if(strcmp(stem, "CON") == 0 || strcmp(stem, "PRN") == 0 || strcmp(stem, "AUX") == 0 || strcmp(stem, "NUL") == 0 ||
       ((strncmp(stem, "COM", 3U) == 0 || strncmp(stem, "LPT", 3U) == 0) && length == 4U && stem[3] >= '0' && stem[3] <= '9')) {
        memmove(name + 1, name, strlen(name) + 1U);
        name[0] = '_';
    }
}

static int copy_book(const char *directory, const char *source_path, const writeros_book *source, bool named,
                     char path[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    char id[WRITEROS_UUID_STRING_SIZE];
    char pending[64];
    char name[WRITEROS_BOOK_FOLDER];
    char bundle[WRITEROS_PROJECT_PATH];
    char temporary[WRITEROS_PROJECT_PATH];
    char manifest[WRITEROS_PROJECT_PATH];
    writeros_book *book;
    char *json;
    size_t length;
    int result = -1;
    if(writeros_directory(directory, false, false, error) != 0 || writeros_uuid_generate(id, error) != 0) return -1;
    (void)snprintf(pending, sizeof(pending), ".pending-%s", id);
    if(named) book_folder(source->title, name);
    else (void)snprintf(name, sizeof(name), "%s", id);
    if(join(bundle, directory, name, error) != 0) return -1;
    if(named) {
        struct stat occupied;
        for(unsigned int suffix = 2U; stat(bundle, &occupied) == 0; ++suffix) {
            char alternative[WRITEROS_BOOK_FOLDER];
            if(suffix > 10000U) {
                writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, directory, 0, "Choose another book name");
                return -1;
            }
            (void)snprintf(alternative, sizeof(alternative), "%.245s (%u)", name, suffix);
            if(join(bundle, directory, alternative, error) != 0) return -1;
        }
    }
    if(join(path, bundle, "book.json", error) != 0 ||
       join(temporary, directory, pending, error) != 0 || join(manifest, temporary, "book.json", error) != 0 ||
       writeros_book_serialize(source, &json, &length, error) != 0) return -1;
    int parsed = writeros_book_parse(json, length, &book, error);
    free(json);
    if(parsed != 0) return -1;
    book->dirty = true;
    if(writeros_directory(temporary, true, true, error) != 0) goto done;
    if(source_path != NULL && copy_project_pages(book, source_path, manifest, temporary, false, error) != 0) goto cleanup;
    if(writeros_book_save(book, manifest, error) != 0 || writeros_publish_new(temporary, bundle, error) != 0) goto cleanup;
    result = 0;
    goto done;

cleanup:
    for(size_t index = 0; index < book->child_count; ++index) remove_staged_pages(book->children[index], temporary);
    char pages[WRITEROS_PROJECT_PATH];
    if(join(pages, temporary, "pages", NULL) == 0) (void)remove_directory(pages);
    (void)remove(manifest);
    (void)remove_directory(temporary);
done:
    writeros_book_destroy(book);
    return result;
}

int writeros_project_copy(const char *directory, const char *source_path, const writeros_book *source,
                          char path[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    return copy_book(directory, source_path, source, true, path, error);
}

int writeros_book_folder_rename(const char *path, const char *title, writeros_error *error)
{
    writeros_book *book = NULL;
    char name[WRITEROS_BOOK_FOLDER];
    char old[WRITEROS_PROJECT_PATH], parent[WRITEROS_PROJECT_PATH], next[WRITEROS_PROJECT_PATH];
    char manifest[WRITEROS_PROJECT_PATH];
    int result = -1;
    if(writeros_book_load(path, &book, error) != 0) return -1;
    if(writeros_book_set_title(book, title, error) != 0 || parent_folder(path, old, error) != 0 ||
       parent_folder(old, parent, error) != 0) goto done;
    book_folder(book->title, name);
    if(join(next, parent, name, error) != 0 || join(manifest, next, "book.json", error) != 0) goto done;
    bool moved = strcmp(old, next) != 0;
    if(moved && writeros_publish_new(old, next, error) != 0) goto done;
    if(!book->dirty || writeros_book_save(book, manifest, error) == 0) result = 0;
    else if(moved) (void)writeros_publish_new(next, old, NULL);
done:
    writeros_book_destroy(book);
    return result;
}

int writeros_book_snapshots(const char *path, bool create, char folder[WRITEROS_PROJECT_PATH], writeros_error *error)
{
    char book[WRITEROS_PROJECT_PATH];
    if(parent_folder(path, book, error) != 0) return -1;
    return writeros_project_directory(book, "Snapshots", create, folder, error);
}

int writeros_snapshot_save(const char *path, const writeros_book *book, writeros_error *error)
{
    char folder[WRITEROS_PROJECT_PATH], snapshot[WRITEROS_PROJECT_PATH];
    if(writeros_book_snapshots(path, true, folder, error) != 0) return -1;
    return copy_book(folder, path, book, false, snapshot, error);
}

int writeros_snapshot_restore(const char *path, const char *snapshot, const writeros_book *current,
                              writeros_book **restored, writeros_error *error)
{
    char folder[WRITEROS_PROJECT_PATH];
    writeros_book *book;
    *restored = NULL;
    if(writeros_book_load(snapshot, &book, error) != 0) return -1;
    if(strcmp(current->id, book->id) != 0) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, snapshot, 0, "This snapshot belongs to another book");
        writeros_book_destroy(book);
        return -1;
    }
    /* Fresh content paths keep the previous on-disk book and drafts intact until
       a single atomic manifest save publishes all restored pages together. */
    book->dirty = true;
    if(writeros_book_set_title(book, current->title, error) != 0 || parent_folder(path, folder, error) != 0 ||
       copy_project_pages(book, snapshot, path, folder, true, error) != 0 || writeros_book_save(book, path, error) != 0) {
        writeros_book_destroy(book);
        return -1;
    }
    *restored = book;
    return 0;
}

int writeros_project_remember(const char *data, const char *book_path, writeros_error *error)
{
    char directory[WRITEROS_PROJECT_PATH];
    writeros_settings settings;
    if(writeros_settings_load(data, false, &settings, error) != 0) return -1;
    settings.library_open = book_path == NULL;
    if(settings.library_open) return writeros_settings_save(data, &settings, error);
    if(join(directory, data, WRITEROS_BOOKS_DIRECTORY, error) != 0) return -1;
    size_t prefix = strlen(directory);
    size_t length = strlen(book_path);
    const char *suffix = strrchr(book_path, '/');
    if(length <= prefix + 11U || strncmp(book_path, directory, prefix) != 0 || book_path[prefix] != '/' ||
       suffix <= book_path + prefix + 1U || strcmp(suffix, "/book.json") != 0 ||
       (size_t)(suffix - (book_path + prefix + 1U)) >= sizeof(settings.active_book)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, book_path, 0, "Book is outside the book library");
        return -1;
    }
    size_t folder_length = (size_t)(suffix - (book_path + prefix + 1U));
    memcpy(settings.active_book, book_path + prefix + 1U, folder_length);
    settings.active_book[folder_length] = '\0';
    if(!folder_component(settings.active_book)) {
        writeros_error_set(error, WRITEROS_ERROR_UNSAFE_PATH, book_path, 0, "Invalid book folder name");
        return -1;
    }
    return writeros_settings_save(data, &settings, error);
}

int writeros_project_start(const char *data, const char *sample, bool writable,
                           char path[WRITEROS_PROJECT_PATH], writeros_book **book, writeros_error *error)
{
    char directory[WRITEROS_PROJECT_PATH];
    writeros_settings settings;
    char *id = NULL;
    size_t length;
    int result;
    *book = NULL;
    if(join(path, data, "book.json", error) != 0 || writeros_directory(data, false, false, error) != 0 ||
       join(directory, data, WRITEROS_BOOKS_DIRECTORY, error) != 0 ||
       writeros_settings_load(data, writable, &settings, error) != 0) return -1;
    if(settings.library_open) {
        path[0] = '\0';
        return 0;
    }
    if(folder_component(settings.active_book)) {
        char archived[WRITEROS_PROJECT_PATH];
        result = writeros_project_path(directory, settings.active_book, path, error);
        if(result == 0) {
            if(archive_path(path, archived, error) != 0) return -1;
            if(writeros_file_read(archived, 32U, &id, &length, error) == 0) {
                bool is_archived = length == 9U && memcmp(id, "archived\n", 9U) == 0;
                free(id);
                if(!is_archived) return writeros_book_load(path, book, error);
            }
            else if(error->code == WRITEROS_ERROR_NOT_FOUND) return writeros_book_load(path, book, error);
            else return -1;
        }
        else if(error->code != WRITEROS_ERROR_NOT_FOUND) return -1;
    }
    if(writeros_directory(directory, writable, false, error) == 0) {
        writeros_project_entry *entries;
        size_t count;
        if(writeros_projects_list(directory, &entries, &count, error) != 0) return -1;
        for(size_t index = 0; index < count; ++index) {
            if(entries[index].archived) continue;
            result = writeros_project_path(directory, entries[index].id, path, error);
            writeros_projects_free(entries, count);
            if(result != 0) return -1;
            return writeros_book_load(path, book, error);
        }
        writeros_projects_free(entries, count);
    }
    else if(writable || error->code != WRITEROS_ERROR_NOT_FOUND) return -1;
    if(writeros_book_load(sample, book, error) != 0) return -1;
    if(!writable) return 0;
    if(writeros_project_copy(directory, sample, *book, path, error) != 0 ||
       writeros_project_remember(data, path, error) != 0) {
        writeros_book_destroy(*book);
        *book = NULL;
        return -1;
    }
    writeros_book_destroy(*book);
    return writeros_book_load(path, book, error);
}

int writeros_seed_fixture(const char *data, const char *manifest, writeros_error *error)
{
    char marker[WRITEROS_PROJECT_PATH], folder[WRITEROS_PROJECT_PATH], path[WRITEROS_PROJECT_PATH];
    char *flag;
    size_t length;
    if(join(marker, data, ".bigtestbook-seeded", error) != 0) return -1;
    if(writeros_file_read(marker, 16U, &flag, &length, error) == 0) {
        free(flag);
        return 0;
    }
    if(error->code != WRITEROS_ERROR_NOT_FOUND ||
       writeros_project_directory(data, WRITEROS_BOOKS_DIRECTORY, true, folder, error) != 0) return -1;
    writeros_book *book;
    if(writeros_book_load(manifest, &book, error) != 0) return -1;
    int result = writeros_project_path(folder, book->title, path, error);
    if(result != 0 && error->code == WRITEROS_ERROR_NOT_FOUND) result = writeros_project_copy(folder, manifest, book, path, error);
    writeros_book_destroy(book);
    if(result != 0) return -1;
    return writeros_file_write(marker, "seeded\n", 7U, true, error);
}
