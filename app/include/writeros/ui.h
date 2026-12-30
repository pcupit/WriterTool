#ifndef WRITEROS_UI_H
#define WRITEROS_UI_H

#include "writeros/model.h"
#include "writeros/platform.h"

typedef struct writeros_ui writeros_ui;

writeros_ui *writeros_ui_create(writeros_book *book, const char *book_path);
void writeros_ui_set_data_root(writeros_ui *ui, const char *path, bool writable);
void writeros_ui_destroy(writeros_ui *ui);
bool writeros_ui_handle_key(writeros_key key,
                            bool pressed,
                            uint32_t modifiers,
                            void *context);
void writeros_ui_handle_context(int32_t x, int32_t y, void *context);
bool writeros_ui_should_exit(const writeros_ui *ui);
void writeros_ui_show_error(writeros_ui *ui, const writeros_error *error);
void writeros_ui_recovery_dialog(writeros_ui *ui, const writeros_error *error);
void writeros_ui_bind_keyboard(writeros_ui *ui, lv_indev_t *keyboard);
void writeros_ui_set_read_only(writeros_ui *ui, bool read_only);
void writeros_ui_status(writeros_ui *ui, const char *message, bool error);
void writeros_ui_enable_console(writeros_ui *ui);
typedef bool (*writeros_network_fn)(char action, const char *ssid, const char *password);
void writeros_ui_enable_network(writeros_ui *ui, writeros_network_fn request, bool internal);
bool writeros_ui_take_console_request(writeros_ui *ui, const char **book_path);
void writeros_ui_return_from_console(writeros_ui *ui, bool changed);

#endif

