#include "writeros/platform.h"

#include <lvgl/lvgl.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int64_t choose_connector(const char *device)
{
    int descriptor = open(device, O_RDWR | O_CLOEXEC);
    drmModeRes *resources;
    int64_t first_connected = -1;
    int64_t internal = -1;
    if(descriptor < 0) return -1;
    resources = drmModeGetResources(descriptor);
    if(resources == NULL) {
        (void)close(descriptor);
        return -1;
    }
    for(int index = 0; index < resources->count_connectors; ++index) {
        drmModeConnector *connector = drmModeGetConnector(descriptor, resources->connectors[index]);
        if(connector == NULL) continue;
        if(connector->connection == DRM_MODE_CONNECTED && connector->count_modes > 0) {
            if(first_connected < 0) first_connected = (int64_t)connector->connector_id;
            if(connector->connector_type == DRM_MODE_CONNECTOR_eDP ||
               connector->connector_type == DRM_MODE_CONNECTOR_LVDS) {
                internal = (int64_t)connector->connector_id;
                drmModeFreeConnector(connector);
                break;
            }
        }
        drmModeFreeConnector(connector);
    }
    drmModeFreeResources(resources);
    (void)close(descriptor);
    return internal >= 0 ? internal : first_connected;
}

lv_display_t *writeros_display_create(void)
{
    char *device = lv_linux_drm_find_device_path();
    lv_display_t *display;
    int64_t connector;
    if(device == NULL) {
        (void)fprintf(stderr, "writeros: no usable DRM device found\n");
        return NULL;
    }
    connector = choose_connector(device);
    display = lv_linux_drm_create();
    if(display == NULL || lv_linux_drm_set_file(display, device, connector) != LV_RESULT_OK) {
        (void)fprintf(stderr, "writeros: failed to initialise DRM device %s connector %" PRId64 "\n",
                      device, connector);
        if(display != NULL) lv_display_delete(display);
        lv_free(device);
        return NULL;
    }
    (void)fprintf(stderr, "writeros: DRM %s connector %" PRId64 " mode %" PRId32 "x%" PRId32 "\n",
                  device, connector, lv_display_get_horizontal_resolution(display),
                  lv_display_get_vertical_resolution(display));
    lv_free(device);
    return display;
}

bool writeros_display_suspend(lv_display_t *display)
{
    return lv_linux_drm_suspend(display) == LV_RESULT_OK;
}

bool writeros_display_resume(lv_display_t *display)
{
    return lv_linux_drm_resume(display) == LV_RESULT_OK;
}

