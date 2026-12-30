#include "test.h"
#include "writeros/clipboard.h"
#include "writeros/settings.h"
#include "writeros/document.h"
#include "writeros/projects.h"
#include "writeros/export.h"
#include "writeros/replace.h"
#include "session.h"

#include <errno.h>
#include <sys/stat.h>
#ifdef __linux__
#include "usb_export.h"
#include <fcntl.h>
#endif

#ifdef _WIN32
#include <direct.h>
#define test_mkdir(path) _mkdir(path)
#define test_rmdir(path) _rmdir(path)
#else
#include <unistd.h>
#define test_mkdir(path) mkdir((path), 0700)
#define test_rmdir(path) rmdir(path)
#endif

typedef struct {
    writeros_save_stage stage;
} fault_context;

static int fail_stage(writeros_save_stage stage, void *context)
{
    const fault_context *fault = context;
    return stage == fault->stage ? -1 : 0;
}

static int make_test_directory(char *path, size_t size)
{
    static char run_id[WRITEROS_UUID_STRING_SIZE];
    writeros_error error;
    bool new_directory = run_id[0] == '\0';
    do {
        if(new_directory && writeros_uuid_generate(run_id, &error) != 0) return -1;
        int result = snprintf(path, size, "%s/out/test-%.8s", WRITEROS_SOURCE_ROOT, run_id);
        if(result < 0 || (size_t)result >= size) return -1;
        if(!new_directory || test_mkdir(path) == 0) return 0;
    } while(errno == EEXIST);
    run_id[0] = '\0';
    return -1;
}

static int copy_file_bytes(const char *source, const char *destination)
{
    size_t length;
    char *bytes = test_read_file(source, &length);
    FILE *file;
    if(bytes == NULL) return -1;
    file = fopen(destination, "wb");
    if(file == NULL || fwrite(bytes, 1U, length, file) != length || fclose(file) != 0) {
        if(file != NULL) (void)fclose(file);
        free(bytes);
        return -1;
    }
    free(bytes);
    return 0;
}

static void paths(char *directory, char *primary, char *sample, char *backup)
{
    (void)make_test_directory(directory, 1024U);
    (void)snprintf(primary, 1200U, "%s/book.json", directory);
    (void)snprintf(backup, 1200U, "%s/.book.json.bak", directory);
    (void)snprintf(sample, 1200U, "%s/sample/book.json", WRITEROS_SOURCE_ROOT);
    (void)remove(primary);
    (void)remove(backup);
}

static void test_seed_save_reload_backup(void)
{
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    writeros_book *book = NULL;
    writeros_book *reloaded = NULL;
    writeros_book *backup_book = NULL;
    writeros_error error;
    writeros_node *chapter;
    char id[WRITEROS_UUID_STRING_SIZE];
    paths(directory, primary, sample, backup);
    TEST_OK(writeros_seed_if_absent(primary, sample, &error), error);
    TEST_OK(writeros_book_load(primary, &book, &error), error);
    chapter = writeros_book_find(book, "d1b753d8-1180-46e3-88c3-ffce1d93a3e4");
    TEST_ASSERT(chapter != NULL);
    (void)snprintf(id, sizeof(id), "%s", chapter->id);
    TEST_OK(writeros_book_rename(book, chapter, "Saved title", &error), error);
    TEST_OK(writeros_book_save(book, primary, &error), error);
    TEST_CHECK(!book->dirty);
    TEST_OK(writeros_book_load(primary, &reloaded, &error), error);
    TEST_CHECK(strcmp(writeros_book_find(reloaded, id)->title, "Saved title") == 0);
    TEST_OK(writeros_book_load(backup, &backup_book, &error), error);
    TEST_CHECK(strcmp(writeros_book_find(backup_book, id)->title, "Arrival") == 0);
    writeros_book_destroy(backup_book);
    writeros_book_destroy(reloaded);
    writeros_book_destroy(book);
}

static void test_faults_preserve_primary(void)
{
    static const writeros_save_stage stages[] = {
        WRITEROS_SAVE_STAGE_OPEN_TEMP, WRITEROS_SAVE_STAGE_WRITE_TEMP,
        WRITEROS_SAVE_STAGE_FSYNC_TEMP, WRITEROS_SAVE_STAGE_BACKUP_OPEN,
        WRITEROS_SAVE_STAGE_BACKUP_WRITE, WRITEROS_SAVE_STAGE_BACKUP_FSYNC,
        WRITEROS_SAVE_STAGE_BACKUP_RENAME, WRITEROS_SAVE_STAGE_PRIMARY_RENAME
    };
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    writeros_error error;
    paths(directory, primary, sample, backup);
    for(size_t index = 0U; index < sizeof(stages) / sizeof(stages[0]); ++index) {
        writeros_book *book = NULL;
        writeros_book *still_valid = NULL;
        writeros_node *node;
        fault_context fault = {stages[index]};
        TEST_ASSERT(copy_file_bytes(sample, primary) == 0);
        (void)remove(backup);
        TEST_OK(writeros_book_load(primary, &book, &error), error);
        node = book->children[0];
        TEST_OK(writeros_book_rename(book, node, "Changed but unsaved", &error), error);
        writeros_set_persistence_fault_injector(fail_stage, &fault);
        TEST_CHECK(writeros_book_save(book, primary, &error) != 0);
        writeros_set_persistence_fault_injector(NULL, NULL);
        TEST_CHECK(book->dirty);
        TEST_OK(writeros_book_load(primary, &still_valid, &error), error);
        TEST_CHECK(strcmp(still_valid->children[0]->title, "Part One") == 0);
        writeros_book_destroy(still_valid);
        writeros_book_destroy(book);
    }
}

