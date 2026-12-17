#include "writeros/persistence.h"
#include "writeros/platform.h"
#include "writeros/projects.h"
#include "writeros/ui.h"
#include "console_client.h"

#include <lvgl/lvgl.h>

#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

static uint32_t clock_milliseconds(void)
{
    struct timespec value;
    if(clock_gettime(CLOCK_MONOTONIC, &value) != 0) return 0U;
    return (uint32_t)(((uint64_t)value.tv_sec * 1000U) + ((uint64_t)value.tv_nsec / 1000000U));
}

static uint32_t console_elapsed;

static uint32_t monotonic_milliseconds(void)
{
    return clock_milliseconds() - console_elapsed;
}

static bool command_shell(writeros_ui *ui, lv_display_t *display, int console)
{
    const char *path;
    if(!writeros_ui_take_console_request(ui, &path)) return true;
    writeros_book_watch watch = writeros_console_watch(path);
    writeros_input_suspend();
    if(!writeros_display_suspend(display)) {
        if(watch.fd >= 0) (void)close(watch.fd);
        (void)writeros_input_resume();
        writeros_ui_status(ui, "Unable to release the display for the command shell", true);
        return true;
    }
    uint32_t started = clock_milliseconds();
    (void)fprintf(stderr, "writeros: entering command shell VT\n");
    char response = writeros_console_switch(console);
    console_elapsed += clock_milliseconds() - started;
    bool changed = path != NULL && writeros_console_changed(&watch);
    if(response == 'F' || !writeros_display_resume(display)) {
        (void)fprintf(stderr, "writeros: failed to restore DRM ownership after command shell\n");
        return false;
    }
    writeros_ui_return_from_console(ui, changed);
    if(!writeros_input_resume() && !changed) writeros_ui_status(ui, "Input could not be restored", true);
    if(response == 'E' && !changed) writeros_ui_status(ui, "Unable to open the command shell", true);
    (void)fprintf(stderr, "writeros: returned from command shell VT\n");
    return true;
}

static void usage(const char *program)
{
    (void)fprintf(stderr, "usage: %s [--book PATH] [--sample PATH]\n", program);
}

