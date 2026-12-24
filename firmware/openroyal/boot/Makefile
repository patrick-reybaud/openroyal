# OpenRoyal - chargeur de démarrage du MSP430F2618
#
#   make          ../build/boot/openroyal-boot.hex : 0xF000-0xFFFF, vecteur de reset compris
#
# Il se flashe une fois par la sonde JTAG (scripts/flash.sh boot) ; l'application passe ensuite par lui, sonde ou
# cordon PC (tools/openroyal_flash.py). Adresses : ../src/flashmap.h ; protocole : protocol.h.

TOOLCHAIN ?= ../../../toolchain/msp430-gcc-9.3.1.11_macos
SUPPORT   ?= ../../../toolchain/msp430-gcc-support-files/include

CC      := $(TOOLCHAIN)/bin/msp430-elf-gcc
OBJCOPY := $(TOOLCHAIN)/bin/msp430-elf-objcopy
SIZE    := $(TOOLCHAIN)/bin/msp430-elf-size

BUILD := ../build/boot

# Modèle mémoire large : le chargeur lit et écrit la flash au-dessus de 64 Ko par des pointeurs ordinaires
CFLAGS := -mmcu=msp430f2618 -mlarge -std=gnu99 -Os -g -Wall -Wextra -Wshadow -ffunction-sections -fdata-sections \
          -I$(SUPPORT)
LDFLAGS := -mmcu=msp430f2618 -mlarge -nostartfiles -L$(SUPPORT) -T $(BUILD)/boot.ld -Wl,--gc-sections \
           -Wl,-Map,$(BUILD)/openroyal-boot.map

all: $(BUILD)/openroyal-boot.hex
	@$(SIZE) $(BUILD)/openroyal-boot.elf

$(BUILD)/boot.ld: boot.ld.in ../src/flashmap.h Makefile
	@mkdir -p $(BUILD)
	$(CC) -E -P -x c boot.ld.in -o $@

$(BUILD)/openroyal-boot.elf: boot.c start.S protocol.h ../src/flashmap.h $(BUILD)/boot.ld Makefile
	$(CC) $(CFLAGS) boot.c start.S $(LDFLAGS) -lgcc -o $@

$(BUILD)/openroyal-boot.hex: $(BUILD)/openroyal-boot.elf
	$(OBJCOPY) -O ihex $< $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
