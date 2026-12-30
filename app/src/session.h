#ifndef WRITEROS_SESSION_H
#define WRITEROS_SESSION_H

#include "writeros/model.h"

typedef struct writeros_session writeros_session;

typedef struct {
    const char *page;
    size_t first;
    size_t end;
    bool redo;
} writeros_session_step;

writeros_session *writeros_session_open(const char *directory, const char *book_id);
void writeros_session_close(writeros_session *session);
bool writeros_session_visit(writeros_session *session, const char *id);
bool writeros_session_navigation(const writeros_session *session, writeros_book *book,
                                  int direction, size_t *position, writeros_node **node);
bool writeros_session_navigate(writeros_session *session, size_t position);
bool writeros_session_edited(const writeros_session *session, const char *page);
bool writeros_session_record(writeros_session *session, const char *page, const char *before, const char *after,
                             uint32_t before_cursor, uint32_t after_cursor, bool join);
bool writeros_session_step_at(const writeros_session *session, const writeros_book *book, bool redo,
                              writeros_session_step *step);
char *writeros_session_apply(const writeros_session *session, writeros_session_step step, const char *text,
                             uint32_t *cursor);
bool writeros_session_complete(writeros_session *session, writeros_session_step step,
                               const char *before, const char *after, uint32_t before_cursor, uint32_t after_cursor);
void writeros_session_checkpoint(writeros_session *session, const char *page, bool discard);
void writeros_session_checkpoint_all(writeros_session *session);
char *writeros_session_recover(const writeros_session *session, const char *page, const char *text, uint32_t *cursor);

#endif
