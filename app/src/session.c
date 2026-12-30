#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "session.h"
#include "writeros/document.h"
#include "writeros/projects.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

typedef enum { VISIT, NAVIGATE, EDIT, PLAY, CHECKPOINT, DISCARD } event_kind;

/* This journal is private to the running image and lives on /run. A full
   record can be replayed after a process restart. A partial tail is dropped. */
typedef struct {
    uint64_t before_hash;
    uint64_t after_hash;
    uint32_t kind;
    uint32_t index;
    uint32_t offset;
    uint32_t removed;
    uint32_t added;
    uint32_t before_cursor;
    uint32_t after_cursor;
    uint32_t join;
    char id[WRITEROS_UUID_STRING_SIZE];
} event_header;

typedef struct {
    event_header header;
    char payload[];
} session_event;

typedef struct {
    session_event **items;
    size_t count;
    size_t capacity;
} event_list;

struct writeros_session {
    FILE *file;
    event_list journal;
    event_list visits;
    event_list edits;
    event_list marked;
    size_t location;
    size_t playhead;
};

static uint64_t text_hash(const char *text)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for(; *text != '\0'; ++text) {
        hash ^= (unsigned char)*text;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static bool reserve(event_list *list)
{
    if(list->count < list->capacity) return true;
    size_t capacity = list->capacity == 0U ? 32U : list->capacity * 2U;
    if(capacity < list->capacity || capacity > SIZE_MAX / sizeof(*list->items)) return false;
    session_event **items = realloc(list->items, capacity * sizeof(*items));
    if(items == NULL) return false;
    list->items = items;
    list->capacity = capacity;
    return true;
}

static size_t mark_position(const event_list *list, const char *id)
{
    size_t first = 0U;
    size_t end = list->count;
    while(first < end) {
        size_t middle = first + (end - first) / 2U;
        if(strcmp(list->items[middle]->header.id, id) < 0) first = middle + 1U;
        else end = middle;
    }
    return first;
}

bool writeros_session_edited(const writeros_session *session, const char *page)
{
    if(session == NULL) return false;
    size_t at = mark_position(&session->marked, page);
    return at < session->marked.count && strcmp(session->marked.items[at]->header.id, page) == 0;
}

static bool accept(writeros_session *session, session_event *entry)
{
    const event_header *header = &entry->header;
    if(!reserve(&session->journal)) return false;
    switch(header->kind) {
        case VISIT:
            if(!reserve(&session->visits)) return false;
            if(session->visits.count != 0U) session->visits.count = session->location + 1U;
            session->location = session->visits.count;
            session->visits.items[session->visits.count++] = entry;
            break;
        case NAVIGATE:
            if(header->index >= session->visits.count) return false;
            session->location = header->index;
            break;
        case EDIT:
            if(!reserve(&session->edits)) return false;
            if(!writeros_session_edited(session, header->id)) {
                event_list *marked = &session->marked;
                if(!reserve(marked)) return false;
                size_t at = mark_position(marked, header->id);
                memmove(marked->items + at + 1U, marked->items + at, (marked->count - at) * sizeof(*marked->items));
                marked->items[at] = entry;
                ++marked->count;
            }
            session->edits.count = session->playhead;
            session->edits.items[session->edits.count++] = entry;
            session->playhead = session->edits.count;
            break;
        case PLAY:
            if(header->index > session->edits.count) return false;
            session->playhead = header->index;
            break;
        case DISCARD: {
            size_t count = 0U;
            size_t playhead = 0U;
            for(size_t index = 0U; index < session->edits.count; ++index) {
                session_event *edit = session->edits.items[index];
                if(strcmp(edit->header.id, header->id) == 0) continue;
                if(index < session->playhead) ++playhead;
                session->edits.items[count++] = edit;
            }
            session->edits.count = count;
            session->playhead = playhead;
            break;
        }
        case CHECKPOINT: break;
        default: return false;
    }
    session->journal.items[session->journal.count++] = entry;
    return true;
}

static bool append(writeros_session *session, const event_header *header, const char *removed, const char *added)
{
    if(session == NULL) return false;
    size_t size = (size_t)header->removed + header->added;
    session_event *entry = malloc(sizeof(*entry) + size);
    if(entry == NULL) return false;
    entry->header = *header;
    if(header->removed > 0U) memcpy(entry->payload, removed, header->removed);
    if(header->added > 0U) memcpy(entry->payload + header->removed, added, header->added);
    if(!accept(session, entry)) {
        free(entry);
        return false;
    }
    if(session->file != NULL &&
       (fwrite(&entry->header, sizeof(entry->header), 1U, session->file) != 1U ||
        fwrite(entry->payload, 1U, size, session->file) != size || fflush(session->file) != 0)) {
        (void)fprintf(stderr, "writeros: unable to preserve session history on /run\n");
        fclose(session->file);
        session->file = NULL;
    }
    return true;
}

static FILE *open_log(const char *directory, const char *book_id)
{
    char path[WRITEROS_PROJECT_PATH];
    int length = snprintf(path, sizeof(path), "%s/%s.events", directory, book_id);
    if(length < 0 || (size_t)length >= sizeof(path)) return NULL;
    FILE *file = fopen(path, "a+b");
    if(file == NULL) (void)fprintf(stderr, "writeros: unable to open boot session journal\n");
    return file;
}

static void read_log(writeros_session *session)
{
    FILE *file = session->file;
    long valid_end = 0L;
    event_header header;
    rewind(file);
    while(fread(&header, sizeof(header), 1U, file) == 1U) {
        if(header.removed > WRITEROS_MAX_PAGE_BYTES || header.added > WRITEROS_MAX_PAGE_BYTES ||
           header.offset > WRITEROS_MAX_PAGE_BYTES || header.id[WRITEROS_UUID_STRING_SIZE - 1U] != '\0' ||
           (header.kind != NAVIGATE && !writeros_uuid_is_canonical_v4(header.id))) break;
        size_t size = (size_t)header.removed + header.added;
        session_event *entry = malloc(sizeof(*entry) + size);
        if(entry == NULL) break;
        entry->header = header;
        if(fread(entry->payload, 1U, size, file) != size || !accept(session, entry)) {
            free(entry);
            break;
        }
        valid_end = ftell(file);
    }
    clearerr(file);
    bool repaired = valid_end >= 0L && fseek(file, 0L, SEEK_END) == 0;
    if(repaired && ftell(file) != valid_end) {
#ifdef _WIN32
        repaired = _chsize_s(_fileno(file), (uint64_t)valid_end) == 0;
#else
        repaired = ftruncate(fileno(file), (off_t)valid_end) == 0;
#endif
    }
    if(!repaired) {
        fclose(file);
        session->file = NULL;
    }
}

writeros_session *writeros_session_open(const char *directory, const char *book_id)
{
    writeros_session *session = calloc(1U, sizeof(*session));
    if(session != NULL && directory != NULL && writeros_uuid_is_canonical_v4(book_id)) {
        session->file = open_log(directory, book_id);
        if(session->file != NULL) read_log(session);
    }
    return session;
}

void writeros_session_close(writeros_session *session)
{
    if(session == NULL) return;
    if(session->file != NULL) fclose(session->file);
    for(size_t index = 0U; index < session->journal.count; ++index) free(session->journal.items[index]);
    free(session->journal.items);
    free(session->visits.items);
    free(session->edits.items);
    free(session->marked.items);
    free(session);
}

bool writeros_session_visit(writeros_session *session, const char *id)
{
    if(session == NULL) return false;
    if(session->visits.count != 0U &&
       strcmp(session->visits.items[session->location]->header.id, id) == 0) return true;
    event_header header = {.kind = VISIT};
    memcpy(header.id, id, sizeof(header.id));
    return append(session, &header, NULL, NULL);
}

bool writeros_session_navigation(const writeros_session *session, writeros_book *book,
                                  int direction, size_t *position, writeros_node **node)
{
    if(session == NULL || session->visits.count == 0U) return false;
    size_t at = direction == 0 ? session->visits.count - 1U : session->location;
    for(;;) {
        if(direction < 0) {
            if(at == 0U) return false;
            --at;
        }
        else if(direction > 0) {
            if(at + 1U == session->visits.count) return false;
            ++at;
        }
        writeros_node *found = writeros_book_find(book, session->visits.items[at]->header.id);
        if(found != NULL) {
            if(direction == 0 && at == session->location && found == *node) return false;
            *position = at;
            *node = found;
            return true;
        }
        if(direction == 0) {
            if(at == 0U) return false;
            --at;
        }
    }
}

bool writeros_session_navigate(writeros_session *session, size_t position)
{
    if(position > UINT32_MAX) return false;
    event_header header = {.kind = NAVIGATE, .index = (uint32_t)position};
    return append(session, &header, NULL, NULL);
}

static bool record_change(writeros_session *session, event_header header, const char *page,
                          const char *before, const char *after)
{
    size_t before_end = strlen(before);
    size_t after_end = strlen(after);
    size_t first = 0U;
    while(first < before_end && first < after_end && before[first] == after[first]) ++first;
    if(first == before_end && first == after_end && header.kind == EDIT) return true;
    while(before_end > first && after_end > first && before[before_end - 1U] == after[after_end - 1U]) {
        --before_end;
        --after_end;
    }
    header.offset = (uint32_t)first;
    header.removed = (uint32_t)(before_end - first);
    header.added = (uint32_t)(after_end - first);
    header.before_hash = text_hash(before);
    header.after_hash = text_hash(after);
    memcpy(header.id, page, sizeof(header.id));
    return append(session, &header, before + first, after + first);
}

bool writeros_session_record(writeros_session *session, const char *page, const char *before, const char *after,
                             uint32_t before_cursor, uint32_t after_cursor, bool join)
{
    if(session == NULL) return false;
    join = join && session->playhead > 0U && session->playhead == session->edits.count &&
           strcmp(session->edits.items[session->playhead - 1U]->header.id, page) == 0;
    event_header header = {.kind = EDIT, .before_cursor = before_cursor, .after_cursor = after_cursor, .join = join};
    return record_change(session, header, page, before, after);
}

bool writeros_session_step_at(const writeros_session *session, const writeros_book *book, bool redo,
                              writeros_session_step *step)
{
    if(session == NULL) return false;
    size_t at = session->playhead;
    while(redo ? at < session->edits.count : at > 0U) {
        size_t first = redo ? at : at - 1U;
        size_t end = redo ? at + 1U : at;
        while(redo && end < session->edits.count && session->edits.items[end]->header.join) ++end;
        while(!redo && first > 0U && session->edits.items[first]->header.join) --first;
        const char *page = session->edits.items[first]->header.id;
        const writeros_node *target = writeros_book_find_const(book, page);
        if(target != NULL && target->type == WRITEROS_NODE_PAGE) {
            *step = (writeros_session_step){page, first, end, redo};
            return true;
        }
        at = redo ? end : first;
    }
    return false;
}

static char *apply_event(const session_event *entry, const char *text, bool forward)
{
    const event_header *header = &entry->header;
    size_t length = strlen(text);
    size_t offset = header->offset;
    size_t remove = forward ? header->removed : header->added;
    size_t insert = forward ? header->added : header->removed;
    const char *old = entry->payload + (forward ? 0U : header->removed);
    const char *replacement = entry->payload + (forward ? header->removed : 0U);
    if(offset > length || remove > length - offset ||
       text_hash(text) != (forward ? header->before_hash : header->after_hash) ||
       memcmp(text + offset, old, remove) != 0 || length - remove + insert > WRITEROS_MAX_PAGE_BYTES) return NULL;
    char *result = malloc(length - remove + insert + 1U);
    if(result == NULL) return NULL;
    memcpy(result, text, offset);
    memcpy(result + offset, replacement, insert);
    memcpy(result + offset + insert, text + offset + remove, length - offset - remove + 1U);
    return result;
}

char *writeros_session_apply(const writeros_session *session, writeros_session_step step, const char *text,
                             uint32_t *cursor)
{
    char *current = NULL;
    size_t at = step.redo ? step.first : step.end;
    while(step.redo ? at < step.end : at > step.first) {
        const session_event *entry = session->edits.items[step.redo ? at++ : --at];
        char *next = apply_event(entry, current == NULL ? text : current, step.redo);
        free(current);
        if(next == NULL) return NULL;
        current = next;
        *cursor = step.redo ? entry->header.after_cursor : entry->header.before_cursor;
    }
    return current;
}

bool writeros_session_complete(writeros_session *session, writeros_session_step step,
                               const char *before, const char *after, uint32_t before_cursor, uint32_t after_cursor)
{
    size_t at = step.redo ? step.end : step.first;
    if(at > UINT32_MAX) return false;
    event_header header = {.kind = PLAY, .index = (uint32_t)at,
                           .before_cursor = before_cursor, .after_cursor = after_cursor};
    return record_change(session, header, step.page, before, after);
}

void writeros_session_checkpoint(writeros_session *session, const char *page, bool discard)
{
    if(!writeros_session_edited(session, page)) return;
    event_header header = {.kind = discard ? DISCARD : CHECKPOINT};
    memcpy(header.id, page, sizeof(header.id));
    (void)append(session, &header, NULL, NULL);
}

void writeros_session_checkpoint_all(writeros_session *session)
{
    if(session == NULL) return;
    for(size_t index = 0U; index < session->marked.count; ++index) {
        writeros_session_checkpoint(session, session->marked.items[index]->header.id, false);
    }
}

char *writeros_session_recover(const writeros_session *session, const char *page, const char *text, uint32_t *cursor)
{
    if(!writeros_session_edited(session, page)) return NULL;
    uint64_t hash = text_hash(text);
    size_t start = session->journal.count;
    while(start > 0U) {
        const event_header *header = &session->journal.items[--start]->header;
        if(strcmp(header->id, page) != 0) continue;
        if(header->kind == CHECKPOINT || header->kind == DISCARD) {
            ++start;
            break;
        }
        if(header->kind != EDIT && header->kind != PLAY) continue;
        if(header->after_hash == hash) {
            ++start;
            break;
        }
    }
    char *current = NULL;
    for(size_t index = start; index < session->journal.count; ++index) {
        const session_event *entry = session->journal.items[index];
        if((entry->header.kind != EDIT && entry->header.kind != PLAY) || strcmp(entry->header.id, page) != 0) continue;
        char *next = apply_event(entry, current == NULL ? text : current, true);
        free(current);
        if(next == NULL) return NULL;
        current = next;
        *cursor = entry->header.after_cursor;
    }
    return current;
}
