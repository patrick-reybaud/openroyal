#!/bin/sh
# Régénère entièrement le projet KiCad du module ELRS : schéma, ERC, netlist, carte placée,
# routage Freerouting, plans de masse, DRC, plans PDF, plans d'implantation HTML et dossier de fabrication JLCPCB.
# usage : tools/build_module_elrs.sh              tout régénérer (le routage Freerouting change à chaque fois)
#         tools/build_module_elrs.sh --marquage   refaire seulement le marquage (logo, date) de la carte existante,
#                                                 puis DRC, plans (PDF et HTML) et dossier JLCPCB ; placement et routage conservés
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/hardware/module_elrs_geprc"
N=module_elrs_geprc
KPY="/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3"
FREEROUTING="/Applications/freerouting.app/Contents/MacOS/freerouting"

mkdir -p "$DIR/build"
cd "$DIR"

if [ "$1" = "--marquage" ]; then
echo "== marquage seul (placement et routage conservés)"
"$KPY" "$ROOT/tools/gen_module_elrs.py" marquage 2>&1 | grep -v wxApp
else
echo "== schéma"
python3 "$ROOT/tools/gen_module_elrs.py" sch
kicad-cli sch erc --severity-all --format report -o build/erc.rpt $N.kicad_sch 2>/dev/null | head -1
kicad-cli sch export netlist --format kicadsexpr -o build/$N.net $N.kicad_sch >/dev/null 2>&1
kicad-cli sch export pdf -o $N.pdf $N.kicad_sch >/dev/null 2>&1

echo "== carte placée"
"$KPY" "$ROOT/tools/gen_module_elrs.py" pcb 2>&1 | grep -v wxApp

echo "== routage (Freerouting, sans interface, sans télémétrie)"
# Freerouting ne donne pas deux fois le même tracé et peut manquer une liaison dans un passage étroit : trois essais au plus
for essai in 1 2 3; do
    rm -f build/$N.ses
    "$FREEROUTING" -de "$DIR/build/$N.dsn" -do "$DIR/build/$N.ses" -mp 30 -mt 1 -da \
        --gui.enabled=false --api_server.enabled=false >build/freerouting.log 2>&1
    grep -o "Auto-routing stage completed.*final score: [0-9.]* ([^)]*)" build/freerouting.log | sed 's/started with.*final score/score/'
    grep -q "could not be routed" build/freerouting.log || break
    echo "essai $essai : routage incomplet"
done
if grep -q "could not be routed" build/freerouting.log; then
    grep -A8 "could not be routed" build/freerouting.log
    echo "ARRÊT : Freerouting n'a pas tout routé en trois essais (revoir le placement dans gen_module_elrs_pcb.py)"
    exit 1
fi

echo "== reprise du routage, vias et plans de masse"
"$KPY" "$ROOT/tools/gen_module_elrs.py" ses 2>&1 | grep -v wxApp
fi

echo "== DRC"
kicad-cli pcb drc --schematic-parity --severity-all --format report -o build/drc.rpt $N.kicad_pcb 2>/dev/null | tail -4

echo "== plans"
kicad-cli pcb export pdf --layers F.Cu,F.SilkS,Edge.Cuts --mode-single -o ${N}_pcb_dessus.pdf $N.kicad_pcb >/dev/null 2>&1
kicad-cli pcb export pdf --layers B.Cu,B.SilkS,Edge.Cuts --mirror --mode-single -o ${N}_pcb_dessous.pdf $N.kicad_pcb >/dev/null 2>&1
kicad-cli pcb render --side top --width 1600 --height 1050 --background opaque -o ${N}_3d_dessus.png $N.kicad_pcb >/dev/null 2>&1 || true
kicad-cli pcb render --side bottom --width 1600 --height 1050 --background opaque -o ${N}_3d_dessous.png $N.kicad_pcb >/dev/null 2>&1 || true

echo "== plans d'implantation (plans/index.html)"
mkdir -p plans
kicad-cli pcb render --side bottom --perspective --rotate '-38,0,-22' --zoom 0.8 --width 1600 --height 1050 --background opaque \
    -o plans/pcb_3d_perspective.png $N.kicad_pcb >/dev/null 2>&1 || true
"$KPY" "$ROOT/tools/gen_module_elrs.py" plans 2>&1 | grep -v wxApp

echo "== dossier JLCPCB"
rm -rf jlcpcb
mkdir -p jlcpcb/gerbers
kicad-cli pcb export gerbers -o jlcpcb/gerbers/ --no-x2 --subtract-soldermask \
    --layers F.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts $N.kicad_pcb >/dev/null 2>&1
kicad-cli pcb export drill -o jlcpcb/gerbers/ --format excellon --drill-origin absolute --excellon-units mm \
    --excellon-zeros-format decimal --excellon-separate-th $N.kicad_pcb >/dev/null 2>&1
rm -f jlcpcb/gerbers/*.gbrjob
(cd jlcpcb/gerbers && zip -q -X ../${N}_gerbers.zip *)
"$KPY" "$ROOT/tools/gen_module_elrs.py" jlc 2>&1 | grep -v wxApp
ls jlcpcb

rm -f "$DIR/~$N.kicad_pro.lck" "$DIR"/*.kicad_prl "$DIR"/fp-info-cache
echo "terminé : $DIR"
