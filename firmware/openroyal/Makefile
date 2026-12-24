# OpenRoyal - firmware libre pour Multiplex Royal evo 7 : firmware de diagnostic et tests sur PC
#
#   make                 firmware de diagnostic pour la carte à MSP430F2618, lancé par le chargeur de boot/
#   make MCU=f149        pour la carte d'origine : entrée rangée en 0xFFFC, vecteur de reset laissé intact (LAYOUT=stub)
#   make MCU=f149 LAYOUT=standalone   firmware autonome : écrit aussi le vecteur de reset 0xFFFE
#   make CRSF_ENABLE=1   active l'émission CRSF d'essai
#   make DIAG_TEXT=1     écran de diagnostic en texte (mesures brutes) au lieu de la vue graphique
#   make LCD=st7565      écran d'origine ; défaut LCD=ls027 : Sharp LS027B7DH01 sur son adaptateur
#   make LCD_LEFT=n      LS027 : points cachés par le boîtier à gauche de l'image, 0..20 (défaut 10, image centrée)
#   make LCD_ROTATE=1    LS027 : image tournée d'un demi-tour
#   make LCD_DMA=0       MSP430F2618 et LS027 : envoi à l'écran par le programme, comme sur le MSP430F149
#   make preview         aperçu sur PC de la vue graphique : build/host/diag_*.png (132x64), build/host/ls027/ (400x240)
#   make test            tests sur PC (CRSF, chaîne de commande, relevé des touches, tension de l'accu, dessin et
#                        pilote de l'écran LS027)
#   make font            régénère la police

TOOLCHAIN ?= ../../toolchain/msp430-gcc-9.3.1.11_macos
SUPPORT   ?= ../../toolchain/msp430-gcc-support-files/include
MCU       ?= f2618
CPU_MHZ   ?= 8
CRSF_ENABLE ?= 0
DIAG_TEXT ?= 0
HF_BAUD ?= 115200
LCD ?= ls027
LCD_LEFT ?= 10
LCD_ROTATE ?= 0
LCD_DMA ?= 1

ifeq ($(filter $(MCU),f2618 f149),)
$(error MCU=$(MCU) : f2618 ou f149)
endif
ifeq ($(filter $(LCD),ls027 st7565),)
$(error LCD=$(LCD) : ls027 ou st7565)
endif
ifeq ($(MCU),f2618)
LAYOUT := f2618
TRAME  := $(if $(filter 1,$(LCD_DMA)),1,0)
MCU_CC := -mmcu=msp430f2618 -mlarge -mcode-region=either -mdata-region=lower
else
LAYOUT ?= stub
TRAME  := 0
MCU_CC := -mmcu=msp430f149
endif
LCD_FLAGS := -DLCD_LS027=$(if $(filter ls027,$(LCD)),1,0) -DLCD_LEFT=$(LCD_LEFT) -DLCD_ROTATE=$(LCD_ROTATE) -DHD_TRAME=$(TRAME)

CC      := $(TOOLCHAIN)/bin/msp430-elf-gcc
OBJCOPY := $(TOOLCHAIN)/bin/msp430-elf-objcopy
SIZE    := $(TOOLCHAIN)/bin/msp430-elf-size

