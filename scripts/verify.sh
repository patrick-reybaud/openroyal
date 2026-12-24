#!/bin/bash
# Compare la flash de la radio à une image ou à une sauvegarde
# Usage: ./scripts/verify.sh [app|app-wdt|diag|boot|fichier.hex] [--no-tpwr] [--port P]

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    echo "Usage: $0 [app|app-wdt|diag|boot|fichier.hex] [--no-tpwr] [--port P]"
    echo ""
    echo "Lecture seule. Défaut : app (dernière image compilée, sans recompiler)."
}

parse_probe_args "$@"
TARGET=app
for arg in ${REST_ARGS[@]+"${REST_ARGS[@]}"}; do
    case "$arg" in
        -h|--help) show_help; exit 0 ;;
        -*) echo "Option inconnue : $arg"; echo ""; show_help; exit 1 ;;
        *) TARGET=$arg ;;
    esac
done

case "$TARGET" in
    *.hex) HEX=$TARGET ;;
    app|app-wdt|diag|boot) HEX=$(hex_for "$TARGET") ;;
    *) echo "Cible inconnue : $TARGET"; echo ""; show_help; exit 1 ;;
esac
[ -f "$HEX" ] || die "fichier introuvable : $HEX"

step "Comparaison de la flash avec ${HEX#$ROOT_DIR/}"
bmp verify "$HEX"
