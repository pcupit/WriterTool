#ifndef WRITEROS_COMMANDS_H
#define WRITEROS_COMMANDS_H

#include "writeros/model.h"

typedef enum {
    WRITEROS_COMMAND_ADD_SECTION = 0,
    WRITEROS_COMMAND_ADD_CHAPTER,
    WRITEROS_COMMAND_ADD_PAGE,
    WRITEROS_COMMAND_RENAME,
    WRITEROS_COMMAND_MOVE_UP,
    WRITEROS_COMMAND_MOVE_DOWN,
    WRITEROS_COMMAND_DELETE,
    WRITEROS_COMMAND_SAVE,
    WRITEROS_COMMAND_RELOAD
} writeros_command_type;

typedef struct {
    writeros_command_type type;
    writeros_node *selection;
    const char *text;
} writeros_command;

int writeros_command_apply(writeros_book *book,
                           const writeros_command *command,
                           writeros_node **result_selection,
                           writeros_error *error);

#endif

