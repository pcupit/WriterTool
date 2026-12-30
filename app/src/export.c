#include "writeros/export.h"
#include "writeros/document.h"
#include "writeros/persistence.h"
#include "core_internal.h"

#include <cJSON.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const writeros_book *book;
    const char *destination;
    bool html;
} export_context;

/* WriterOS 15 exports also remain readable. A leading backslash quotes a reserved marker line. */
static const char markdown_header[] = "```json writeros-book";
static const char marker_prefix[] = "<!-- writeros-";
static const char end_marker[] = "<!-- writeros-end-page -->";
static const char page_header[] = "<!-- writeros-page ";
static const char book_footer[] = "<!-- writeros-book-v2";

static bool marker_line(const char *line)
{
    while(*line == '\\') ++line;
    return strncmp(line, marker_prefix, sizeof(marker_prefix) - 1U) == 0;
}

static int comment_json(FILE *out, const char *json)
{
    for(; *json != '\0'; ++json) {
        /* Keep a title or synopsis from closing its own HTML comment. */
        if(*json == '-' && json[1] == '-') {
            if(fputs("\\u002d", out) == EOF) return -1;
        }
        else if(*json == '\n') {
            if(fputs("\r\n", out) == EOF) return -1;
        }
        else if(fputc((unsigned char)*json, out) == EOF) return -1;
    }
    return 0;
}

static char wrap_marker(const char *text)
{
    bool space = false, tab = false;
    for(const char *line = text; *line != '\0';) {
        const char *newline = strchr(line, '\n');
        if(newline == NULL) break;
        const char *end = newline > line && newline[-1] == '\r' ? newline - 1 : newline;
        if(end > line && end[-1] == ' ' && (end - line == 1 || end[-2] != ' ')) space = true;
        if(end > line && end[-1] == '\t') tab = true;
        line = newline + 1;
    }
    return !space ? ' ' : !tab ? '\t' : '\0';
}

static bool prose_line(const char *line, const char *end, size_t *fence, char *delimiter)
{
    const char *start = line;
    while(start < end && *start == ' ' && start - line < 3) ++start;
    if(start < end && (*start == '`' || *start == '~')) {
        const char *tail = start;
        while(tail < end && *tail == *start) ++tail;
        if(tail - start >= 3) {
            if(*fence == 0U) {
                *fence = (size_t)(tail - start);
                *delimiter = *start;
            }
            else if(*start == *delimiter && (size_t)(tail - start) >= *fence &&
                    tail + strspn(tail, " \t") == end) *fence = 0U;
            return false;
        }
    }
    const char *digits = line + strspn(line, "0123456789");
    if(*fence != 0U || line == end || strchr(" \t#>*+-=_<", *line) != NULL ||
       (digits > line && digits < end && strchr(".)", *digits) != NULL)) return false;
    for(const char *at = line; at < end; ++at) {
        if(strchr("`[]|\\", *at) != NULL) return false;
    }
    return true;
}

static int write_prose(FILE *out, const char *line, const char *end, char marker)
{
    while(line < end) {
        const char *split = NULL;
        size_t columns = 0U;
        for(const char *at = line; at < end; ++at) {
            if(*at == ' ' && at > line && at + 1 < end && at[-1] != ' ' &&
               strchr(" \t#>*+-=_<0123456789", at[1]) == NULL) {
                if(columns > 76U && split != NULL) break;
                split = at;
            }
            if(((unsigned char)*at & 0xc0U) != 0x80U) ++columns;
            if(columns > 76U && split != NULL) break;
        }
        if(columns <= 76U || split == NULL) break;
        size_t length = (size_t)(split - line);
        if(fwrite(line, 1U, length, out) != length || fputc(marker, out) == EOF || fputs("\r\n", out) == EOF)
            return -1;
        line = split + 1;
    }
    size_t length = (size_t)(end - line);
    return fwrite(line, 1U, length, out) == length ? 0 : -1;
}

