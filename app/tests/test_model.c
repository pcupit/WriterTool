#include "test.h"

static int entropy_failure(void *buffer, size_t length, void *context)
{
    (void)buffer;
    (void)length;
    (void)context;
    return -1;
}

static void test_sample_shape(void)
{
    static const char *const titles[] = {
        "Section 1 — Part One", "Chapter 1 — Arrival", "Page 1", "Page 2",
        "Chapter 2 — The Letter", "Page 3", "Section 2 — Part Two",
        "Chapter 3 — Turning Back", "Page 4", "Page 5"
    };
    writeros_book *book = test_load_sample();
    size_t position = 0U;
    const writeros_node *stack[WRITEROS_MAX_NODES];
    size_t stack_count = 0U;
    TEST_ASSERT(book != NULL);
    TEST_CHECK(writeros_book_node_count(book) == 10U);
    for(size_t index = book->child_count; index > 0U; --index) stack[stack_count++] = book->children[index - 1U];
    while(stack_count > 0U) {
        const writeros_node *node = stack[--stack_count];
        TEST_CHECK(position < sizeof(titles) / sizeof(titles[0]));
        char label[WRITEROS_NODE_LABEL_SIZE];
        writeros_node_label(node, label);
        TEST_CHECK(strcmp(label, titles[position++]) == 0);
        for(size_t index = node->child_count; index > 0U; --index) stack[stack_count++] = node->children[index - 1U];
    }
    TEST_CHECK(position == sizeof(titles) / sizeof(titles[0]));
    writeros_book_destroy(book);
}

