#!/bin/bash
# Identifie la sonde et le MSP430 (lecture seule, ne s'attache pas à la cible)
# Usage: ./scripts/info.sh [--no-tpwr] [--port P]

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

parse_probe_args "$@"
for arg in ${REST_ARGS[@]+"${REST_ARGS[@]}"}; do
    case "$arg" in
        -h|--help)
            echo "Usage: $0 [--no-tpwr] [--port P]"
            echo ""
            echo "Résultats possibles (probe/README.md) :"
            echo "  MSP430F26x (F26F)      : MSP430F2618, tout va bien"
            echo "  MSP430F14x (F149)      : MSP430F149 (carte d'origine), tout va bien"
            echo "  « qu'elle ne sait pas adresser » : sonde à mettre à jour, ./scripts/probe_update.sh"
            echo "  identifiant 0xff/0x00  : câblage ou tension"
            echo "  « fuse is blown »      : couper complètement la radio et la sonde, vérifier l'alimentation"
            echo "                           et le câblage, réessayer ; si ça persiste, s'arrêter"
            exit 0 ;;
        *) echo "Option inconnue : $arg"; exit 1 ;;
    esac
done

bmp info
