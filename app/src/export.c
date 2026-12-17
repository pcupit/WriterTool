#include "writeros/export.h"
#include "writeros/document.h"
#include "writeros/persistence.h"
#include "core_internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const writeros_book *book;
    const char *source;
    const char *destination;
    bool html;
} export_context;

static int escaped(FILE *out, const char *text, bool html)
{
    for(; *text != '\0'; ++text) {
        if(html) {
            const char *entity = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" : *text == '>' ? "&gt;" :
                                 *text == '"' ? "&quot;" : NULL;
            if(entity != NULL) {
                if(fputs(entity, out) == EOF) return -1;
                continue;
            }
        }
        else if(strchr("\\`*_{}[]<>#+-.!|", *text) != NULL && fputc('\\', out) == EOF) return -1;
        if(fputc((unsigned char)*text, out) == EOF) return -1;
    }
    return 0;
}

static int heading(FILE *out, unsigned int level, const char *kind, size_t number,
                   const char *title, bool html)
{
    if(html) {
        if(fprintf(out, "<h%u>", level) < 0) return -1;
    }
    else {
        for(unsigned int index = 0; index < level; ++index) if(fputc('#', out) == EOF) return -1;
        if(fputc(' ', out) == EOF) return -1;
    }
    if(kind != NULL && fprintf(out, "%s %zu — ", kind, number) < 0) return -1;
    if(escaped(out, title, html) != 0) return -1;
    return (html ? fprintf(out, "</h%u>\n", level) : fputs("\n\n", out)) < 0 ? -1 : 0;
}

static int export_page(FILE *out, const export_context *context, const writeros_node *page,
                       size_t number, writeros_error *error)
{
    char *text;
    bool recovered;
    if(writeros_document_load(context->source, page->content_file, &text, &recovered, error) != 0) return -1;
    char title[WRITEROS_NODE_LABEL_SIZE];
    writeros_node_label(page, title);
    int result;
    if(context->html) {
        result = fputs("<article>\n", out) == EOF ||
                 heading(out, 4U, NULL, 0U, title, true) != 0 ||
                 fputs("<pre>", out) == EOF || escaped(out, text, true) != 0 ||
                 fprintf(out, "</pre>\n<footer>Page %zu</footer>\n</article>\n", number) < 0;
    }
    else {
        result = heading(out, 4U, NULL, 0U, title, false) != 0 ||
                 fputs(text, out) == EOF || fprintf(out, "\n\n*Page %zu*\n\n", number) < 0;
    }
    free(text);
    if(result != 0) {
        writeros_error_set(error, WRITEROS_ERROR_IO, context->destination, errno, "Unable to write exported page");
        return -1;
    }
    return 0;
}

static int export_stream(FILE *out, void *opaque, writeros_error *error)
{
    const export_context *context = opaque;
    bool html = context->html;
    size_t chapter_number = 0U;
    size_t page_number = 0U;
    if(html && (fputs("<!doctype html>\n<html lang=\"en\"><meta charset=\"utf-8\">\n<title>", out) == EOF ||
                escaped(out, context->book->title, true) != 0 ||
                fputs("</title>\n<style>body{max-width:46rem;margin:2rem auto;padding:0 1rem}"
                      "pre{white-space:pre-wrap;font:inherit}footer{text-align:right}</style>\n<body>\n", out) == EOF)) {
        goto failure;
    }
    if(heading(out, 1U, NULL, 0U, context->book->title, html) != 0) goto failure;
    for(size_t s = 0; s < context->book->child_count; ++s) {
        const writeros_node *section = context->book->children[s];
        if(heading(out, 2U, "Section", s + 1U, section->title, html) != 0) goto failure;
        for(size_t c = 0; c < section->child_count; ++c) {
            const writeros_node *chapter = section->children[c];
            if(heading(out, 3U, "Chapter", ++chapter_number, chapter->title, html) != 0) goto failure;
            for(size_t p = 0; p < chapter->child_count; ++p) {
                if(export_page(out, context, chapter->children[p], ++page_number, error) != 0) return -1;
            }
        }
    }
    if(!html || fputs("</body>\n</html>\n", out) != EOF) return 0;
failure:
    writeros_error_set(error, WRITEROS_ERROR_IO, context->destination, errno, "Unable to write export");
    return -1;
}

