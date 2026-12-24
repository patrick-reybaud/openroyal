#!/bin/bash
# Nettoyage des dossiers de build
# Usage: ./scripts/clean.sh [app|app-wdt|diag|boot|host|all]

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    echo "Usage: $0 [app|app-wdt|diag|boot|host|all]"
    echo ""
    echo "  app     : firmware/openroyal/build/app et app-f149 (y compris les écrans du simulateur)"
    echo "  app-wdt : firmware/openroyal/build/app-wdt et app-f149-wdt"
    echo "  diag    : firmware/openroyal/build/f2618, stub et standalone"
    echo "  boot    : firmware/openroyal/build/boot"
    echo "  host    : firmware/openroyal/build/host, bench, complet, demo (tests, banc et aperçus PC)"
    echo "  all     : tout cela (défaut)"
    echo ""
    echo "build/memoires (réglages et modèles portés d'une sauvegarde) n'est supprimé que par « all »."
    echo ""
    echo "Les sauvegardes (sauvegardes/) ne sont jamais touchées."
}

remove() {
    local dir="$FW_DIR/build/$1"
    if [ -d "$dir" ]; then
        echo "Suppression de ${dir#$ROOT_DIR/}"
        rm -rf "$dir"
    else
        echo "${dir#$ROOT_DIR/} absent, ignoré"
    fi
}

# Pas de « make clean » côté diag : il efface tout build/, y compris le firmware complet
case "$(lower "${1:-all}")" in
    -h|--help) show_help ;;
    app)     remove app; remove app-f149 ;;
    app-wdt) remove app-wdt; remove app-f149-wdt ;;
    diag)    remove f2618; remove stub; remove standalone ;;
    boot)    remove boot ;;
    host)    remove host; remove bench; remove bench-f149; remove complet; remove complet_diag; remove demo; remove demo-f149 ;;
    all)     for dir in app app-f149 app-wdt app-f149-wdt f2618 stub standalone boot host bench bench-f149 complet \
                        complet_diag demo demo-f149 memoires; do remove "$dir"; done ;;
    *) echo "Cible inconnue : $1"; echo ""; show_help; exit 1 ;;
esac
