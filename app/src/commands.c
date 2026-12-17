#include "writeros/commands.h"

int writeros_command_apply(writeros_book *book,
                           const writeros_command *command,
                           writeros_node **result_selection,
                           writeros_error *error)
{
    writeros_node_type type;
    if(result_selection != NULL) *result_selection = command != NULL ? command->selection : NULL;
    if(book == NULL || command == NULL) {
        writeros_error_clear(error);
        if(error != NULL) {
            error->code = WRITEROS_ERROR_INVALID_ARGUMENT;
        }
        return -1;
    }
    switch(command->type) {
        case WRITEROS_COMMAND_ADD_SECTION:
        case WRITEROS_COMMAND_ADD_CHAPTER:
        case WRITEROS_COMMAND_ADD_PAGE:
            type = command->type == WRITEROS_COMMAND_ADD_SECTION ? WRITEROS_NODE_SECTION :
                   command->type == WRITEROS_COMMAND_ADD_CHAPTER ? WRITEROS_NODE_CHAPTER : WRITEROS_NODE_PAGE;
            return writeros_book_add(book, command->selection, type, command->text,
                                     result_selection, error);
        case WRITEROS_COMMAND_RENAME:
            return writeros_book_rename(book, command->selection, command->text, error);
        case WRITEROS_COMMAND_MOVE_UP:
            return writeros_book_move(book, command->selection, -1, error);
        case WRITEROS_COMMAND_MOVE_DOWN:
            return writeros_book_move(book, command->selection, 1, error);
        case WRITEROS_COMMAND_DELETE:
            return writeros_book_delete(book, command->selection, result_selection, error);
        case WRITEROS_COMMAND_SAVE:
        case WRITEROS_COMMAND_RELOAD:
            writeros_error_clear(error);
            if(error != NULL) error->code = WRITEROS_ERROR_NOT_ALLOWED;
            return -1;
        default:
            writeros_error_clear(error);
            if(error != NULL) error->code = WRITEROS_ERROR_INVALID_ARGUMENT;
            return -1;
    }
}