static void test_corrupt_recovery(void)
{
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    writeros_book *book = NULL;
    writeros_book *recovered = NULL;
    writeros_error error;
    FILE *file;
    paths(directory, primary, sample, backup);
    TEST_ASSERT(copy_file_bytes(sample, primary) == 0);
    TEST_OK(writeros_book_load(primary, &book, &error), error);
    TEST_OK(writeros_book_rename(book, book->children[0], "First save", &error), error);
    TEST_OK(writeros_book_save(book, primary, &error), error);
    writeros_book_destroy(book);
    book = NULL;
    file = fopen(primary, "wb");
    TEST_ASSERT(file != NULL);
    TEST_CHECK(fputs("{corrupt", file) >= 0);
    TEST_CHECK(fclose(file) == 0);
    TEST_CHECK(writeros_book_load(primary, &book, &error) != 0);
    TEST_OK(writeros_book_recover_backup(primary, &recovered, &error), error);
    TEST_CHECK(strcmp(recovered->children[0]->title, "Part One") == 0);
    writeros_book_destroy(recovered);
}

static void test_missing_backup(void)
{
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    writeros_book *book = NULL;
    writeros_error error;
    paths(directory, primary, sample, backup);
    TEST_ASSERT(copy_file_bytes(sample, primary) == 0);
    TEST_ERROR(writeros_book_recover_backup(primary, &book, &error),
               WRITEROS_ERROR_BACKUP_UNAVAILABLE, error);
}

#ifndef _WIN32
static void test_directory_fsync_failure(void)
{
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    writeros_book *book = NULL;
    writeros_book *on_disk = NULL;
    writeros_error error;
    fault_context fault = {WRITEROS_SAVE_STAGE_DIRECTORY_FSYNC};
    paths(directory, primary, sample, backup);
    TEST_ASSERT(copy_file_bytes(sample, primary) == 0);
    TEST_OK(writeros_book_load(primary, &book, &error), error);
    TEST_OK(writeros_book_rename(book, book->children[0], "Renamed before directory fsync", &error), error);
    writeros_set_persistence_fault_injector(fail_stage, &fault);
    TEST_ERROR(writeros_book_save(book, primary, &error), WRITEROS_ERROR_IO, error);
    writeros_set_persistence_fault_injector(NULL, NULL);
    TEST_CHECK(book->dirty);
    TEST_OK(writeros_book_load(primary, &on_disk, &error), error);
    TEST_CHECK(strcmp(on_disk->children[0]->title, "Renamed before directory fsync") == 0);
    writeros_book_destroy(on_disk);
    writeros_book_destroy(book);
}

static void test_symlink_and_permissions(void)
{
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    char symlink_path[1200];
    writeros_book *book = NULL;
    writeros_book *rejected = NULL;
    writeros_error error;
    struct stat status;
    paths(directory, primary, sample, backup);
    TEST_ASSERT(copy_file_bytes(sample, primary) == 0);
    TEST_OK(writeros_book_load(primary, &book, &error), error);
    TEST_OK(writeros_book_rename(book, book->children[0], "Restricted", &error), error);
    TEST_OK(writeros_book_save(book, primary, &error), error);
    TEST_CHECK(stat(primary, &status) == 0);
    TEST_CHECK((status.st_mode & 0777) == 0600);
    TEST_CHECK(stat(backup, &status) == 0);
    TEST_CHECK((status.st_mode & 0777) == 0600);
    (void)snprintf(symlink_path, sizeof(symlink_path), "%s/book-link.json", directory);
    (void)unlink(symlink_path);
    TEST_CHECK(symlink(primary, symlink_path) == 0);
    TEST_ERROR(writeros_book_load(symlink_path, &rejected, &error), WRITEROS_ERROR_UNSAFE_PATH, error);
    TEST_CHECK(rejected == NULL);
    (void)unlink(symlink_path);
    writeros_book_destroy(book);
}
#endif

