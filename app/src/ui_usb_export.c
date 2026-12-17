#include "ui_internal.h"
#include "usb_export.h"
#include "core_internal.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    writeros_ui *ui;
    writeros_export_format format;
    char device[64];
    writeros_export_target replace;
    lv_timer_t *timer;
    uint32_t eject_started;
} usb_dialog;

static void destroy(lv_event_t *event)
{
    usb_dialog *dialog = lv_event_get_user_data(event);
    if(dialog->timer != NULL) lv_timer_delete(dialog->timer);
    free(dialog);
}

static lv_obj_t *panel_for(writeros_ui *ui, writeros_export_format format, const char *title, usb_dialog **dialog)
{
    *dialog = calloc(1U, sizeof(**dialog));
    if(*dialog == NULL) {
        writeros_ui_status(ui, "Unable to open the export", true);
        return NULL;
    }
    (*dialog)->ui = ui;
    (*dialog)->format = format;
    lv_obj_t *panel = writeros_ui_modal_panel(ui, title);
    lv_obj_add_event_cb(panel, destroy, LV_EVENT_DELETE, *dialog);
    return panel;
}

static void label(lv_obj_t *parent, const char *value)
{
    lv_obj_t *text = lv_label_create(parent);
    lv_obj_set_width(text, LV_PCT(100));
    lv_label_set_text(text, value);
}

static lv_obj_t *button(usb_dialog *dialog, lv_obj_t *parent, const char *caption, lv_event_cb_t click)
{
    lv_obj_t *obj = writeros_ui_modal_button(parent, caption);
    lv_obj_set_scroll_on_focus(obj, true);
    lv_obj_add_event_cb(obj, click, LV_EVENT_CLICKED, dialog);
    lv_group_add_obj(dialog->ui->overlay_group, obj);
    return obj;
}

