#!/bin/bash
# Mémoires de démonstration : modèles repris de la sauvegarde du firmware d'origine, plus deux multirotors.
# Carte d'origine (MSP430F149). Pour la carte à MSP430F2618 : ./scripts/demo.sh
# Usage: ./scripts/f149/demo.sh [--flash] [--origine sauvegarde.bin] [--no-tpwr] [--port P] [--yes]
#
# Sans option, tout se passe sur le PC : l'image de la zone des réglages et modèles (de 0x1200 au début du programme
# de l'app, PROGRAM_START de app/platform.h) est fabriquée
# pour une radio vierge, relue comme le fera la radio, et l'écran d'état de chaque modèle est dessiné.
# Avec --flash, la radio est lue d'abord : ses réglages, son étalonnage et ses modèles sont gardés, les modèles de
# démonstration prennent des mémoires libres, puis seule cette zone est réécrite.

set -euo pipefail
MCU=f149
source "$(dirname "${BASH_SOURCE[0]}")/../common.sh"

ORIGIN="$BACKUP_DIR/origine_v1.40/evo7_v1.40_reglages.bin"
DEMO_DIR="$FW_DIR/build/demo-f149"
DATA_LAST=$(printf '%04X' $((0x$(app_program_start) - 1)))
RANGE=1200-$DATA_LAST

show_help() {
    echo "Usage: $0 [--flash] [--origine sauvegarde.bin] [options de sonde]"
    echo ""
    echo "Fabrique firmware/openroyal/build/demo/openroyal-demo.hex : la zone des réglages et modèles (0x1200-0x$DATA_LAST)"
    echo "avec les modèles de la sauvegarde du firmware d'origine convertis pour OpenRoyal, plus Pavo20 et Quad250."
    echo "Le compte rendu dit ce qui est repris et ce qui ne l'est pas ; build/demo/ecrans/ montre chaque modèle."
    echo ""
    echo "  (sans option)  sur le PC seulement, image pour une radio vierge (étalonnage des manches à refaire)"
    echo "  --flash        lit la radio, garde ses réglages, son étalonnage et ses modèles, ajoute les modèles de"
    echo "                 démonstration dans des mémoires libres, puis écrit la zone 0x1200-0x$DATA_LAST et la vérifie."
    echo "                 La radio doit déjà tourner sous cette version d'OpenRoyal."
    echo "  --origine F    sauvegarde du firmware d'origine à reprendre (.bin de 0x1000 à 0xFFFF)"
    echo "                 défaut : sauvegardes/origine_v1.40/evo7_v1.40_reglages.bin"
    echo "  --no-tpwr      broche 1 de la sonde reliée au 3,2 V de la radio"
    echo "  --port P       port série GDB de la sonde"
    echo "  --yes          ne pas demander de confirmation"
}

parse_probe_args "$@"
FLASH=0
ASSUME_YES=0
set -- ${REST_ARGS[@]+"${REST_ARGS[@]}"}
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) show_help; exit 0 ;;
        --flash) FLASH=1 ;;
        --yes|-y) ASSUME_YES=1 ;;
        --origine) [ -n "${2:-}" ] || die "--origine attend un fichier .bin"; ORIGIN=$(cd "$(dirname "$2")" && pwd)/$(basename "$2"); shift ;;
        *) echo "Option inconnue : $1"; echo ""; show_help; exit 1 ;;
    esac
    shift
done
[ -f "$ORIGIN" ] || die "sauvegarde d'origine introuvable : $ORIGIN"

if [ "$FLASH" = 0 ]; then
    step "Mémoires de démonstration pour une radio vierge"
    make -C "$APP_DIR" demo MCU=f149 ORIGIN="$ORIGIN"
    echo ""
    ok "Image : ${DEMO_DIR#$ROOT_DIR/}/openroyal-demo.hex ; écrans : ${DEMO_DIR#$ROOT_DIR/}/ecrans/"
    echo "Pour l'ajouter au contenu de la radio : $0 --flash"
    exit 0
fi

BACKUP=$(free_backup_path "avant_flash/avant_demo")
echo ""
echo "La radio est lue, puis la zone 0x1200-0x$DATA_LAST (réglages et modèles) est réécrite avec son contenu actuel"
echo "augmenté des modèles de démonstration. Le programme (0x$(app_program_start)-0xFFFF) n'est pas touché."
echo "Sauvegarde : ${BACKUP#$ROOT_DIR/}"
echo ""
echo "La radio doit être allumée sur sa batterie et la sonde branchée."
confirm "Continuer ?" || { echo "Abandon."; exit 1; }

step "Sauvegarde de la flash actuelle"
bmp dump "$BACKUP" || die "lecture impossible : rien n'a été écrit dans la radio"

step "Ajout des modèles de démonstration au contenu de la radio"
make -C "$APP_DIR" demo MCU=f149 ORIGIN="$ORIGIN" BASE="${BACKUP%.hex}.bin" \
    || die "image non fabriquée : rien n'a été écrit dans la radio"

echo ""
echo "Compte rendu ci-dessus ; écrans dans ${DEMO_DIR#$ROOT_DIR/}/ecrans/"
confirm "Écrire ces mémoires dans la radio ?" || { echo "Abandon : rien n'a été écrit dans la radio."; exit 1; }

step "Écriture de la zone 0x1200-0x$DATA_LAST"
if ! bmp flash "$DEMO_DIR/openroyal-demo.hex" --range "$RANGE" --backup "$BACKUP"; then
    echo ""
    die "écriture interrompue. Retour arrière : ./scripts/restore.sh ${BACKUP#$ROOT_DIR/}"
fi

step "Vérification"
bmp verify "$DEMO_DIR/openroyal-demo.hex" || die "la zone relue diffère. Retour arrière : ./scripts/restore.sh ${BACKUP#$ROOT_DIR/}"

echo ""
ok "Mémoires de démonstration écrites."
echo "Retour arrière si besoin : ./scripts/restore.sh ${BACKUP#$ROOT_DIR/}"
