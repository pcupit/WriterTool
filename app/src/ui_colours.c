#include "ui_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct colour_dialog colour_dialog;

typedef struct {
    colour_dialog *dialog;
    lv_obj_t *button;
    lv_obj_t *swatch;
    uint32_t rgb;
} colour_field;

struct colour_dialog {
    writeros_ui *ui;
    writeros_settings settings;
    colour_field fields[WRITEROS_COLOUR_COUNT];
    colour_field *editing;
    lv_obj_t *form, *picker, *presets, *restore, *name, *feedback;
    lv_obj_t *hex, *sample, *use;
    lv_obj_t *sliders[3], *values[3];
    bool updating_picker;
};

static void format_hex(char text[8], uint32_t rgb)
{
    (void)snprintf(text, 8U, "#%06x", (unsigned)rgb);
}

static lv_obj_t *box(lv_obj_t *parent, lv_flex_flow_t flow)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_size(object, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_style_pad_column(object, 8, 0);
    lv_obj_set_style_pad_row(object, 9, 0);
    lv_obj_set_flex_flow(object, flow);
    lv_obj_set_flex_align(object, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return object;
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, int32_t width)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_set_width(object, width);
    lv_label_set_text(object, text);
    return object;
}

static lv_obj_t *button(colour_dialog *dialog, lv_obj_t *parent, const char *text, lv_event_cb_t action)
{
    lv_obj_t *object = writeros_ui_modal_button(parent, text);
    lv_group_add_obj(dialog->ui->overlay_group, object);
    lv_obj_add_event_cb(object, action, LV_EVENT_CLICKED, dialog);
    return object;
}

static void set_colour(colour_field *entry, uint32_t rgb)
{
    char hex[8];
    format_hex(hex, rgb);
    entry->rgb = rgb;
    lv_label_set_text(lv_obj_get_child(entry->button, 0), hex);
    lv_obj_set_style_bg_color(entry->swatch, lv_color_hex(rgb), 0);
}

static void set_colours(colour_dialog *dialog, const writeros_colours *colours)
{
    for(size_t index = 0U; index < WRITEROS_COLOUR_COUNT; ++index) {
        set_colour(&dialog->fields[index], colours->rgb[index]);
    }
    lv_label_set_text(dialog->feedback, "");
}

static void select_preset(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    size_t index = lv_dropdown_get_selected(dialog->presets);
    const writeros_colours *colours = &dialog->settings.colours;
    if(writeros_builtin_preset(index) != NULL) colours = &dialog->settings.builtin_colours[index - 1U];
    else if(index > WRITEROS_BUILTIN_PRESETS) {
        size_t custom = index - WRITEROS_BUILTIN_PRESETS - 1U;
        if(custom < dialog->settings.custom_preset_count) colours = &dialog->settings.custom_presets[custom].colours;
    }
    set_colours(dialog, colours);
    lv_obj_set_state(dialog->restore, LV_STATE_DISABLED, writeros_builtin_preset(index) == NULL);
}

static void restore_preset(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    const writeros_colour_preset *original = writeros_builtin_preset(lv_dropdown_get_selected(dialog->presets));
    if(original == NULL) return;
    set_colours(dialog, &original->colours);
    lv_label_set_text(dialog->feedback, "Original colours loaded. Select Save colours to keep them.");
}

static bool read_draft(colour_dialog *dialog, writeros_colours *colours)
{
    for(size_t index = 0U; index < WRITEROS_COLOUR_COUNT; index += 2U) {
        colours->rgb[index] = dialog->fields[index].rgb;
        colours->rgb[index + 1U] = dialog->fields[index + 1U].rgb;
        if(colours->rgb[index] == colours->rgb[index + 1U]) {
            lv_label_set_text(dialog->feedback, "Choose different colours for text and its background.");
            return false;
        }
    }
    return true;
}

