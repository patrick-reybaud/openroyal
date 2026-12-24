#!/bin/bash
# Flashage de la radio par la sonde Black Magic : compile, flashe, vérifie.
# Carte d'origine (MSP430F149 et chargeur Multiplex). Pour la carte à MSP430F2618 : ./scripts/flash.sh
# Usage: ./scripts/f149/flash.sh [app|app-wdt|diag|image.hex] [VARIABLE=valeur ...] [--erase-user] [--backup] [--no-tpwr] [--port P] [--no-build] [--range R] [--yes]

set -euo pipefail
MCU=f149
source "$(dirname "${BASH_SOURCE[0]}")/../common.sh"

ORIGIN="sauvegardes/origine_v1.40/evo7_v1.40_reglages.hex"

show_help() {
    echo "Usage: $0 [cible|image.hex] [options]"
    echo ""
    echo "Cibles :"
    echo "  app      : firmware complet (défaut)"
    echo "  app-wdt  : firmware complet avec chien de garde"
    echo "  diag     : firmware de diagnostic"
    echo "  fichier.hex : une image déjà compilée"
    echo ""
    echo "Étapes :"
    echo "  1. compilation (sauf --no-build ou fichier .hex)"
    echo "  2. flashage du programme, du début de l'image à FFFD ($(app_program_start) pour l'app) : la puce est"
    echo "     lue, seuls les segments qui changent sont réécrits"
    echo "     et chacun est vérifié ; le chargeur d'origine et le vecteur de reset restent intacts"
    echo "  3. relecture et comparaison avec l'image"
    echo ""
    echo "Options :"
    echo "  --erase-user : efface aussi les réglages et modèles (de 0x1200 au début du programme) : l'app repart à vierge"
    echo "  --backup     : sauvegarde d'abord la flash dans sauvegardes/avant_flash/avant_<cible>.hex"
    echo "                 (pour garder des réglages faits avec l'app)"
    echo "  --no-tpwr    : broche 1 de la sonde reliée au 3,2 V de la radio (défaut : la sonde fournit sa référence 3,3 V)"
    echo "  --port P     : port série GDB de la sonde (défaut : détection automatique)"
    echo "  --no-build   : ne pas recompiler"
    echo "  --range R    : plage à écrire (défaut : du début de l'image à FFFD)"
    echo "  --yes        : ne pas demander de confirmation"
    echo ""
    echo "Les VARIABLE=valeur sont passées à la compilation (voir build.sh), par exemple l'écran :"
    echo "  LCD=ls027 (défaut) : Sharp LS027B7DH01 sur son adaptateur ; LCD=st7565 : écran d'origine"
    echo "  LCD_ROTATE=1 : image tournée d'un demi-tour ; LCD_LEFT=n : marge gauche de l'image, 0 à 21 points (défaut 10)"
    echo ""
    echo "Exemples :"
    echo "  $0 app --erase-user     # premier flash propre de l'app"
    echo "  $0 app                  # mise à jour, réglages de l'app conservés"
    echo "  $0 diag LCD=st7565      # firmware de diagnostic pour une radio à écran d'origine"
    echo ""
    echo "Retour au firmware Multiplex d'origine avec tes réglages :"
    echo "  ./scripts/restore.sh $ORIGIN"
}

parse_probe_args "$@"
TARGET=app
BUILD=1
RANGE=
ASSUME_YES=0
BACKUP_FIRST=0
ERASE_USER=0
MAKE_VARS=()
set -- ${REST_ARGS[@]+"${REST_ARGS[@]}"}
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) show_help; exit 0 ;;
        --no-build) BUILD=0 ;;
        --yes|-y) ASSUME_YES=1 ;;
        --backup) BACKUP_FIRST=1 ;;
        --erase-user) ERASE_USER=1 ;;
        --range) [ -n "${2:-}" ] || die "--range attend une plage, ex. 3E00-FFFD"; RANGE=$2; shift ;;
        --range=*) RANGE=${1#--range=} ;;
        -*) echo "Option inconnue : $1"; echo ""; show_help; exit 1 ;;
        *.hex) TARGET=$1 ;;
        *=*) MAKE_VARS+=("$1") ;;
        *) TARGET=$1 ;;
    esac
    shift