int writeros_export_book(const writeros_book *book, const char *book_path, const char *destination,
                         bool html, writeros_error *error)
{
    export_context context = {book, book_path, destination, html};
    if(writeros_book_validate(book, error) != 0) return -1;
    return writeros_file_stream_new(destination, export_stream, &context, error);
}

int writeros_export_text(const writeros_book *book, const char *book_path, FILE *output,
                         bool html, writeros_error *error)
{
    export_context context = {book, book_path, book_path, html};
    return export_stream(output, &context, error);
}

int writeros_import_markdown(const char *path, char **text, writeros_error *error)
{
    size_t length;
    if(writeros_file_read(path, WRITEROS_MAX_PAGE_BYTES, text, &length, error) != 0) return -1;
    if(strlen(*text) != length || writeros_document_count(*text, NULL, NULL) != 0) {
        free(*text);
        *text = NULL;
        writeros_error_set(error, WRITEROS_ERROR_INVALID_UTF8, path, 0, "Import must be plain UTF-8 text");
        return -1;
    }
    if(length >= 3U && memcmp(*text, "\xef\xbb\xbf", 3U) == 0) memmove(*text, *text + 3U, length - 2U);
    return 0;
}

static unsigned char ascii_lower(unsigned char character)
{
    return character >= 'A' && character <= 'Z' ? (unsigned char)(character + ('a' - 'A')) : character;
}

static bool includes(const char *text, const char *query)
{
    for(; *text != '\0'; ++text) {
        size_t i = 0;
        while(query[i] != '\0' && ascii_lower((unsigned char)text[i]) == ascii_lower((unsigned char)query[i])) ++i;
        if(query[i] == '\0') return true;
    }
    return false;
}

typedef struct {
    const char *book_path;
    const char *query;
    writeros_replace *pattern;
    writeros_search_fn found;
    void *context;
    writeros_error *error;
} search_run;

static int match_text(const search_run *run, const char *text)
{
    if(run->pattern == NULL) return includes(text, run->query) ? 1 : 0;
    writeros_match match;
    return writeros_replace_find(run->pattern, text, 0U, false, &match, run->error);
}

static int search_node(const writeros_node *node, const search_run *run)
{
    char name[WRITEROS_NODE_LABEL_SIZE];
    writeros_node_label(node, name);
    int match = match_text(run, name);
    if(match == 0 && node->type == WRITEROS_NODE_PAGE) {
        char *text;
        bool recovered;
        if(writeros_document_load(run->book_path, node->content_file, &text, &recovered, run->error) != 0) return -1;
        match = match_text(run, text);
        free(text);
    }
    if(match < 0) return -1;
    if(match > 0 && !run->found(node, run->context)) return 1;
    for(size_t index = 0; index < node->child_count; ++index) {
        int result = search_node(node->children[index], run);
        if(result != 0) return result;
    }
    return 0;
}

int writeros_search_scope(const writeros_book *book, const writeros_node *scope, const char *book_path,
                          const char *query, writeros_replace *pattern, writeros_search_fn found,
                          void *context, writeros_error *error)
{
    if(query[0] == '\0') return 0;
    search_run run = {book_path, query, pattern, found, context, error};
    if(scope != NULL) return search_node(scope, &run) < 0 ? -1 : 0;
    for(size_t index = 0; index < book->child_count; ++index) {
        int result = search_node(book->children[index], &run);
        if(result != 0) return result < 0 ? -1 : 0;
    }
    return 0;
}

int writeros_search_book(const writeros_book *book, const char *book_path, const char *query,
                         writeros_search_fn found, void *context, writeros_error *error)
{
    return writeros_search_scope(book, NULL, book_path, query, NULL, found, context, error);
}
