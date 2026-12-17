#include "test.h"
#include "core_internal.h"

static char *replace_once(const char *input, const char *needle, const char *replacement)
{
    const char *position = strstr(input, needle);
    size_t prefix;
    size_t result_length;
    char *result;
    if(position == NULL) return NULL;
    prefix = (size_t)(position - input);
    result_length = strlen(input) - strlen(needle) + strlen(replacement);
    result = malloc(result_length + 1U);
    if(result == NULL) return NULL;
    memcpy(result, input, prefix);
    memcpy(result + prefix, replacement, strlen(replacement));
    (void)strcpy(result + prefix + strlen(replacement), position + strlen(needle));
    return result;
}

static void expect_bad_replacement(const char *needle,
                                   const char *replacement,
                                   writeros_error_code expected)
{
    char path[1024];
    size_t length;
    char *sample;
    char *changed;
    writeros_book *book = NULL;
    writeros_error error;
    (void)snprintf(path, sizeof(path), "%s/sample/book.json", WRITEROS_SOURCE_ROOT);
    sample = test_read_file(path, &length);
    TEST_ASSERT(sample != NULL);
    changed = replace_once(sample, needle, replacement);
    TEST_ASSERT(changed != NULL);
    TEST_ERROR(writeros_book_parse(changed, strlen(changed), &book, &error), expected, error);
    TEST_CHECK(book == NULL);
    free(changed);
    free(sample);
}

static void test_round_trip(void)
{
    writeros_book *book = test_load_sample();
    writeros_book *parsed = NULL;
    writeros_error error;
    char *json = NULL;
    size_t length = 0U;
    TEST_ASSERT(book != NULL);
    writeros_node *page = book->children[0]->children[0]->children[0];
    TEST_OK(writeros_book_rename(book, page, "Page 9, 9, 9", &error), error);
    TEST_OK(writeros_book_set_synopsis(book, page, "Draft summary", &error), error);
    TEST_OK(writeros_book_serialize(book, &json, &length, &error), error);
    TEST_CHECK(length > 0U && json[length - 1U] == '\n');
    TEST_CHECK(strstr(json, "\t") == NULL);
    TEST_OK(writeros_book_parse(json, length, &parsed, &error), error);
    TEST_CHECK(writeros_book_node_count(parsed) == writeros_book_node_count(book));
    TEST_CHECK(strcmp(parsed->id, book->id) == 0);
    TEST_CHECK(strcmp(parsed->children[0]->children[0]->id,
                      book->children[0]->children[0]->id) == 0);
    const writeros_node *restored = writeros_book_find_const(parsed, page->id);
    TEST_ASSERT(restored != NULL);
    TEST_CHECK(restored->number == 1U && strcmp(restored->title, "Page 9, 9, 9") == 0);
    TEST_CHECK(strcmp(restored->synopsis, "Draft summary") == 0);
    free(json);
    writeros_book_destroy(parsed);
    writeros_book_destroy(book);
}

static void test_negative_documents(void)
{
    expect_bad_replacement("\"writeros-book\"", "\"other\"", WRITEROS_ERROR_INVALID_FORMAT);
    expect_bad_replacement("\"version\": 3", "\"version\": 4", WRITEROS_ERROR_UNSUPPORTED_VERSION);
    expect_bad_replacement("\"version\": 3", "\"version\": 1", WRITEROS_ERROR_UNSUPPORTED_VERSION);
    expect_bad_replacement("\"title\": \"My Book\"", "\"title\": \"My Book\", \"extra\": true",
                           WRITEROS_ERROR_UNKNOWN_PROPERTY);
    expect_bad_replacement("2a5f8ee1-85c9-4d54-9cb2-6d9d0833a2a1",
                           "2A5F8EE1-85C9-4D54-9CB2-6D9D0833A2A1", WRITEROS_ERROR_INVALID_UUID);
    expect_bad_replacement("64d72356-cc02-4e28-9b98-2fb18d5a4c6a",
                           "c3ee1b21-f4ba-4d2c-8522-983cfbe67bb5", WRITEROS_ERROR_DUPLICATE_ID);
    expect_bad_replacement("pages/64d72356-cc02-4e28-9b98-2fb18d5a4c6a.md",
                           "pages/c3ee1b21-f4ba-4d2c-8522-983cfbe67bb5.md",
                           WRITEROS_ERROR_DUPLICATE_CONTENT_PATH);
    expect_bad_replacement("pages/c3ee1b21-f4ba-4d2c-8522-983cfbe67bb5.md",
                           "../outside.md", WRITEROS_ERROR_UNSAFE_PATH);
    expect_bad_replacement("\"children\": []", "\"children\": [{\"id\":\"11111111-1111-4111-8111-111111111111\",\"type\":\"page\",\"title\":\"bad\",\"contentFile\":\"pages/11111111-1111-4111-8111-111111111111.md\",\"children\":[]}]",
                           WRITEROS_ERROR_INVALID_NESTING);
}

