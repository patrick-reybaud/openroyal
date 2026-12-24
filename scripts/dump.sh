#!/bin/bash
# Sauvegarde de la flash de la radio (0x1000-0x1FFFF sur le MSP430F2618, 0x1000-0xFFFF sur le MSP430F149 ; lue deux
# fois et comparée)
# Usage: ./scripts/dump.sh [nom] [--no-tpwr] [--port P]

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    echo "Usage: $0 [nom] [--no-tpwr] [--port P]"
    echo ""
    echo "Écrit sauvegardes/dumps/<nom>.hex et .bin (défaut : dump_<date>). Un nom existant est horodaté, jamais écrasé."
    echo ""
    echo "Options :"
    echo "  --no-tpwr : broche 1 de la sonde reliée au 3,2 V de la radio (défaut : la sonde fournit sa référence 3,3 V)"
    echo "  --port P : port série GDB de la sonde"
    echo ""
    echo "Exemple : $0 avant_essai_touches"
}

parse_probe_args "$@"
NAME=""
for arg in ${REST_ARGS[@]+"${REST_ARGS[@]}"}; do
    case "$arg" in
        -h|--help) show_help; exit 0 ;;
        -*) echo "Option inconnue : $arg"; echo ""; show_help; exit 1 ;;
        *) NAME=$(basename "$arg" .hex) ;;
    esac
done
[ -n "$NAME" ] || NAME="dump_$(date +%Y%m%d-%H%M%S)"

OUT=$(free_backup_path "dumps/$NAME")
step "Sauvegarde vers ${OUT#$ROOT_DIR/}"
bmp dump "$OUT"
