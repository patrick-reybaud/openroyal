# OpenRoyal - firmware complet (voilure fixe)
#
#   make          firmware pour la radio : build/app/openroyal-app.hex
#   make WATCHDOG=1   avec chien de garde : seulement après mesure des temps de boucle sur la radio (target.c)
#   make sim      simulateur PC : joue les scénarios, vérifie, écrit les écrans dans build/app/ecrans/*.png
#                 (400x240 pour LCD=ls027 ; avec LCD=st7565, 132x64 dans build/app/ecrans_st7565/)
#   make demo     mémoires de démonstration : build/demo/openroyal-demo.hex (zone des réglages et modèles)
#   make bench    banc de mesure : le firmware de la radio dans un simulateur du microcontrôleur qui compte les cycles
#
#   MCU=f149      carte d'origine (MSP430F149), dans build/app-f149/ ; défaut MCU=f2618 : carte à MSP430F2618, avec
#                 le chargeur de ../boot (../src/mcu.h, ../src/flashmap.h)
#   LCD=st7565    écran d'origine ; défaut LCD=ls027 : Sharp LS027B7DH01 sur son adaptateur, dessin à sa résolution
#   LCD_LEFT=n    LS027 : points cachés par le boîtier à gauche de l'image, 0..20 (défaut 10, image centrée)
#   LCD_ROTATE=1  LS027 : image tournée d'un demi-tour
#   LCD_SPI_DIV=n LS027 : horloge SPI = 8 MHz / n, de 4 à 16 (défaut 6 : 1,33 MHz ; 4 : 2 MHz, limite de l'écran)
#   LCD_DMA=0     MSP430F2618 et LS027 : envoi à l'écran par le programme, bandes de 6 lignes, comme sur le
#                 MSP430F149 ; défaut 1 : envoi par le contrôleur DMA, bandes de 30 lignes
#   CPU_MHZ=n     MSP430F2618 : fréquence du processeur, 8 (défaut, sur le quartz), 12 ou 16 (sur l'oscillateur
#                 interne étalonné, le quartz gardé pour les périphériques : ../src/board.h). 12 MHz demande 2,7 V
#                 d'alimentation ; 16 MHz en demande 3,3, la tension nominale de la carte de la Royal evo :
#                 sans marge, à mesurer aux broches du microcontrôleur avant de s'en servir
#   HF_BAUD=n     débit de la liaison CRSF vers le module HF (défaut 115200 ; 400000 convient aussi à ExpressLRS)
#   HF_WIRES=n    2 : un fil par sens (défaut du MSP430F2618) ; 1 : alternat sur un fil (défaut du MSP430F149)
#
# Les modules matériels et la chaîne de commande viennent de ../src, sans modification.

TOOLCHAIN ?= ../../../toolchain/msp430-gcc-9.3.1.11_macos
SUPPORT   ?= ../../../toolchain/msp430-gcc-support-files/include
MCU ?= f2618
HF_BAUD ?= 115200
WATCHDOG ?= 0
LCD ?= ls027
LCD_LEFT ?= 10
LCD_ROTATE ?= 0
LCD_SPI_DIV ?= 6
LCD_DMA ?= 1
CPU_MHZ ?= 8

ifeq ($(filter $(MCU),f2618 f149),)
$(error MCU=$(MCU) : f2618 ou f149)
endif
ifeq ($(filter $(LCD),ls027 st7565),)
$(error LCD=$(LCD) : ls027 ou st7565)
endif
ifeq ($(filter $(CPU_MHZ),8 12 16),)
$(error CPU_MHZ=$(CPU_MHZ) : 8, 12 ou 16)
endif
ifeq ($(CPU_MHZ),16)
$(warning CPU_MHZ=16 demande 3,3 V au moins aux broches du microcontrôleur : c'est la tension nominale de la carte de la Royal evo, sans marge ; la mesurer avant de s'en servir)
endif
ifneq ($(MCU)-$(CPU_MHZ),$(MCU)-8)
ifneq ($(MCU),f2618)
$(error CPU_MHZ=$(CPU_MHZ) : le MSP430F149 ne dépasse pas 8 MHz)
endif
endif
F2618 := $(if $(filter f2618,$(MCU)),1,0)
ifeq ($(MCU),f2618)
HF_WIRES ?= 2
TRAME := $(if $(filter 1,$(LCD_DMA)),1,0)
else
HF_WIRES ?= 1
TRAME := 0
endif
# MCU_F2618 et HD_TRAME sont donnés aussi aux programmes PC (simulateur, démonstration) : mêmes bandes, même zone de
# stockage que la radio visée
MCU_FLAGS := -DMCU_F2618=$(F2618) -DHD_TRAME=$(TRAME)
LCD_FLAGS := -DLCD_LS027=$(if $(filter ls027,$(LCD)),1,0) -DLCD_LEFT=$(LCD_LEFT) -DLCD_ROTATE=$(LCD_ROTATE) \
             -DLCD_SPI_DIV=$(LCD_SPI_DIV) -DLS027_BAND_HASH=0