static lv_obj_t *show_splash(lv_display_t *display)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x343634), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_t *card = lv_obj_create(screen);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, LV_PCT(50), LV_PCT(50));
    lv_obj_set_scrollable(card, false);
    lv_obj_set_style_bg_color(card, lv_color_hex(0xf5f3ee), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_center(card);
    lv_obj_t *wordmark = lv_label_create(card);
    lv_obj_set_style_text_font(wordmark, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_color(wordmark, lv_color_hex(0x222522), 0);
    lv_label_set_text(wordmark, "WriterOS");
    lv_obj_center(wordmark);
    lv_screen_load(screen);
    lv_refr_now(display);
    return screen;
}

int main(int argc, char **argv)
{
    const char *book_path = NULL;
    char active_path[WRITEROS_PROJECT_PATH] = "/data/book.json";
    const char *sample_path = "/usr/share/writeros/sample-book.json";
    writeros_book *book = NULL;
    writeros_error startup_error;
    writeros_error displayed_error;
    bool have_startup_error = false;
    bool read_only = false;
    bool library_writable = false;
    lv_display_t *display;
    lv_indev_t *pointer = NULL;
    lv_indev_t *keyboard = NULL;
    writeros_ui *ui;

    for(int index = 1; index < argc; ++index) {
        if(strcmp(argv[index], "--book") == 0 && index + 1 < argc) book_path = argv[++index];
        else if(strcmp(argv[index], "--sample") == 0 && index + 1 < argc) sample_path = argv[++index];
        else {
            usage(argv[0]);
            return 2;
        }
    }
    lv_init();
    int console = writeros_console_descriptor();
    lv_tick_set_cb(monotonic_milliseconds);
    (void)fprintf(stderr, "writeros: release %s\n", WRITEROS_VERSION);
    display = writeros_display_create();
    if(display == NULL) {
        lv_deinit();
        return 1;
    }
    lv_obj_t *app_screen = lv_screen_active();
    lv_obj_t *splash = show_splash(display);
    uint32_t splash_started = lv_tick_get();
    bool library = book_path == NULL;
    int loaded;
    if(library) {
        struct statvfs status;
        read_only = statvfs("/data", &status) != 0 || (status.f_flag & ST_RDONLY) != 0U ||
                    access("/data", W_OK) != 0;
        library_writable = !read_only;
        loaded = writeros_project_start("/data", sample_path, !read_only, active_path, &book, &startup_error);
        if(loaded == 0 && !read_only) {
            writeros_error seed_error;
            if(writeros_seed_fixture("/data", "/usr/share/writeros/BigTestBook/book.json", &seed_error) != 0) {
                (void)fprintf(stderr, "writeros: unable to seed BigTestBook: %s\n", seed_error.message);
            }
        }
        book_path = active_path;
    }
    else {
        loaded = writeros_seed_if_absent(book_path, sample_path, &startup_error);
        if(loaded == 0) loaded = writeros_book_load(book_path, &book, &startup_error);
    }
    if(loaded != 0) {
        have_startup_error = true;
        read_only = true;
        displayed_error = startup_error;
        (void)fprintf(stderr, "writeros: book load failed: %s at %s: %s (errno %d)\n",
                      writeros_error_code_name(startup_error.code), startup_error.path,
                      startup_error.message, startup_error.system_errno);
        if(writeros_book_load(sample_path, &book, &startup_error) != 0) {
            (void)fprintf(stderr, "writeros: sample load failed: %s at %s: %s\n",
                          writeros_error_code_name(startup_error.code), startup_error.path,
                          startup_error.message);
            lv_deinit();
            return 1;
        }
    }

    while(lv_tick_elaps(splash_started) < 2400U) {
        (void)lv_timer_handler();
        (void)poll(NULL, 0U, 16);
    }
    lv_screen_load(app_screen);
    lv_obj_delete(splash);
    ui = writeros_ui_create(book, book_path);
    if(ui == NULL) {
        writeros_book_destroy(book);
        lv_deinit();
        return 1;
    }
    if(library) writeros_ui_set_data_root(ui, "/data", library_writable);
    writeros_ui_set_read_only(ui, read_only);
    if(console >= 0) writeros_ui_enable_console(ui);
    if(have_startup_error) writeros_ui_recovery_dialog(ui, &displayed_error);
    if(writeros_input_create(display, writeros_ui_handle_key, writeros_ui_handle_context,
                             ui, &pointer, &keyboard) != 0) {
        writeros_ui_status(ui, "No pointer/keyboard detected — connect a device", true);
    }
    else {
        writeros_ui_bind_keyboard(ui, keyboard);
        if(!writeros_input_has_pointer() && !read_only) {
            writeros_ui_status(ui, "No pointer detected · keyboard navigation is available", true);
        }
    }
    (void)pointer;

    bool display_restored = true;
    while(!writeros_ui_should_exit(ui)) {
        if(console >= 0 && !command_shell(ui, display, console)) {
            display_restored = false;
            break;
        }
        int input_descriptor = writeros_input_fd();
        uint32_t next = lv_timer_handler();
        int timeout = next > 20U ? 20 : (int)next;
        if(timeout < 1) timeout = 1;
        if(input_descriptor >= 0) {
            struct pollfd descriptor = {.fd = input_descriptor, .events = POLLIN, .revents = 0};
            int result;
            do result = poll(&descriptor, 1U, timeout);
            while(result < 0 && errno == EINTR);
            if(result > 0 && (descriptor.revents & POLLIN) != 0) writeros_input_dispatch();
        }
        else (void)poll(NULL, 0U, timeout);
    }
    writeros_ui_destroy(ui);
    writeros_input_destroy();
    lv_deinit();
    /* The appliance supervisor translates a deliberate exit into an orderly poweroff. */
    return display_restored ? 42 : 1;
}