BUILD := build/$(LAYOUT)
SRC   := $(wildcard src/*.c)
OBJDIR := $(BUILD)/obj-crsf$(CRSF_ENABLE)-text$(DIAG_TEXT)-baud$(HF_BAUD)-$(LCD)-left$(LCD_LEFT)-rot$(LCD_ROTATE)-dma$(TRAME)
OBJ   := $(patsubst src/%.c,$(OBJDIR)/%.o,$(SRC))

CFLAGS := $(MCU_CC) -std=gnu99 -Os -g -Wall -Wextra -Wshadow \
          -ffunction-sections -fdata-sections -I$(SUPPORT) \
          -DCRSF_ENABLE=$(CRSF_ENABLE) -DDIAG_TEXT=$(DIAG_TEXT) -DHF_BAUD=$(HF_BAUD)UL $(LCD_FLAGS)
LDFLAGS := $(MCU_CC) -L$(SUPPORT) -T $(BUILD)/evo.ld -Wl,--gc-sections -Wl,-Map,$(BUILD)/openroyal.map

ifeq ($(LAYOUT),standalone)
CFLAGS += -DLAYOUT_STANDALONE=1
endif

all: $(BUILD)/openroyal.hex
	@$(SIZE) $(BUILD)/openroyal.elf

ifeq ($(MCU),f2618)
# Script d'édition de liens de TI, adapté au partage de la flash de src/flashmap.h : le firmware de diagnostic
# prend la place de l'application, derrière le chargeur de boot/
$(BUILD)/evo.ld: $(SUPPORT)/msp430f2618.ld tools/gen_ld.py tools/flashmap.py src/flashmap.h Makefile
	@mkdir -p $(BUILD)
	python3 tools/gen_ld.py $(SUPPORT)/msp430f2618.ld src/flashmap.h > $@.tmp
	mv $@.tmp $@
else
# Script d'édition de liens dérivé de celui de TI : le programme commence en 0x3E00 (la zone 0x1100-0x3DFF
# est laissée aux données). En disposition « stub », l'adresse d'entrée est rangée en 0xFFFC, comme le fait
# le firmware d'origine, et le vecteur de reset 0xFFFE n'est pas produit.
$(BUILD)/evo.ld: $(SUPPORT)/msp430f149.ld Makefile
	@mkdir -p $(BUILD)
	sed -e 's/ORIGIN = 0x1100, LENGTH = 0xEEE0/ORIGIN = 0x3E00, LENGTH = 0xC1E0/' $< > $@
ifeq ($(LAYOUT),stub)
	sed -i.bak -e '/> VECT15$$/d' -e 's/} > RESETVEC/} > VECT15/' $@ && rm -f $@.bak
endif
	@grep -q 'ORIGIN = 0x3E00' $@ || (echo "script d'édition de liens non adapté" && false)
endif

# Les objets sont rangés dans un dossier propre à chaque jeu d'options : changer d'option ne réutilise donc
# jamais un objet compilé autrement. L'édition de liens est refaite à chaque appel (le make de macOS compare les
# dates à la seconde près et garderait sinon un exécutable périmé).
$(OBJDIR)/%.o: src/%.c $(wildcard src/*.h) Makefile
	@mkdir -p $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/openroyal.elf: $(OBJ) $(BUILD)/evo.ld FORCE
	$(CC) $(OBJ) $(LDFLAGS) -o $@

# MSP430F2618 : le chargeur ne démarre qu'un programme qui porte son descripteur (tools/add_crc.py)
$(BUILD)/openroyal.hex: $(BUILD)/openroyal.elf
	$(OBJCOPY) -O ihex $< $@
ifeq ($(MCU),f2618)
	python3 tools/add_crc.py $@ --f2618 src/flashmap.h
endif

# Le dessin est vérifié dans ses deux géométries : bandes de 6 lignes (MSP430F149) et bandes de 30 lignes rangées
# comme la trame de l'écran (MSP430F2618). Le pilote vérifié ici face à un modèle de l'écran est celui qui envoie par
# le programme ; l'envoi par le DMA est vérifié par le banc (make -C app bench), dans le simulateur du microcontrôleur.
# Le relevé des touches (app/inputs.c) est rejoué au cadencement de la radio : conversions toutes les 16 ms, relevé
# toutes les 10 ms, contacts qui s'établissent progressivement (tests/test_inputs.c).
# La mesure de tension de l'accu (src/battery.h) l'est aussi : lissage face au bruit, lecture stable, étalonnage
# (tests/test_battery.c).
test:
	@mkdir -p build/host
	cc -std=c99 -Wall -Wextra -Isrc tests/test_crsf.c src/crsf.c -o build/host/test_crsf
	build/host/test_crsf
	cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -Isrc tests/test_mixer.c src/mixer.c src/templates.c -o build/host/test_mixer
	build/host/test_mixer
	cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -DMCU_F2618=1 -Iapp -Isrc tests/test_inputs.c app/inputs.c -o build/host/test_inputs
	build/host/test_inputs
	cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -DMCU_F2618=1 -Isrc tests/test_battery.c -o build/host/test_battery
	build/host/test_battery
	@for trame in 0 1; do \
		cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -Isrc -DLCD_LS027=1 -DHD_TRAME=$$trame tests/test_hd.c src/hd.c src/gfx_hd.c src/font_hd.c -o build/host/test_hd && build/host/test_hd || exit 1; \
	done
	@for options in "-DLCD_ROTATE=0" "-DLCD_ROTATE=1"; do \
		cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -Itests/host -Isrc -DMCU_F2618=0 -DHD_TRAME=0 $$options tests/test_ls027_driver.c src/ls027.c -o build/host/test_ls027_driver && build/host/test_ls027_driver || exit 1; \
	done

# Essai du chargeur et de l'outil de flashage par la prise multifonction : le binaire du chargeur tourne dans le
# simulateur du MSP430F2618, l'outil PC lui parle par un pseudo-terminal (tests/test_boot.py). Une minute environ.
test-boot:
	@mkdir -p build/bench
	@$(MAKE) --no-print-directory -C boot >/dev/null
	@$(MAKE) --no-print-directory -C app MCU=f2618 >/dev/null
	cc -O2 -Wall -Wextra tools/msp430emu.c -o build/bench/msp430emu
	python3 tests/test_boot.py build/bench/msp430emu build/boot/openroyal-boot.hex build/app/openroyal-app.hex

# Image complète de la radio (chargeur, réglages et modèles s'il y en a, application avec sa vraie couche
# matérielle) dans le simulateur : mise en marche, ENTER, arrêt par l'interrupteur, veille, remise en marche.
# MEMOIRES=image.hex : réglages et modèles à charger. CPU_MHZ=12 (ou 16), LCD_SPI_DIV=4 : la même vérification
# pour ces options de app/Makefile, que make transmet d'elle-même ; les périphériques doivent rester à 8 MHz.
test-complet:
	@mkdir -p build/bench build/complet
	@$(MAKE) --no-print-directory -C boot >/dev/null
	@$(MAKE) --no-print-directory -C app MCU=f2618 >/dev/null
	cc -O2 -Wall -Wextra tools/msp430emu.c -o build/bench/msp430emu
	build/bench/msp430emu --mcu f2618 --full 15 --key 3000:4 --key 6000:4 --switch-off-at 11000 --switch-on-at 12500 \
		--screens build/complet build/boot/openroyal-boot.hex $(MEMOIRES) build/app/openroyal-app.hex | tee build/complet/compte_rendu.txt
	@grep -q 'resets : 1 ; passages du chargeur à l.application : 2 ; mises en veille : 1' build/complet/compte_rendu.txt || (echo "ECHEC : arrêt, veille et remise en marche attendus" && false)
	@grep -q 'quartz de 8 MHz en service, défaut d.oscillateur absent' build/complet/compte_rendu.txt || (echo "ECHEC : horloge" && false)
	@grep -q 'processeur : $(CPU_MHZ) MHz.*périphériques : 8 MHz' build/complet/compte_rendu.txt || (echo "ECHEC : fréquence du processeur ou des périphériques" && false)
	@grep -q 'fausses : 0$$' build/complet/compte_rendu.txt || (echo "ECHEC : trames CRSF fausses" && false)
	@grep -Eq 'trames CRSF valables : [1-9][0-9]{2}' build/complet/compte_rendu.txt || (echo "ECHEC : pas de trames CRSF" && false)
	@# Arrêt puis remise en marche sans toucher à rien : la radio doit attendre ENTER, pas émettre. Le reset de fin de
	@# veille lève WDTIFG comme un chien de garde, et le firmware le prenait pour une reprise en vol (24/12/2026).
	build/bench/msp430emu --mcu f2618 --full 10 --switch-off-at 3000 --switch-on-at 4500 \
		build/boot/openroyal-boot.hex $(MEMOIRES) build/app/openroyal-app.hex > build/complet/remise_en_marche.txt
	@grep -q 'resets : 1 ; passages du chargeur à l.application : 2 ; mises en veille : 1' build/complet/remise_en_marche.txt || (echo "ECHEC : arrêt et remise en marche attendus" && false)
	@grep -q 'module HF : 0 octets émis' build/complet/remise_en_marche.txt || (echo "ECHEC : la radio émet à la remise en marche sans attendre ENTER" && false)
	@# Le même binaire face à un module ExpressLRS simulé (app/sim/fake_devices.h) : Setup > Liaison > Appareils (4e ligne), le
	@# module est trouvé et ses 16 paramètres lus, puis dossier « TX Power », « Max Power » abaissé d'un cran (indice 2).
	@# Aucun octet du module ne doit être perdu pendant que l'écran se dessine.
	@mkdir -p build/complet/appareils
	build/bench/msp430emu --mcu f2618 --full 19 --module-elrs --key 3000:4 --key 6000:4 --key 7000:13 \
		--key 7400:6 --key 7800:6 --key 8200:6 --key 8600:4 --key 9000:6 --key 9400:6 --key 9800:6 \
		--key 10600:4 --key 11600:4 --key 13000:6 --key 13400:6 --key 13800:6 --key 14200:6 --key 14600:6 \
		--key 15000:4 --key 15600:4 --key 16400:6 --key 17000:4 --screens build/complet/appareils \
		build/boot/openroyal-boot.hex $(MEMOIRES) build/app/openroyal-app.hex > build/complet/appareils.txt
	@grep -q 'puissance d.indice 2, trames mal formées : 0' build/complet/appareils.txt || (echo "ECHEC : réglage de la puissance du module simulé" && false)
	@grep -Eq 'module HF : [0-9]+ octets émis, [0-9]+ reçus, 0 perdus' build/complet/appareils.txt || (echo "ECHEC : octets du module perdus" && false)
	@grep -q 'fausses : 0$$' build/complet/appareils.txt || (echo "ECHEC : trames CRSF fausses pendant le dialogue" && false)
	@echo "image complète : tout passe"

# Aperçu de la vue graphique sur chacun des deux écrans : 132x64 dans build/host/, 400x240 dans build/host/ls027/
preview:
	@mkdir -p build/host/ls027
	cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -Isrc -DLCD_LS027=0 -DHD_TRAME=$(TRAME) tests/preview_diag.c src/diagview.c src/gfx.c src/font3x5.c -o build/host/preview_diag
	build/host/preview_diag build/host
	for image in build/host/diag_*.pbm; do python3 tools/pbm2png.py $$image 6; done
	cc -std=c11 -Wall -Wextra -Wshadow -fsanitize=undefined,address -Isrc -DLCD_LS027=1 -DLCD_LEFT=$(LCD_LEFT) -DHD_TRAME=$(TRAME) tests/preview_diag.c src/diagview.c src/gfx_hd.c src/hd.c src/font_hd.c -o build/host/preview_diag_ls027
	build/host/preview_diag_ls027 build/host/ls027
	for image in build/host/ls027/diag_*.pbm; do python3 tools/pbm2png.py $$image 2; done

font:
	python3 tools/gen_font.py > src/font5x7.c
	python3 tools/gen_font3x5.py > src/font3x5.c
	python3 tools/gen_font_hd.py > src/font_hd.c

clean:
	rm -rf build

FORCE:

.PHONY: all test test-boot test-complet preview font clean FORCE
