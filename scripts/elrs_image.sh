#!/bin/bash
# Fabrique l'image ExpressLRS qui fait du récepteur de la baie HF un émetteur.
# Usage: ./scripts/elrs_image.sh "phrase de liaison" | --sans-phrase  [--puissance 10|25|50|100] [--fcc] [--sortie dossier]
#                                [--cible identifiant]
#
# Cible par défaut : deepspace.rx_2400.nano, « DEEPSPACE 2.4GHz Nano 100mw RX » (ESP32-C3), ce que le module monté
# dans la radio dit être sur sa page WiFi (relevé du 24/12/2026). --cible geprc.rx_2400.pa pour un GEPRC Nano PA100
# (ESP8285). Une image faite pour une autre cible que celle du module peut le rendre inutilisable.
# L'image dépend du domaine et, si on la donne, de la phrase de liaison (la même que sur les récepteurs des modèles).
# --sans-phrase : la phrase se saisit ensuite sur la radio (OpenRoyal 0.12, Setup > Liaison > Phrase liaison), qui
# l'envoie au module. L'image se fabrique sur ce PC avec l'outil officiel, rien n'est envoyé ailleurs. Procédure
# complète et envoi au module : hardware/module_elrs_geprc/README.md, « Passer le module de récepteur en émetteur ».

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

VERSION=4.1.0   # la 4.2.0-RC1 perd ses réglages sur un récepteur à ESP8285 utilisé en émetteur (ticket 3925)
ARCHIVE="$ROOT_DIR/firmware/archive/expresslrs_${VERSION}_firmware.zip"
ARCHIVE_SHA=bb6f55e86c9231aee70a740f1fc536445c6d5030641cad3f7db4f38326615663
ARCHIVE_URL="https://artifactory.expresslrs.org/ExpressLRS/a9d4a9cb5b5687c4c9d7e9e7fbdf44ad93651da6/firmware.zip"
TARGET=deepspace.rx_2400.nano

show_help() { sed -n '2,13p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

PHRASE=""
NO_PHRASE=0
POWER=25
DOMAIN=--lbt
OUT=""
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) show_help; exit 0 ;;
        --puissance) POWER=${2:-}; shift ;;
        --fcc) DOMAIN="" ;;
        --sans-phrase) NO_PHRASE=1 ;;
        --cible) TARGET=${2:-}; shift ;;
        --sortie) OUT=${2:-}; shift ;;
        -*) echo "Option inconnue : $1"; echo ""; show_help; exit 1 ;;
        *) [ -z "$PHRASE" ] || die "une seule phrase de liaison, entre guillemets"; PHRASE=$1 ;;
    esac
    shift
done
[ -n "$PHRASE" ] || [ "$NO_PHRASE" = 1 ] || { show_help; exit 1; }
[ -z "$PHRASE" ] || [ "$NO_PHRASE" = 0 ] || die "une phrase de liaison, ou --sans-phrase : pas les deux"
case "$POWER" in
    10) LEVEL=0 ;; 25) LEVEL=1 ;; 50) LEVEL=2 ;; 100) LEVEL=3 ;;
    *) die "puissance par défaut : 10, 25, 50 ou 100 mW" ;;
esac
REGION=$([ -n "$DOMAIN" ] && echo lbt || echo fcc)
case "$TARGET" in
    *.rx_*.*) ;;
    *) die "cible attendue : un récepteur, sous la forme fabricant.rx_bande.modèle (liste : hardware/targets.json de l'archive)" ;;
esac
[ -n "$OUT" ] || OUT="$BACKUP_DIR/elrs/$(echo "$TARGET" | tr '.' '_')_emetteur_${VERSION}_${REGION}_${POWER}mW"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

if [ ! -f "$ARCHIVE" ]; then
    step "Téléchargement d'ExpressLRS $VERSION"
    curl -fsS -m 300 -o "$ARCHIVE" "$ARCHIVE_URL" || die "téléchargement impossible : $ARCHIVE_URL"
