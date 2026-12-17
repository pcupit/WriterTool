WRITEROS_NTFS_TOOLS_VERSION = 2026.7.7
WRITEROS_NTFS_TOOLS_SOURCE = ntfs-3g_ntfsprogs-$(WRITEROS_NTFS_TOOLS_VERSION).tgz
WRITEROS_NTFS_TOOLS_SITE = https://tuxera.com/opensource
WRITEROS_NTFS_TOOLS_LICENSE = GPL-2.0+, LGPL-2.0+
WRITEROS_NTFS_TOOLS_LICENSE_FILES = COPYING COPYING.LIB
WRITEROS_NTFS_TOOLS_CONF_OPTS = --disable-ntfs-3g --disable-library --disable-ldconfig --disable-plugins
HOST_WRITEROS_NTFS_TOOLS_CONF_OPTS = $(WRITEROS_NTFS_TOOLS_CONF_OPTS)

define WRITEROS_NTFS_TOOLS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/ntfsprogs/mkntfs $(TARGET_DIR)/usr/sbin/mkntfs
endef

$(eval $(autotools-package))
$(eval $(host-autotools-package))
