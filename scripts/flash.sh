#!/bin/bash
# Flashage de la radio à MSP430F2618 par la sonde Black Magic : compile, flashe, vérifie.
# Usage: ./scripts/flash.sh [tout|boot|app|app-wdt|diag|memoires|image.hex] [options]
# Carte d'origine (MSP430F149) : ./scripts/f149/flash.sh

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

MEMOIRES_HEX="$FW_DIR/build/memoires/memoires_f2618.hex"

show_help() {
    echo "Usage: $0 [cible|image.hex] [options]"
    echo ""
    echo "La flash du MSP430F2618 est partagée en trois zones (firmware/openroyal/src/flashmap.h) :"
    echo "  chargeur 0xF000-0xFFFF, application 0x3100-0xEFFF et 0x10000-0x19FFF, réglages et modèles 0x1A000-0x1FFFF."
    echo "Une cible ne remplace que ses zones ; les autres ne bougent pas."
    echo ""
    echo "Cibles :"
    echo "  tout     : première programmation d'une puce vierge : chargeur et firmware complet, plus les réglages"
    echo "             et modèles si --memoires est donné"
    echo "  boot     : chargeur seul"
    echo "  app      : firmware complet (défaut) ; le chargeur doit déjà être dans la puce"
    echo "  app-wdt  : firmware complet avec chien de garde"
    echo "  diag     : firmware de diagnostic, à la place du firmware complet"
    echo "  memoires : réglages et modèles seuls, pris dans --memoires"
    echo "  fichier.hex : une image déjà compilée, écrite dans la zone où elle tombe"
    echo ""
    echo "Options :"
    echo "  --memoires F : sauvegarde d'où reprendre réglages et modèles, d'une radio à MSP430F149 ou à MSP430F2618"
    echo "                 (.hex ou .bin de tools/msp430_bmp.py). Seuls ses enregistrements OpenRoyal sont repris."
    echo "  --erase-user : efface les réglages et modèles : l'app repart à vierge"
    echo "  --backup     : sauvegarde d'abord la flash dans sauvegardes/avant_flash/avant_<cible>.hex"
    echo "  --no-tpwr    : broche 1 de la sonde reliée au 3,2 V de la radio (défaut : la sonde fournit sa référence 3,3 V)"
    echo "  --port P     : port série GDB de la sonde (défaut : détection automatique)"
    echo "  --no-build   : ne pas recompiler"
    echo "  --yes        : ne pas demander de confirmation"
    echo ""
    echo "Les VARIABLE=valeur sont passées à la compilation (voir build.sh) : LCD_ROTATE=1, LCD_SPI_DIV=4, HF_BAUD=400000..."
    echo ""
    echo "Exemples :"
    echo "  $0 tout --memoires sauvegardes/avant_flash/avant_app_0.8.hex   # puce vierge, mémoires de l'ancienne puce"
    echo "  $0 app                                                         # mise à jour, réglages conservés"
    echo "  $0 diag                                                        # firmware de diagnostic"
    echo ""
    echo "Une fois le chargeur en place, l'application se met aussi à jour sans la sonde, par la prise multifonction :"
    echo "  ./scripts/update.sh"
}

parse_probe_args "$@"
TARGET=app
BUILD=1
ASSUME_YES=0
BACKUP_FIRST=0
ERASE_USER=0
MEMOIRES=
MAKE_VARS=()
set -- ${REST_ARGS[@]+"${REST_ARGS[@]}"}
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) show_help; exit 0 ;;
        --no-build) BUILD=0 ;;
        --yes|-y) ASSUME_YES=1 ;;
        --backup) BACKUP_FIRST=1 ;;
        --erase-user) ERASE_USER=1 ;;
        --memoires) [ -n "${2:-}" ] || die "--memoires attend une sauvegarde"; MEMOIRES=$2; shift ;;
        --memoires=*) MEMOIRES=${1#--memoires=} ;;
        --range|--range=*) die "--range ne vaut que pour la carte d'origine : ./scripts/f149/flash.sh" ;;
        MCU=*) die "ce script est celui de la carte à MSP430F2618 ; pour la carte d'origine : ./scripts/f149/flash.sh" ;;
        -*) echo "Option inconnue : $1"; echo ""; show_help; exit 1 ;;
        *.hex) TARGET=$1 ;;
        *=*) MAKE_VARS+=("$1") ;;
        *) TARGET=$1 ;;
    esac
    shift
done

build() {
    if [ "$BUILD" = 1 ]; then
        "$(dirname "${BASH_SOURCE[0]}")/build.sh" "$1" ${MAKE_VARS[@]+"${MAKE_VARS[@]}"}
    fi
    [ -f "$(hex_for "$1")" ] || die "image absente : $(hex_for "$1") — lancer ./scripts/build.sh $1"
}

