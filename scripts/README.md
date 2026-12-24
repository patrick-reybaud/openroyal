# Scripts de build et de flash — Royal evo 7

Ces scripts enveloppent les Makefile de `firmware/openroyal/`, l'outil de sonde `tools/msp430_bmp.py` et l'outil de
la prise multifonction `tools/openroyal_flash.py`. Ils se lancent depuis n'importe quel dossier, acceptent `--help`
et fonctionnent avec le bash 3.2 de macOS.

Ils visent la carte à **MSP430F2618** (chargeur OpenRoyal). Ceux de la carte d'origine, à MSP430F149 et chargeur
Multiplex, sont dans `scripts/f149/`.

## Prérequis

- compilateur TI MSP430 GCC dans `toolchain/msp430-gcc-9.3.1.11_macos/` (déjà présent) ;
- `make`, `python3`, `cc` (outils en ligne de commande Xcode) ;
- par la sonde : sonde Black Magic avec le pilote MSP430 **du 23/12/2026** (`probe/README.md`), radio allumée sur
  sa batterie ;
- par la prise multifonction : le cordon de `hardware/cordon_pc_din/` (pas encore fabriqué).

## Première programmation du MSP430F2618

La puce est vierge. Dans l'ordre :

```bash
./scripts/probe_update.sh        # 1. sonde seule sur l'USB : nouveau firmware de sonde (adresses de 20 bits)
./scripts/info.sh                # 2. sonde sur la radio allumée : doit annoncer « MSP430F26x (F26F) »
python3 tools/msp430_bmp.py selftest   # 3. essai d'écriture sur un segment vierge, remis à blanc
./scripts/flash.sh tout --memoires sauvegardes/avant_flash/avant_app_0.8.hex   # 4. tout, en une fois
```

L'étape 4 compile le chargeur et le firmware complet, reprend les réglages et modèles de la sauvegarde de
l'ancienne puce, écrit les trois zones et les relit. **Rien de cela n'a encore été fait sur la radio** : le pilote
de sonde sur 20 bits est écrit d'après la note SLAU320 de TI et compilé, pas essayé. S'arrêter à la première
étape qui ne donne pas le résultat attendu ; l'étape 3 est là pour que la première écriture se fasse sur un segment
sans importance.

Ensuite, à la mise en marche : voir « À contrôler au premier essai sur la radio » dans
`firmware/openroyal/app/README.md`.

## Compilation

```bash
./scripts/build.sh [app|app-wdt|diag|boot|all] [VARIABLE=valeur ...]
```

| Cible | Contenu | Image |
|---|---|---|
| `app` (défaut) | firmware complet | `firmware/openroyal/build/app/openroyal-app.hex` |
| `app-wdt` | firmware complet avec chien de garde | `firmware/openroyal/build/app-wdt/openroyal-app.hex` |
| `diag` | firmware de diagnostic | `firmware/openroyal/build/f2618/openroyal.hex` |
| `boot` | chargeur | `firmware/openroyal/build/boot/openroyal-boot.hex` |

Les `VARIABLE=valeur` sont passées à make : `./scripts/build.sh diag DIAG_TEXT=1 CRSF_ENABLE=1`.
Écran : `LCD=ls027` (défaut) ou `LCD=st7565` ; `LCD_ROTATE=1`, `LCD_LEFT=n`, `LCD_SPI_DIV=n`, `LCD_DMA=0`
(`firmware/openroyal/README.md`). Liaison vers le module : `HF_BAUD=400000`. `flash.sh` et `update.sh` acceptent
les mêmes variables. `MCU=f149` compile pour la carte d'origine (`build/app-f149/`, `build/stub/`).

## Flash par la sonde

```bash
./scripts/flash.sh [tout|boot|app|app-wdt|diag|memoires|image.hex] [--memoires F] [--erase-user] [--backup] [--no-build] [--yes]
```

La flash est partagée en trois zones (`firmware/openroyal/src/flashmap.h`) : chargeur 0xF000–0xFFFF, application
0x3100–0xEFFF et 0x10000–0x19FFF, réglages et modèles 0x1A000–0x1FFFF. Une cible ne remplace que ses zones.

