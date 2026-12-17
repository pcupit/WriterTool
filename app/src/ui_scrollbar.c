#include "ui_internal.h"

#include <stdlib.h>

typedef struct {
    lv_obj_t *target;
    lv_obj_t *track;
    lv_obj_t *thumb;
    int32_t extent;
    int32_t travel;
    int32_t grab;
    bool dragging;
} scrollbar;

static void sync_position(scrollbar *bar)
{
    int32_t height = lv_obj_get_height(bar->track);
    int32_t view = lv_obj_get_content_height(bar->target);
    int32_t offset = lv_obj_get_scroll_y(bar->target);
    bar->extent = offset + lv_obj_get_scroll_bottom(bar->target);
    bool active = bar->extent > 0 && height > 0 && view > 0;
    lv_obj_set_hidden(bar->thumb, !active);
    lv_obj_set_clickable(bar->track, active);
    if(!active) return;
    int32_t thumb_height = (int32_t)((int64_t)height * view / (view + bar->extent));
    thumb_height = LV_CLAMP(16, thumb_height, height);
    bar->travel = height - thumb_height;
    offset = LV_CLAMP(0, offset, bar->extent);
    lv_obj_set_height(bar->thumb, thumb_height);
    lv_obj_set_y(bar->thumb, (int32_t)((int64_t)offset * bar->travel / bar->extent));
}

static void sync_event(lv_event_t *event)
{
    scrollbar *bar = lv_event_get_user_data(event);
    sync_position(bar);
}

static void track_event(lv_event_t *event)
{
    scrollbar *bar = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    if(code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        bar->dragging = false;
        return;
    }
    lv_indev_t *device = lv_indev_active();
    if(device == NULL || bar->extent <= 0) return;
    lv_point_t point;
    lv_indev_get_point(device, &point);
    if(code == LV_EVENT_PRESSED) {
        lv_area_t thumb;
        lv_obj_get_coords(bar->thumb, &thumb);
        bar->dragging = point.y >= thumb.y1 && point.y <= thumb.y2;
        bar->grab = point.y - thumb.y1;
        if(!bar->dragging) {
            int32_t page = lv_obj_get_content_height(bar->target);
            lv_obj_scroll_by_bounded(bar->target, 0, point.y < thumb.y1 ? page : -page, LV_ANIM_OFF);
        }
    }
    else if(bar->dragging && bar->travel > 0) {
        lv_area_t track;
        lv_obj_get_coords(bar->track, &track);
        int32_t position = LV_CLAMP(0, point.y - track.y1 - bar->grab, bar->travel);
        lv_obj_scroll_to_y(bar->target, (int32_t)((int64_t)position * bar->extent / bar->travel), LV_ANIM_OFF);
    }
}

static void free_bar(lv_event_t *event)
{
    free(lv_event_get_user_data(event));
}

void writeros_ui_attach_scrollbar(lv_obj_t *target, lv_obj_t *content)
{
    scrollbar *bar = calloc(1U, sizeof(*bar));
    if(bar == NULL) return;
    bar->target = target;
    bar->track = lv_obj_create(target);
    lv_obj_remove_style_all(bar->track);
    lv_obj_set_floating(bar->track, true);
    lv_obj_set_scrollable(bar->track, false);
    lv_obj_set_scroll_chain(bar->track, false);
    lv_obj_set_press_lock(bar->track, true);
    lv_obj_set_size(bar->track, 16, LV_PCT(100));
    lv_obj_align(bar->track, LV_ALIGN_RIGHT_MID, lv_obj_get_style_pad_right(target, LV_PART_MAIN) - 1, 0);
    lv_obj_set_style_bg_color(bar->track, lv_color_hex(0xe2dfd7), 0);
    lv_obj_set_style_bg_opa(bar->track, LV_OPA_COVER, 0);
    bar->thumb = lv_obj_create(bar->track);
    lv_obj_remove_style_all(bar->thumb);
    lv_obj_set_pos(bar->thumb, 1, 0);
    lv_obj_set_width(bar->thumb, 14);
    lv_obj_set_clickable(bar->thumb, false);
    lv_obj_set_scrollable(bar->thumb, false);
    lv_obj_set_style_bg_color(bar->thumb, lv_color_hex(0x62756d), 0);
    lv_obj_set_style_bg_opa(bar->thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bar->thumb, 3, 0);
    lv_obj_set_scrollbar_mode(target, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(target, LV_DIR_VER);
    lv_obj_set_scroll_elastic(target, false);
    lv_obj_add_event_cb(target, sync_event, LV_EVENT_SCROLL, bar);
    lv_obj_add_event_cb(target, sync_event, LV_EVENT_SIZE_CHANGED, bar);
    lv_obj_add_event_cb(content, sync_event, LV_EVENT_SIZE_CHANGED, bar);
    lv_obj_add_event_cb(bar->track, sync_event, LV_EVENT_SIZE_CHANGED, bar);
    lv_obj_add_event_cb(bar->track, track_event, LV_EVENT_PRESSED, bar);
    lv_obj_add_event_cb(bar->track, track_event, LV_EVENT_PRESSING, bar);
    lv_obj_add_event_cb(bar->track, track_event, LV_EVENT_RELEASED, bar);
    lv_obj_add_event_cb(bar->track, track_event, LV_EVENT_PRESS_LOST, bar);
    lv_obj_add_event_cb(bar->track, free_bar, LV_EVENT_DELETE, bar);
    sync_position(bar);
}
