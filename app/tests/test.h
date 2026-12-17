#ifndef WRITEROS_TEST_H
#define WRITEROS_TEST_H

#include "writeros/model.h"
#include "writeros/persistence.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*writeros_test_fn)(void);

extern int writeros_test_failures;
extern int writeros_test_assertions;

#define TEST_ASSERT(condition) \
    do { \
        ++writeros_test_assertions; \
        if(!(condition)) { \
            ++writeros_test_failures; \
            (void)fprintf(stderr, "%s:%d: assertion failed: %s\n", __FILE__, __LINE__, #condition); \
            return; \
        } \
    } while(0)

#define TEST_CHECK(condition) \
    do { \
        ++writeros_test_assertions; \
        if(!(condition)) { \
            ++writeros_test_failures; \
            (void)fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
        } \
    } while(0)

#define TEST_OK(expression, error) \
    do { \
        int test_result_ = (expression); \
        ++writeros_test_assertions; \
        if(test_result_ != 0) { \
            ++writeros_test_failures; \
            (void)fprintf(stderr, "%s:%d: expected success: %s (%s at %s: %s)\n", \
                          __FILE__, __LINE__, #expression, writeros_error_code_name((error).code), \
                          (error).path, (error).message); \
            return; \
        } \
    } while(0)

#define TEST_ERROR(expression, expected, error) \
    do { \
        int test_result_ = (expression); \
        ++writeros_test_assertions; \
        if(test_result_ == 0 || (error).code != (expected)) { \
            ++writeros_test_failures; \
            (void)fprintf(stderr, "%s:%d: expected %s: %s (got %s at %s: %s)\n", \
                          __FILE__, __LINE__, writeros_error_code_name(expected), #expression, \
                          writeros_error_code_name((error).code), (error).path, (error).message); \
            return; \
        } \
    } while(0)

void writeros_run_test(const char *name, writeros_test_fn test);
char *test_read_file(const char *path, size_t *length);
writeros_book *test_load_sample(void);

void register_model_tests(void);
void register_validation_tests(void);
void register_persistence_tests(void);

#endif

