#include "page_writer.h"
#include "core_internal.h"
#include "writeros/persistence.h"

#include <stdlib.h>
#include <string.h>
#include <threads.h>

typedef enum { WRITER_IDLE, WRITER_BUSY, WRITER_DONE } writer_state;

struct writeros_page_writer {
    mtx_t mutex;
    cnd_t changed;
    thrd_t thread;
    writer_state state;
    bool closing;
    writeros_page_write request;
    char *book_path;
    char *snapshot;
    writeros_page_write_result result;
};

void writeros_page_write_now(writeros_page_write request, const char *book_path, const char *snapshot,
                             writeros_page_write_result *result)
{
    *result = (writeros_page_write_result){.request = request};
    writeros_book *book = NULL;
    if(writeros_book_parse(snapshot, strlen(snapshot), &book, &result->save_error) != 0) {
        result->save_failed = true;
        return;
    }
    book->dirty = true;
    book->storage_revision = request.storage_revision;
    result->save_failed = writeros_book_save(book, book_path, &result->save_error) != 0;
    result->storage_revision = book->storage_revision;
    if(!result->save_failed) {
        (void)snprintf(result->modified_utc, sizeof(result->modified_utc), "%s", book->modified_utc);
    }
    writeros_book_destroy(book);
}

static int run_writer(void *context)
{
    writeros_page_writer *writer = context;
    (void)mtx_lock(&writer->mutex);
    while(true) {
        while(writer->state != WRITER_BUSY && !writer->closing) (void)cnd_wait(&writer->changed, &writer->mutex);
        if(writer->state != WRITER_BUSY) break;
        (void)mtx_unlock(&writer->mutex);

        writeros_page_write_now(writer->request, writer->book_path, writer->snapshot, &writer->result);
        free(writer->book_path);
        free(writer->snapshot);

        (void)mtx_lock(&writer->mutex);
        writer->state = WRITER_DONE;
        (void)cnd_signal(&writer->changed);
    }
    (void)mtx_unlock(&writer->mutex);
    return 0;
}

writeros_page_writer *writeros_page_writer_create(void)
{
    writeros_page_writer *writer = calloc(1U, sizeof(*writer));
    if(writer == NULL) return NULL;
    if(mtx_init(&writer->mutex, mtx_plain) == thrd_success) {
        if(cnd_init(&writer->changed) == thrd_success) {
            if(thrd_create(&writer->thread, run_writer, writer) == thrd_success) return writer;
            cnd_destroy(&writer->changed);
        }
        mtx_destroy(&writer->mutex);
    }
    free(writer);
    return NULL;
}

void writeros_page_writer_destroy(writeros_page_writer *writer)
{
    if(writer == NULL) return;
    (void)mtx_lock(&writer->mutex);
    writer->closing = true;
    (void)cnd_signal(&writer->changed);
    (void)mtx_unlock(&writer->mutex);
    (void)thrd_join(writer->thread, NULL);
    cnd_destroy(&writer->changed);
    mtx_destroy(&writer->mutex);
    free(writer);
}

/* The UI is the sole producer. It takes the previous result before submitting again. */
bool writeros_page_writer_submit(writeros_page_writer *writer, writeros_page_write request,
                                 const char *book_path, char *snapshot)
{
    char *book_copy = writeros_string_duplicate(book_path);
    if(book_copy == NULL) return false;
    (void)mtx_lock(&writer->mutex);
    if(writer->state != WRITER_IDLE) {
        (void)mtx_unlock(&writer->mutex);
        free(book_copy);
        return false;
    }
    writer->request = request;
    writer->book_path = book_copy;
    writer->snapshot = snapshot;
    writer->state = WRITER_BUSY;
    (void)cnd_signal(&writer->changed);
    (void)mtx_unlock(&writer->mutex);
    return true;
}

bool writeros_page_writer_take(writeros_page_writer *writer, bool wait, writeros_page_write_result *result)
{
    if(writer == NULL) return false;
    (void)mtx_lock(&writer->mutex);
    while(wait && writer->state == WRITER_BUSY) (void)cnd_wait(&writer->changed, &writer->mutex);
    bool ready = writer->state == WRITER_DONE;
    if(ready) {
        *result = writer->result;
        writer->state = WRITER_IDLE;
    }
    (void)mtx_unlock(&writer->mutex);
    return ready;
}
