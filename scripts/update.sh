#!/bin/bash
# Mise à jour du firmware par la prise multifonction de la radio, sans la sonde : compile, puis passe par le chargeur.
# Usage: ./scripts/update.sh [app|diag|image.hex] [VARIABLE=valeur ...] [--port P] [--baud N] [--no-build] [--no-run]
#
# Cordon : hardware/cordon_pc_din/README.md. Radio éteinte, brancher le cordon, puis mettre en marche : la LED reste
# allumée et l'écran éteint, le chargeur attend. Les réglages et modèles ne sont pas touchés.

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    sed -n '2,6p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    echo ""
    echo "  --port P   : port série du cordon (défaut : le seul adaptateur USB-série branché)"
    echo "  --baud N   : débit de travail, 115200 par défaut ; l'outil commence toujours à 19200 et y reste si N ne passe pas"
    echo "  --no-build : ne pas recompiler"
    echo "  --no-run   : laisser la radio dans le chargeur après la mise à jour"
    echo ""
    echo "Autres usages de la prise (tools/openroyal_flash.py --help) : sauvegarde et écriture des réglages et modèles,"
    echo "passerelle vers le module HF pour programmer le module ExpressLRS."
}

TARGET=app
BUILD=1
DIN_ARGS=()
FLASH_ARGS=()
MAKE_VARS=()
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) show_help; exit 0 ;;
        --no-build) BUILD=0 ;;
        --no-run) FLASH_ARGS+=(--no-run) ;;
        --port|--baud) [ -n "${2:-}" ] || die "$1 attend une valeur"; DIN_ARGS+=("$1" "$2"); shift ;;
        -*) echo "Option inconnue : $1"; echo ""; show_help; exit 1 ;;
        *.hex) TARGET=$1 ;;
        *=*) MAKE_VARS+=("$1") ;;
        *) TARGET=$1 ;;
    esac
    shift
done

case "$TARGET" in
    *.hex) [ -f "$TARGET" ] || die "fichier introuvable : $TARGET"; HEX=$TARGET ;;
    app|diag)
        if [ "$BUILD" = 1 ]; then
            "$(dirname "${BASH_SOURCE[0]}")/build.sh" "$TARGET" ${MAKE_VARS[@]+"${MAKE_VARS[@]}"}
        fi
        HEX=$(hex_for "$TARGET") ;;
    *) echo "Cible inconnue : $TARGET"; echo ""; show_help; exit 1 ;;
esac
[ -f "$HEX" ] || die "image absente : $HEX"

step "Mise à jour par la prise multifonction : ${HEX#$ROOT_DIR/}"
din ${DIN_ARGS[@]+"${DIN_ARGS[@]}"} flash "$HEX" ${FLASH_ARGS[@]+"${FLASH_ARGS[@]}"}