static int write_markdown_page(FILE *out, const writeros_node *page, size_t number)
{
    char marker = wrap_marker(page->text);
    cJSON *details = cJSON_CreateObject();
    char *json = NULL;
    if(details != NULL && cJSON_AddStringToObject(details, "id", page->id) != NULL &&
       cJSON_AddNumberToObject(details, "page", (double)number) != NULL &&
       cJSON_AddStringToObject(details, "title", page->title) != NULL &&
       (page->synopsis == NULL || cJSON_AddStringToObject(details, "synopsis", page->synopsis) != NULL) &&
       cJSON_AddStringToObject(details, "wrap", marker == ' ' ? "space" : marker == '\t' ? "tab" : "none") != NULL)
        json = cJSON_PrintUnformatted(details);
    cJSON_Delete(details);
    bool failed = json == NULL || fputs(page_header, out) == EOF || comment_json(out, json) != 0 ||
                  fputs(" -->\r\n", out) == EOF;
    cJSON_free(json);
    if(failed) return -1;

    size_t fence = 0U;
    char delimiter = '\0';
    for(const char *line = page->text; *line != '\0';) {
        const char *newline = strchr(line, '\n');
        const char *end = newline == NULL ? line + strlen(line) : newline;
        if(newline != NULL && end > line && end[-1] == '\r') --end;
        bool prose = prose_line(line, end, &fence, &delimiter);
        if(marker_line(line) && fputc('\\', out) == EOF) return -1;
        if(marker != '\0' && prose) {
            if(write_prose(out, line, end, marker) != 0) return -1;
        }
        else if(fwrite(line, 1U, (size_t)(end - line), out) != (size_t)(end - line)) return -1;
        if(newline == NULL) break;
        if(fputs("\r\n", out) == EOF) return -1;
        line = newline + 1;
    }
    return fputs("\r\n", out) == EOF ? -1 : 0;
}

static int escaped(FILE *out, const char *text)
{
    for(; *text != '\0'; ++text) {
        const char *entity = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" : *text == '>' ? "&gt;" :
                             *text == '"' ? "&quot;" : NULL;
        if(entity != NULL) {
            if(fputs(entity, out) == EOF) return -1;
            continue;
        }
        if(fputc((unsigned char)*text, out) == EOF) return -1;
    }
    return 0;
}

static int heading(FILE *out, unsigned int level, const char *kind, size_t number,
                   const char *title)
{
    if(fprintf(out, "<h%u>", level) < 0) return -1;
    if(kind != NULL && fprintf(out, "%s %zu — ", kind, number) < 0) return -1;
    if(escaped(out, title) != 0) return -1;
    return fprintf(out, "</h%u>\n", level) < 0 ? -1 : 0;
}

static int export_page(FILE *out, const export_context *context, const writeros_node *page,
                       size_t number, writeros_error *error)
{
    const char *text = page->text;
    char title[WRITEROS_NODE_LABEL_SIZE];
    writeros_node_label(page, title);
    int result;
    if(context->html) {
        result = fputs("<article>\n", out) == EOF ||
                 heading(out, 4U, NULL, 0U, title) != 0 ||
                 fputs("<pre>", out) == EOF || escaped(out, text) != 0 ||
                 fprintf(out, "</pre>\n<footer>Page %zu</footer>\n</article>\n", number) < 0;
    }
    else {
        result = write_markdown_page(out, page, number) != 0;
    }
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
                escaped(out, context->book->title) != 0 ||
                fputs("</title>\n<style>body{max-width:46rem;margin:2rem auto;padding:0 1rem}"
                      "pre{white-space:pre-wrap;font:inherit}footer{text-align:right}</style>\n<body>\n", out) == EOF)) {
        goto failure;
    }
    if(html && heading(out, 1U, NULL, 0U, context->book->title) != 0) goto failure;
    for(size_t s = 0; s < context->book->child_count; ++s) {
        const writeros_node *section = context->book->children[s];
        if(html && heading(out, 2U, "Section", s + 1U, section->title) != 0) goto failure;
        for(size_t c = 0; c < section->child_count; ++c) {
            const writeros_node *chapter = section->children[c];
            if(html && heading(out, 3U, "Chapter", ++chapter_number, chapter->title) != 0) goto failure;
            for(size_t p = 0; p < chapter->child_count; ++p) {
                if(export_page(out, context, chapter->children[p], ++page_number, error) != 0) return -1;
            }
        }
    }
    if(html) {
        if(fputs("</body>\n</html>\n", out) != EOF) return 0;
    }
    else {
        char *metadata;
        size_t length;
        if(writeros_book_serialize_metadata(context->book, &metadata, &length, error) != 0) return -1;
        bool failed = fprintf(out, "%s\r\n", book_footer) < 0 ||
                      comment_json(out, metadata) != 0 || fputs("-->\r\n", out) == EOF;
        free(metadata);
        if(!failed) return 0;
    }