done

case "$TARGET" in
    *.hex)
        [ -f "$TARGET" ] || die "fichier introuvable : $TARGET"
        HEX=$(cd "$(dirname "$TARGET")" && pwd)/$(basename "$TARGET")
        LABEL=$(label_for "$HEX")
        ;;
    app|app-wdt|diag)
        if [ "$BUILD" = 1 ]; then
            "$(dirname "${BASH_SOURCE[0]}")/../build.sh" "$TARGET" MCU=f149 ${MAKE_VARS[@]+"${MAKE_VARS[@]}"}
        fi
        HEX=$(hex_for "$TARGET")
        LABEL=$(label_for "$TARGET")
        [ -f "$HEX" ] || die "image absente : ${HEX#$ROOT_DIR/} — lancer ./scripts/build.sh $TARGET"
        ;;
    *) echo "Cible inconnue : $TARGET"; echo ""; show_help; exit 1 ;;
esac

# Le programme va du début de l'image à FFFD ; ce qui précède, depuis 0x1200, est la zone des réglages et modèles.
# L'app commence plus bas que le firmware de diagnostic (PROGRAM_START de app/platform.h).
START=$(image_start "$HEX") || die "image illisible : ${HEX#$ROOT_DIR/}"
[ -n "$RANGE" ] || RANGE="$START-FFFD"
case "$TARGET" in
    app|app-wdt) [ "$START" = "$(app_program_start)" ] \
        || die "l'image commence en 0x$START, platform.h annonce 0x$(app_program_start) : recompiler" ;;
esac
DATA_LAST=$(printf '%04X' $((0x$START - 1)))
if [ "${RANGE#*-}" != "FFFD" ]; then
    warn "plage $RANGE : au-delà de FFFD, le vecteur de reset et le démarrage par le chargeur d'origine sont modifiés"
fi
if [ "$TARGET" = app-wdt ]; then
    warn "chien de garde : à n'utiliser qu'après mesure des temps de boucle sur la radio"
fi

FLASH_ARGS=(--range "$RANGE")
[ "$ERASE_USER" = 1 ] && FLASH_ARGS+=(--erase-user)
if [ "$BACKUP_FIRST" = 1 ]; then
    BACKUP=$(free_backup_path "avant_flash/avant_$LABEL")
    FLASH_ARGS+=(--backup "$BACKUP")
    ROLLBACK=${BACKUP#$ROOT_DIR/}
else
    ROLLBACK=$ORIGIN
fi

echo ""
echo "Image      : ${HEX#$ROOT_DIR/}"
echo "Plage      : $RANGE"
if [ "$ERASE_USER" = 1 ]; then
    echo "Réglages   : ${C_YEL}EFFACÉS${C_RST} (0x1200-0x$DATA_LAST)"
else
    echo "Réglages   : conservés (0x1200-0x$DATA_LAST)"
fi
if [ "$BACKUP_FIRST" = 1 ]; then
    echo "Sauvegarde : ${BACKUP#$ROOT_DIR/}"
else
    echo "Sauvegarde : aucune (retour arrière : $ORIGIN)"
fi
echo ""
echo "La radio doit être allumée sur sa batterie et la sonde branchée."
confirm "Lancer le flashage ?" || { echo "Abandon."; exit 1; }

if [ "$BACKUP_FIRST" = 1 ]; then
    step "Sauvegarde de la flash actuelle"
    bmp dump "$BACKUP" || die "sauvegarde impossible : rien n'a été écrit dans la radio"
fi

step "Flashage"
if ! bmp flash "$HEX" "${FLASH_ARGS[@]}"; then
    echo ""
    die "flashage interrompu. Retour arrière : ./scripts/restore.sh $ROLLBACK"
fi

step "Vérification"
bmp verify "$HEX" || die "l'image relue diffère. Retour arrière : ./scripts/restore.sh $ROLLBACK"

echo ""
ok "Flashage réussi : ${HEX#$ROOT_DIR/}"
echo "Retour arrière si besoin : ./scripts/restore.sh $ROLLBACK"
