include $(sort $(wildcard $(BR2_EXTERNAL_WRITEROS_PATH)/package/*/*.mk))

# Give Vim's version banner a stable attribution without a local user or host name.
VIM_CONF_OPTS += --with-compiledby=WriterOS

