#!/bin/bash
# Met à jour le firmware de la sonde Black Magic avec le pilote MSP430 qui connaît le MSP430F2618 (adresses de 20 bits).
# Usage: ./scripts/probe_update.sh [native|stlinkv3]
#
# Sans cette mise à jour, la sonde ne sait parler qu'au MSP430F149 : sur un MSP430F2618 elle lirait et écrirait aux
# mauvaises adresses. Le binaire est dans probe/backup/ (sources : probe/README.md). Rien n'est branché à la radio
# pendant l'opération : la sonde seule, sur l'USB.

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

KIND=$(lower "${1:-native}")
case "$KIND" in
    -h|--help) sed -n '2,7p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
    native)   IMAGE="$ROOT_DIR/probe/backup/bmp_native_app_msp430x_20261223.bin";   ADDRESS=0x08002000 ;;
    stlinkv3) IMAGE="$ROOT_DIR/probe/backup/bmp_stlinkv3_app_msp430x_20261223.bin"; ADDRESS=0x08020000 ;;
    *) die "sonde inconnue : $KIND (native : Black Magic Probe d'origine ; stlinkv3 : ST-Link V3 MINI)" ;;
esac
[ -f "$IMAGE" ] || die "binaire absent : ${IMAGE#$ROOT_DIR/}"
command -v dfu-util >/dev/null || die "dfu-util introuvable (brew install dfu-util)"

echo "Sonde      : $KIND"
echo "Firmware   : ${IMAGE#$ROOT_DIR/} à l'adresse $ADDRESS"
echo "Débrancher la sonde de la radio ; seule la sonde reste sur l'USB."
confirm "Charger ce firmware dans la sonde ?" || { echo "Abandon."; exit 1; }

step "Passage de la sonde en mode chargeur"
dfu-util -d 1d50:6018 -e || warn "bascule non confirmée : la sonde est peut-être déjà en mode chargeur"
sleep 2
step "Chargement"
dfu-util -d 1d50:6017 -a 0 -s "$ADDRESS:leave" -D "$IMAGE" || die "chargement échoué : rebrancher la sonde et recommencer"
sleep 2
ok "Sonde mise à jour. Contrôle, sonde branchée sur la radio allumée : ./scripts/info.sh (attendu : MSP430F26x (F26F))"
