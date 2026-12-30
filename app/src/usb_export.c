#define _GNU_SOURCE
#include "usb_export.h"
#include "core_internal.h"
#include "writeros/export.h"
#include "writeros/persistence.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef WRITEROS_ARCHIVE_HELPER
#define WRITEROS_ARCHIVE_HELPER "/usr/libexec/writeros-export-book"
#endif

extern char **environ;
static const char *const extensions[] = {".md", ".html", ".docx", ".zip"};

bool writeros_export_filename(const char *name, writeros_export_format format)
{
    size_t length = strlen(name);
    const char *suffix = strrchr(name, '.');
    return *name != '.' && length < WRITEROS_ARCHIVE_NAME && strpbrk(name, "/\\") == NULL &&
           suffix != NULL && strcasecmp(suffix, extensions[format]) == 0;
}

static int archive_book(int source, int destination, char *operation)
{
    char *const arguments[] = {"python3", "-I", WRITEROS_ARCHIVE_HELPER, operation, NULL};
    posix_spawn_file_actions_t actions;
    int result = posix_spawn_file_actions_init(&actions);
    if(result != 0) return result;
    result = posix_spawn_file_actions_adddup2(&actions, destination, STDOUT_FILENO);
    if(result == 0) result = posix_spawn_file_actions_adddup2(&actions, source, 3);
    pid_t child;
    if(result == 0) result = posix_spawn(&child, "/usr/bin/python3", &actions, NULL, arguments, environ);
    (void)posix_spawn_file_actions_destroy(&actions);
    if(result != 0) return result;
    int status;
    pid_t waited;
    do waited = waitpid(child, &status, 0);
    while(waited < 0 && errno == EINTR);
    if(waited < 0) return errno;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : EIO;
}

static unsigned next_index(int directory_fd, const char *stem, const char *extension)
{
    int fd = openat(directory_fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if(fd < 0) return 0U;
    DIR *directory = fdopendir(fd);
    if(directory == NULL) {
        (void)close(fd);
        return 0U;
    }
    unsigned next = 1U;
    size_t prefix = strlen(stem);
    struct dirent *entry;
    errno = 0;
    while((entry = readdir(directory)) != NULL) {
        if(strncmp(entry->d_name, stem, prefix) != 0) continue;
        const char *digits = entry->d_name + prefix;
        size_t count = strspn(digits, "0123456789");
        if(count < 3U || count > 6U || strcmp(digits + count, extension) != 0) continue;
        unsigned index = 0U;
        for(size_t digit = 0; digit < count; ++digit) index = index * 10U + (unsigned)(digits[digit] - '0');
        if(index >= next) next = index + 1U;
    }
    int failure = errno;
    (void)closedir(directory);
    if(failure == 0) return next;
    errno = failure;
    return 0U;
}

/* M15-05: Both archive formats read the same validated book JSON. */
int writeros_export_to_fd(const writeros_book *book, const char *path, int output,
                          writeros_export_format format, writeros_error *error)
{
    if(format == WRITEROS_EXPORT_MARKDOWN || format == WRITEROS_EXPORT_HTML) {
        int duplicate = dup(output);
        if(duplicate < 0) return errno;
        FILE *stream = fdopen(duplicate, "wb");
        if(stream == NULL) {
            int failure = errno;
            (void)close(duplicate);
            return failure;
        }
        int result = writeros_export_text(book, path, stream, format == WRITEROS_EXPORT_HTML, error);
        int closed = fclose(stream);
        return result != 0 ? EIO : closed == 0 ? 0 : errno;
    }
    char *json = NULL;
    size_t length;
    if(writeros_book_serialize(book, &json, &length, error) != 0) return EIO;
    int source = memfd_create("writeros-book-export", MFD_CLOEXEC);
    if(source < 0) {
        free(json);
        return errno;
    }
    FILE *manifest = fdopen(source, "w+b");
    int result;
    if(manifest == NULL) {
        result = errno;
        (void)close(source);
    }
    else {
        result = fwrite(json, 1U, length, manifest) == length && fseek(manifest, 0L, SEEK_SET) == 0 ?
                 archive_book(source, output, format == WRITEROS_EXPORT_WORD ? "docx" : "zip") : EIO;
        (void)fclose(manifest);
    }
    free(json);
    return result;
}

int writeros_import_zip_book(const char *path, writeros_book **out, writeros_error *error)
{
    *out = NULL;
    struct stat status;
    int source = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    FILE *temporary = NULL;
    char *bytes = NULL;
    int result = -1;
    if(source < 0 || fstat(source, &status) != 0 || !S_ISREG(status.st_mode) ||
       status.st_size > (off_t)WRITEROS_MAX_JSON_SIZE + 1024 * 1024) goto invalid;
    int spool = memfd_create("writeros-book-import", MFD_CLOEXEC);
    if(spool >= 0) {
        temporary = fdopen(spool, "w+b");
        if(temporary == NULL) (void)close(spool);
    }
    if(temporary == NULL || archive_book(source, fileno(temporary), "unzip") != 0 ||
       fstat(fileno(temporary), &status) != 0 || status.st_size <= 0 ||
       status.st_size > (off_t)WRITEROS_MAX_JSON_SIZE || fseek(temporary, 0L, SEEK_SET) != 0) goto invalid;
    size_t length = (size_t)status.st_size;
    bytes = malloc(length);
    if(bytes == NULL || fread(bytes, 1U, length, temporary) != length) goto invalid;
    if(writeros_book_parse(bytes, length, out, error) != 0) goto cleanup;
    if((*out)->legacy_storage) {
        writeros_book_destroy(*out);
        *out = NULL;
        goto invalid;
    }
    result = 0;
    goto cleanup;

invalid:
    writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, path, 0,
                       "Choose a WriterOS ZIP that contains one complete book.json");
cleanup:
    free(bytes);
    if(temporary != NULL) (void)fclose(temporary);
    if(source >= 0) (void)close(source);
    return result;
}

