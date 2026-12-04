# Included by Makefile before the object list is built. Adds the Java-port layers (switch/app) and
# the host adapters (switch/host) to a build whose SOURCE_DIR is under app_probe (the app-layer
# probe NRO). The runtime binding (runtime_input_port_host.c) and the POSIX clock are excluded:
# the first needs the game runtime, the second is replaced by platform_libnx.c.
ifneq (,$(findstring app_probe,$(SOURCE_DIR)))
APP_LAYER_SOURCES := $(wildcard app/*.c) \
    $(filter-out host/runtime_input_port_host.c host/platform_posix.c,$(wildcard host/*.c))
EXTRA_SOURCES += $(APP_LAYER_SOURCES)
APP_CFLAGS := -Iapp -Ihost -Werror
APP_LIBS := -lm
endif

$(OBJECT_DIR)/%.o: app/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) -c $< -o $@

$(OBJECT_DIR)/%.o: host/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) -c $< -o $@

ifeq ($(SOURCE_DIR),render)
include render/renderer.mk
endif

ifeq ($(SOURCE_DIR),audio_probe)
EXTRA_SOURCES += audio/mixer.c
APP_CFLAGS += -Iaudio -std=gnu11 -Werror
APP_LIBS += -lm
endif

$(OBJECT_DIR)/%.o: audio/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) -c $< -o $@

ifeq ($(SOURCE_DIR),app_probe/input)
EXTRA_SOURCES += host/runtime_input_port_host.c
APP_CFLAGS += -I../android/host -std=gnu11
endif

ifeq ($(SOURCE_DIR),audio_runtime_probe)
include audio/runtime.mk
endif
