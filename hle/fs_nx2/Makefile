.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment.")
endif

include $(DEVKITPRO)/libnx/switch_rules

TARGET      := fs_nx2
BUILD       := build
SOURCES     := source

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS      := -g -Wall -Wextra -Werror -O2 -ffunction-sections $(ARCH) -I$(DEVKITPRO)/libnx/include -D__SWITCH__
CFLAGS      += $(CFLAGS_EXTRA)
NX2_DUMP_DIR ?= ../../dump
SYSDATA      := $(NX2_DUMP_DIR)/nx2_romfs_dump/sysdata
ASFLAGS      := -g $(ARCH) -Wa,-I$(SYSDATA)
LDFLAGS     := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -L$(DEVKITPRO)/libnx/lib -Wl,-Map,$(TARGET).map
LIBS        := -lnx

CFILES      := $(wildcard $(SOURCES)/*.c)
SFILES      := $(wildcard $(SOURCES)/*.s)
OFILES      := $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES)) $(patsubst $(SOURCES)/%.s,$(BUILD)/%.o,$(SFILES))

ifeq ($(wildcard $(SYSDATA)/0400000000000809.romfs),)
$(error "Missing sysdata RomFS dump at $(SYSDATA). Set NX2_DUMP_DIR to your Switch 2 dump directory.")
endif

all: $(TARGET).kip

$(TARGET).kip: $(TARGET).elf $(TARGET).json
	@$(DEVKITPRO)/tools/bin/elf2kip $(TARGET).elf $(TARGET).json $@
	@echo "built $@"

$(TARGET).elf: $(OFILES)
	@$(CC) $(LDFLAGS) $(OFILES) $(LIBS) -o $@

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SOURCES)/%.s | $(BUILD)
	@$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/embed_romfs.o: \
	$(SYSDATA)/0400000000000809.romfs \
	$(SYSDATA)/0400000000000818.romfs \
	$(SYSDATA)/0400000000000834.romfs \
	$(SYSDATA)/0400000000000866.romfs \
	$(SYSDATA)/040000000000080e.romfs \
	$(SYSDATA)/0400000000000810.romfs \
	$(SYSDATA)/0400000000000858.romfs

$(BUILD):
	@mkdir -p $(BUILD)

clean:
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).kip $(TARGET).map

.PHONY: all clean