fi
[ "$(shasum -a 256 "$ARCHIVE" | cut -d' ' -f1)" = "$ARCHIVE_SHA" ] || die "archive ExpressLRS inattendue (somme de contrôle) : ${ARCHIVE#$ROOT_DIR/}"

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
unzip -q "$ARCHIVE" -d "$WORK"
# Puissance à la première mise sous tension : 100 mW d'origine. Ce circuit n'a ni mesure de température ni
# ventilateur : on choisit ici la puissance qu'il prendra tant qu'on ne l'a pas réglée depuis la radio (Setup >
# Liaison > Puissance), réglage que le module retient ensuite par numéro de modèle.
python3 -I - "$WORK/firmware/hardware/targets.json" "$LEVEL" "$TARGET" <<'PY' || die "cible inconnue d'ExpressLRS $VERSION : $TARGET"
import json, sys
path, level = sys.argv[1], int(sys.argv[2])
vendor, band, model = sys.argv[3].split('.')
targets = json.load(open(path))
target = targets[vendor][band][model]
target.setdefault('overlay', {})['power_default'] = level
json.dump(targets, open(path, 'w'))
print('  cible : %s (%s, firmware %s)' % (target['product_name'], target['platform'], target['firmware'].replace('_RX', '_TX')))
PY

step "Image $TARGET en émetteur, ExpressLRS $VERSION, $REGION, $POWER mW par défaut"
PHRASE_OPTION=()
[ -z "$PHRASE" ] || PHRASE_OPTION=(--phrase "$PHRASE")
python3 -I "$WORK/firmware/flasher.pyz" --dir "$WORK/firmware" --target "$TARGET" --rx-as-tx internal $DOMAIN \
    ${PHRASE_OPTION[@]+"${PHRASE_OPTION[@]}"} --auto-wifi 60 --flash dir --out "$OUT" 2>&1 | grep -v "SyntaxWarning\|return inst" || true
# Un ESP8285 reçoit une image compressée (firmware.bin.gz), un ESP32 une image telle quelle (firmware.bin)
IMAGE="$OUT/firmware.bin.gz"
[ -f "$IMAGE" ] || IMAGE="$OUT/firmware.bin"
[ -f "$IMAGE" ] || die "l'outil d'ExpressLRS n'a pas produit d'image"

python3 -I - "$IMAGE" "$LEVEL" <<'PY'
import gzip, json, re, sys
image = open(sys.argv[1], 'rb').read()
if image[:2] == b'\x1f\x8b':
    image = gzip.decompress(image)
assert image[0] == 0xe9, "ce n'est pas une image de firmware"
assert b'ExpressLRS TX' in image and b'ExpressLRS RX' not in image, "ce n'est pas le firmware émetteur"
options = [json.loads(m.group(0)) for m in re.finditer(rb'\{[^{}]{20,}\}', image[-4096:])]
layout = next(o for o in options if 'serial_rx' in o)
config = next(o for o in options if 'wifi-on-interval' in o)
assert layout['power_default'] == int(sys.argv[2]), 'puissance par défaut non prise en compte'
print('  firmware émetteur, %d octets ; série sur les broches %d (réception) et %d (émission) ; WiFi après %d s sans trames'
      % (len(image), layout['serial_rx'], layout['serial_tx'], config['wifi-on-interval']))
print('  phrase de liaison : %s' % ('dans l\'image' if 'uid' in config else 'aucune, à saisir sur la radio'))
PY
ok "Image : ${IMAGE#$ROOT_DIR/}"
echo "À envoyer telle quelle au module par son WiFi (réseau « ExpressLRS RX », mot de passe « expresslrs »,"
echo "page http://10.0.0.1, onglet de mise à jour). La page signale une cible différente (récepteur vers émetteur) :"
echo "confirmer. Vérifier d'abord, en haut de cette page, que le module est bien celui de la cible ci-dessus."