failure:
    writeros_error_set(error, WRITEROS_ERROR_IO, context->destination, errno, "Unable to write export");
    return -1;
}

int writeros_export_book(const writeros_book *book, const char *book_path, const char *destination,
                         bool html, writeros_error *error)
{
    (void)book_path;
    export_context context = {book, destination, html};
    if(writeros_book_validate(book, error) != 0) return -1;
    return writeros_file_stream_new(destination, export_stream, &context, error);
}

int writeros_export_text(const writeros_book *book, const char *book_path, FILE *output,
                         bool html, writeros_error *error)
{
    export_context context = {book, book_path, html};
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

static bool same_line(const char *line, const char *next, const char *value)
{
    size_t length = (size_t)(next - line);
    if(length > 0U && line[length - 1U] == '\n') --length;
    if(length > 0U && line[length - 1U] == '\r') --length;
    return strlen(value) == length && memcmp(line, value, length) == 0;
}

static char *next_line(char *line)
{
    char *newline = strchr(line, '\n');
    return newline == NULL ? line + strlen(line) : newline + 1U;
}

static int invalid_book_markdown(const char *path, writeros_error *error)
{
    writeros_error_set(error, WRITEROS_ERROR_INVALID_FORMAT, path, 0,
                       "Invalid WriterOS Markdown metadata or page markers");
    return -1;
}

static int import_page_text(writeros_node *page, char **cursor, const char *path, writeros_error *error)
{
    char opening[72];
    (void)snprintf(opening, sizeof(opening), "<!-- writeros-page %s -->", page->id);
    char *line = *cursor;
    while(*line != '\0' && strncmp(line, marker_prefix, sizeof(marker_prefix) - 1U) != 0) line = next_line(line);
    char *body = next_line(line);
    if(!same_line(line, body, opening)) return invalid_book_markdown(path, error);
    char *write = body;
    for(line = body; *line != '\0';) {
        char *next = next_line(line);
        if(same_line(line, next, end_marker)) {
            if(write == body || write[-1] != '\n') return invalid_book_markdown(path, error);
            --write;
            if(next - line >= 2 && next[-2] == '\r' && write != body && write[-1] == '\r') --write;
            *write = '\0';
            *cursor = next;
            return writeros_page_set_text(page, body, error);
        }
        if(strncmp(line, marker_prefix, sizeof(marker_prefix) - 1U) == 0) return invalid_book_markdown(path, error);
        if(*line == '\\' && marker_line(line)) ++line;
        size_t length = (size_t)(next - line);
        if((size_t)(write - body) + length > WRITEROS_MAX_PAGE_BYTES + 2U) return invalid_book_markdown(path, error);
        memmove(write, line, length);
        write += length;
        line = next;
    }
    return invalid_book_markdown(path, error);
}

static int import_node_pages(writeros_node *node, char **cursor, const char *path, writeros_error *error)
{
    if(node->type == WRITEROS_NODE_PAGE) return import_page_text(node, cursor, path, error);
    for(size_t index = 0U; index < node->child_count; ++index) {
        if(import_node_pages(node->children[index], cursor, path, error) != 0) return -1;
    }
    return 0;
}

static int read_page_details(writeros_node *page, char *line, char *next, char *wrap,
                             const char *path, writeros_error *error)
{
    char *end = next;
    if(end > line && end[-1] == '\n') --end;
    if(end > line && end[-1] == '\r') --end;
    size_t span = (size_t)(end - line);
    if(span <= sizeof(page_header) + 3U || span > 32768U ||
       strncmp(line, page_header, sizeof(page_header) - 1U) != 0 || memcmp(end - 4, " -->", 4U) != 0)
        return invalid_book_markdown(path, error);
    end -= 4;
    char saved = *end;
    *end = '\0';
    char *json = line + sizeof(page_header) - 1U;
    cJSON *details = cJSON_ParseWithLengthOpts(json, (size_t)(end - json) + 1U, NULL, true);
    *end = saved;
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(details, "id");
    const cJSON *title = cJSON_GetObjectItemCaseSensitive(details, "title");
    const cJSON *synopsis = cJSON_GetObjectItemCaseSensitive(details, "synopsis");
    const cJSON *mode = cJSON_GetObjectItemCaseSensitive(details, "wrap");
    int result = -1;
    if(!cJSON_IsString(id) || strcmp(id->valuestring, page->id) != 0 || !cJSON_IsString(title) ||
       (synopsis != NULL && !cJSON_IsString(synopsis)) || !cJSON_IsString(mode) ||
       (strcmp(mode->valuestring, "space") != 0 && strcmp(mode->valuestring, "tab") != 0 &&
        strcmp(mode->valuestring, "none") != 0)) {
        (void)invalid_book_markdown(path, error);
        goto done;
    }
    if((*title->valuestring != '\0' && writeros_title_check(title->valuestring, NULL, NULL, error, path) != 0) ||
       (synopsis != NULL && writeros_synopsis_check(synopsis->valuestring, path, error) != 0)) goto done;
    char *name = writeros_string_duplicate(title->valuestring);
    char *summary = synopsis == NULL ? NULL : writeros_string_duplicate(synopsis->valuestring);
    if(name == NULL || (synopsis != NULL && summary == NULL)) {
        free(name);
        free(summary);
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate page details");
        goto done;
    }
    free(page->title);
    free(page->synopsis);
    page->title = name;
    page->synopsis = summary;
    *wrap = strcmp(mode->valuestring, "space") == 0 ? ' ' : strcmp(mode->valuestring, "tab") == 0 ? '\t' : '\0';
    result = 0;
done:
    cJSON_Delete(details);
    return result;
}

static int import_markdown_page_v2(writeros_node *page, char **cursor, char *footer,
                                   const char *path, writeros_error *error)
{
    if(*cursor >= footer) return invalid_book_markdown(path, error);
    char *body = next_line(*cursor);
    char wrap;
    if(read_page_details(page, *cursor, body, &wrap, path, error) != 0) return -1;
    char *next = body;
    while(next < footer && strncmp(next, marker_prefix, sizeof(marker_prefix) - 1U) != 0)
        next = next_line(next);
    *cursor = next;
    char *end = next;
    /* Remove the separator before the next block, preserving authored final blank lines. */
    if(end > body && end[-1] == '\n') {
        --end;
        if(end > body && end[-1] == '\r') --end;
    }
    size_t length = (size_t)(end - body);
    if(length > (size_t)WRITEROS_MAX_PAGE_BYTES * 3U) return invalid_book_markdown(path, error);
    char *text = malloc(length + 1U);
    if(text == NULL) {
        writeros_error_set(error, WRITEROS_ERROR_OUT_OF_MEMORY, path, errno, "Unable to allocate imported page");
        return -1;
    }
    char *write = text;
    for(char *line = body; line < end;) {
        char *newline = memchr(line, '\n', (size_t)(end - line));
        char *stop = newline == NULL ? end : newline;
        if(newline != NULL && stop > line && stop[-1] == '\r') --stop;
        bool generated = newline != NULL && stop > line && stop[-1] == wrap &&
                         (wrap != ' ' || stop - line == 1 || stop[-2] != ' ');
        if(*line == '\\' && marker_line(line)) ++line;
        size_t count = (size_t)(stop - line);
        memcpy(write, line, count);
        write += count;
        if(generated) write[-1] = ' ';
        else if(newline != NULL) *write++ = '\n';
        line = newline != NULL ? newline + 1 : end;
    }
    *write = '\0';
    int result = writeros_page_set_text(page, text, error);
    free(text);
    return result;
}

static int import_markdown_v2(char *first, const char *path, writeros_book **out, writeros_error *error)
{
    char *footer = first;
    while(*footer != '\0' && !same_line(footer, next_line(footer), book_footer)) footer = next_line(footer);
    if(*footer == '\0') return invalid_book_markdown(path, error);
    char *metadata = next_line(footer);
    char *end = metadata;
    while(*end != '\0' && !same_line(end, next_line(end), "-->")) end = next_line(end);
    if(*end == '\0') return invalid_book_markdown(path, error);
    const char *tail = next_line(end);
    if(tail[strspn(tail, "\r\n \t")] != '\0')
        return invalid_book_markdown(path, error);
    writeros_book *book = NULL;
    if(writeros_book_parse(metadata, (size_t)(end - metadata), &book, error) != 0) return -1;
    if(book->legacy_storage) {
        (void)invalid_book_markdown(path, error);
        goto failure;
    }
    char *cursor = first;
    for(size_t s = 0; s < book->child_count; ++s) {
        writeros_node *section = book->children[s];
        for(size_t c = 0; c < section->child_count; ++c) {
            writeros_node *chapter = section->children[c];
            for(size_t p = 0; p < chapter->child_count; ++p) {
                if(import_markdown_page_v2(chapter->children[p], &cursor, footer, path, error) != 0) goto failure;
            }
        }
    }
    if(cursor != footer) {
        (void)invalid_book_markdown(path, error);
        goto failure;
    }
    if(writeros_book_validate(book, error) != 0) goto failure;
    *out = book;
    return 0;
failure:
    writeros_book_destroy(book);
    return -1;
}

int writeros_import_markdown_book(const char *path, writeros_book **out, writeros_error *error)
{
    char *bytes;
    size_t length;
    *out = NULL;
    if(writeros_file_read(path, WRITEROS_MAX_JSON_SIZE * 2U, &bytes, &length, error) != 0) return -1;
    writeros_book *book = NULL;
    int result = -1;
    if(memchr(bytes, '\0', length) != NULL) goto invalid;
    char *first = length >= 3U && memcmp(bytes, "\xef\xbb\xbf", 3U) == 0 ? bytes + 3U : bytes;
    if(strncmp(first, page_header, sizeof(page_header) - 1U) == 0 ||
       same_line(first, next_line(first), book_footer)) {
        result = import_markdown_v2(first, path, out, error);
        goto cleanup;
    }
    char *metadata = next_line(first);
    if(!same_line(first, metadata, markdown_header)) goto invalid;
    char *end = metadata;
    while(*end != '\0' && !same_line(end, next_line(end), "```")) end = next_line(end);
    if(*end == '\0') goto invalid;
    if(writeros_book_parse(metadata, (size_t)(end - metadata), &book, error) != 0) goto cleanup;
    if(book->legacy_storage) goto invalid;
    char *cursor = next_line(end);
    for(size_t index = 0U; index < book->child_count; ++index) {
        if(import_node_pages(book->children[index], &cursor, path, error) != 0) goto cleanup;
    }
    for(; *cursor != '\0'; cursor = next_line(cursor)) {
        if(strncmp(cursor, marker_prefix, sizeof(marker_prefix) - 1U) == 0) goto invalid;
    }
    *out = book;
    book = NULL;
    result = 0;
    goto cleanup;

invalid:
    (void)invalid_book_markdown(path, error);
cleanup:
    writeros_book_destroy(book);
    free(bytes);
    return result;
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
    if(match == 0 && node->type == WRITEROS_NODE_PAGE) match = match_text(run, node->text);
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
    (void)book_path;
    search_run run = {query, pattern, found, context, error};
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
