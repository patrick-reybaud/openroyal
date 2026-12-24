#!/bin/bash
# Compilation du firmware OpenRoyal pour la radio
# Usage: ./scripts/build.sh [app|app-wdt|diag|boot|all] [VARIABLE=valeur ...]

set -euo pipefail
for arg in "$@"; do case "$arg" in MCU=*) MCU=${arg#MCU=} ;; esac; done
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    echo "Usage: $0 [cible] [VARIABLE=valeur ...]"
    echo ""
    echo "Cibles (carte à MSP430F2618, défaut) :"
    echo "  app      : firmware complet (défaut)         -> firmware/openroyal/build/app/openroyal-app.hex"
    echo "  app-wdt  : firmware complet + chien de garde -> firmware/openroyal/build/app-wdt/openroyal-app.hex"
    echo "  diag     : firmware de diagnostic            -> firmware/openroyal/build/f2618/openroyal.hex"
    echo "  boot     : chargeur de démarrage             -> firmware/openroyal/build/boot/openroyal-boot.hex"
    echo "  all      : chargeur, diagnostic, firmware complet"
    echo ""
    echo "Les VARIABLE=valeur sont passées à make, par exemple :"
    echo "  $0 diag DIAG_TEXT=1 CRSF_ENABLE=1"
    echo "  $0 app HF_BAUD=400000"
    echo ""
    echo "Écran : LCD=ls027 (défaut, Sharp LS027B7DH01 sur son adaptateur) ou LCD=st7565 (écran d'origine) ;"
    echo "avec le LS027, LCD_ROTATE=1 tourne l'image d'un demi-tour, LCD_LEFT=n règle sa marge gauche (0 à 20, défaut 10),"
    echo "LCD_SPI_DIV=4 porte sa liaison à 2 MHz, LCD_DMA=0 revient à l'envoi par le programme."
    echo "Processeur : CPU_MHZ=12 le fait tourner à 12 MHz sur l'oscillateur interne, le quartz de 8 MHz restant"
    echo "l'horloge des périphériques (MSP430F2618 seulement ; avec LCD_SPI_DIV=4, l'affichage le plus rapide)."
    echo ""
    echo "Carte d'origine (MSP430F149, chargeur Multiplex) : ajouter MCU=f149 ; les images vont dans build/app-f149/"
    echo "et build/stub/. Il n'y a pas de chargeur à compiler pour elle."
}

TARGET=app
MAKE_VARS=()
for arg in "$@"; do
    case "$arg" in
        -h|--help) show_help; exit 0 ;;
        *=*) MAKE_VARS+=("$arg") ;;
        *) TARGET=$(lower "$arg") ;;
    esac
done

check_toolchain

build_app() {
    local wdt=$1
    step "Compilation du firmware complet v$(app_version) pour le MSP430$(echo "$MCU" | tr '[:lower:]' '[:upper:]')$([ "$wdt" = 1 ] && echo ' (chien de garde)')"
    if [ "$wdt" = 1 ]; then
        warn "chien de garde à n'activer qu'après mesure des temps de boucle sur la radio (app/target.c)"
    fi
    make -C "$APP_DIR" WATCHDOG="$wdt" ${MAKE_VARS[@]+"${MAKE_VARS[@]}"}
}

build_diag() {
    step "Compilation du firmware de diagnostic"
    make -C "$FW_DIR" ${MAKE_VARS[@]+"${MAKE_VARS[@]}"}
}

build_boot() {
    [ "$MCU" = f2618 ] || die "le chargeur OpenRoyal est celui du MSP430F2618 ; la carte d'origine garde le chargeur Multiplex"
    step "Compilation du chargeur"
    make -C "$FW_DIR/boot"
}

case "$TARGET" in
    app)     build_app 0; HEXES=("$(hex_for app)") ;;
    app-wdt) build_app 1; HEXES=("$(hex_for app-wdt)") ;;
    diag)    build_diag;  HEXES=("$(hex_for diag)") ;;
    boot)    build_boot;  HEXES=("$(hex_for boot)") ;;
    all)     HEXES=()
             if [ "$MCU" = f2618 ]; then build_boot; HEXES+=("$(hex_for boot)"); fi
             build_diag; build_app 0
             HEXES+=("$(hex_for diag)" "$(hex_for app)") ;;
    *) echo "Cible inconnue : $TARGET"; echo ""; show_help; exit 1 ;;
esac

for hex in "${HEXES[@]}"; do
    [ -f "$hex" ] && ok "OK : ${hex#$ROOT_DIR/}"
done
