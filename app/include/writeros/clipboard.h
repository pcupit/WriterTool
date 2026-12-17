#ifndef WRITEROS_CLIPBOARD_H
#define WRITEROS_CLIPBOARD_H

#include "writeros/model.h"

typedef struct writeros_clipboard writeros_clipboard;

writeros_clipboard *writeros_clipboard_capture(const writeros_book *book, const char *book_path,
                                               writeros_node *const *items, size_t count, bool cut,
                                               writeros_error *error);
void writeros_clipboard_destroy(writeros_clipboard *clipboard);
bool writeros_clipboard_can_paste(const writeros_clipboard *clipboard, const writeros_book *book,
                                  const writeros_node *destination);
int writeros_clipboard_paste(const writeros_clipboard *clipboard, writeros_book *book, const char *book_path,
                             writeros_node *destination, writeros_node **first, writeros_error *error);

#endif