# Réglages et modèles : les enregistrements OpenRoyal de la sauvegarde, portés dans la zone du MSP430F2618
prepare_memoires() {
    [ -f "$MEMOIRES" ] || die "sauvegarde introuvable : $MEMOIRES"
    mkdir -p "$(dirname "$MEMOIRES_HEX")"
    step "Réglages et modèles repris de ${MEMOIRES#$ROOT_DIR/}"
    python3 "$STORE_TOOL" migrate "$MEMOIRES" -o "$MEMOIRES_HEX" || die "rien à reprendre dans $MEMOIRES"
}

IMAGES=()
case "$TARGET" in
    *.hex)
        [ -f "$TARGET" ] || die "fichier introuvable : $TARGET"
        IMAGES=("$(cd "$(dirname "$TARGET")" && pwd)/$(basename "$TARGET")")
        LABEL=$(label_for "${IMAGES[0]}")
        WHAT="image ${TARGET}" ;;
    tout)
        build boot; build app
        IMAGES=("$(hex_for boot)" "$(hex_for app)")
        LABEL=$(label_for tout)
        WHAT="chargeur et firmware complet v$(app_version)" ;;
    boot|app|app-wdt|diag)
        build "$TARGET"
        IMAGES=("$(hex_for "$TARGET")")
        LABEL=$(label_for "$TARGET")
        WHAT=$TARGET ;;
    memoires)
        [ -n "$MEMOIRES" ] || die "la cible memoires demande --memoires <sauvegarde>"
        LABEL=memoires
        WHAT="réglages et modèles" ;;
    *) echo "Cible inconnue : $TARGET"; echo ""; show_help; exit 1 ;;
esac
if [ -n "$MEMOIRES" ]; then
    [ "$ERASE_USER" = 0 ] || die "--memoires et --erase-user ne vont pas ensemble"
    prepare_memoires
    IMAGES+=("$MEMOIRES_HEX")
fi
if [ "$TARGET" = app-wdt ]; then
    warn "chien de garde : à n'utiliser qu'après mesure des temps de boucle sur la radio"
fi

FLASH_ARGS=()
[ "$ERASE_USER" = 1 ] && FLASH_ARGS+=(--erase-user)
if [ "$BACKUP_FIRST" = 1 ]; then
    BACKUP=$(free_backup_path "avant_flash/avant_$LABEL")
    FLASH_ARGS+=(--backup "$BACKUP")
fi

echo ""
echo "À écrire   : $WHAT"
for image in "${IMAGES[@]}"; do echo "             ${image#$ROOT_DIR/}"; done
if [ -n "$MEMOIRES" ]; then
    echo "Réglages   : ${C_YEL}REMPLACÉS${C_RST} par ceux de ${MEMOIRES#$ROOT_DIR/}"
elif [ "$ERASE_USER" = 1 ]; then
    echo "Réglages   : ${C_YEL}EFFACÉS${C_RST} (0x1A000-0x1FFFF)"
else
    echo "Réglages   : conservés (0x1A000-0x1FFFF)"
fi
if [ "$BACKUP_FIRST" = 1 ]; then
    echo "Sauvegarde : ${BACKUP#$ROOT_DIR/}"
else
    echo "Sauvegarde : aucune (--backup pour en faire une)"
fi
echo ""
echo "La radio doit être allumée sur sa batterie et la sonde branchée."
confirm "Lancer le flashage ?" || { echo "Abandon."; exit 1; }

if [ "$BACKUP_FIRST" = 1 ]; then
    step "Sauvegarde de la flash actuelle"
    bmp dump "$BACKUP" || die "sauvegarde impossible : rien n'a été écrit dans la radio"
fi

step "Flashage"
if ! bmp flash "${IMAGES[@]}" ${FLASH_ARGS[@]+"${FLASH_ARGS[@]}"}; then
    echo ""
    if [ "$BACKUP_FIRST" = 1 ]; then
        die "flashage interrompu. Retour arrière : ./scripts/restore.sh ${BACKUP#$ROOT_DIR/}"
    fi
    die "flashage interrompu : relancer la même commande (chaque segment écrit est vérifié, rien n'est à moitié fait)"
fi

step "Vérification"
for image in "${IMAGES[@]}"; do
    bmp verify "$image" || die "l'image relue diffère : ${image#$ROOT_DIR/}"
done

echo ""
ok "Flashage réussi."
[ "$BACKUP_FIRST" = 1 ] && echo "Retour arrière si besoin : ./scripts/restore.sh ${BACKUP#$ROOT_DIR/}"
exit 0
