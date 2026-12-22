.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment.")
endif

include $(DEVKITPRO)/libnx/switch_rules

TARGET      := nx2_loader
BUILD       := build
SOURCES     := source

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS      := -g -Wall -Wextra -Werror -O2 -ffunction-sections $(ARCH) -I$(DEVKITPRO)/libnx/include -I../build -D__SWITCH__
CFLAGS      += $(CFLAGS_EXTRA)
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -L$(DEVKITPRO)/libnx/lib -Wl,-Map,$(TARGET).map
LIBS        := -lnx

CFILES      := $(wildcard $(SOURCES)/*.c)
SFILES      := $(wildcard $(SOURCES)/*.s)
OFILES      := $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES)) $(patsubst $(SOURCES)/%.s,$(BUILD)/%.o,$(SFILES))

all: $(TARGET).kip

$(TARGET).kip: $(TARGET).elf $(TARGET).json
	@$(DEVKITPRO)/tools/bin/elf2kip $(TARGET).elf $(TARGET).json $@
	@echo "built $@"

$(TARGET).elf: $(OFILES)
	@$(CC) $(LDFLAGS) $(OFILES) $(LIBS) -o $@

$(BUILD)/main.o: ../build/nx2_meta.h

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SOURCES)/%.s | $(BUILD)
	@$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD):
	@mkdir -p $(BUILD)

clean:
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).kip $(TARGET).map

.PHONY: all clean
