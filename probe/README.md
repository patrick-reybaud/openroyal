# Sonde JTAG MSP430 : Black Magic

Le support MSP430 est ajouté à une copie locale du projet Black Magic Debug
(https://github.com/blackmagic-debug/blackmagic), sur une branche à part :

- dépôt : la copie locale, hors de ce dépôt, branche `feature/msp430-jtag` (modifications non validées dans git) ;
- fichiers : `src/target/msp430.c`, `src/target/msp430.h`, commandes ajoutées dans `src/command.c`, option de cible `msp430` (`meson_options.txt`, `src/target/meson.build`) ;
- binaires compilés : `build-native-msp430/blackmagic_native_firmware.bin` (Black Magic Probe d'origine, la sonde retenue) et `build-stlinkv3-msp430/blackmagic_stlinkv3_firmware.bin`. Le dossier `build-stlinkv3` n'a pas été touché.

## MSP430F2618 : pilote étendu le 23/12/2026, pas encore essayé

Le pilote d'origine ne parlait qu'aux puces à processeur 16 bits (MSP430F149). Le MSP430F2618 a le processeur
étendu : son registre d'adresse JTAG fait 20 bits. D'après la note SLAU320 de TI et son code de référence
(Replicator430X), deux choses changent, et elles seules :

- toute adresse se charge par un décalage de 20 bits, poids fort en premier (« un décalage de 16 bits ne remet pas
  à zéro les quatre bits de poids fort ») ;
- le compteur de programme se charge par `MOVA #adresse, PC` au lieu de `MOV`.

Le pilote reconnaît la puce à son identifiant (0xF26F, commun aux F241x et F261x), l'annonce `MSP430F26x (F26F)`
et déclare la carte mémoire du F2618 : RAM en 0x1100, flash de 0x3100 à 0x1FFFF, dont un premier segment de 256
octets. Avant d'avoir lu l'identifiant, il décale toujours 20 bits, ce qui ne gêne pas une puce 16 bits. La
mémoire d'information reste interdite d'écriture.

| | |
|---|---|
| Binaires du 23/12/2026 | `probe/backup/bmp_native_app_msp430x_20261223.bin` (120 684 octets, 98 % de la flash de la sonde), `bmp_stlinkv3_app_msp430x_20261223.bin` |
| Source correspondante | copie dans `probe/backup/msp430_pilote_f149_f2618_20261223.c` |
| Version précédente (F149 seul) | `probe/backup/bmp_native_app_msp430_f149_avant_20261223.bin`, `msp430_pilote_f149_avant_20261223.c` |
| Mise à jour de la sonde | `./scripts/probe_update.sh` (sonde seule sur l'USB) |

**Ce pilote compile ; il n'a parlé à aucun MSP430F2618.** L'outil `tools/msp430_bmp.py`, lui, est essayé contre une
fausse sonde (`tools/test_msp430_bmp.py`), ce qui ne dit rien du dialogue JTAG. L'ordre de `scripts/README.md`
(« Première programmation ») est fait pour qu'un défaut se voie avant toute écriture utile : identification, puis
`selftest` sur un segment vierge. Un ancien firmware de sonde lit bien l'identifiant du F2618 mais l'adresserait
sur 16 bits : l'outil le reconnaît à ce qu'il ne nomme pas la puce, et refuse.

Points à surveiller au premier essai : la lecture rapide de la flash au-dessus de 64 Ko, et le nombre d'impulsions
d'écriture (35, que TI donne pour toute la famille ; la puce en demande 30).

## MSP430F149 : état au 22/11/2026

**Chargé dans la sonde et validé sur la radio** : dump complet lu deux fois à l'identique, essai d'écriture,
flashages des versions 0.2 à 0.8.

| Essai (sonde seule) | Résultat |
|---|---|
| Version affichée | `v2.0.0-318-gdfb01732-dirty`, commandes `msp430_scan` et `msp430_tclk` présentes |
| `msp430_scan` sans cible | réponse en 80 ms : « No MSP430 found: JTAG ID read as 0x00 » (attendu) |
| `msp430_tclk` | 350 000 impulsions en 0,998 s, quatre fois de suite : **fréquence moyenne 350,7 kHz**, dans la plage 257–476 kHz |

La mesure de durée valide la base de temps du pilote. Elle ne montre pas la régularité des impulsions.

Le pilote suit la note TI SLAU320 (famille 1xx/2xx/4xx, identifiant JTAG 0x89).

## Ce que fait le pilote

| Commande `monitor` | Effet |
|---|---|
| `msp430_scan` | cherche un MSP430 sur les 4 fils JTAG, vérifie le fusible, lit l'identifiant de la puce, puis la laisse redémarrer |
| `msp430_tclk` | **sans cible branchée** : sort pendant 1 s, sur TDI, l'horloge qui cadence la programmation de la flash |

Une fois la cible attachée : lecture de toute la mémoire, écriture en RAM, effacement par segment et écriture de la flash principale (0x1100–0xFFFF sur le F149, 0x3100–0x1FFFF sur le F2618).
Volontairement absents : effacement général, écriture de la mémoire d'information (0x1000–0x10FF), grillage du fusible, lecture des registres, points d'arrêt.

## Reconstruire

```
cd blackmagic        # la copie locale du projet Black Magic Debug
git checkout feature/msp430-jtag
meson setup build-stlinkv3-msp430 --cross-file=cross-file/stlinkv3.ini -Dtargets=cortexm,stm,msp430
ninja -C build-stlinkv3-msp430
```
La compilation actuelle contient toutes vos cibles habituelles plus `msp430`.

## Charger le firmware dans la sonde

La sonde contient le bootloader Black Magic ; le firmware applicatif se charge par DFU à l'adresse 0x08020000 :
```
dfu-util -d 1d50:6018 -e          # bascule en mode bootloader (la sonde devient 1d50:6017)
dfu-util -d 1d50:6017 -a 0 -s 0x08020000:leave -D build-stlinkv3-msp430/blackmagic_stlinkv3_firmware.bin
```
Retour au firmware précédent : même commande avec `probe/backup/bmp_stlinkv3_app_before.bin`
(relu dans la sonde avant la mise à jour, identique à `build-stlinkv3/blackmagic_stlinkv3_firmware.bin`).

## Sonde retenue : Black Magic Probe d'origine (V2.1c)

Choisie le 21/11/2026 à la place du ST-Link V3 MINI : son connecteur porte le JTAG complet, TDI compris.

**Firmware** : `build-native-msp430/blackmagic_native_firmware.bin` dans le dépôt Black Magic (120 Ko).
**Chargé le 22/11/2026** dans la sonde n° 7BB06FBB (matériel version 3, auparavant en firmware 1.6.1) et essayé sans cible :
la sonde s'annonce en `v2.0.0-318-gdfb01732-dirty`, `msp430_scan` répond « No MSP430 found » en 80 ms, la tension de
référence passe de 0,0 V à 3,3 V avec `tpwr enable`, et `msp430_tclk` envoie 350 000 impulsions en 0,99 s (353 kHz,
dans la plage 257–476 kHz). Pas encore essayé sur un vrai MSP430.

Le chargeur de démarrage de cette sonde refuse la relecture : **l'ancien firmware 1.6.1 n'a pas pu être sauvegardé**.
Pour revenir à un firmware standard, charger de la même façon une version officielle ou une compilation `native`
sans l'option msp430. Cibles incluses : cortexm, lpc, nrf, nxp, sam, stm, ti et msp430. Les familles
Renesas et RP du firmware standard ont été retirées pour tenir dans les 120 Ko de la sonde.

```
# chargement (application à 0x08002000)
dfu-util -d 1d50:6018 -e
dfu-util -d 1d50:6017 -a 0 -s 0x08002000:leave -D build-native-msp430/blackmagic_native_firmware.bin
```

**Câblage**, connecteur JTAG 2 × 5 au pas de 1,27 mm (numérotation ARM standard, broche 1 repérée par un triangle) :

| Signal | MSP430F149 ou F2618 (broche, les mêmes) | Connecteur JTAG de la sonde |
|---|---|---|
| TMS | 56 | 2 |
| TCK | 57 | 4 |
| TDO | 54 | 6 |
| TDI | 55 | 8 |
| Masse | 62 / 63 | 3 (ou 5, 9) |
| RST/NMI | 58 | ne pas relier (10) |
| Référence de tension | – | 1 : ne pas relier (la sonde fournit sa référence, c'est le défaut de l'outil et des scripts) |

Les adaptateurs de niveau de cette sonde sont alimentés par la broche 1. Deux façons de faire, **jamais les deux à la fois** :
- broche 1 non reliée : la sonde fournit elle-même 3,3 V à ses adaptateurs (retenu, la radio est à 3,2 V). C'est le
  **défaut** de `tools/msp430_bmp.py` et de tous les scripts de `scripts/`, sans option à taper ;
- broche 1 reliée au 3,2 V du microcontrôleur : ajouter `--no-tpwr`.

Exemple : `python3 tools/msp430_bmp.py info`. La ligne « Target voltage » doit alors afficher environ 3,3 V.
L'ancienne option `--tpwr` est toujours acceptée, sans effet.

**Piège rencontré le 22/11/2026** : radio branchée, la commande standard `tpwr enable` de la sonde est annulée sans
erreur dès qu'elle voit plus de 0,5 V sur la broche 1 (retour de la radio par les adaptateurs de niveau). La sonde
travaillait alors à 1,8 V. L'outil utilise donc une commande ajoutée au firmware, `msp430_vref enable`, qui
force l'alimentation, et l'outil refuse de lire ou d'écrire sous 3,0 V.

**Fausse mesure « 1.8V » (22/11/2026)** : `./scripts/demo.sh --flash` s'arrêtait sur « tension de référence 1.8 V »
à la seconde connexion, alors que la lecture juste avant passait à 3,3 V. Cause probable, lue dans le firmware de
la sonde et non mesurée : quand la sonde fournit sa référence, elle surveille sa propre alimentation toutes les
10 ms avec le même convertisseur que la mesure de tension (`sys_tick_handler`, `timing_stm32.c`). Pendant la
milliseconde qui sépare le lancement de cette surveillance de sa lecture, `platform_target_voltage_sense()` trouve
l'indicateur de fin de conversion déjà levé et rend la référence interne de 1,2 V, affichée entre 1,6 et 1,9 V : une
mesure sur dix environ. `tools/msp430_bmp.py` refait donc la mesure jusqu'à 8 fois avant de renoncer.
Correction de fond possible dans le firmware de la sonde, non faite : effacer l'indicateur de fin de conversion
avant de lancer la mesure, interruptions masquées.

**Essai d'écriture** : `python3 tools/msp430_bmp.py selftest` écrit un motif dans un segment vierge (0x1200),
le vérifie, l'efface et contrôle que toute la mémoire est revenue à l'identique. Réussi sur la radio le 22/11/2026 :
c'est la première écriture réelle faite avec ce pilote.

## Câblage de l'ancienne sonde (ST-Link V3 MINI sur carte adaptatrice)

La sonde est un ST-Link V3 MINI monté sur la carte adaptatrice FL3-STM_HM2. Son connecteur 2 × 5 (« B06 ») ne sort
que les signaux SWD et la liaison série : **TDI n'y est pas routé**. Le firmware de la sonde recopie donc TDI sur sa
sortie série pendant qu'il parle à un MSP430 (modification du 21/11/2026, `msp430_tdi()` dans `src/target/msp430.c`).

| Signal MSP430 | MSP430F149 (broche) | Connecteur B06 de la carte adaptatrice | Nom du signal sur la carte |
|---|---|---|---|
| TMS | 56 | 3 | SWD-IO |
| TCK | 57 | 5 | SWD-CLK |
| TDO | 54 | 7 | SWO |
| TDI | 55 | 8 | UART-RX (sortie série de la sonde) |
| Masse | 62 / 63 | 1 ou 2 | GND |
| RST/NMI | 58 | ne pas relier | RST (porte un condensateur et un bouton, inutile ici) |
| – | – | 6 : ne pas relier | UART-TX (entrée série de la sonde) |

Les noms « UART-RX » et « UART-TX » de la carte sont ceux de la cible : UART-RX est bien une **sortie** de la sonde
(T_VCP_RX dans la notice ST UM2502, pastille 15 du module).

Contrôle sans oscilloscope, sonde seule : `python3 tools/msp430_bmp.py tclk 20` émet l'horloge sur TDI pendant 20 s.
Un voltmètre en continu doit lire environ 1,6 V sur la broche 8 pendant l'essai, et 3,3 V le reste du temps.

Autres accès à TDI, sans passer par la recopie : la pastille 28 du bord du module (patte 5 de J2 sur la carte
adaptatrice, non routée) ou la broche 10 du connecteur STDC14 du module.

La tension de la cible n'est pas routée non plus : la ligne « Target voltage » affichée par la sonde n'a pas de sens ici.

- La radio est alimentée par **sa propre batterie** ; la sonde ne l'alimente pas.
- Mesurez d'abord la tension du MSP430 (broche 1). Elle doit être proche de 3,3 V : les sorties de la sonde sont en 3,3 V et le MSP430 n'accepte pas plus que sa tension d'alimentation + 0,3 V. Si elle est nettement plus basse (3,0 V ou moins), ajoutez 330 Ω en série sur TMS, TCK et TDI, ou utilisez un adaptateur de niveau.
- Fils courts (moins de 15 cm), masse reliée en premier.

## Marche à suivre

Les commandes passent par `tools/msp430_bmp.py` (aucun GDB nécessaire). Le port de la sonde est détecté automatiquement, sinon `--port /dev/cu.usbmodemXXXX1`.

1. **Sans la radio** : `python3 tools/msp430_bmp.py tclk`. Fait : fréquence moyenne 350,7 kHz. Reste à regarder la forme du signal sur TDI à l'oscilloscope (impulsions régulières, sans trous) avant la première écriture en flash.
2. Radio branchée : `python3 tools/msp430_bmp.py info`. Résultats possibles :
   - `MSP430F26x (F26F)` : MSP430F2618, tout va bien ; `MSP430F14x (F149)` : carte d'origine, tout va bien ;
   - « un MSP430 qu'elle ne sait pas adresser » : sonde à mettre à jour, `./scripts/probe_update.sh` (un firmware de sonde
     d'avant le 23/12/2026 lit `MSP430 (FFFF)` sur un MSP430F2618) ;
   - identifiant lu `0xff` ou `0x00` : câblage ou tension ;
   - « fuse is blown » : le JTAG est verrouillé, on s'arrête là et on en reparle.
3. Sauvegarde : `python3 tools/msp430_bmp.py dump sauvegardes/evo7_v140_a.hex`, puis une seconde fois vers `..._b.hex`.
   Chaque dump lit déjà la mémoire deux fois et refuse d'écrire le fichier si les lectures diffèrent. Les deux empreintes SHA-256 affichées doivent être identiques.
   Copiez ces fichiers ailleurs que sur ce Mac.
4. **Arrêt ici** : le dump doit être analysé (zone 0x1100–0x11FF, vecteur de reset, firmware 1.40) avant tout flashage. C'est lui qui dira comment le firmware maison doit être lié.
5. Flashage, plus tard : `python3 tools/msp430_bmp.py flash image.hex --backup <sauvegarde de l'état actuel>` (fait par `./scripts/flash.sh`).
   L'outil refuse d'écrire si la sauvegarde ne correspond pas octet pour octet à la puce, ne touche qu'à la plage 0x3E00–0xFFFD par défaut, et vérifie chaque segment après écriture.
6. Retour arrière : `./scripts/restore.sh sauvegardes/origine_v1.40/evo7_v1.40_reglages.hex` (index : `sauvegardes/README.md`).

L'outil a été essayé contre une sonde simulée (dump, flashage partiel, refus d'une mauvaise sauvegarde, restauration) ; pas encore contre la vraie.

Pendant qu'une cible est attachée, le MSP430 est arrêté et toutes ses broches sont en entrée : la radio est inerte. Elle redémarre quand l'outil se détache.