| Cible | Écrit |
|---|---|
| `tout` | chargeur et firmware complet ; avec `--memoires`, les réglages et modèles aussi |
| `boot` | le chargeur |
| `app` (défaut), `app-wdt`, `diag` | l'application ; refusé si la puce n'a pas de chargeur |
| `memoires` | réglages et modèles, pris dans `--memoires` |
| `fichier.hex` | la zone où l'image tombe |

| Option | Effet |
|---|---|
| `--memoires F` | reprend les enregistrements OpenRoyal d'une sauvegarde `.hex` ou `.bin`, d'une radio à MSP430F149 ou à MSP430F2618, et **remplace** la zone des réglages et modèles |
| `--erase-user` | efface les réglages et modèles : l'app repart à vierge |
| `--backup` | sauvegarde d'abord la flash dans `sauvegardes/avant_flash/avant_<cible>.hex` |

Le script compile, lit la puce une fois, n'efface et ne réécrit que les segments qui changent, vérifie chacun, puis
relit et compare. La mémoire d'information (étalonnage d'usine de TI) n'est jamais touchée.

Référence de tension : sans rien taper, la sonde fournit elle-même 3,3 V à ses adaptateurs de niveau (broche 1 non
reliée à la radio). `--no-tpwr` si la broche 1 est reliée au 3,2 V de la radio. La sonde n'alimente **pas** la
radio, qui doit rester allumée sur sa batterie.

## Mise à jour par la prise multifonction

Une fois le chargeur dans la puce, la sonde n'est plus nécessaire :

```bash
./scripts/update.sh [app|diag|image.hex] [--port P] [--baud N] [--no-build] [--no-run]
```

Radio éteinte, brancher le cordon, puis mettre en marche : la LED reste allumée et l'écran éteint. Le script
compile, compare segment par segment, ne réécrit que ce qui change, vérifie, puis démarre l'application. Les
réglages et modèles ne sont pas touchés. Interrompue, la mise à jour se recommence : la radio reste dans le
chargeur tant qu'elle n'a pas d'application valable.

Le reste passe par l'outil lui-même :

```bash
python3 tools/openroyal_flash.py info                        # chargeur, horloge, application présente ou non
python3 tools/openroyal_flash.py store-read memoires.hex     # sauvegarde des réglages et modèles
python3 tools/openroyal_flash.py store-write memoires.hex    # leur écriture (remplace la zone)
python3 tools/openroyal_flash.py module                      # module HF sous tension, sans rien lui envoyer
python3 tools/openroyal_flash.py elrs firmware.bin           # programmation du module ExpressLRS (esptool requis)
```

Module ExpressLRS : `hardware/module_elrs_geprc/README.md`. Protocole : `firmware/openroyal/boot/README.md`.

## Réglages et modèles

```bash
python3 tools/openroyal_store.py list sauvegarde.hex               # ce qu'une sauvegarde contient
python3 tools/openroyal_store.py migrate sauvegarde.hex -o m.hex   # image de la zone du MSP430F2618
```

Les enregistrements ne dépendent pas de leur place en flash : ils passent d'une puce à l'autre sans conversion.

## Lecture et retour arrière

| Commande | Effet |
|---|---|
| `./scripts/info.sh` | identifie la sonde et le MSP430, sans s'attacher |
| `./scripts/dump.sh [nom]` | sauvegarde dans `sauvegardes/dumps/<nom>.hex` (défaut `dump_<date>`) |
| `./scripts/verify.sh [app\|diag\|boot\|fichier.hex]` | compare la flash à une image ou à une sauvegarde |
| `./scripts/restore.sh sauvegardes/xxx.hex` | sauvegarde l'état actuel, puis réécrit la flash à l'identique |

Une sauvegarde ne se restaure que dans la puce dont elle vient : celles de `sauvegardes/` au 23/12/2026 sont celles
du MSP430F149 (`sauvegardes/README.md`). Toutes ces commandes acceptent `--no-tpwr` et `--port`.

## Mémoires de démonstration

```bash
./scripts/demo.sh            # sur le PC seulement : image pour une radio vierge, compte rendu, écrans
./scripts/demo.sh --flash    # lit la radio, ajoute les modèles à son contenu, écrit la zone 0x1A000-0x1FFFF
```