static void test_document_journal(void)
{
    char directory[1024];
    char primary[1200];
    char sample[1200];
    char backup[1200];
    char pages[1100];
    char page_path[1200];
    char draft_path[1200];
    writeros_error error;
    writeros_book *book = NULL;
    const char *content_file;
    char *text = NULL;
    bool recovered;
    size_t words;
    size_t characters;
    size_t missing;
    size_t orphaned;
    fault_context fault = {WRITEROS_SAVE_STAGE_PRIMARY_RENAME};
    content_file = "pages/c3ee1b21-f4ba-4d2c-8522-983cfbe67bb5.md";
    paths(directory, primary, sample, backup);
    (void)snprintf(sample, sizeof(sample), "%s/app/tests/fixtures/book-v3.json", WRITEROS_SOURCE_ROOT);
    size_t manifest_size;
    char *manifest = test_read_file(sample, &manifest_size);
    TEST_ASSERT(manifest != NULL);
    TEST_OK(writeros_book_parse(manifest, manifest_size, &book, &error), error);
    free(manifest);
    (void)snprintf(pages, sizeof(pages), "%s/pages", directory);
    (void)snprintf(page_path, sizeof(page_path), "%s/%s", directory, content_file);
    (void)snprintf(draft_path, sizeof(draft_path), "%s/%s.draft", directory, content_file);
    (void)remove(page_path);
    (void)remove(draft_path);
    TEST_OK(writeros_document_load(primary, content_file, &text, &recovered, &error), error);
    TEST_CHECK(!recovered && strcmp(text, "") == 0);
    free(text);
    TEST_CHECK(writeros_document_count("Hello café\nworld", &words, &characters) == 0);
    TEST_CHECK(words == 3U && characters == 16U);
    TEST_CHECK(writeros_document_count("\xc0\x80", NULL, NULL) != 0);
    TEST_ERROR(writeros_document_journal(primary, "../draft.md", "Draft", &error), WRITEROS_ERROR_UNSAFE_PATH, error);
    TEST_OK(writeros_document_journal(primary, content_file, "Original", &error), error);
    TEST_OK(writeros_document_save(primary, content_file, "Original", &error), error);
    TEST_OK(writeros_document_journal(primary, content_file, "# café\nRecovered draft", &error), error);
    writeros_set_persistence_fault_injector(fail_stage, &fault);
    TEST_CHECK(writeros_document_save(primary, content_file, "# café\nRecovered draft", &error) != 0);
    writeros_set_persistence_fault_injector(NULL, NULL);
    text = test_read_file(page_path, &characters);
    TEST_ASSERT(text != NULL);
    TEST_CHECK(strcmp(text, "Original") == 0);
    free(text);
    TEST_OK(writeros_document_load(primary, content_file, &text, &recovered, &error), error);
    TEST_CHECK(recovered && strcmp(text, "# café\nRecovered draft") == 0);
    TEST_ASSERT(copy_file_bytes(sample, primary) == 0);
    writeros_book *converted = NULL;
    TEST_OK(writeros_book_load(primary, &converted, &error), error);
    TEST_CHECK(converted->dirty && converted->legacy_storage);
    TEST_CHECK(strcmp(converted->children[0]->children[0]->children[0]->text, text) == 0);
    TEST_OK(writeros_book_save(converted, primary, &error), error);
    writeros_book_destroy(converted);
    converted = NULL;
    TEST_OK(writeros_book_load(primary, &converted, &error), error);
    TEST_CHECK(!converted->legacy_storage && strcmp(converted->children[0]->children[0]->children[0]->text, text) == 0);
    writeros_book_destroy(converted);
    char original[1220];
    (void)snprintf(original, sizeof(original), "%s.legacy", primary);
    TEST_CHECK(remove(original) == 0);
    TEST_OK(writeros_document_save(primary, content_file, text, &error), error);
    free(text);
    TEST_OK(writeros_document_load(primary, content_file, &text, &recovered, &error), error);
    TEST_CHECK(!recovered && strcmp(text, "# café\nRecovered draft") == 0);
    free(text);
    TEST_OK(writeros_document_check(primary, book, &missing, &orphaned, &error), error);
    TEST_CHECK(missing == 4U && orphaned == 0U);
    TEST_OK(writeros_book_delete(book, book->children[0]->children[0]->children[0], NULL, &error), error);
    TEST_OK(writeros_document_check(primary, book, &missing, &orphaned, &error), error);
    TEST_CHECK(missing == 4U && orphaned == 1U);
    TEST_CHECK(remove(page_path) == 0);
    TEST_CHECK(test_rmdir(pages) == 0);
#ifndef _WIN32
    TEST_CHECK(symlink(directory, pages) == 0);
    TEST_ERROR(writeros_document_journal(primary, "pages/c3ee1b21-f4ba-4d2c-8522-983cfbe67bb5.md",
                                         "Draft", &error), WRITEROS_ERROR_UNSAFE_PATH, error);
    TEST_CHECK(unlink(pages) == 0);
#endif
    writeros_book_destroy(book);
}

static bool search_hit(const writeros_node *node, void *context)
{
    const writeros_node **hit = context;
    *hit = node;
    return false;
}

