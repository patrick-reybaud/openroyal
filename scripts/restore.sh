#!/bin/bash
# Remet la radio dans l'état d'une sauvegarde complète
# Usage: ./scripts/restore.sh sauvegardes/xxx.hex [--no-tpwr] [--port P] [--yes]

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    echo "Usage: $0 sauvegarde.hex [--no-tpwr] [--port P] [--yes]"
    echo ""
    echo "Réécrit toute la flash principale à l'identique de la sauvegarde (mémoire d'information jamais touchée),"
    echo "après une sauvegarde de sécurité de l'état actuel (sauvegardes/avant_flash/avant_restore_<nom>.hex)."
    echo ""
    echo "Exemples :"
    echo "  $0 sauvegardes/avant_flash/avant_app_0.9.hex"
    echo ""
    echo "La sauvegarde doit venir de la même puce : une sauvegarde de l'ancien MSP430F149 (dont le firmware Multiplex"
    echo "d'origine, sauvegardes/origine_v1.40/) ne se restaure pas dans le MSP430F2618. Ses réglages et modèles"
    echo "OpenRoyal, eux, se reprennent : ./scripts/flash.sh memoires --memoires <sauvegarde>"
}

parse_probe_args "$@"
FILE=""
ASSUME_YES=0
for arg in ${REST_ARGS[@]+"${REST_ARGS[@]}"}; do
    case "$arg" in
        -h|--help) show_help; exit 0 ;;
        --yes|-y) ASSUME_YES=1 ;;
        -*) echo "Option inconnue : $arg"; echo ""; show_help; exit 1 ;;
        *) FILE=$arg ;;
    esac
done
[ -n "$FILE" ] || { show_help; exit 1; }
[ -f "$FILE" ] || die "sauvegarde introuvable : $FILE"

SAFETY=$(free_backup_path "avant_flash/avant_restore_$(basename "$FILE" .hex)")
echo "Sauvegarde à restaurer : $FILE"
echo "État actuel conservé   : ${SAFETY#$ROOT_DIR/}"
confirm "Réécrire la flash de la radio ?" || { echo "Abandon."; exit 1; }

step "1/2 Sauvegarde de l'état actuel"
bmp dump "$SAFETY" || die "sauvegarde impossible : rien n'a été écrit dans la radio"

step "2/2 Restauration"
bmp restore "$FILE"
ok "Restauration terminée"
