.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment.")
endif

include $(DEVKITPRO)/libounce/switch2_rules

TARGET      := applet_host
BUILD       := build
SOURCES     := source
INCLUDES    := include

NO_ICON     := 1
NO_NACP     := 1

ARCH        := $(SWITCH2_CPU) -mtp=soft -fPIE
CFLAGS      := -g -Wall -Wextra -Werror -O2 -ffunction-sections $(ARCH) -I$(LIBNX)/include -D__SWITCH2__
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=$(DEVKITPRO)/libounce/switch.specs -g $(ARCH) -L$(DEVKITPRO)/libounce/lib -Wl,-Map,$(TARGET).map
LIBS        := -lnx

CFILES      := $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.c))
OFILES      := $(patsubst $(SOURCES)/%.c,$(BUILD)/%.o,$(CFILES))

all: $(TARGET).nro

$(TARGET).nro: $(TARGET).elf
	@$(DEVKITPRO)/tools/bin/elf2nro $< $@
	@echo "built $@"

$(TARGET).elf: $(OFILES)
	@$(CC) $(LDFLAGS) $(OFILES) $(LIBS) -o $@

$(BUILD)/%.o: $(SOURCES)/%.c | $(BUILD)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	@mkdir -p $(BUILD)

clean:
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).nro $(TARGET).map

.PHONY: all clean
