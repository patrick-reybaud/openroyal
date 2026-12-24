#!/bin/bash
# Tests sur PC, sans radio
# Usage: ./scripts/test.sh [unit|sim|sim-origine|sim-f149|preview|bench [sauvegarde.hex]|boot|complet|sonde|all]

set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

show_help() {
    echo "Usage: $0 [unit|sim|sim-origine|sim-f149|preview|bench [memoires.hex]|boot|complet|sonde|all]"
    echo ""
    echo "  unit    : tests CRSF, chaîne de commande, relevé des touches, tension de l'accu, dessin (bandes de 6 et"
    echo "            de 30 lignes) et pilote de l'écran LS027"
    echo "  sim     : simulateur du firmware complet, écrans du LS027 (400 x 240) dans build/app/ecrans/ (make sim)"
    echo "  sim-origine : le même avec le dessin de l'écran d'origine, écrans dans build/app/ecrans_st7565/"
    echo "  sim-f149    : le même dans la configuration de la carte d'origine (17 mémoires, bandes de 6 lignes)"
    echo "  preview : aperçu de l'écran de diagnostic, build/host/diag_*.png (make preview)"
    echo "  bench   : banc de mesure : le firmware de la radio dans un simulateur du MSP430F2618 à cycles comptés ;"
    echo "            durées de dessin, d'envoi, de calcul, et temps entre un appui de touche et l'image complète."
    echo "            Avec une image de réglages et modèles (.hex, tools/openroyal_store.py migrate), ils sont utilisés."
    echo "            Résultat dans build/bench/mesures.txt, écrans dans build/bench/ecrans/ (make bench)"
    echo "  boot    : le chargeur dans le simulateur, face à l'outil de mise à jour par la prise (une minute)"
    echo "  complet : l'image complète de la radio dans le simulateur : chargeur, mise en marche, HF, arrêt, veille, réveil"
    echo "  sonde   : l'outil de la sonde JTAG face à une fausse sonde et un MSP430F2618 simulé"
    echo "  all     : tout sauf preview et bench (défaut)"
    echo ""
    echo "Ce que ces tests ne remplacent pas : l'essai sur la radio. Le simulateur du microcontrôleur est écrit d'après"
    echo "les notices de TI ; ce que la notice ne dit pas, ou que j'ai mal lu, ne se verra que sur le matériel."
}

MEMOIRES="$FW_DIR/build/memoires/memoires_f2618.hex"

run_boot()    { step "Chargeur et mise à jour par la prise, dans le simulateur"; make -C "$FW_DIR" test-boot; }
run_complet() { step "Image complète de la radio dans le simulateur"
                if [ -f "$MEMOIRES" ]; then make -C "$FW_DIR" test-complet MEMOIRES="$MEMOIRES"; else make -C "$FW_DIR" test-complet; fi; }
run_sonde()   { step "Outil de la sonde JTAG face à une fausse sonde"
                make -C "$FW_DIR/boot" >/dev/null; make -C "$APP_DIR" >/dev/null
                local store="$MEMOIRES"
                if [ ! -f "$store" ]; then
                    # À défaut de mémoires portées d'une sauvegarde, celles de démonstration
                    make -C "$APP_DIR" demo >/dev/null; store="$FW_DIR/build/demo/openroyal-demo.hex"
                fi
                python3 "$ROOT_DIR/tools/test_msp430_bmp.py" "$(hex_for boot)" "$(hex_for app)" "$store"; }

TARGET=$(lower "${1:-all}")
case "$TARGET" in
    -h|--help) show_help ;;
    unit)    step "Tests unitaires"; make -C "$FW_DIR" test ;;
    sim)     step "Simulation du firmware complet"; make -C "$APP_DIR" sim ;;
    preview) step "Aperçu de l'écran de diagnostic"; make -C "$FW_DIR" preview ;;
    bench)   step "Banc de mesure"
             if [ -n "${2:-}" ]; then
                 [ -f "$2" ] || die "image introuvable : $2"
                 make -C "$APP_DIR" bench DATA="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
             else
                 make -C "$APP_DIR" bench
             fi ;;
    sim-origine) step "Simulation du firmware complet, écran d'origine"; make -C "$APP_DIR" sim LCD=st7565 ;;
    sim-f149)    step "Simulation du firmware complet, carte d'origine"; make -C "$APP_DIR" sim MCU=f149 ;;
    boot)    run_boot ;;
    complet) run_complet ;;
    sonde)   run_sonde ;;
    all)     step "Tests unitaires"; make -C "$FW_DIR" test
             step "Simulation du firmware complet"; make -C "$APP_DIR" sim
             step "Simulation du firmware complet, écran d'origine"; make -C "$APP_DIR" sim LCD=st7565
             step "Simulation du firmware complet, carte d'origine"; make -C "$APP_DIR" sim MCU=f149
             run_sonde
             run_complet
             run_boot
             ok "Tous les tests sont passés" ;;
    *) echo "Cible inconnue : $TARGET"; echo ""; show_help; exit 1 ;;
esac
