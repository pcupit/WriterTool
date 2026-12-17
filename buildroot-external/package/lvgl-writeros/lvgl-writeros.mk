################################################################################
#
# lvgl-writeros
#
################################################################################

LVGL_WRITEROS_VERSION = 9.6.0
LVGL_WRITEROS_SITE = $(call github,lvgl,lvgl,v$(LVGL_WRITEROS_VERSION))
LVGL_WRITEROS_LICENSE = MIT, OFL-1.1 (bundled fonts)
LVGL_WRITEROS_FONT_NOTICES = scripts/generators/built_in_font/font_license
LVGL_WRITEROS_LICENSE_FILES = LICENCE.txt \
	$(LVGL_WRITEROS_FONT_NOTICES)/Montserrat/OFL.txt \
	$(LVGL_WRITEROS_FONT_NOTICES)/FontAwesome5/LICENSE.txt
LVGL_WRITEROS_INSTALL_STAGING = YES
LVGL_WRITEROS_DEPENDENCIES = host-pkgconf libdrm

LVGL_WRITEROS_CONF_OPTS = \
	-DLV_BUILD_CONF_PATH=$(BR2_EXTERNAL_WRITEROS_PATH)/package/lvgl-writeros/lv_conf.h \
	-DLV_BUILD_INSTALL=ON \
	-DLV_BUILD_LVGL_H_SYSTEM_INCLUDE=ON \
	-DLV_BUILD_TESTS=OFF \
	-DCONFIG_LV_BUILD_DEMOS=OFF \
	-DCONFIG_LV_BUILD_EXAMPLES=OFF \
	-DCONFIG_LV_USE_THORVG=OFF \
	-DCONFIG_LV_USE_THORVG_INTERNAL=OFF \
	-DCONFIG_LV_USE_LINUX_DRM=ON \
	-DCONFIG_LV_USE_LIBINPUT=OFF \
	-DLV_USE_FIND_PACKAGE=OFF \
	-DLV_USE_PKG_CONFIG=ON \
	-DLV_FETCH_DEPENDENCIES=OFF

define LVGL_WRITEROS_INSTALL_FONT_NOTICES
	$(INSTALL) -D -m 0644 $(@D)/LICENCE.txt \
		$(TARGET_DIR)/usr/share/writeros/licenses/LVGL-MIT.txt
	$(INSTALL) -D -m 0644 $(@D)/$(LVGL_WRITEROS_FONT_NOTICES)/Montserrat/OFL.txt \
		$(TARGET_DIR)/usr/share/writeros/licenses/Montserrat-OFL.txt
	$(INSTALL) -D -m 0644 $(@D)/$(LVGL_WRITEROS_FONT_NOTICES)/FontAwesome5/LICENSE.txt \
		$(TARGET_DIR)/usr/share/writeros/licenses/FontAwesome5-LICENSE.txt
endef
LVGL_WRITEROS_POST_INSTALL_TARGET_HOOKS += LVGL_WRITEROS_INSTALL_FONT_NOTICES

$(eval $(cmake-package))