static int volume(const char *name)
{
    if(*name == '\0' || *name == '.' || strlen(name) >= 64U || strpbrk(name, "/\\") != NULL) return -1;
    int parent = open(WRITEROS_USB_ROOT, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if(parent < 0) return -1;
    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    struct stat mount, base;
    if(fd >= 0 && (fstat(parent, &base) != 0 || fstat(fd, &mount) != 0 || base.st_dev == mount.st_dev)) {
        close(fd);
        fd = -1;
    }
    close(parent);
    return fd;
}

static void close_dialog(lv_event_t *event)
{
    usb_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui_close_modal(dialog->ui);
}

static void refresh(lv_event_t *event)
{
    usb_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui_export_dialog(dialog->ui, dialog->format);
}

static void check_ejected(lv_timer_t *timer)
{
    usb_dialog *dialog = lv_timer_get_user_data(timer);
    int fd = volume(dialog->device);
    if(fd >= 0) {
        close(fd);
        if(lv_tick_elaps(dialog->eject_started) < 5000U) return;
    }
    writeros_ui *ui = dialog->ui;
    uint32_t elapsed = lv_tick_elaps(dialog->eject_started);
    writeros_ui_close_modal(ui);
    if(fd < 0) (void)fprintf(stderr, "writeros: USB safe to eject after %u ms\n", (unsigned)elapsed);
    writeros_ui_status(ui, fd < 0 ? "USB ejected. You can unplug it." : "USB is still mounted. Try ejecting again.", fd >= 0);
}

static void eject(lv_event_t *event)
{
    usb_dialog *current = lv_event_get_user_data(event);
    char request[128];
    (void)snprintf(request, sizeof(request), "%s/%s", WRITEROS_USB_EJECT, current->device);
    int fd = open(request, O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    writeros_ui *ui = current->ui;
    if(fd < 0) {
        writeros_ui_status(ui, "Unable to request USB eject", true);
        return;
    }
    close(fd);
    char device[sizeof(current->device)];
    memcpy(device, current->device, sizeof(device));
    usb_dialog *dialog;
    lv_obj_t *panel = panel_for(ui, current->format, "Eject USB", &dialog);
    if(panel == NULL) return;
    memcpy(dialog->device, device, sizeof(device));
    label(panel, "Waiting for the USB drive to unmount.");
    dialog->eject_started = lv_tick_get();
    dialog->timer = lv_timer_create(check_ejected, 250U, dialog);
}

static int open_destination(const usb_dialog *dialog, bool create, writeros_error *error)
{
    int fd;
    if(dialog->device[0] != '\0') fd = volume(dialog->device);
    else {
        char directory[WRITEROS_PROJECT_PATH];
        if(writeros_project_directory(dialog->ui->data_root, "exports", create, directory, error) != 0) return -1;
        fd = open(directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    }
    if(fd < 0) writeros_error_set(error, WRITEROS_ERROR_IO, dialog->device, 0, "Export destination is unavailable");
    return fd;
}

static void export_selected(lv_event_t *event)
{
    usb_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui *ui = dialog->ui;
    char name[WRITEROS_ARCHIVE_NAME];
    writeros_error error;
    bool external = dialog->device[0] != '\0';
    const writeros_export_target *replace = dialog->replace.name[0] == '\0' ? NULL : &dialog->replace;
    int fd = open_destination(dialog, replace == NULL, &error);
    if(fd < 0) { writeros_ui_status(ui, error.message, true); return; }
    if(!ui->read_only && !writeros_ui_save_current(ui)) {
        close(fd);
        return;
    }
    uint32_t start = lv_tick_get();
    writeros_ui_status(ui, "Exporting book", false);
    lv_refr_now(NULL);
    int result = writeros_export_to_directory(ui->book, ui->book_path, fd, dialog->format, replace, name, &error);
    close(fd);
    if(result != 0) {
        writeros_ui_status(ui, error.message, true);
        return;
    }
    (void)fprintf(stderr, "writeros: exported %s in %u ms\n", name, (unsigned)lv_tick_elaps(start));
    char device[sizeof(dialog->device)];
    memcpy(device, dialog->device, sizeof(device));
    usb_dialog *finished;
    lv_obj_t *panel = panel_for(ui, dialog->format, "Book exported", &finished);
    if(panel != NULL) {
        memcpy(finished->device, device, sizeof(device));
        label(panel, name);
        if(external) button(finished, panel, "Eject USB", eject);
        else label(panel, "Saved in WriterOS Data / exports");
        button(finished, panel, "Done", close_dialog);
    }
    writeros_ui_status(ui, "Book export saved", false);
}

static const char *format_title(writeros_export_format format)
{
    static const char *const titles[] = {"Export as Markdown", "Export as HTML", "Export as Word", "Export as ZIP"};
    return titles[format];
}

static void confirm_destination(usb_dialog *current, const char *destination);

static void back_to_destination(lv_event_t *event)
{
    usb_dialog *dialog = lv_event_get_user_data(event);
    confirm_destination(dialog, dialog->device);
}

static void choose_replacement(lv_event_t *event)
{
    usb_dialog *current = lv_event_get_user_data(event);
    const char *name = lv_label_get_text(lv_obj_get_child(lv_event_get_target_obj(event), 0));
    writeros_error error;
    int fd = open_destination(current, false, &error);
    if(fd < 0) { writeros_ui_status(current->ui, error.message, true); return; }
    writeros_export_target replace;
    int found = fstatat(fd, name, &replace.identity, AT_SYMLINK_NOFOLLOW);
    close(fd);
    if(found != 0 || !S_ISREG(replace.identity.st_mode) || !writeros_export_filename(name, current->format)) {
        writeros_ui_status(current->ui, "The export changed. Choose the file again.", true);
        return;
    }
    (void)snprintf(replace.name, sizeof(replace.name), "%s", name);
    char device[sizeof(current->device)];
    memcpy(device, current->device, sizeof(device));
    usb_dialog *dialog;
    lv_obj_t *panel = panel_for(current->ui, current->format, "Replace this existing file?", &dialog);
    if(panel == NULL) return;
    memcpy(dialog->device, device, sizeof(device));
    dialog->replace = replace;
    label(panel, replace.name);
    button(dialog, panel, "Cancel", back_to_destination);
    writeros_style_primary(button(dialog, panel, "Replace file", export_selected));
}

static void list_existing(lv_event_t *event)
{
    usb_dialog *current = lv_event_get_user_data(event);
    writeros_error error;
    int fd = open_destination(current, false, &error);
    if(fd < 0) {
        writeros_ui_status(current->ui, error.code == WRITEROS_ERROR_NOT_FOUND ?
                           "This destination has no exports yet" : error.message, true);
        return;
    }
    DIR *entries = fdopendir(fd);
    if(entries == NULL) {
        close(fd);
        writeros_ui_status(current->ui, "Unable to list files at the destination", true);
        return;
    }
    char device[sizeof(current->device)];
    memcpy(device, current->device, sizeof(device));
    usb_dialog *dialog;
    lv_obj_t *panel = panel_for(current->ui, current->format, "Choose a file to replace", &dialog);
    if(panel == NULL) { closedir(entries); return; }
    memcpy(dialog->device, device, sizeof(device));
    lv_obj_t *list = lv_obj_create(panel);
    lv_obj_set_size(list, LV_PCT(100), 210);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    size_t count = 0U;
    struct dirent *entry;
    while((entry = readdir(entries)) != NULL) {
        struct stat info;
        if(!writeros_export_filename(entry->d_name, dialog->format) ||
           fstatat(fd, entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISREG(info.st_mode)) continue;
        lv_obj_t *row = button(dialog, list, entry->d_name, choose_replacement);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_t *row_label = lv_obj_get_child(row, 0);
        lv_obj_set_width(row_label, LV_PCT(100));
        lv_label_set_long_mode(row_label, LV_LABEL_LONG_MODE_DOTS);
        ++count;
    }
    closedir(entries);
    if(count == 0U) label(list, "No existing files in this format");
    button(dialog, panel, "Back", back_to_destination);
}

static void confirm_destination(usb_dialog *current, const char *destination)
{
    char device[64];
    (void)snprintf(device, sizeof(device), "%s", destination);
    usb_dialog *dialog;
    lv_obj_t *panel = panel_for(current->ui, current->format, format_title(current->format), &dialog);
    if(panel == NULL) return;
    memcpy(dialog->device, device, sizeof(device));
    label(panel, dialog->ui->book->title);
    bool external = device[0] != '\0';
    label(panel, external ? device : "WriterOS Data / exports");
    writeros_style_primary(button(dialog, panel, external ? "Export to USB" : "Save internally", export_selected));
    button(dialog, panel, "Replace an existing file", list_existing);
    button(dialog, panel, "Back", refresh);
}

static void choose_device(lv_event_t *event)
{
    usb_dialog *current = lv_event_get_user_data(event);
    const char *name = lv_label_get_text(lv_obj_get_child(lv_event_get_target_obj(event), 0));
    confirm_destination(current, name);
}

static void choose_internal(lv_event_t *event)
{
    confirm_destination(lv_event_get_user_data(event), "");
}

void writeros_ui_export_dialog(writeros_ui *ui, writeros_export_format format)
{
    if(ui->external_book_change) {
        writeros_ui_status(ui, "Reload the manuscript before exporting", true);
        return;
    }
    usb_dialog *dialog;
    lv_obj_t *panel = panel_for(ui, format, format_title(format), &dialog);
    if(panel == NULL) return;
    label(panel, "Choose a destination");
    lv_obj_t *list = lv_obj_create(panel);
    lv_obj_set_size(list, LV_PCT(100), 176);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    DIR *entries = opendir(WRITEROS_USB_ROOT);
    size_t count = 0U;
    if(entries != NULL) {
        struct dirent *entry;
        while((entry = readdir(entries)) != NULL) {
            int fd = volume(entry->d_name);
            if(fd < 0) continue;
            close(fd);
            ++count;
            lv_obj_set_width(button(dialog, list, entry->d_name, choose_device), LV_PCT(100));
        }
        closedir(entries);
    }
    if(count == 0U) {
        lv_obj_set_height(list, LV_SIZE_CONTENT);
        label(list, "No mounted USB drives. Connect one and choose Refresh.");
    }
    if(ui->library_writable) button(dialog, panel, "Internal storage", choose_internal);
    button(dialog, panel, "Refresh", refresh);
    button(dialog, panel, "Cancel", close_dialog);
}