static int export_stem(const char *title, char stem[218], writeros_error *error)
{
    char date[16], prefix[201];
    time_t now = time(NULL);
    struct tm local;
    if(localtime_r(&now, &local) == NULL || strftime(date, sizeof(date), "%Y-%m-%d", &local) == 0U) {
        writeros_error_set(error, WRITEROS_ERROR_IO, title, 0, "Unable to determine the export date");
        return -1;
    }
    size_t length = strlen(title);
    if(length >= sizeof(prefix)) {
        length = sizeof(prefix) - 1U;
        while(((unsigned char)title[length] & 0xc0U) == 0x80U) --length;
    }
    for(size_t index = 0; index < length; ++index) {
        unsigned char ch = (unsigned char)title[index];
        prefix[index] = ch < 32U || strchr("<>:\"/\\|?*", ch) != NULL ? '-' : (char)ch;
    }
    prefix[length] = '\0';
    (void)snprintf(stem, 218U, "%s-%s-", prefix, date);
    return 0;
}

static bool unchanged_target(int directory, const writeros_export_target *target)
{
    struct stat current;
    const struct stat *previous = &target->identity;
    if(fstatat(directory, target->name, &current, AT_SYMLINK_NOFOLLOW) != 0) return false;
    return S_ISREG(current.st_mode) && current.st_dev == previous->st_dev && current.st_ino == previous->st_ino &&
           current.st_size == previous->st_size && current.st_mtim.tv_sec == previous->st_mtim.tv_sec &&
           current.st_mtim.tv_nsec == previous->st_mtim.tv_nsec && current.st_ctim.tv_sec == previous->st_ctim.tv_sec &&
           current.st_ctim.tv_nsec == previous->st_ctim.tv_nsec;
}

int writeros_export_to_directory(const writeros_book *book, const char *book_path, int directory,
                                 writeros_export_format format, const writeros_export_target *replace,
                                 char name[WRITEROS_ARCHIVE_NAME], writeros_error *error)
{
    char uuid[WRITEROS_UUID_STRING_SIZE], temporary[64], stem[218];
    name[0] = '\0';
    if((unsigned)format >= sizeof(extensions) / sizeof(extensions[0])) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, book_path, 0, "Unknown export format");
        return -1;
    }
    if(replace != NULL && (!writeros_export_filename(replace->name, format) || !unchanged_target(directory, replace))) {
        writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, replace->name, 0, "The export changed. Choose the file again.");
        return -1;
    }
    if(writeros_book_validate(book, error) != 0 || (replace == NULL && export_stem(book->title, stem, error) != 0) ||
       writeros_uuid_generate(uuid, error) != 0) return -1;
    const char *extension = extensions[format];
    (void)snprintf(temporary, sizeof(temporary), ".writeros-export-%s.tmp", uuid);
    int output = openat(directory, temporary, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    writeros_error_clear(error);
    int failure = output < 0 ? errno : writeros_export_to_fd(book, book_path, output, format, error);
    if(output >= 0) {
        if(failure == 0 && fsync(output) != 0) failure = errno;
        if(close(output) != 0 && failure == 0) failure = errno;
    }
    bool published = false;
    if(failure == 0 && replace != NULL) {
        (void)snprintf(name, WRITEROS_ARCHIVE_NAME, "%s", replace->name);
        if(!unchanged_target(directory, replace)) {
            failure = ESTALE;
            writeros_error_set(error, WRITEROS_ERROR_NOT_ALLOWED, name, failure, "The export changed. Choose the file again.");
        }
        else if(renameat(directory, temporary, directory, name) == 0) published = true;
        else failure = errno;
    }
    else if(failure == 0) {
        unsigned index = next_index(directory, stem, extension);
        failure = index == 0U ? errno : EEXIST;
        for(; index > 0U && index <= 999999U; ++index) {
            (void)snprintf(name, WRITEROS_ARCHIVE_NAME, "%s%03u%s", stem, index, extension);
            if(syscall(SYS_renameat2, directory, temporary, directory, name, RENAME_NOREPLACE) == 0) {
                published = true;
                break;
            }
            failure = errno;
            if(failure != EEXIST) break;
        }
    }
    if(published) {
        if(fsync(directory) == 0) return 0;
        writeros_error_set(error, WRITEROS_ERROR_DURABILITY, name, errno, "Export written but storage flush failed");
        return -1;
    }
    if(output >= 0) (void)unlinkat(directory, temporary, 0);
    if(error->code == WRITEROS_OK)
        writeros_error_set(error, WRITEROS_ERROR_IO, book_path, failure, "Unable to export book: %s", strerror(failure));
    return -1;
}
