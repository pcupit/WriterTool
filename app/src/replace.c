#include "writeros/replace.h"
#include "writeros/document.h"
#include "core_internal.h"

#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct writeros_replace {
    pcre2_code *code;
    pcre2_match_context *context;
    pcre2_match_data *data;
    char *replacement;
    size_t offset;
    uint32_t options;
    bool regex;
};

static void regex_error(writeros_error *error, int code)
{
    PCRE2_UCHAR reason[160] = "Invalid search expression or replacement";
    (void)pcre2_get_error_message(code, reason, sizeof(reason));
    writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "search", 0, "%s", (const char *)reason);
}

writeros_replace *writeros_replace_create(const char *query, const char *replacement, bool regex, writeros_error *error)
{
    if(*query == '\0') {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_ARGUMENT, "search", 0, "Enter the text to find");
        return NULL;
    }
    writeros_replace *replace = calloc(1U, sizeof(*replace));
    if(replace != NULL) {
        int code;
        PCRE2_SIZE offset;
        uint32_t options = PCRE2_UTF | (regex ? PCRE2_UCP | PCRE2_NEVER_BACKSLASH_C : PCRE2_LITERAL);
        replace->regex = regex;
        replace->code = pcre2_compile((PCRE2_SPTR)query, PCRE2_ZERO_TERMINATED, options, &code, &offset, NULL);
        if(replace->code == NULL) {
            regex_error(error, code);
            free(replace);
            return NULL;
        }
        replace->data = pcre2_match_data_create_from_pattern(replace->code, NULL);
        replace->context = pcre2_match_context_create(NULL);
        replace->replacement = writeros_string_duplicate(replacement);
        if(replace->data != NULL && replace->context != NULL && replace->replacement != NULL) {
            (void)pcre2_set_match_limit(replace->context, 200000U);
            (void)pcre2_set_depth_limit(replace->context, 500U);
            return replace;
        }
        writeros_replace_destroy(replace);
    }
    writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "search", errno, "Unable to prepare search");
    return NULL;
}

void writeros_replace_destroy(writeros_replace *replace)
{
    if(replace == NULL) return;
    pcre2_match_context_free(replace->context);
    pcre2_match_data_free(replace->data);
    pcre2_code_free(replace->code);
    free(replace->replacement);
    free(replace);
}

int writeros_replace_find(writeros_replace *replace, const char *text, size_t offset, bool after_empty,
                          writeros_match *match, writeros_error *error)
{
    size_t length = strlen(text);
    if(offset > length) return 0;
    replace->offset = offset;
    replace->options = after_empty ? PCRE2_ANCHORED | PCRE2_NOTEMPTY_ATSTART : 0U;
    int result = pcre2_match(replace->code, (PCRE2_SPTR)text, length, replace->offset, replace->options,
                             replace->data, replace->context);
    if(after_empty && result == PCRE2_ERROR_NOMATCH && offset < length) {
        do ++offset;
        while(((unsigned char)text[offset] & 0xc0U) == 0x80U);
        return writeros_replace_find(replace, text, offset, false, match, error);
    }
    if(result == PCRE2_ERROR_NOMATCH) return 0;
    if(result < 0) {
        regex_error(error, result);
        return -1;
    }
    const PCRE2_SIZE *positions = pcre2_get_ovector_pointer(replace->data);
    match->start = positions[0];
    match->end = positions[1];
    return 1;
}

int writeros_replace_text(writeros_replace *replace, const char *text, bool all, char **output,
                          size_t *changed, writeros_error *error)
{
    *output = NULL;
    *changed = 0U;
    PCRE2_SIZE length = WRITEROS_MAX_PAGE_BYTES + 1U;
    char *result = malloc(length);
    if(result == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, "search", errno, "Unable to allocate replacement text");
        return -1;
    }
    uint32_t options = replace->regex ? PCRE2_SUBSTITUTE_UNSET_EMPTY : PCRE2_SUBSTITUTE_LITERAL;
    options |= all ? PCRE2_SUBSTITUTE_GLOBAL : PCRE2_SUBSTITUTE_MATCHED | replace->options;
    int count = pcre2_substitute(replace->code, (PCRE2_SPTR)text, PCRE2_ZERO_TERMINATED, all ? 0U : replace->offset,
                                 options, replace->data, replace->context, (PCRE2_SPTR)replace->replacement,
                                 PCRE2_ZERO_TERMINATED, (PCRE2_UCHAR *)result, &length);
    if(count == PCRE2_ERROR_NOMEMORY || (count >= 0 &&
       (strlen(result) != length || writeros_document_count(result, NULL, NULL) != 0))) {
        writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, "search", 0,
                           "Replacement would exceed the page limit or produce invalid page text");
    }
    else if(count < 0) regex_error(error, count);
    else {
        *output = result;
        *changed = (size_t)count;
        return 0;
    }
    free(result);
    return -1;
}