static void add_setup(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    writeros_settings *settings = &dialog->settings;
    const char *name = lv_textarea_get_text(dialog->name);
    if(!writeros_valid_preset_name(name)) {
        lv_label_set_text(dialog->feedback, "Enter a setup name of up to 40 bytes, without spaces at either end.");
        lv_group_focus_obj(dialog->name);
        return;
    }
    if(writeros_find_preset(settings, name) != 0U) {
        lv_label_set_text(dialog->feedback, "That setup name already exists.");
        return;
    }
    if(settings->custom_preset_count == WRITEROS_CUSTOM_PRESETS) {
        lv_label_set_text(dialog->feedback, "You can keep up to 16 named setups.");
        return;
    }
    writeros_colour_preset *setup = &settings->custom_presets[settings->custom_preset_count];
    if(!read_draft(dialog, &setup->colours)) return;
    (void)snprintf(setup->name, sizeof(setup->name), "%s", name);
    ++settings->custom_preset_count;
    lv_dropdown_add_option(dialog->presets, setup->name, LV_DROPDOWN_POS_LAST);
    lv_dropdown_set_selected(dialog->presets, (uint32_t)(WRITEROS_BUILTIN_PRESETS + settings->custom_preset_count));
    lv_obj_add_state(dialog->restore, LV_STATE_DISABLED);
    lv_textarea_set_text(dialog->name, "");
    lv_label_set_text(dialog->feedback, "Setup added. Select Save colours to keep it.");
}

static void save_colours(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui *ui = dialog->ui;
    writeros_colours colours;
    if(!read_draft(dialog, &colours)) return;
    writeros_settings settings;
    writeros_error error;
    if(writeros_settings_load(ui->data_root, false, &settings, &error) != 0) {
        lv_label_set_text(dialog->feedback, error.message);
        return;
    }
    size_t selected = lv_dropdown_get_selected(dialog->presets);
    settings.colour_preset = selected;
    settings.colours = colours;
    settings.custom_preset_count = dialog->settings.custom_preset_count;
    memcpy(settings.builtin_colours, dialog->settings.builtin_colours, sizeof(settings.builtin_colours));
    memcpy(settings.custom_presets, dialog->settings.custom_presets, sizeof(settings.custom_presets));
    if(writeros_builtin_preset(selected) != NULL) settings.builtin_colours[selected - 1U] = colours;
    else if(selected > WRITEROS_BUILTIN_PRESETS) {
        settings.custom_presets[selected - WRITEROS_BUILTIN_PRESETS - 1U].colours = colours;
    }
    if(writeros_settings_save(ui->data_root, &settings, &error) != 0) {
        lv_label_set_text(dialog->feedback, error.message);
        return;
    }
    writeros_ui_apply_colours(ui, &colours);
    writeros_ui_close_modal(ui);
    writeros_ui_status(ui, "Interface colours saved", false);
}

static void cancel_colours(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    writeros_ui_close_modal(dialog->ui);
}

static void delete_colours(lv_event_t *event)
{
    free(lv_event_get_user_data(event));
}

/* Sliders and the hexadecimal field are two ways to edit the same colour. */
static void show_rgb(colour_dialog *dialog, uint32_t rgb, bool update_hex)
{
    dialog->updating_picker = true;
    for(size_t index = 0U; index < 3U; ++index) {
        unsigned channel = (unsigned)((rgb >> (8U * (2U - index))) & 255U);
        lv_slider_set_value(dialog->sliders[index], (int32_t)channel, LV_ANIM_OFF);
        lv_label_set_text_fmt(dialog->values[index], "%u", channel);
    }
    if(update_hex) {
        char hex[8];
        format_hex(hex, rgb);
        lv_textarea_set_text(dialog->hex, hex);
    }
    lv_obj_set_style_bg_color(dialog->sample, lv_color_hex(rgb), 0);
    lv_obj_remove_state(dialog->use, LV_STATE_DISABLED);
    dialog->updating_picker = false;
}

static void slider_changed(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    if(dialog->updating_picker) return;
    uint32_t rgb = 0U;
    for(size_t index = 0U; index < 3U; ++index) {
        rgb = (rgb << 8U) | (uint32_t)lv_slider_get_value(dialog->sliders[index]);
    }
    show_rgb(dialog, rgb, true);
}

