# Hello-world NRO. Invoked by tools/build_switch.py inside the pinned toolchain
# image with fixed paths: sources at /src/switch (read-only), outputs in /out.
# Reproducibility: no __DATE__/__TIME__ in sources, -ffile-prefix-map strips
# build paths, and the object dir is fixed. nacptool/elf2nro embed no
# timestamps (verified by byte-identical double builds in check_switch_nro.py).
# These must come before the include: switch_rules fills unset APP_* with 'Unspecified ...'.
APP_TITLE   ?= The Sims 2 (Switch spike)
APP_AUTHOR  ?= Owner TBD
APP_VERSION ?= 0.1.0-spike
APP_ICON    ?= assets/icon.jpg
include $(DEVKITPRO)/libnx/switch_rules

OUTPUT_DIR ?= /out
OBJECT_DIR := /tmp/sims2-obj
TARGET     ?= sims2
SOURCE_DIR ?= src
SOURCES    := $(wildcard $(SOURCE_DIR)/*.c)
# The default app also links the guest_mem backend and the generated-code window exerciser.
ifeq ($(SOURCE_DIR),src)
EXTRA_SOURCES := platform/svc_port_libnx.c platform/guest_mem_switch.c platform/page_pool.c platform/page_bitmap.c platform/window_placement.c gen_probe/window_exerciser.c
endif
# FULL_LINK=1 (tools/check_switch_m2_link.py): also link the real generated objects, taken from
# GEN_OBJECT_DIR (built by tools/build_switch_generated.py --all), plus the host-runtime stubs.
# The exerciser is compiled here with the generated flags, so its prebuilt object is skipped.
ifeq ($(FULL_LINK),1)
# guest_mem_switch.c (Task 4) calls pread, which newlib declares but does not define; with --no-gc-sections
# below it must resolve, so the M3 POSIX-gap shim and its libnx seam join this link too (no change to the default M2 NRO).
EXTRA_SOURCES += gen_probe/host_runtime_stubs.c compat/compat_posix_gaps.c compat/compat_nx.c
GEN_OBJECT_DIR ?= /gen_obj
EXTRA_OBJECTS := $(filter-out %/window_exerciser.o,$(wildcard $(GEN_OBJECT_DIR)/*.o))
endif
# M3_LINK=1 (tools/build_switch_runtime.py --link): the M3 NRO. SOURCE_DIR=m3/src; the host runtime objects come
# from RUNTIME_OBJECT_DIR (compiled by the sweep, includes switch/runtime and switch/compat) and the patched
# generated objects from GEN_OBJECT_DIR. host_runtime_stubs.c is never part of this branch.
ifeq ($(M3_LINK),1)
EXTRA_SOURCES := platform/svc_port_libnx.c platform/guest_mem_switch.c platform/page_pool.c platform/page_bitmap.c platform/window_placement.c platform/va_policy.c platform/pool_plan.c src/heartbeat.c launcher/file_log.c
EXTRA_SOURCES += host/game_input.c host/input_world.c host/input_applet.c host/input_bridge.c host/input_script.c \
                 host/input_session.c host/input_pump.c host/hid_libnx.c host/hid_snapshot.c host/platform_libnx.c host/fs_probe_libnx.c \
                 host/runtime_input_port_host.c host/view_fit.c host/input_bridge_desktop.c host/desktop_feed.c host/pad_trace.c host/trap_facts.c host/open_failures.c host/cursor_image.c host/cursor_registry.c host/cursor_visibility.c host/exit_route_libnx.c
# R1: the per-thread core and CPU log (pure core here, libnx glue and the pthread_create wrapper in runtime/).
EXTRA_SOURCES += host/thread_profile.c host/thread_profile_sample.c host/thread_profile_report.c host/thread_profile_format.c host/mem_stress.c host/gfx_live.c
RUNTIME_OBJECT_DIR ?= /runtime_obj
GEN_OBJECT_DIR ?= /gen_obj
EXTRA_OBJECTS := $(filter-out %/android__host__audio.c.o,$(wildcard $(RUNTIME_OBJECT_DIR)/*.o)) $(wildcard $(GEN_OBJECT_DIR)/*.o)
M3_INCLUDES := -DVOID_SWITCH_M3_GAME_INPUT -Icompat/include -I../android/runtime -I../android/host -Iruntime -Ihost -Im3/src
PORTLIBS ?= $(DEVKITPRO)/portlibs/switch
endif
.DEFAULT_GOAL := all
include app.mk
OBJECTS    := $(patsubst $(SOURCE_DIR)/%.c,$(OBJECT_DIR)/%.o,$(SOURCES)) \
              $(patsubst %.c,$(OBJECT_DIR)/%.o,$(notdir $(EXTRA_SOURCES)))
LINK_OBJECTS = $(OBJECTS) $(EXTRA_OBJECTS)
GENERATED_FLAGS := -DRECOMP_GENERATED_CODE -DRECOMP_LOCAL_REGS -DRECOMP_PLAIN_MEMORY -DVOID_GUEST_BASE_RUNTIME \
                   -fno-strict-aliasing -fwrapv -ffp-contract=off -fno-math-errno -Wno-unused-function

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -ffunction-sections $(ARCH) -D__SWITCH__ \
            -I$(LIBNX)/include -Iplatform -Igen_probe -I../android/runtime $(APP_CFLAGS) -ffile-prefix-map=$(CURDIR)=. -ffile-prefix-map=$(OBJECT_DIR)=.
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--build-id=none
ifeq ($(M3_LINK),1)
CFLAGS  += $(M3_INCLUDES)
LDFLAGS += -Wl,-Map=$(OUTPUT_DIR)/$(TARGET).map
# switch/runtime/switch_fatal.c reports a libnx fatalThrow on the log channel before the real one runs.
LDFLAGS += -Wl,--wrap=fatalThrow
# switch/runtime/switch_ipc_guard_libnx.c keeps guest-window (code memory) addresses out of IPC buffers: file data
# is bounced, any other request naming the window is refused before it reaches a server (fs_mitm in ams.mitm).
LDFLAGS += -Wl,--wrap=fsFileRead -Wl,--wrap=fsFileWrite -Wl,--wrap=svcSendSyncRequest
# switch/runtime/switch_thread_profile_libnx.c lists every pthread thread for [debug] thread_profile; it is a direct
# call of the real pthread_create while the key is off.
LDFLAGS += -Wl,--wrap=pthread_create
endif
ifeq ($(FULL_LINK),1)
# Nothing references the generated code yet, so section GC would discard it and hide unresolved
# symbols and branch-range problems; keep every section so the link really covers the full set.
LDFLAGS += -Wl,--no-gc-sections
LIBMATH := -lm
endif
LIBS     := -L$(LIBNX)/lib -lnx $(LIBMATH) $(APP_LIBS)
ifeq ($(M3_LINK),1)
LIBS     := -L$(PORTLIBS)/lib -L$(LIBNX)/lib -lEGL -lglapi -ldrm_nouveau -lGLESv2 -lz -lstdc++ -lm -lnx
endif

.PHONY: all clean
all: $(OUTPUT_DIR)/$(TARGET).nro

clean:
	rm -rf $(OBJECT_DIR) $(OUTPUT_DIR)/$(TARGET).*

$(OBJECT_DIR)/%.o: $(SOURCE_DIR)/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) $(BUILD_ID_CFLAGS) -c $< -o $@

$(OBJECT_DIR)/%.o: platform/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) $(BUILD_ID_CFLAGS) -c $< -o $@

$(OBJECT_DIR)/compat_posix_gaps.o $(OBJECT_DIR)/compat_nx.o: $(OBJECT_DIR)/%.o: compat/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) -Icompat -c $< -o $@

$(OBJECT_DIR)/heartbeat.o: src/heartbeat.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) $(BUILD_ID_CFLAGS) -c $< -o $@

$(OBJECT_DIR)/file_log.o: launcher/file_log.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) $(BUILD_ID_CFLAGS) -c $< -o $@

$(OBJECT_DIR)/window_exerciser.o $(OBJECT_DIR)/host_runtime_stubs.o: $(OBJECT_DIR)/%.o: gen_probe/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) $(GENERATED_FLAGS) -c $< -o $@

$(OUTPUT_DIR)/$(TARGET).elf: $(LINK_OBJECTS)
	@mkdir -p $(OUTPUT_DIR)
	$(CC) $(LDFLAGS) $(LINK_OBJECTS) $(LIBS) -o $@

$(OUTPUT_DIR)/$(TARGET).nacp: $(MAKEFILE_LIST)
$(OUTPUT_DIR)/$(TARGET).nro: $(OUTPUT_DIR)/$(TARGET).elf $(OUTPUT_DIR)/$(TARGET).nacp
	@elf2nro $< $@ --nacp=$(OUTPUT_DIR)/$(TARGET).nacp --icon=$(APP_ICON)
