# Hello-world NRO. Invoked by tools/build_switch.py inside the pinned toolchain
# image with fixed paths: sources at /src/switch (read-only), outputs in /out.
# Reproducibility: no __DATE__/__TIME__ in sources, -ffile-prefix-map strips
# build paths, and the object dir is fixed. nacptool/elf2nro embed no
# timestamps (verified by byte-identical double builds in check_switch_nro.py).
include $(DEVKITPRO)/libnx/switch_rules

OUTPUT_DIR ?= /out
OBJECT_DIR := /tmp/sims2-obj
TARGET     := sims2
SOURCE_DIR := src
SOURCES    := $(wildcard $(SOURCE_DIR)/*.c)
OBJECTS    := $(patsubst $(SOURCE_DIR)/%.c,$(OBJECT_DIR)/%.o,$(SOURCES))

APP_TITLE   := Sims 2
APP_AUTHOR  := sims2-port
APP_VERSION := 0.1.0

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -ffunction-sections $(ARCH) -D__SWITCH__ \
            -I$(LIBNX)/include -ffile-prefix-map=$(CURDIR)=. -ffile-prefix-map=$(OBJECT_DIR)=.
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--build-id=none
LIBS     := -L$(LIBNX)/lib -lnx

.PHONY: all clean
all: $(OUTPUT_DIR)/$(TARGET).nro

clean:
	rm -rf $(OBJECT_DIR) $(OUTPUT_DIR)/$(TARGET).*

$(OBJECT_DIR)/%.o: $(SOURCE_DIR)/%.c
	@mkdir -p $(OBJECT_DIR)
	$(CC) -MMD -MP $(CFLAGS) -c $< -o $@

$(OUTPUT_DIR)/$(TARGET).elf: $(OBJECTS)
	@mkdir -p $(OUTPUT_DIR)
	$(CC) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $@

$(OUTPUT_DIR)/$(TARGET).nacp: $(MAKEFILE_LIST)
$(OUTPUT_DIR)/$(TARGET).nro: $(OUTPUT_DIR)/$(TARGET).elf $(OUTPUT_DIR)/$(TARGET).nacp
	@elf2nro $< $@ --nacp=$(OUTPUT_DIR)/$(TARGET).nacp --icon=$(APP_ICON)
