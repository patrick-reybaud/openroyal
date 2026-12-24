#!/bin/bash
# Captures de tous les écrans du firmware complet, par le simulateur PC
# Usage: ./scripts/screens.sh [--open]
#
# Le simulateur compile le même code de dessin que la radio (app/draw.c, app/ui*.c, src/gfx.c) : les images sont
# au point près ce que la radio affiche. Une capture sur la radio elle-même n'est pas possible : l'écran est en
# écriture seule, le firmware dessine page par page sans image complète en RAM, et la sonde remet le MSP430 à zéro
# quand elle s'y attache.

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

OPEN=0
for arg in "$@"; do
    case "$arg" in
        -h|--help)
            echo "Usage: $0 [--open]"
            echo ""
            echo "Joue les scénarios du simulateur et écrit :"
            echo "  firmware/openroyal/build/app/ecrans/NN_nom.png     un écran par image (400 x 240, agrandi 2 fois)"
            echo "  firmware/openroyal/build/app/ecrans/planche_N.png  planches de relecture, 24 écrans chacune"
            echo ""
            echo "  --open : ouvre les planches dans Aperçu"
            exit 0 ;;
        --open) OPEN=1 ;;
        *) echo "Option inconnue : $arg"; exit 1 ;;
    esac
done

step "Simulation et captures"
make -C "$APP_DIR" sim

OUT="$FW_DIR/build/app/ecrans"
cd "$OUT"
PBMS=()
while IFS= read -r f; do PBMS+=("$f"); done < <(ls [0-9]*.pbm)
SHEETS=()
index=1
for ((start = 0; start < ${#PBMS[@]}; start += 24)); do
    sheet="planche_$index.png"
    python3 "$APP_DIR/tools/planche.py" "$sheet" 3 "${PBMS[@]:start:24}"
    SHEETS+=("$OUT/$sheet")
    index=$((index + 1))
done

ok "${#PBMS[@]} écrans, ${#SHEETS[@]} planche(s) dans ${OUT#$ROOT_DIR/}"
if [ "$OPEN" = 1 ]; then
    open "${SHEETS[@]}"
fi