CC      := $(TOOLCHAIN)/bin/msp430-elf-gcc
OBJCOPY := $(TOOLCHAIN)/bin/msp430-elf-objcopy
SIZE    := $(TOOLCHAIN)/bin/msp430-elf-size

# Un dossier par variante : le résultat ne dépend jamais d'une option oubliée
SUFFIX := $(if $(filter f149,$(MCU)),-f149)
BUILD  := ../build/app$(SUFFIX)$(if $(filter 1,$(WATCHDOG)),-wdt)
# Pictogrammes de l'écran Sharp : le MSP430F149, dont la flash est pleine, garde ceux de la 0.17 (fichier figé)
PICTURES := $(if $(filter f149,$(MCU)),pictures_hd_f149.c,pictures_hd.c)
COMMON := app.c boot.c devices.c draw.c draw_hd.c font_ui.c icons.c inputs.c $(PICTURES) screen.c store.c \
          telemetry.c ui.c ui_devices.c ui_menus.c ui_status.c ui_test.c
SHARED := ../src/gfx.c ../src/gfx_hd.c ../src/hd.c ../src/font_hd.c ../src/font3x5.c ../src/mixer.c ../src/templates.c \
          ../src/crsf.c
TARGET := main.c target.c ../src/hal.c ../src/uart_hf.c ../src/ls027.c

# MSP430F2618 : modèle mémoire large. Les fonctions vont en flash basse tant qu'il y reste de la place, puis en
# flash haute (-mcode-region=either) ; données et constantes restent sous 64 Ko (-mdata-region=lower), les routines
# d'interruption aussi (le compilateur les range à part).
ifeq ($(MCU),f2618)
MCU_CC := -mmcu=msp430f2618 -mlarge -mcode-region=either -mdata-region=lower
else
MCU_CC := -mmcu=msp430f149
endif

# -Os : en -O2 le firmware fait 62 Ko. Les trois -fno-... retirent des passes qui, sur ce code, ne font que le
# grossir : 290 octets de gagnés, durées inchangées au banc (make bench).
CFLAGS := $(MCU_CC) -std=gnu99 -Os -g -Wall -Wextra -Wshadow -ffunction-sections -fdata-sections \
          -fno-tree-dominator-opts -fno-guess-branch-probability -fno-caller-saves \
          -I$(SUPPORT) -DHF_BAUD=$(HF_BAUD)UL -DHF_WIRES=$(HF_WIRES) -DWATCHDOG=$(WATCHDOG) -DCPU_MHZ=$(CPU_MHZ) \
          $(MCU_FLAGS) $(LCD_FLAGS) $(EXTRA)
LDFLAGS := $(MCU_CC) -L$(SUPPORT) -T $(BUILD)/app.ld -Wl,--gc-sections -Wl,-Map,$(BUILD)/openroyal-app.map

all: $(BUILD)/openroyal-app.hex
	@$(SIZE) $(BUILD)/openroyal-app.elf

ifeq ($(MCU),f2618)
# Script d'édition de liens de TI, adapté au partage de la flash de ../src/flashmap.h
$(BUILD)/app.ld: $(SUPPORT)/msp430f2618.ld ../tools/gen_ld.py ../tools/flashmap.py ../src/flashmap.h Makefile
	@mkdir -p $(BUILD)
	python3 ../tools/gen_ld.py $(SUPPORT)/msp430f2618.ld ../src/flashmap.h > $@.tmp
	mv $@.tmp $@