Reprend les modèles de `sauvegardes/origine_v1.40/evo7_v1.40_reglages.bin` (firmware Multiplex 1.40), les convertit
pour OpenRoyal et ajoute deux multirotors neufs, Pavo20 et Quad250. L'image est écrite avec le code de stockage du
firmware, relue comme à la mise en marche, et l'écran d'état de chaque modèle est dessiné dans
`firmware/openroyal/build/demo/ecrans/`. Le compte rendu dit ce qui est repris et ce qui ne l'est pas.

`--flash` sauvegarde d'abord la radio, garde ses réglages, son étalonnage et ses modèles, range les modèles de
démonstration dans des mémoires libres et ne réécrit que la zone des réglages et modèles. Un modèle déjà présent
sous le même nom est laissé tel quel.

Repris : nom, modèle de base, mode de pilotage, phases, trims, expo, D/R, courses, temporisations, valeurs fixes,
Combi-Switch, différentiel, mixages utilisés par les servos, source et courbe des 7 servos. Non repris : les
listes d'attribution (quel organe commande quoi), Mixer A/B, gyro, chronomètres. Avant tout essai : hélice
démontée, chaque voie contrôlée au moniteur de servos.

## Tests sur PC

```bash
./scripts/test.sh [unit|sim|sim-origine|sim-f149|preview|bench [memoires.hex]|boot|complet|sonde|all]
```

| Cible | Contenu |
|---|---|
| `unit` | CRSF, chaîne de commande, dessin (bandes de 6 et de 30 lignes), pilote de l'écran LS027 |
| `sim` | firmware complet compilé pour le PC : scénarios, coupures d'alimentation, 100 000 actions au hasard ; écrans dans `build/app/ecrans/` |
| `sim-origine`, `sim-f149` | le même avec l'écran d'origine ; dans la configuration de la carte d'origine |
| `bench` | banc de mesure : le binaire de la radio dans le simulateur du microcontrôleur, à cycles comptés ; `build/bench/mesures.txt` |
| `complet` | l'image complète de la radio dans le simulateur : chargeur, mise en marche, HF, arrêt, veille, réveil |
| `boot` | le chargeur dans le simulateur, face à l'outil de mise à jour (une minute) |
| `sonde` | `msp430_bmp.py` face à une fausse sonde et un MSP430F2618 simulé |
| `all` (défaut) | tout sauf `preview` et `bench` |

Ces tests exécutent les vrais binaires et les vrais outils, mais contre un microcontrôleur et une sonde simulés
d'après les notices : ils ne remplacent pas l'essai sur la radio.

## Captures d'écran

```bash
./scripts/screens.sh [--open]
```

Joue les scénarios du simulateur et écrit chaque écran dans `firmware/openroyal/build/app/ecrans/NN_nom.png`, plus des
planches de relecture `planche_N.png`. Le simulateur compile le même code de dessin que la radio : les images sont au
point près ce que la radio affiche.

## Nettoyage

```bash
./scripts/clean.sh [app|app-wdt|diag|boot|host|all]
```

Supprime les dossiers de `firmware/openroyal/build/` concernés. Ne touche jamais à `sauvegardes/`.

## Carte d'origine (MSP430F149)

```bash
./scripts/build.sh app MCU=f149
./scripts/f149/flash.sh [app|app-wdt|diag|image.hex] [--erase-user] [--backup] [--range R]
./scripts/f149/demo.sh [--flash]
```

Le programme va de 0x3E00 à 0xFFFD ; le chargeur Multiplex (0x1000–0x11FF) et le vecteur de reset restent intacts ;
réglages et modèles en 0x1200–0x3DFF. `dump.sh`, `verify.sh`, `restore.sh` et `info.sh` reconnaissent la puce.

## En cas de « fuse is blown »

Le fusible JTAG ne se grille qu'avec environ 6,5 V sur TDI : un flash ne peut pas le griller.
Ce message vient presque toujours de l'alimentation ou du câblage :

1. couper complètement la radio (batterie retirée) et débrancher la sonde ;
2. rallumer la radio sur batterie, rebrancher la sonde, relancer `./scripts/info.sh` ;
3. vérifier les fils et la masse, essayer aussi avec `--no-tpwr` (broche 1 reliée au 3,2 V de la radio).

Si le message persiste, s'arrêter et ne rien flasher.