static void hex_changed(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    if(dialog->updating_picker) return;
    uint32_t rgb;
    if(writeros_colour_parse(lv_textarea_get_text(dialog->hex), &rgb)) show_rgb(dialog, rgb, false);
    else lv_obj_add_state(dialog->use, LV_STATE_DISABLED);
}

static void open_picker(lv_event_t *event)
{
    colour_field *entry = lv_event_get_user_data(event);
    colour_dialog *dialog = entry->dialog;
    dialog->editing = entry;
    show_rgb(dialog, entry->rgb, true);
    lv_obj_set_hidden(dialog->form, true);
    lv_obj_set_hidden(dialog->picker, false);
    lv_group_focus_obj(dialog->sliders[0]);
}

static void finish_picker(lv_event_t *event)
{
    colour_dialog *dialog = lv_event_get_user_data(event);
    if(lv_event_get_current_target_obj(event) == dialog->use) {
        uint32_t rgb;
        if(!writeros_colour_parse(lv_textarea_get_text(dialog->hex), &rgb)) return;
        set_colour(dialog->editing, rgb);
    }
    lv_obj_set_hidden(dialog->picker, true);
    lv_obj_set_hidden(dialog->form, false);
    lv_group_focus_obj(dialog->editing->button);
    dialog->editing = NULL;
}