ADD_CRC = python3 ../tools/add_crc.py $(1) --f2618 ../src/flashmap.h
else
# Début du programme : la seule définition est PROGRAM_START de platform.h (partage de la flash avec les modèles)
PROGRAM_START  := $(shell sed -n 's/^.define PROGRAM_START *\(0x[0-9A-Fa-f]*\)U.*/\1/p' platform.h)
ifeq ($(PROGRAM_START),)
$(error PROGRAM_START introuvable dans platform.h)
endif
PROGRAM_LENGTH := $(shell printf '0x%X' $$((0xFFE0 - $(PROGRAM_START))))

# Même script d'édition de liens que ../Makefile en disposition « stub », le programme commençant plus bas :
# l'entrée est rangée en 0xFFFC, où le chargeur Multiplex d'origine vient la lire
$(BUILD)/app.ld: $(SUPPORT)/msp430f149.ld Makefile platform.h
	@mkdir -p $(BUILD)
	sed -e 's/ORIGIN = 0x1100, LENGTH = 0xEEE0/ORIGIN = $(PROGRAM_START), LENGTH = $(PROGRAM_LENGTH)/' $< > $@
	sed -i.bak -e '/> VECT15$$/d' -e 's/} > RESETVEC/} > VECT15/' $@ && rm -f $@.bak
	@grep -q 'ORIGIN = $(PROGRAM_START), LENGTH = $(PROGRAM_LENGTH)' $@ || (echo "script d'édition de liens non adapté" && false)
	@# Les variables à zéro (.bss) n'occupent pas la flash, mais le script du fabricant leur y compte une adresse de
	@# chargement à la suite des données : l'édition de liens échoue dès qu'il reste en flash moins de place que la
	@# taille de ces variables. Leur adresse de chargement est donc fixée en RAM ; l'image produite est la même.
	sed -i.bak -e '/PROVIDE (__bssend = .);/{n;s/} > RAM$$/} > RAM AT>RAM/;}' $@ && rm -f $@.bak
	@grep -q '} > RAM AT>RAM' $@ || (echo "script d'édition de liens : .bss non adapté" && false)

ADD_CRC = python3 ../tools/add_crc.py $(1) $(PROGRAM_START)
endif

# Les options de compilation sont notées dans un fichier, comparé à la lecture de ce Makefile : quand elles changent,
# l'exécutable est supprimé, donc recompilé sans make clean. (Une dépendance ne suffirait pas : le make de macOS
# compare les dates à la seconde près.)
OPTIONS := MCU=$(MCU) CPU_MHZ=$(CPU_MHZ) LCD=$(LCD) LCD_LEFT=$(LCD_LEFT) LCD_ROTATE=$(LCD_ROTATE) LCD_SPI_DIV=$(LCD_SPI_DIV) LCD_DMA=$(TRAME) HF_BAUD=$(HF_BAUD) HF_WIRES=$(HF_WIRES) WATCHDOG=$(WATCHDOG) $(EXTRA)
ifeq ($(filter sim demo font clean bench,$(MAKECMDGOALS)),)
$(shell mkdir -p $(BUILD); echo '$(OPTIONS)' | cmp -s - $(BUILD)/options || \
	{ echo '$(OPTIONS)' > $(BUILD)/options; rm -f $(BUILD)/openroyal-app.elf; })
endif

