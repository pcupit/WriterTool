#include "test.h"

int writeros_test_failures;
int writeros_test_assertions;

void writeros_run_test(const char *name, writeros_test_fn test)
{
    int failures_before = writeros_test_failures;
    (void)printf("TEST %s ... ", name);
    (void)fflush(stdout);
    test();
    (void)printf("%s\n", writeros_test_failures == failures_before ? "PASS" : "FAIL");
}

char *test_read_file(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    long size;
    char *bytes;
    if(file == NULL || fseek(file, 0L, SEEK_END) != 0 || (size = ftell(file)) < 0L ||
       fseek(file, 0L, SEEK_SET) != 0) {
        if(file != NULL) (void)fclose(file);
        return NULL;
    }
    bytes = malloc((size_t)size + 1U);
    if(bytes == NULL || fread(bytes, 1U, (size_t)size, file) != (size_t)size) {
        free(bytes);
        (void)fclose(file);
        return NULL;
    }
    (void)fclose(file);
    bytes[(size_t)size] = '\0';
    *length = (size_t)size;
    return bytes;
}

writeros_book *test_load_sample(void)
{
    char path[1024];
    char *json;
    size_t length;
    writeros_book *book = NULL;
    writeros_error error;
    (void)snprintf(path, sizeof(path), "%s/sample/book.json", WRITEROS_SOURCE_ROOT);
    json = test_read_file(path, &length);
    if(json == NULL || writeros_book_parse(json, length, &book, &error) != 0) {
        (void)fprintf(stderr, "Unable to load sample: %s at %s: %s\n",
                      writeros_error_code_name(error.code), error.path, error.message);
        free(json);
        return NULL;
    }
    free(json);
    return book;
}

int main(void)
{
    register_model_tests();
    register_validation_tests();
    register_persistence_tests();
    (void)printf("%d assertions, %d failures\n", writeros_test_assertions, writeros_test_failures);
    return writeros_test_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