static void test_external_book_edit(void)
{
    char directory[1024], primary[1200], sample[1200], backup[1200];
    paths(directory, primary, sample, backup);
    writeros_book *first = NULL;
    writeros_book *stale = NULL;
    writeros_error error;
    TEST_OK(writeros_seed_if_absent(primary, sample, &error), error);
    TEST_OK(writeros_book_load(primary, &first, &error), error);
    TEST_OK(writeros_book_load(primary, &stale, &error), error);
    TEST_OK(writeros_book_set_title(first, "Saved elsewhere", &error), error);
    TEST_OK(writeros_book_save(first, primary, &error), error);
    TEST_OK(writeros_book_set_title(stale, "My unsaved title", &error), error);
    TEST_ERROR(writeros_book_save(stale, primary, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    writeros_book_destroy(first);
    writeros_book_destroy(stale);
    TEST_OK(writeros_book_load(primary, &first, &error), error);
    TEST_CHECK(strcmp(first->title, "Saved elsewhere") == 0);
    writeros_book_destroy(first);
}

static void test_project_workflow(void)
{
    char data[1024];
    char sample[1200];
    char first[WRITEROS_PROJECT_PATH];
    char backup[WRITEROS_PROJECT_PATH];
    char restored[WRITEROS_PROJECT_PATH];
    char snapshots[WRITEROS_PROJECT_PATH];
    char markdown[1200];
    char html[1200];
    writeros_error error;
    writeros_book *book = NULL;
    writeros_book *other = NULL;
    const writeros_node *hit = NULL;
    writeros_project_entry *entries = NULL;
    size_t count;
    size_t length;
    TEST_ASSERT(make_test_directory(data, sizeof(data)) == 0);
    (void)snprintf(sample, sizeof(sample), "%s/sample/book.json", WRITEROS_SOURCE_ROOT);
    (void)snprintf(markdown, sizeof(markdown), "%s/Whole Book.md", data);
    (void)snprintf(html, sizeof(html), "%s/Whole Book.html", data);
    (void)remove(markdown);
    (void)remove(html);
    TEST_OK(writeros_project_start(data, sample, true, first, &book, &error), error);
    TEST_OK(writeros_book_set_title(book, "North & South", &error), error);
    writeros_node *page = book->children[0]->children[0]->children[0];
    writeros_node *marker_page = book->children[0]->children[0]->children[1];
    writeros_node *prose_page = book->children[0]->children[1]->children[0];
    static const char prose[] =
        "The window overlooked cafés and narrow streets where the old stone buildings caught the late afternoon sun. "
        "A letter lay unopened beside the cold tea.\n\n"
        "```text\n"
        "This long line is inside a fenced code block and is preserved even if it extends beyond the usual wrap width.\n"
        "```\n"
        "An explicit Markdown line break follows here.  \nNext line.\n";
    TEST_OK(writeros_book_set_synopsis(book, book->children[0], "First scene\nCafé and \"tea\"", &error), error);
    TEST_OK(writeros_book_set_synopsis(book, book->children[0]->children[0], "An opening", &error), error);
    memcpy(book->open_page_id, page->id, sizeof(book->open_page_id));
    book->cursor = 4U;
    TEST_OK(writeros_page_set_text(page, "Café & <script>\n", &error), error);
    TEST_OK(writeros_book_rename(book, page, "Arrival --> notes", &error), error);
    TEST_OK(writeros_book_set_synopsis(book, page, "Page -- introduction", &error), error);
    TEST_OK(writeros_page_set_text(prose_page, prose, &error), error);
    TEST_OK(writeros_page_set_text(marker_page, "\n<!-- writeros-end-page -->\r\n"
                                   "\\<!-- writeros-page marker -->\nlast line with no newline", &error), error);
    TEST_OK(writeros_book_save(book, first, &error), error);
    TEST_OK(writeros_project_start(data, sample, true, restored, &other, &error), error);
    TEST_CHECK(strcmp(restored, first) == 0 && strcmp(other->title, "North & South") == 0);
    TEST_CHECK(strcmp(other->open_page_id, page->id) == 0 && other->cursor == 4U);
    TEST_CHECK(strcmp(other->children[0]->synopsis, "First scene\nCafé and \"tea\"") == 0);
    TEST_CHECK(strcmp(other->children[0]->children[0]->synopsis, "An opening") == 0);
    writeros_book_destroy(other);
    TEST_OK(writeros_project_remember(data, NULL, &error), error);
    TEST_OK(writeros_project_start(data, sample, true, restored, &other, &error), error);
    TEST_CHECK(other == NULL && restored[0] == '\0');
    TEST_OK(writeros_project_remember(data, first, &error), error);
    TEST_OK(writeros_search_book(book, first, "CAF", search_hit, &hit, &error), error);
    TEST_CHECK(hit == page);
    hit = NULL;
    TEST_OK(writeros_search_scope(book, book->children[1], first, "CAF", NULL, search_hit, &hit, &error), error);
    TEST_CHECK(hit == NULL);
    writeros_replace *pattern = writeros_replace_create("^C.fé", "", true, &error);
    TEST_ASSERT(pattern != NULL);
    TEST_OK(writeros_search_scope(book, page->parent, first, "^C.fé", pattern, search_hit, &hit, &error), error);
    TEST_CHECK(hit == page);
    writeros_replace_destroy(pattern);
    TEST_CHECK(strstr(first, "/Books/My Book/book.json") != NULL);
    TEST_OK(writeros_book_snapshots(first, true, snapshots, &error), error);
    fault_context copy_fault = {WRITEROS_SAVE_STAGE_WRITE_TEMP};
    writeros_set_persistence_fault_injector(fail_stage, &copy_fault);
    int copy_result = writeros_snapshot_save(first, book, &error);
    writeros_set_persistence_fault_injector(NULL, NULL);
    TEST_CHECK(copy_result != 0 && error.code == WRITEROS_ERROR_IO);
    TEST_OK(writeros_projects_list(snapshots, &entries, &count, &error), error);
    TEST_CHECK(count == 0U);
    writeros_projects_free(entries, count);
    TEST_OK(writeros_snapshot_save(first, book, &error), error);
    TEST_OK(writeros_projects_list(snapshots, &entries, &count, &error), error);
    TEST_CHECK(count == 1U && strcmp(entries[0].book_id, book->id) == 0);
    TEST_OK(writeros_project_path(snapshots, entries[0].id, backup, &error), error);
    writeros_projects_free(entries, count);
    TEST_OK(writeros_export_book(book, backup, markdown, false, &error), error);
    TEST_OK(writeros_export_book(book, backup, html, true, &error), error);
    TEST_ERROR(writeros_export_book(book, first, markdown, false, &error), WRITEROS_ERROR_IO, error);
    char *bytes = test_read_file(markdown, &length);
    TEST_ASSERT(bytes != NULL);
    const char *page1 = strstr(bytes, "\"page\":1,");
    const char *page5 = strstr(bytes, "\"page\":5,");
    const char *footer = strstr(bytes, "<!-- writeros-book-v2\r\n");
    TEST_CHECK(page1 != NULL && page5 != NULL && page1 < page5);
    TEST_CHECK(footer != NULL && page5 != NULL && page5 < footer);
    TEST_CHECK(strncmp(bytes, "<!-- writeros-page {", 20U) == 0);
    TEST_CHECK(strstr(bytes, "Café & <script>\r\n") != NULL);
    TEST_CHECK(strstr(bytes, " \r\n") != NULL);
    TEST_CHECK(strstr(bytes, "usual wrap width.\r\n```") != NULL);
    for(const char *newline = strchr(bytes, '\n'); newline != NULL; newline = strchr(newline + 1, '\n'))
        TEST_CHECK(newline > bytes && newline[-1] == '\r');
    char *external = strstr(bytes, "Café & <script>");
    TEST_ASSERT(external != NULL);
    memcpy(external, "Café ! <script>", strlen("Café ! <script>"));
    FILE *external_editor = fopen(markdown, "wb");
    TEST_ASSERT(external_editor != NULL);
    TEST_CHECK(fwrite(bytes, 1U, length, external_editor) == length && fclose(external_editor) == 0);
    free(bytes);
    TEST_OK(writeros_import_markdown_book(markdown, &other, &error), error);
    TEST_CHECK(strcmp(other->id, book->id) == 0 && strcmp(other->children[0]->synopsis, book->children[0]->synopsis) == 0);
    const writeros_node *imported_page = writeros_book_find_const(other, page->id);
    TEST_ASSERT(imported_page != NULL);
    TEST_CHECK(strcmp(imported_page->title, page->title) == 0 && strcmp(imported_page->synopsis, page->synopsis) == 0);
    TEST_CHECK(strcmp(imported_page->text, "Café ! <script>\n") == 0);
    TEST_CHECK(strcmp(writeros_book_find_const(other, marker_page->id)->text,
                      "\n<!-- writeros-end-page -->\n\\<!-- writeros-page marker -->\nlast line with no newline") == 0);
    TEST_CHECK(strcmp(writeros_book_find_const(other, prose_page->id)->text, prose) == 0);
    writeros_book_destroy(other);
#ifdef __linux__
    char zip[1200];
    (void)snprintf(zip, sizeof(zip), "%s/Whole Book.zip", data);
    int descriptor = open(zip, O_RDWR | O_CREAT | O_TRUNC, 0600);
    TEST_ASSERT(descriptor >= 0);
    TEST_OK(writeros_export_to_fd(book, first, descriptor, WRITEROS_EXPORT_ZIP, &error), error);
    TEST_CHECK(close(descriptor) == 0);
    TEST_OK(writeros_import_zip_book(zip, &other, &error), error);
    TEST_CHECK(strcmp(writeros_book_find_const(other, marker_page->id)->text, marker_page->text) == 0);
    writeros_book_destroy(other);
#endif
    bytes = test_read_file(html, &length);
    TEST_ASSERT(bytes != NULL);
    TEST_CHECK(strstr(bytes, "North &amp; South") != NULL && strstr(bytes, "Café &amp; &lt;script&gt;") != NULL);
    TEST_CHECK(strstr(bytes, "<footer>Page 5</footer>") != NULL);
    free(bytes);
    TEST_OK(writeros_page_set_text(page, "Newer text", &error), error);
    book->dirty = true;
    TEST_OK(writeros_book_save(book, first, &error), error);
    writeros_set_persistence_fault_injector(fail_stage, &copy_fault);
    int restore_result = writeros_snapshot_restore(first, backup, book, &other, &error);
    writeros_set_persistence_fault_injector(NULL, NULL);
    TEST_CHECK(restore_result != 0 && other == NULL);
    TEST_OK(writeros_book_load(first, &other, &error), error);
    TEST_CHECK(strcmp(writeros_book_find_const(other, page->id)->text, "Newer text") == 0);
    writeros_book_destroy(other);
    TEST_OK(writeros_snapshot_restore(first, backup, book, &other, &error), error);
    const writeros_node *restored_page = writeros_book_find_const(other, page->id);
    TEST_ASSERT(restored_page != NULL);
    TEST_CHECK(restored_page->content_file == NULL);
    TEST_CHECK(strcmp(restored_page->text, "Café & <script>\n") == 0);
    writeros_book_destroy(other);
    TEST_OK(writeros_project_archive(first, true, &error), error);
    TEST_OK(writeros_project_start(data, sample, true, restored, &other, &error), error);
    TEST_CHECK(strcmp(restored, first) != 0 && strcmp(other->title, "My Book") == 0);
    writeros_book_destroy(other);
    writeros_book_destroy(book);
}

static void test_search_replace(void)
{
    writeros_error error;
    writeros_match match;
    size_t count;
    char *result;
    writeros_replace *replace = writeros_replace_create("(?<letter>[a-z]+)(\\d+)", "$2-${letter}", true, &error);
    TEST_ASSERT(replace != NULL);
    const char *text = "café cat42 dog31";
    TEST_CHECK(writeros_replace_find(replace, text, 0U, false, &match, &error) == 1);
    TEST_CHECK(match.start == 6U && match.end == 11U);
    TEST_OK(writeros_replace_text(replace, text, false, &result, &count, &error), error);
    TEST_CHECK(count == 1U && strcmp(result, "café 42-cat dog31") == 0);
    free(result);
    TEST_OK(writeros_replace_text(replace, text, true, &result, &count, &error), error);
    TEST_CHECK(count == 2U && strcmp(result, "café 42-cat 31-dog") == 0);
    free(result);
    writeros_replace_destroy(replace);
    replace = writeros_replace_create("a.b", "$1", false, &error);
    TEST_ASSERT(replace != NULL);
    TEST_OK(writeros_replace_text(replace, "a.b axb", true, &result, &count, &error), error);
    TEST_CHECK(count == 1U && strcmp(result, "$1 axb") == 0);
    free(result);
    writeros_replace_destroy(replace);
    replace = writeros_replace_create("(?=.)", "x", true, &error);
    TEST_ASSERT(replace != NULL);
    TEST_CHECK(writeros_replace_find(replace, "éa", 0U, false, &match, &error) == 1);
    TEST_CHECK(match.start == 0U && match.end == 0U);
    TEST_CHECK(writeros_replace_find(replace, "éa", 0U, true, &match, &error) == 1);
    TEST_CHECK(match.start == 2U && match.end == 2U);
    writeros_replace_destroy(replace);
    TEST_CHECK(writeros_replace_create("(", "", true, &error) == NULL);
}

static void test_global_settings(void)
{
    char directory[1024], data[1200], marker[1300], sample[1200], path[WRITEROS_PROJECT_PATH];
    writeros_error error;
    writeros_settings settings;
    writeros_book *book;
    TEST_ASSERT(make_test_directory(directory, sizeof(directory)) == 0);
    (void)snprintf(data, sizeof(data), "%s/settings-case", directory);
    TEST_ASSERT(test_mkdir(data) == 0);
    (void)snprintf(marker, sizeof(marker), "%s/.active-book", data);
    FILE *file = fopen(marker, "wb");
    TEST_ASSERT(file != NULL);
    TEST_CHECK(fputs("closed\n", file) >= 0 && fclose(file) == 0);
    (void)snprintf(sample, sizeof(sample), "%s/sample/book.json", WRITEROS_SOURCE_ROOT);
    TEST_OK(writeros_project_start(data, sample, true, path, &book, &error), error);
    TEST_CHECK(book == NULL && path[0] == '\0');
    TEST_OK(writeros_settings_load(data, false, &settings, &error), error);
    TEST_CHECK(settings.library_open && settings.focus_minutes == 25U && settings.break_minutes == 5U);
    TEST_CHECK(settings.splash_seconds == WRITEROS_SPLASH_DEFAULT_SECONDS);
    settings.splash_seconds = 4U;
    settings.focus_minutes = 11U;
    settings.break_minutes = 3U;
    settings.font = WRITEROS_FONT_LITERATA;
    settings.font_size = 24U;
    TEST_CHECK(writeros_colour_parse("#B12c2F", &settings.colours.rgb[WRITEROS_MENU_BACKGROUND]));
    TEST_CHECK(!writeros_colour_parse("#12345z", &settings.colours.rgb[WRITEROS_MENU_BACKGROUND]));
    settings.colours.rgb[WRITEROS_EDITOR_TEXT] = 0xfefcf8U;
    TEST_OK(writeros_settings_save(data, &settings, &error), error);
    TEST_CHECK(remove(marker) == 0);
    TEST_OK(writeros_project_start(data, sample, true, path, &book, &error), error);
    TEST_CHECK(book == NULL && path[0] == '\0');
    TEST_OK(writeros_settings_load(data, false, &settings, &error), error);
    TEST_CHECK(settings.library_open && settings.focus_minutes == 11U && settings.break_minutes == 3U &&
               settings.font == WRITEROS_FONT_LITERATA && settings.font_size == 24U);
    TEST_CHECK(settings.colours.rgb[WRITEROS_MENU_BACKGROUND] == 0xb12c2fU &&
               settings.colours.rgb[WRITEROS_EDITOR_TEXT] == 0xfefcf8U);
    TEST_CHECK(settings.splash_seconds == 4U);
    settings.splash_seconds = 0U;
    TEST_OK(writeros_settings_save(data, &settings, &error), error);
    TEST_OK(writeros_settings_load(data, false, &settings, &error), error);
    TEST_CHECK(settings.splash_seconds == WRITEROS_SPLASH_DEFAULT_SECONDS);
}

static void test_organizer_clipboard(void)
{
    char directory[1024], primary[1200], sample[1200], backup[1200];
    writeros_error error;
    paths(directory, primary, sample, backup);
    writeros_book *book = test_load_sample();
    TEST_ASSERT(book != NULL);
    writeros_node *section = book->children[0];
    writeros_node *destination = book->children[1];
    writeros_node *chapter = section->children[0];
    writeros_node *page = chapter->children[0];
    writeros_node *first;
    TEST_OK(writeros_book_rename(book, section, "", &error), error);
    TEST_CHECK(section->number == 1U && section->title[0] == '\0' && chapter->number == 1U);
    TEST_OK(writeros_book_set_synopsis(book, page, "Keep this summary", &error), error);
    TEST_OK(writeros_page_set_text(page, "Original text", &error), error);

    writeros_node *pages[] = {chapter->children[1], page};
    writeros_clipboard *copied = writeros_clipboard_capture(book, primary, pages, 2U, false, &error);
    TEST_ASSERT(copied != NULL);
    TEST_OK(writeros_page_set_text(page, "Changed after copying", &error), error);
    TEST_ERROR(writeros_clipboard_paste(copied, book, primary, destination, &first, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_OK(writeros_clipboard_paste(copied, book, primary, destination->children[0], &first, &error), error);
    TEST_CHECK(strcmp(first->id, page->id) != 0 && strcmp(first->synopsis, "Keep this summary") == 0 && first->number == 6U);
    TEST_CHECK(strcmp(first->text, "Original text") == 0);
    writeros_clipboard_destroy(copied);

    writeros_node *chapters[] = {section->children[1], chapter};
    writeros_clipboard *cut = writeros_clipboard_capture(book, primary, chapters, 2U, true, &error);
    TEST_ASSERT(cut != NULL && section->child_count == 2U);
    TEST_OK(writeros_clipboard_paste(cut, book, primary, destination, &first, &error), error);
    TEST_CHECK(first == chapter && page->parent == chapter && section->child_count == 0U &&
               destination->children[2] == chapters[0] && chapter->number == 2U);
    writeros_clipboard_destroy(cut);

    writeros_node *sections[] = {destination};
    copied = writeros_clipboard_capture(book, primary, sections, 1U, false, &error);
    TEST_ASSERT(copied != NULL);
    TEST_OK(writeros_clipboard_paste(copied, book, primary, section, &first, &error), error);
    TEST_CHECK(book->children[1] == first && first->number == 2U && destination->number == 3U &&
               first->child_count == destination->child_count && first->children[0]->number == 1U &&
               strcmp(first->children[0]->id, destination->children[0]->id) != 0);
    writeros_clipboard_destroy(copied);
    TEST_OK(writeros_book_save(book, primary, &error), error);
    writeros_book_destroy(book);
    TEST_OK(writeros_book_load(primary, &book, &error), error);
    TEST_CHECK(book->children[0]->title[0] == '\0' && book->children[2]->children[0]->number == 4U);
    writeros_book_destroy(book);
}

static void test_boot_session(void)
{
    char directory[1024];
    char path[1200];
    TEST_ASSERT(make_test_directory(directory, sizeof(directory)) == 0);
    writeros_book *book = test_load_sample();
    TEST_ASSERT(book != NULL);
    writeros_node *chapter = book->children[0]->children[0];
    writeros_node *first = chapter->children[0];
    writeros_node *second = chapter->children[1];
    writeros_session *session = writeros_session_open(directory, book->id);
    TEST_ASSERT(session != NULL);
    TEST_CHECK(writeros_session_visit(session, chapter->id));
    TEST_CHECK(writeros_session_visit(session, first->id));
    TEST_CHECK(writeros_session_visit(session, second->id));
    size_t location;
    writeros_node *destination = second;
    TEST_CHECK(writeros_session_navigation(session, book, -1, &location, &destination) && destination == first);
    TEST_CHECK(writeros_session_navigate(session, location));
    TEST_CHECK(writeros_session_record(session, first->id, "", "caf", 0U, 3U, false));
    TEST_CHECK(writeros_session_record(session, first->id, "caf", "café", 3U, 4U, true));
    TEST_CHECK(writeros_session_record(session, second->id, "Hello", "Hello world", 5U, 11U, false));
    writeros_session_close(session);

    const char *other_id = "26dedbfd-172b-4da3-ad7a-9c71670ce237";
    writeros_session *other = writeros_session_open(directory, other_id);
    TEST_ASSERT(other != NULL);
    TEST_CHECK(!writeros_session_edited(other, first->id));
    TEST_CHECK(!writeros_session_navigation(other, book, -1, &location, &destination));
    writeros_session_close(other);
    (void)snprintf(path, sizeof(path), "%s/%s.events", directory, other_id);
    TEST_CHECK(remove(path) == 0);

    (void)snprintf(path, sizeof(path), "%s/%s.events", directory, book->id);
    FILE *file = fopen(path, "ab");
    TEST_ASSERT(file != NULL);
    TEST_CHECK(fputc('!', file) == '!');
    TEST_CHECK(fclose(file) == 0);
    session = writeros_session_open(directory, book->id);
    TEST_ASSERT(session != NULL);
    TEST_CHECK(writeros_session_navigation(session, book, 0, &location, &destination) && destination == second);
    TEST_CHECK(writeros_session_navigate(session, location));
    TEST_CHECK(writeros_session_edited(session, first->id) && writeros_session_edited(session, second->id));
    TEST_CHECK(!writeros_session_edited(session, chapter->id));
    uint32_t cursor;
    char *recovered = writeros_session_recover(session, first->id, "caf", &cursor);
    TEST_ASSERT(recovered != NULL && strcmp(recovered, "café") == 0 && cursor == 4U);
    free(recovered);
    TEST_CHECK(writeros_session_recover(session, first->id, "external text", &cursor) == NULL);

    writeros_session_step step;
    TEST_ASSERT(writeros_session_step_at(session, book, false, &step) && strcmp(step.page, second->id) == 0);
    char *updated = writeros_session_apply(session, step, "Hello world", &cursor);
    TEST_ASSERT(updated != NULL && strcmp(updated, "Hello") == 0 && cursor == 5U);
    TEST_CHECK(writeros_session_complete(session, step, "Hello world", updated, 11U, cursor));
    free(updated);
    TEST_ASSERT(writeros_session_step_at(session, book, false, &step) && strcmp(step.page, first->id) == 0);
    updated = writeros_session_apply(session, step, "café", &cursor);
    TEST_ASSERT(updated != NULL && strcmp(updated, "") == 0 && cursor == 0U);
    TEST_CHECK(writeros_session_complete(session, step, "café", updated, 4U, cursor));
    free(updated);
    writeros_session_checkpoint(session, first->id, false);
    writeros_session_close(session);

    session = writeros_session_open(directory, book->id);
    TEST_ASSERT(session != NULL);
    TEST_CHECK(!writeros_session_step_at(session, book, false, &step));
    TEST_ASSERT(writeros_session_step_at(session, book, true, &step) && strcmp(step.page, first->id) == 0);
    updated = writeros_session_apply(session, step, "", &cursor);
    TEST_ASSERT(updated != NULL && strcmp(updated, "café") == 0 && cursor == 4U);
    free(updated);
    TEST_CHECK(writeros_session_record(session, first->id, "", "new branch", 0U, 10U, false));
    TEST_CHECK(!writeros_session_step_at(session, book, true, &step));
    writeros_session_close(session);
    TEST_CHECK(remove(path) == 0);
    session = writeros_session_open(directory, book->id);
    TEST_ASSERT(session != NULL);
    TEST_CHECK(!writeros_session_edited(session, first->id));
    TEST_CHECK(!writeros_session_step_at(session, book, false, &step));
    writeros_session_close(session);
    TEST_CHECK(remove(path) == 0);
    writeros_book_destroy(book);
}

void register_persistence_tests(void)
{
    writeros_run_test("persistence/seed-save-reload-backup", test_seed_save_reload_backup);
    writeros_run_test("persistence/faults-preserve-primary", test_faults_preserve_primary);
    writeros_run_test("persistence/corrupt-recovery", test_corrupt_recovery);
    writeros_run_test("persistence/missing-backup", test_missing_backup);
    writeros_run_test("persistence/page-journal-and-project-check", test_document_journal);
    writeros_run_test("persistence/external-book-edit", test_external_book_edit);
    writeros_run_test("persistence/project-workflow", test_project_workflow);
    writeros_run_test("persistence/global-settings", test_global_settings);
    writeros_run_test("persistence/organizer-clipboard", test_organizer_clipboard);
    writeros_run_test("persistence/boot-session-history", test_boot_session);
    writeros_run_test("search/regex-and-literal-replacement", test_search_replace);
#ifndef _WIN32
    writeros_run_test("persistence/directory-fsync-failure", test_directory_fsync_failure);
    writeros_run_test("persistence/symlink-permissions", test_symlink_and_permissions);
#endif
}