$(BUILD)/openroyal-app.elf: $(COMMON) $(SHARED) $(TARGET) $(wildcard *.h ../src/*.h) $(BUILD)/app.ld
	$(CC) $(CFLAGS) $(COMMON) $(SHARED) $(TARGET) $(LDFLAGS) -o $@

# La somme de contrôle du programme, que l'autotest de mise en marche vérifie, est ajoutée à l'image
$(BUILD)/openroyal-app.hex: $(BUILD)/openroyal-app.elf ../tools/add_crc.py
	$(OBJCOPY) -O ihex $< $@
	$(call ADD_CRC,$@)

# Le simulateur compile le dessin de l'écran choisi : captures de 400x240 (LS027) ou de 132x64 (écran d'origine)
HOST_CC := cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -g $(MCU_FLAGS) $(LCD_FLAGS)
ifeq ($(LCD),ls027)
ECRANS := ecrans$(if $(filter 0,$(TRAME)),_bandes6)
ZOOM   := 2
else
ECRANS := ecrans_$(LCD)
ZOOM   := 4
endif

sim:
	@mkdir -p $(BUILD)/$(ECRANS)
	@rm -f $(BUILD)/$(ECRANS)/*
	$(HOST_CC) $(COMMON) $(SHARED) sim/sim.c -o $(BUILD)/sim_$(LCD)_$(TRAME)
	$(BUILD)/sim_$(LCD)_$(TRAME) $(BUILD)/$(ECRANS)
	@for image in $(BUILD)/$(ECRANS)/*.pbm; do python3 ../tools/pbm2png.py $$image $(ZOOM) >/dev/null; done

# Mémoires de démonstration : modèles repris d'une sauvegarde du firmware d'origine, plus deux multirotors.
# BASE=dump.bin : part du contenu d'une radio déjà en OpenRoyal (réglages et modèles gardés). Voir scripts/demo.sh.
ORIGIN ?= ../../../sauvegardes/origine_v1.40/evo7_v1.40_reglages.bin
DEMO   := ../build/demo$(SUFFIX)
demo:
	@mkdir -p $(DEMO)/ecrans
	@rm -f $(DEMO)/ecrans/*
	$(HOST_CC) $(COMMON) $(SHARED) tools/demo_models.c -o $(DEMO)/demo_models
	$(DEMO)/demo_models --origine $(ORIGIN) $(if $(BASE),--base $(BASE)) $(DEMO)
	@for image in $(DEMO)/ecrans/*.pbm; do python3 ../tools/pbm2png.py $$image $(ZOOM) >/dev/null; done

# Banc de mesure : le firmware de la radio, avec un faux matériel (bench/bench_hal.c), exécuté par un simulateur du
# microcontrôleur qui compte les cycles (../tools/msp430emu.c). Donne les durées de dessin, d'envoi et de tour de
# boucle, et pour chaque appui de touche du scénario le temps jusqu'à l'image complète. DATA=sauvegarde.hex : réglages
# et modèles d'une radio (zone des réglages et modèles), sinon mémoire vierge. FRAMES=1 : chaque envoi qui change
# l'écran est daté. MSP430F149 : DATA est nécessaire, c'est la sauvegarde qui apporte le chargeur d'origine.
BENCH := ../build/bench$(SUFFIX)
TIMED := app_control app_run ui_input survey_pass draw_pass ls027_step ls027_send_lines
bench:
	@mkdir -p $(BENCH)/ecrans $(BUILD)
	@rm -f $(BENCH)/ecrans/*
	@$(MAKE) --no-print-directory MCU=$(MCU) $(BUILD)/app.ld >/dev/null
	cc -O2 -Wall -Wextra ../tools/msp430emu.c -o $(BENCH)/msp430emu
	$(CC) $(CFLAGS) $(COMMON) $(SHARED) main.c target.c ../src/ls027.c bench/bench_hal.c $(MCU_CC) -L$(SUPPORT) \
		-T $(BUILD)/app.ld -Wl,--gc-sections -o $(BENCH)/bench.elf
	$(OBJCOPY) -O ihex $(BENCH)/bench.elf $(BENCH)/bench.hex
	$(call ADD_CRC,$(BENCH)/bench.hex) $(if $(filter f2618,$(MCU)),--sans-vecteurs) >/dev/null
	$(TOOLCHAIN)/bin/msp430-elf-nm -n $(BENCH)/bench.elf > $(BENCH)/symbols.txt
ifeq ($(MCU),f2618)
	@$(MAKE) --no-print-directory -C ../boot >/dev/null
	$(BENCH)/msp430emu --mcu f2618 --symbols $(BENCH)/symbols.txt $(foreach name,$(TIMED),--time $(name)) --screens $(BENCH)/ecrans \
		$(if $(FRAMES),--frames) ../build/boot/openroyal-boot.hex $(DATA) $(BENCH)/bench.hex | tee $(BENCH)/mesures.txt
else
	$(BENCH)/msp430emu --symbols $(BENCH)/symbols.txt $(foreach name,$(TIMED),--time $(name)) --screens $(BENCH)/ecrans \
		$(if $(FRAMES),--frames) $(DATA) $(BENCH)/bench.hex | tee $(BENCH)/mesures.txt
endif
	@for image in $(BENCH)/ecrans/*.pbm; do python3 ../tools/pbm2png.py $$image 1 >/dev/null; done

font:
	python3 tools/gen_font_ui.py > font_ui.c
	python3 tools/gen_icons.py > icons.c
	python3 tools/gen_pictures_hd.py > pictures_hd.c

clean:
	rm -rf $(BUILD)

.PHONY: all sim demo bench font clean