static void test_add_policy(void)
{
    writeros_book *book = test_load_sample();
    writeros_error error;
    writeros_node *section = NULL;
    writeros_node *chapter = NULL;
    writeros_node *page = NULL;
    writeros_node *subsection = NULL;
    TEST_ASSERT(book != NULL);
    TEST_OK(writeros_book_add(book, NULL, WRITEROS_NODE_SECTION, "  New Section  ", &section, &error), error);
    TEST_CHECK(strcmp(section->title, "New Section") == 0);
    TEST_OK(writeros_book_add(book, section, WRITEROS_NODE_CHAPTER, "Chapter", &chapter, &error), error);
    TEST_OK(writeros_book_add(book, chapter, WRITEROS_NODE_PAGE, NULL, &page, &error), error);
    TEST_CHECK(page->number == 6U && page->title[0] == '\0');
    TEST_CHECK(page->parent == chapter);
    TEST_CHECK(strncmp(page->content_file, "pages/", 6U) == 0);
    TEST_CHECK(strstr(page->content_file, page->id) != NULL);
    TEST_ERROR(writeros_book_add(book, page, WRITEROS_NODE_PAGE, "Sibling", NULL, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_ERROR(writeros_book_add(book, chapter, WRITEROS_NODE_CHAPTER, "Sibling", NULL, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_ERROR(writeros_book_add(book, page, WRITEROS_NODE_CHAPTER, "Sibling", NULL, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_OK(writeros_book_add(book, chapter, WRITEROS_NODE_SECTION, "Before current section", &subsection, &error), error);
    TEST_CHECK(subsection->parent == NULL && book->children[book->child_count - 2U] == subsection &&
               book->children[book->child_count - 1U] == section);
    TEST_OK(writeros_book_add(book, page, WRITEROS_NODE_SECTION, "New part", &subsection, &error), error);
    TEST_CHECK(subsection->parent == NULL && book->children[book->child_count - 1U] == subsection);
    TEST_ERROR(writeros_book_reparent(book, section, subsection, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_ERROR(writeros_book_reparent(book, subsection, chapter, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_ERROR(writeros_book_reparent(book, page, subsection, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_ERROR(writeros_book_reparent(book, page, NULL, &error), WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_OK(writeros_book_reparent(book, chapter, subsection, &error), error);
    TEST_CHECK(chapter->parent == subsection && page->parent == chapter && section->child_count == 0U);
    TEST_CHECK(writeros_book_node_count(book) == 15U);
    writeros_book_destroy(book);
}

static void test_rename_move_delete(void)
{
    writeros_book *book = test_load_sample();
    writeros_error error;
    writeros_node *chapter;
    writeros_node *page;
    writeros_node *selection = NULL;
    char id[WRITEROS_UUID_STRING_SIZE];
    char *content;
    TEST_ASSERT(book != NULL);
    chapter = writeros_book_find(book, "d1b753d8-1180-46e3-88c3-ffce1d93a3e4");
    page = writeros_book_find(book, "c3ee1b21-f4ba-4d2c-8522-983cfbe67bb5");
    TEST_ASSERT(chapter != NULL && page != NULL);
    (void)snprintf(id, sizeof(id), "%s", page->id);
    content = malloc(strlen(page->content_file) + 1U);
    TEST_ASSERT(content != NULL);
    (void)strcpy(content, page->content_file);
    TEST_OK(writeros_book_rename(book, chapter, "  Renamed Arrival  ", &error), error);
    TEST_CHECK(strcmp(chapter->title, "Renamed Arrival") == 0);
    TEST_OK(writeros_book_rename(book, page, "First sight", &error), error);
    TEST_OK(writeros_book_set_synopsis(book, page, "A page summary", &error), error);
    TEST_CHECK(page->number == 1U && strcmp(page->title, "First sight") == 0);
    TEST_CHECK(strcmp(page->id, id) == 0 && strcmp(page->content_file, content) == 0);
    TEST_ERROR(writeros_book_move(book, page, -1, &error), WRITEROS_ERROR_BOUNDARY, error);
    TEST_OK(writeros_book_move(book, page, 1, &error), error);
    TEST_CHECK(chapter->children[1] == page && page->number == 2U &&
               strcmp(page->title, "First sight") == 0 && strcmp(page->synopsis, "A page summary") == 0);
    TEST_OK(writeros_book_move(book, page, -1, &error), error);
    TEST_CHECK(chapter->children[0] == page);
    TEST_OK(writeros_book_delete(book, chapter, &selection, &error), error);
    TEST_CHECK(writeros_book_find(book, id) == NULL);
    TEST_CHECK(writeros_book_node_count(book) == 7U);
    TEST_CHECK(selection != NULL);
    free(content);
    writeros_book_destroy(book);
}

static void test_uuid_generation_and_failure(void)
{
    writeros_error error;
    char uuid[WRITEROS_UUID_STRING_SIZE];
    TEST_OK(writeros_uuid_generate(uuid, &error), error);
    TEST_CHECK(writeros_uuid_is_canonical_v4(uuid));
    TEST_CHECK(uuid[14] == '4');
    TEST_CHECK(strchr("89ab", uuid[19]) != NULL);
    writeros_set_entropy_provider(entropy_failure, NULL);
    TEST_ERROR(writeros_uuid_generate(uuid, &error), WRITEROS_ERROR_ENTROPY, error);
    writeros_set_entropy_provider(NULL, NULL);
}

static void test_adjacent_moves(void)
{
    writeros_book *book = test_load_sample();
    writeros_error error;
    TEST_ASSERT(book != NULL);
    writeros_node *first = book->children[0];
    writeros_node *second = book->children[1];
    writeros_node *arrival = first->children[0];
    writeros_node *letter = first->children[1];
    writeros_node *returning = second->children[0];
    writeros_node *page = arrival->children[1];
    TEST_CHECK(writeros_can_move(book, page, 1));
    TEST_OK(writeros_book_move(book, page, 1, &error), error);
    TEST_CHECK(page->parent == letter && letter->children[0] == page && arrival->child_count == 1U);
    TEST_CHECK(page->number == 2U);
    TEST_OK(writeros_book_move(book, page, -1, &error), error);
    TEST_CHECK(page->parent == arrival && arrival->children[1] == page);
    writeros_node *message = letter->children[0];
    TEST_OK(writeros_book_move(book, message, 1, &error), error);
    TEST_CHECK(message->parent == returning && returning->children[0] == message && letter->child_count == 0U);
    TEST_CHECK(message->number == 3U);
    TEST_OK(writeros_book_move(book, message, -1, &error), error);
    TEST_CHECK(message->parent == letter && letter->children[0] == message);
    TEST_OK(writeros_book_move(book, letter, 1, &error), error);
    TEST_CHECK(letter->parent == second && second->children[0] == letter && message->parent == letter);
    TEST_OK(writeros_book_move(book, letter, -1, &error), error);
    TEST_CHECK(letter->parent == first && first->children[1] == letter);
    TEST_OK(writeros_book_validate(book, &error), error);
    writeros_book_destroy(book);
}

static void test_strict_levels(void)
{
    writeros_error error;
    writeros_book *book = writeros_book_create("Depth", &error);
    writeros_node *node = NULL;
    TEST_ASSERT(book != NULL);
    TEST_ERROR(writeros_book_add(book, NULL, WRITEROS_NODE_CHAPTER, "Chapter", NULL, &error),
               WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_OK(writeros_book_add(book, NULL, WRITEROS_NODE_SECTION, "Section", &node, &error), error);
    TEST_ERROR(writeros_book_add(book, node, WRITEROS_NODE_PAGE, "Page", NULL, &error),
               WRITEROS_ERROR_NOT_ALLOWED, error);
    TEST_OK(writeros_book_add(book, node, WRITEROS_NODE_SECTION, "Next section", NULL, &error), error);
    TEST_CHECK(book->child_count == 2U && node->child_count == 0U);
    writeros_book_destroy(book);
}

static void test_title_edges(void)
{
    writeros_book *book = test_load_sample();
    writeros_node *node;
    writeros_error error;
    char title[401];
    TEST_ASSERT(book != NULL);
    node = book->children[0];
    memset(title, 'a', 200U);
    title[200] = '\0';
    TEST_OK(writeros_book_rename(book, node, title, &error), error);
    title[200] = 'a';
    title[201] = '\0';
    TEST_ERROR(writeros_book_rename(book, node, title, &error), WRITEROS_ERROR_INVALID_TITLE, error);
    TEST_ERROR(writeros_book_rename(book, node, " \t\n ", &error), WRITEROS_ERROR_INVALID_TITLE, error);
    memcpy(title, "\xc0\x80", 2U);
    title[2] = '\0';
    TEST_ERROR(writeros_book_rename(book, node, title, &error), WRITEROS_ERROR_INVALID_UTF8, error);
    TEST_OK(writeros_book_rename(book, node, "  Καλημέρα 世界  ", &error), error);
    TEST_CHECK(strcmp(node->title, "Καλημέρα 世界") == 0);
    writeros_book_destroy(book);
}

void register_model_tests(void)
{
    writeros_run_test("model/adjacent-container-moves", test_adjacent_moves);
    writeros_run_test("model/sample-shape", test_sample_shape);
    writeros_run_test("model/add-policy", test_add_policy);
    writeros_run_test("model/rename-move-delete", test_rename_move_delete);
    writeros_run_test("model/uuid", test_uuid_generation_and_failure);
    writeros_run_test("model/strict-levels", test_strict_levels);
    writeros_run_test("model/title-edges", test_title_edges);
}

