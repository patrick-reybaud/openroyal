#!/bin/bash
# Fonctions communes aux scripts de build et de flash (à sourcer, pas à exécuter).
# Compatible bash 3.2 (macOS).

# Microcontrôleur visé : f2618 (défaut, carte modifiée, chargeur OpenRoyal) ou f149 (carte d'origine, scripts/f149/)
MCU="${MCU:-f2618}"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FW_DIR="$ROOT_DIR/firmware/openroyal"
APP_DIR="$FW_DIR/app"
BACKUP_DIR="$ROOT_DIR/sauvegardes"
BMP_TOOL="$ROOT_DIR/tools/msp430_bmp.py"
DIN_TOOL="$ROOT_DIR/tools/openroyal_flash.py"
STORE_TOOL="$ROOT_DIR/tools/openroyal_store.py"
TOOLCHAIN_BIN="$ROOT_DIR/toolchain/msp430-gcc-9.3.1.11_macos/bin"

if [ -t 1 ]; then
    C_RED=$'\033[31m'; C_GRN=$'\033[32m'; C_YEL=$'\033[33m'; C_BLD=$'\033[1m'; C_RST=$'\033[0m'
else
    C_RED=''; C_GRN=''; C_YEL=''; C_BLD=''; C_RST=''
fi

step() { echo "${C_BLD}==> $*${C_RST}"; }
ok()   { echo "${C_GRN}$*${C_RST}"; }
warn() { echo "${C_YEL}ATTENTION : $*${C_RST}"; }
die()  { echo "${C_RED}ERREUR : $*${C_RST}" >&2; exit 1; }

lower() { echo "$1" | tr '[:upper:]' '[:lower:]'; }

check_toolchain() {
    [ -x "$TOOLCHAIN_BIN/msp430-elf-gcc" ] || die "compilateur MSP430 introuvable : $TOOLCHAIN_BIN/msp430-elf-gcc"
}

app_version() {
    sed -n 's/^#define APP_VERSION "\(.*\)".*/\1/p' "$APP_DIR/app.h"
}

# Début du programme de l'app, limite avec la zone des réglages et modèles : lu dans platform.h, rendu « 3E00 »
app_program_start() {
    sed -n 's/^#define PROGRAM_START *0x\([0-9A-Fa-f]*\)U.*/\1/p' "$APP_DIR/platform.h" | tr '[:lower:]' '[:upper:]'
}

# Plus basse adresse d'une image .hex, ramenée au début de son segment de 512 octets : « 3E00 »
image_start() {
    python3 -c 'import sys
low = min(int(l[3:7], 16) for l in open(sys.argv[1]) if l[:1] == ":" and l[7:9] == "00" and int(l[1:3], 16))
print("%04X" % (low & ~0x1FF))' "$1"
}

# Image .hex produite pour une cible de build, selon le microcontrôleur visé
hex_for() {
    local suffix=""
    [ "$MCU" = f149 ] && suffix="-f149"
    case "$1" in
        app)     echo "$FW_DIR/build/app$suffix/openroyal-app.hex" ;;
        app-wdt) echo "$FW_DIR/build/app$suffix-wdt/openroyal-app.hex" ;;
        diag)    if [ "$MCU" = f149 ]; then echo "$FW_DIR/build/stub/openroyal.hex"; else echo "$FW_DIR/build/f2618/openroyal.hex"; fi ;;
        boot)    echo "$FW_DIR/build/boot/openroyal-boot.hex" ;;
        *)       return 1 ;;
    esac
}

# Étiquette utilisée dans le nom des sauvegardes (« avant_<étiquette>.hex »)
label_for() {
    case "$1" in
        app)     echo "app_$(app_version)" ;;
        app-wdt) echo "app_$(app_version)_wdt" ;;
        diag)    echo "diag" ;;
        boot)    echo "chargeur" ;;
        tout)    echo "tout_$(app_version)" ;;
        *)       basename "$1" .hex ;;
    esac
}

# Chemin de sauvegarde libre : <dossier>/<nom>.hex, horodaté si le nom existe déjà
# (msp430_bmp.py refuse d'écraser une sauvegarde).
free_backup_path() {
    local base="$BACKUP_DIR/$1"
    if [ -e "$base.hex" ] || [ -e "$base.bin" ]; then
        base="${base}_$(date +%Y%m%d-%H%M%S)"
    fi
    echo "$base.hex"
}

# Options de sonde communes : --no-tpwr et --port <port>.
# Sans rien taper, la sonde fournit sa référence 3,3 V : câblage retenu, broche 1 non reliée à la radio
# (probe/README.md). C'est aussi le défaut de msp430_bmp.py lancé à la main. --no-tpwr : broche 1 reliée au 3,2 V
# de la radio. --tpwr reste accepté, sans effet.
# Remplit PROBE_ARGS (passé à msp430_bmp.py) et REST_ARGS (arguments restants).
PROBE_ARGS=()
REST_ARGS=()
parse_probe_args() {
    local tpwr=1
    PROBE_ARGS=(); REST_ARGS=()
    while [ $# -gt 0 ]; do
        case "$1" in
            --tpwr) tpwr=1 ;;
            --no-tpwr) tpwr=0 ;;
            --port) [ -n "${2:-}" ] || die "--port attend un port série"; PROBE_ARGS+=("--port" "$2"); shift ;;
            --port=*) PROBE_ARGS+=("--port" "${1#--port=}") ;;
            *) REST_ARGS+=("$1") ;;
        esac
        shift
    done
    if [ "$tpwr" = 1 ]; then PROBE_ARGS+=("--tpwr"); else PROBE_ARGS+=("--no-tpwr"); fi
}

bmp() {
    # "${PROBE_ARGS[@]}" vide déclenche « unbound variable » avec set -u en bash 3.2 : forme protégée
    python3 "$BMP_TOOL" ${PROBE_ARGS[@]+"${PROBE_ARGS[@]}"} "$@"
}

din() {
    python3 "$DIN_TOOL" "$@"
}

confirm() {
    local answer
    if [ "${ASSUME_YES:-0}" = 1 ]; then return 0; fi
    printf '%s [o/N] ' "$1"
    read -r answer
    case "$(lower "$answer")" in o|oui|y|yes) return 0 ;; *) return 1 ;; esac
}