static void test_malformed_and_nul(void)
{
    writeros_book *book = NULL;
    writeros_error error;
    static const char malformed[] = "{\"format\": ";
    static const char nul_escape[] = "{\"format\":\"writeros-book\",\"version\":1,\"project\":{\"id\":\"2a5f8ee1-85c9-4d54-9cb2-6d9d0833a2a1\",\"title\":\"a\\u0000b\",\"createdUtc\":\"2026-12-05T00:00:00Z\",\"modifiedUtc\":\"2026-12-05T00:00:00Z\",\"children\":[]}}";
    TEST_ERROR(writeros_book_parse(malformed, sizeof(malformed) - 1U, &book, &error), WRITEROS_ERROR_PARSE, error);
    TEST_ERROR(writeros_book_parse(nul_escape, sizeof(nul_escape) - 1U, &book, &error), WRITEROS_ERROR_INVALID_UTF8, error);
}

static void test_size_limit(void)
{
    char *large = malloc(WRITEROS_MAX_JSON_SIZE + 1U);
    writeros_book *book = NULL;
    writeros_error error;
    TEST_ASSERT(large != NULL);
    memset(large, ' ', WRITEROS_MAX_JSON_SIZE + 1U);
    TEST_ERROR(writeros_book_parse(large, WRITEROS_MAX_JSON_SIZE + 1U, &book, &error),
               WRITEROS_ERROR_FILE_TOO_LARGE, error);
    free(large);
}

static void test_node_count_boundaries(void)
{
    writeros_error error;
    writeros_book *book = writeros_book_create("Count", &error);
    writeros_node *section;
    writeros_node *chapter;
    TEST_ASSERT(book != NULL);
    TEST_OK(writeros_book_add(book, NULL, WRITEROS_NODE_SECTION, "Section", &section, &error), error);
    TEST_OK(writeros_book_add(book, section, WRITEROS_NODE_CHAPTER, "Chapter", &chapter, &error), error);
    for(size_t index = 0U; index < WRITEROS_MAX_NODES - 2U; ++index) {
        char id[WRITEROS_UUID_STRING_SIZE];
        char content_file[64];
        writeros_node *node;
        (void)snprintf(id, sizeof(id), "00000000-0000-4000-8000-%012llx",
                       (unsigned long long)(index + 1U));
        (void)snprintf(content_file, sizeof(content_file), "pages/%s.md", id);
        node = writeros_node_create_known(WRITEROS_NODE_PAGE, id, "Page", content_file,
                                          &error, "project.children");
        TEST_ASSERT(node != NULL);
        TEST_OK(writeros_append_node(&chapter->children, &chapter->child_count,
                                     &chapter->child_capacity, node, chapter, &error), error);
    }
    TEST_OK(writeros_book_validate(book, &error), error);
    {
        const char *id = "00000000-0000-4000-8000-000000002712";
        const char *content_file = "pages/00000000-0000-4000-8000-000000002712.md";
        writeros_node *node = writeros_node_create_known(WRITEROS_NODE_PAGE, id, "Too many",
                                                         content_file, &error, "project.children");
        TEST_ASSERT(node != NULL);
        TEST_OK(writeros_append_node(&chapter->children, &chapter->child_count,
                                     &chapter->child_capacity, node, chapter, &error), error);
    }
    TEST_ERROR(writeros_book_validate(book, &error), WRITEROS_ERROR_NODE_LIMIT, error);
    writeros_book_destroy(book);
}

void register_validation_tests(void)
{
    writeros_run_test("validation/round-trip", test_round_trip);
    writeros_run_test("validation/negatives", test_negative_documents);
    writeros_run_test("validation/malformed-nul", test_malformed_and_nul);
    writeros_run_test("validation/size-limit", test_size_limit);
    writeros_run_test("validation/node-count-boundaries", test_node_count_boundaries);
}

