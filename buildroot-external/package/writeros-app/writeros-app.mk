################################################################################
#
# writeros-app
#
################################################################################

WRITEROS_APP_VERSION = 12.0.0
WRITEROS_APP_SITE = $(BR2_EXTERNAL_WRITEROS_PATH)/../app
WRITEROS_APP_SITE_METHOD = local
WRITEROS_APP_LICENSE = MIT, Bitstream Vera and Arev (DejaVu), OFL-1.1 (Literata and Source Serif 4)
WRITEROS_APP_LICENSE_FILES = LICENSE fonts/DejaVu-LICENSE.txt fonts/Literata-OFL.txt fonts/SourceSerif4-OFL.txt
WRITEROS_APP_DEPENDENCIES = cjson eudev host-pkgconf host-python3 libdrm libinput lvgl-writeros pcre2

WRITEROS_APP_CONF_OPTS = \
	-DWRITEROS_BUILD_TARGET=ON \
	-DWRITEROS_BUILD_TESTS=OFF \
	-DWRITEROS_WARNINGS_AS_ERRORS=ON \
	-DWRITEROS_SANITIZERS=OFF

define WRITEROS_APP_INSTALL_SAMPLE
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_WRITEROS_PATH)/../sample/book.json \
		$(TARGET_DIR)/usr/share/writeros/sample-book.json
	printf '%s\n' '$(WRITEROS_APP_VERSION)' > $(TARGET_DIR)/usr/share/writeros/version
	$(INSTALL) -D -m 0644 $(@D)/LICENSE \
		$(TARGET_DIR)/usr/share/writeros/licenses/WriterOS-MIT.txt
	$(INSTALL) -D -m 0644 $(@D)/fonts/DejaVu-LICENSE.txt \
		$(TARGET_DIR)/usr/share/writeros/licenses/DejaVu-LICENSE.txt
	$(INSTALL) -d -m 0755 $(TARGET_DIR)/usr/share/writeros/fonts
	$(INSTALL) -m 0644 $(@D)/fonts/*.ttf $(TARGET_DIR)/usr/share/writeros/fonts/
	$(INSTALL) -m 0644 $(@D)/fonts/*-OFL.txt $(TARGET_DIR)/usr/share/writeros/licenses/
	$(HOST_DIR)/bin/python3 $(BR2_EXTERNAL_WRITEROS_PATH)/../scripts/generate-bell.py \
		$(TARGET_DIR)/usr/share/writeros/bell.wav
	$(HOST_DIR)/bin/python3 $(BR2_EXTERNAL_WRITEROS_PATH)/../scripts/generate-bigtestbook.py \
		$(@D)/bigtestbook
	$(INSTALL) -d -m 0755 $(TARGET_DIR)/usr/share/writeros/BigTestBook
	cp -R $(@D)/bigtestbook/. $(TARGET_DIR)/usr/share/writeros/BigTestBook/
endef
WRITEROS_APP_POST_INSTALL_TARGET_HOOKS += WRITEROS_APP_INSTALL_SAMPLE

$(eval $(cmake-package))

