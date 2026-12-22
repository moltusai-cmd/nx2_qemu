.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment.")
endif

include $(DEVKITPRO)/libnx/switch_rules

TARGET      := pm_nx2
BUILD       := build
SOURCES     := source

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
HLE_LOG_LEVEL ?= 1
CFLAGS      := -g -Wall -Wextra -Werror -O2 -ffunction-sections $(ARCH) -I$(DEVKITPRO)/libnx/include -D__SWITCH__ -DHLE_LOG_LEVEL=$(HLE_LOG_LEVEL)
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -L$(DEVKITPRO)/libnx/lib -Wl,-Map,$(TARGET).map
LIBS        := -lnx

CFILES      := $(wildcard $(SOURCES)/*.c)
OFILES      := $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES))

all: $(TARGET).kip

$(TARGET).kip: $(TARGET).elf $(TARGET).json
	@$(DEVKITPRO)/tools/bin/elf2kip $(TARGET).elf $(TARGET).json $@
	@echo "built $@"

$(TARGET).elf: $(OFILES)
	@$(CC) $(LDFLAGS) $(OFILES) $(LIBS) -o $@

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	@mkdir -p $(BUILD)

clean:
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).kip $(TARGET).map

.PHONY: all clean