static lv_obj_t *swatch(lv_obj_t *row, int32_t size)
{
    lv_obj_t *sample = lv_obj_create(row);
    lv_obj_remove_style_all(sample);
    lv_obj_set_size(sample, size, size);
    lv_obj_set_style_bg_opa(sample, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(sample, 1, 0);
    lv_obj_set_style_border_color(sample, lv_color_hex(0x626861), 0);
    return sample;
}

static void add_colour(colour_dialog *dialog, lv_obj_t *row, size_t index)
{
    colour_field *entry = &dialog->fields[index];
    entry->dialog = dialog;
    entry->button = writeros_ui_modal_button(row, "");
    lv_obj_set_width(entry->button, 108);
    lv_group_add_obj(dialog->ui->overlay_group, entry->button);
    entry->swatch = swatch(row, 24);
    lv_obj_add_event_cb(entry->button, open_picker, LV_EVENT_CLICKED, entry);
    lv_obj_add_event_cb(entry->swatch, open_picker, LV_EVENT_CLICKED, entry);
}

static void make_picker(colour_dialog *dialog, lv_obj_t *panel)
{
    static const char *const channels[] = {"Red", "Green", "Blue"};
    dialog->picker = box(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_hidden(dialog->picker, true);
    lv_obj_t *sample_row = box(dialog->picker, LV_FLEX_FLOW_ROW);
    dialog->sample = swatch(sample_row, 36);
    dialog->hex = lv_textarea_create(sample_row);
    lv_obj_set_width(dialog->hex, 122);
    lv_textarea_set_one_line(dialog->hex, true);
    lv_textarea_set_max_length(dialog->hex, 7U);
    lv_textarea_set_accepted_chars(dialog->hex, "#0123456789abcdefABCDEF");
    for(size_t index = 0U; index < 3U; ++index) {
        lv_obj_t *row = box(dialog->picker, LV_FLEX_FLOW_ROW);
        (void)label(row, channels[index], 55);
        dialog->sliders[index] = lv_slider_create(row);
        lv_obj_set_height(dialog->sliders[index], 12);
        lv_obj_set_ext_click_area(dialog->sliders[index], 8);
        lv_obj_set_flex_grow(dialog->sliders[index], 1);
        lv_slider_set_range(dialog->sliders[index], 0, 255);
        lv_group_add_obj(dialog->ui->overlay_group, dialog->sliders[index]);
        lv_obj_add_event_cb(dialog->sliders[index], slider_changed, LV_EVENT_VALUE_CHANGED, dialog);
        dialog->values[index] = label(row, "0", 36);
    }
    lv_group_add_obj(dialog->ui->overlay_group, dialog->hex);
    lv_obj_add_event_cb(dialog->hex, hex_changed, LV_EVENT_VALUE_CHANGED, dialog);
    lv_obj_t *buttons = box(dialog->picker, LV_FLEX_FLOW_ROW);
    dialog->use = button(dialog, buttons, "Use colour", finish_picker);
    writeros_style_primary(dialog->use);
    (void)button(dialog, buttons, "Back", finish_picker);
}

void writeros_ui_colours_dialog(writeros_ui *ui)
{
    if(!ui->library_writable) return;
    colour_dialog *dialog = calloc(1U, sizeof(*dialog));
    if(dialog == NULL) return;
    dialog->ui = ui;
    writeros_error error;
    if(writeros_settings_load(ui->data_root, false, &dialog->settings, &error) != 0) {
        free(dialog);
        writeros_ui_show_error(ui, &error);
        return;
    }

    lv_obj_t *panel = writeros_ui_modal_panel(ui, "Interface colours");
    lv_obj_add_event_cb(panel, delete_colours, LV_EVENT_DELETE, dialog);
    dialog->form = box(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *setup = box(dialog->form, LV_FLEX_FLOW_ROW);
    dialog->presets = lv_dropdown_create(setup);
    lv_obj_set_flex_grow(dialog->presets, 1);
    lv_dropdown_set_options(dialog->presets, writeros_preset_name(&dialog->settings, 0U));
    for(size_t index = 1U; index <= WRITEROS_BUILTIN_PRESETS + dialog->settings.custom_preset_count; ++index) {
        lv_dropdown_add_option(dialog->presets, writeros_preset_name(&dialog->settings, index), LV_DROPDOWN_POS_LAST);
    }
    lv_group_add_obj(ui->overlay_group, dialog->presets);
    lv_obj_add_event_cb(dialog->presets, select_preset, LV_EVENT_VALUE_CHANGED, dialog);
    dialog->restore = button(dialog, setup, "Restore original", restore_preset);
    lv_obj_set_state(dialog->restore, LV_STATE_DISABLED, writeros_builtin_preset(dialog->settings.colour_preset) == NULL);

    lv_obj_t *labels = box(dialog->form, LV_FLEX_FLOW_ROW);
    (void)label(labels, "", 106);
    (void)label(labels, "Background", 140);
    (void)label(labels, "Text", 132);
    static const char *const areas[] = {"Menus", "Organizer", "Page editor"};
    for(size_t index = 0U; index < 3U; ++index) {
        lv_obj_t *row = box(dialog->form, LV_FLEX_FLOW_ROW);
        (void)label(row, areas[index], 106);
        add_colour(dialog, row, index * 2U);
        add_colour(dialog, row, index * 2U + 1U);
    }

    lv_obj_t *new_setup = box(dialog->form, LV_FLEX_FLOW_ROW);
    dialog->name = lv_textarea_create(new_setup);
    lv_obj_set_flex_grow(dialog->name, 1);
    lv_textarea_set_one_line(dialog->name, true);
    lv_textarea_set_max_length(dialog->name, WRITEROS_PRESET_NAME - 1U);
    lv_textarea_set_placeholder_text(dialog->name, "New setup name");
    lv_group_add_obj(ui->overlay_group, dialog->name);
    (void)button(dialog, new_setup, "Add setup", add_setup);
    dialog->feedback = label(dialog->form, "", LV_PCT(100));
    lv_obj_t *buttons = box(dialog->form, LV_FLEX_FLOW_ROW);
    writeros_style_primary(button(dialog, buttons, "Save colours", save_colours));
    (void)button(dialog, buttons, "Cancel", cancel_colours);
    make_picker(dialog, panel);
    set_colours(dialog, &ui->colours);
    lv_dropdown_set_selected(dialog->presets, (uint32_t)dialog->settings.colour_preset);
    lv_group_focus_obj(dialog->presets);
}
