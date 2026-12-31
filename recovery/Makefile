include $(DEVKITPRO)/libnx/switch_rules
OUT   := $(abspath ../out/recovery)
ARCH  := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
APP_TITLE := VERTEX Recovery
APP_AUTHOR := DMC Systems
APP_VERSION := $(or $(VERSION),0.1.0-dev)
all: $(OUT)/VERTEX-Recovery.nro
$(OUT)/main.o: source/main.c
	@mkdir -p $(OUT)
	$(CC) -g -O2 -Wall -Wextra $(ARCH) -D__SWITCH__ -I$(LIBNX)/include -c $< -o $@
$(OUT)/VERTEX-Recovery.elf: $(OUT)/main.o
	$(CC) -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) $^ -L$(LIBNX)/lib -lnx -o $@
$(OUT)/VERTEX-Recovery.nacp:
	nacptool --create "$(APP_TITLE)" "$(APP_AUTHOR)" "$(APP_VERSION)" $@
$(OUT)/VERTEX-Recovery.nro: $(OUT)/VERTEX-Recovery.elf $(OUT)/VERTEX-Recovery.nacp
	elf2nro $< $@ --nacp=$(OUT)/VERTEX-Recovery.nacp --icon=$(LIBNX)/default_icon.jpg
.PHONY: all
