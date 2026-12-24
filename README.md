# OpenRoyal — firmware pour la Multiplex Royal evo 7

OpenRoyal remplace le firmware d'une radiocommande Multiplex Royal evo 7 (carte 4040370) par un firmware écrit de
zéro, qui pilote un module 2,4 GHz actuel (ExpressLRS, protocole CRSF) et affiche la télémétrie à l'écran. Il
reprend la logique d'utilisation de la ROYALpro (six menus appelés chacun par une touche, écrans d'état, mixages,
phases de vol, mémoires de modèles) sans rien reprendre de Multiplex : police, textes, pictogrammes, tables de
menus et format de données sont propres au projet.

La radio de travail a été modifiée : écran Sharp LS027B7DH01 (15/12/2026), puis microcontrôleur **MSP430F2618** à la
place du MSP430F149 d'origine et module ExpressLRS dans la baie HF (23/12/2026). La marche à suivre pour la
première programmation d'un MSP430F2618 vierge est dans `scripts/README.md`. Les sources se compilent toujours
pour la carte d'origine (`MCU=f149`).

**État au 24/12/2026 : version 0.19, en cours de mise au point sur une seule radio.** Une grande partie n'est
vérifiée que par simulation sur PC ; chaque README dit ce qui a été vu sur la radio et ce qui ne l'a pas été. La
liaison avec un récepteur n'est pas encore validée, et rien n'a volé avec ce firmware.

Présentation et photos : <https://electro-crea.com/projets/openroyal/>

> **Avertissement.** Une radiocommande pilote des engins qui peuvent blesser. Ce firmware est expérimental et fourni
> sans aucune garantie. L'installer demande d'ouvrir la radio et de la programmer par une sonde JTAG ; le firmware
> d'origine est remplacé. Projet personnel, sans lien avec MULTIPLEX Modellsport : « Multiplex », « ROYAL evo » et
> « ROYALpro » sont des marques de leur propriétaire.

## Par où commencer

| Document | Contenu |
|---|---|
| `spec/FIRMWARE_SPEC.md` | spécification du firmware maison (exigences numérotées, plan de validation, questions ouvertes) |
| `spec/FEATURES_ROYALPRO.md` | fonctions de la ROYALpro 12 V3.56, décision de portage et état de chacune, lots de réalisation |
| `analysis/HARDWARE_MAP.md` | broche par broche : rôle et niveau de confiance |
| `analysis/CONTINUITY_CHECKLIST.md` | contrôles à faire sur la carte, avec colonne « Relevé » |
| `analysis/FIRMWARE_NOTES.md` | fonctionnement du firmware d'origine, revue des hypothèses (hors du dépôt public) |
| `analysis/UI_NOTES.md` | interface de la ROYALpro 3.56 : polices, textes, format des menus ; extraction dans `analysis/ui_356/` (hors du dépôt public) |
| `hardware/royal_evo7/` | schéma reconstitué : projet KiCad + `royal_evo7.pdf` ; `brochage-msp430-evo7.html` : brochage du microcontrôleur et branchement de la sonde sur les pastilles de test |
| `hardware/module_elrs_geprc/README.md` | module HF de remplacement : GEPRC Nano ExpressLRS 2.4G PA100 + alimentation 5 V sur les connecteurs de la baie (projet KiCad v0.3 : connecteurs aux cotes relevées le 06/12/2026, carte rabotée à 64,5 × 23,5 mm, dossier de fabrication JLCPCB ; jamais fabriqué) |
| `probe/README.md` | sonde JTAG : Black Magic avec pilote MSP430 (F149 et F2618), câblage, marche à suivre |
| `firmware/openroyal/README.md` | les trois programmes, les deux microcontrôleurs, ce que le MSP430F2618 apporte à l'affichage, firmware de diagnostic, simulateur du microcontrôleur |
| `firmware/openroyal/boot/README.md` | chargeur du MSP430F2618 : partage de la flash, mise à jour par la prise multifonction, passerelle vers le module HF |
| `hardware/ecran_ls027b7dh01/README.md` | remplacement de l'écran par un Sharp LS027B7DH01 (2,7", 400 × 240) : adaptateur, plans, fabrication ; **monté le 15/12/2026** |
| `hardware/cordon_pc_din/README.md` | cordon PC pour la prise multifonction (USB-série, 3 fils) : brochage de la prise, schéma, contrôles avant branchement ; **jamais fabriqué** |
| `firmware/openroyal/app/README.md` | firmware complet voilure fixe : menus, mémoires, liaison ; ce qu'il faut contrôler au premier essai du MSP430F2618 |
| `scripts/README.md` | compilation, première programmation, mises à jour, sauvegardes, tests |

## Arborescence

Les lignes marquées ✗ existent sur le poste de travail mais ne sont pas dans le dépôt public : voir « Ce qui n'est
pas publié ».

| Dossier | Contenu |
|---|---|
| `analysis/` | documents ci-dessus + `roypro7_356.asm` (désassemblage, ✗) |
| `firmware/openroyal/` | firmware maison (sources, Makefile, tests) |
| `firmware/archive/` | ✗ images compilées de chaque version flashée dans la radio |
| `firmware/royalpro_official/` | ✗ binaires officiels ROYALpro 2.62 → 3.56, extraits du MULTIPLEX Launcher — **usage personnel, ne pas redistribuer** |
| `hardware/royal_evo7/` | schéma KiCad généré par `tools/gen_kicad.py` |
| `hardware/module_elrs_geprc/` | carte du module ExpressLRS, générée par `tools/build_module_elrs.sh` ; plans d'implantation dans `plans/index.html` |
| `reference/` | ✗ EVOSKY (protocole radio ↔ module HF), outil PC Multiplex, notice DataManager ; `manuals/` : notices ROYALpro, Royal evo, module M-LINK, note de mise à niveau |
| `scripts/` | build, flash, sauvegarde, restauration, tests (`scripts/README.md`) |
| `spec/` | spécification |
| `sauvegardes/` | ✗ dumps de la radio de travail : firmware d'origine, réglages, modèles, journaux (`sauvegardes/README.md`) |
| `toolchain/` | ✗ compilateur GCC MSP430 de TI et ses fichiers de support (téléchargés depuis ti.com) |
| `tools/` | `msp430_bmp.py` (dump et flashage par la sonde), `openroyal_flash.py` (mise à jour par la prise multifonction, passerelle vers le module HF), `openroyal_store.py` (réglages et modèles d'une sauvegarde : liste, passage d'une puce à l'autre), `msp430dis.py` (désassembleur), `xref.py` (références croisées), `show.sh` (extrait de listing), `gen_kicad.py` (schéma), `extract_ui.py` (✗ polices, textes et menus de la ROYALpro) |

## Ce qui n'est pas publié

Ce dépôt est public. Il ne contient que les travaux du projet ; le reste est écarté par `.gitignore` :

| Écarté | Raison |
|---|---|
| `firmware/royalpro_official/`, `reference/` | firmwares officiels, notices et logiciel PC de Multiplex : à télécharger chez Multiplex (adresse plus bas) |
| `analysis/roypro7_356.asm`, `analysis/ui_356/`, `analysis/FIRMWARE_NOTES.md`, `analysis/UI_NOTES.md`, `tools/extract_ui.py` | désassemblage du firmware d'origine, ce qui en est extrait et ce qui le décrit |
| `sauvegardes/` | contenu de la flash d'une radio : firmware d'origine, réglages et modèles personnels |
| `toolchain/` | GCC MSP430 de TI, 477 Mo : à télécharger sur ti.com (`scripts/README.md`) |
| `firmware/archive/`, `firmware/openroyal/build/`, binaires de `probe/backup/` | fichiers compilés |
| modèles 3D des connecteurs Hirose et Molex, assemblages FreeCAD et STEP qui les contiennent | modèles de fabricants, non redistribuables ; l'assemblage se régénère par `hardware/ecran_ls027b7dh01/gen_freecad.py` |

Les documents du dépôt citent ces dossiers tels qu'ils sont sur le poste de travail.

## Licence

La licence des sources du projet n'est pas encore choisie. Composants tiers et leurs licences : `LICENCES.md`.

## Commandes

Build, flash, sauvegarde, tests : `scripts/` (voir `scripts/README.md`).
```
./scripts/probe_update.sh             # une fois : la sonde apprend à adresser le MSP430F2618
./scripts/flash.sh tout --memoires sauvegardes/avant_flash/avant_app_0.8.hex
                                      # puce vierge : chargeur, firmware complet, réglages et modèles de l'ancienne puce
./scripts/flash.sh app                # mises à jour suivantes par la sonde, réglages conservés
./scripts/update.sh                   # les mêmes par la prise multifonction, sans la sonde (cordon à fabriquer)
./scripts/test.sh                     # tous les tests sur PC
./scripts/f149/flash.sh app           # carte d'origine (MSP430F149)
```

Outils d'analyse :
```
# désassemblage
python3 tools/msp430dis.py firmware/royalpro_official/RoyPro7_3v56FR.bin 3e00 \
  cdfe ce36 ce52 cedc cfd8 cfe0 e1e8 e1ea e1ec e1ee e1f0 e1f2 \
  702c 702e 7030 7032 7034 7036 7038 703a gap=7000-e400 > analysis/roypro7_356.asm

# références à un registre ou une adresse ; extrait de listing
python3 tools/xref.py analysis/roypro7_356.asm '&P2(IN|OUT|DIR)'
tools/show.sh 7ee8 8188

# schéma (après modification des tables dans gen_kicad.py)
python3 tools/gen_kicad.py
kicad-cli sch export pdf -o hardware/royal_evo7/royal_evo7.pdf hardware/royal_evo7/royal_evo7.kicad_sch
```

## Source du firmware officiel
MULTIPLEX Launcher : https://www.multiplex-rc.de/userdata/filegallery/original/2513_mpx_launcher.exe
(installeur Inno Setup → `innoextract`, dossier `app/legacy/ROYALpro/updates/`)

## Feuille de route
1. ✅ Firmware officiel récupéré et identifié (MSP430F149, image 0x3E00–0xFFFD, non chiffrée)
2. ✅ Carte matérielle, schéma reconstitué, spécification v0.1
3. ✅ Pilote MSP430 pour la sonde Black Magic / ST-Link V3 — compilé, **non essayé sur matériel**
4. ✅ Squelette du firmware maison avec écran de diagnostic — **tourne sur la radio** depuis le 22/11/2026 (démarrage par le chargeur, LED, écran)
5. ⏳ Contrôles de continuité sur la carte (liste dédiée)
6. ✅ Sonde validée sur la radio (Black Magic Probe V2.1), dump complet de la flash d'origine lu deux fois à l'identique : `sauvegardes/origine_v1.40/` (index : `sauvegardes/README.md`)
7. ✅ Dump analysé : chargeur d'origine en 0x1000–0x11FF, disposition « stub » confirmée
8. 🔧 Premier flashage du firmware de diagnostic fait (22/11/2026) ; relevé des touches et interrupteurs à faire
9. ✅ Notices ROYALpro récupérées, inventaire des fonctions à porter, spécification v0.2
10. ✅ Lot 1 du portage : chaîne de commande voilure fixe (mixages libres, phases de vol, servos) — **testée sur PC seulement**
11. 🔧 Lots 2 à 6 (entrées et attribution, mémoires, menus, réglage en vol, liaison et télémétrie, chronomètres) : écrits dans `firmware/openroyal/app/`, **vérifiés par simulation sur PC seulement** (plus de 90 vérifications, coupures d'alimentation, 100 000 actions au hasard) ; douze types de modèles dont multirotor, voiture, bateau et char, chacun avec son pictogramme
12. 🔧 Écran Sharp LS027B7DH01 monté et raccordé (15/12/2026) ; pilote dans `firmware/openroyal/src/ls027.c`, compilé par défaut ; l'écran de diagnostic s'y est affiché. Tous les écrans sont redessinés à sa résolution (380 × 240 visibles) : **vérifié sur PC, à essayer sur la radio**
13. 🔧 MSP430F2618 monté à la place du MSP430F149, module ExpressLRS monté (23/12/2026). Écrits et **vérifiés sur PC seulement** : chargeur avec mise à jour par la prise multifonction et passerelle vers le module HF, firmware porté (USCI, envoi à l'écran par le DMA, 36 mémoires, 91 Ko pour le programme), pilote de sonde sur 20 bits, simulateur du microcontrôleur qui exécute les binaires. Le simulateur a trouvé un défaut ancien : la trame CRSF partait d'une variable locale
14. ✅ Première programmation du MSP430F2618 par la sonde (24/12/2026) : sonde mise à jour, puce reconnue, chargeur, firmware et les 7 modèles de l'ancienne puce écrits et relus identiques. Sur la radio : le quartz de 8 MHz démarre, l'écran (envoi par le DMA) et la mélodie de démarrage sont normaux. Version 0.9.1 le même jour : l'autotest annonçait un organe en défaut pour le curseur E en butée basse ; il ne contrôle plus les curseurs et nomme l'organe
15. ✅ Version 0.10 (24/12/2026), dans la radio (compilation de diagnostic, avec journal des redémarrages) : plus d'autotest à attendre à la mise en marche (écran de démarrage d'une seconde, contrôles instantanés, un écran d'attention par défaut, qui nomme ce qui est en cause), somme de contrôle du programme en tâche de fond, étalonnage guidé des manches et curseurs, page de test des organes. Avec deux correctifs trouvés sur la radio : la ligne d'émission série partagée avec P2.3 (redémarrage à chaque trame), et la remise en marche prise pour une reprise après chien de garde. Mise en marche vue conforme sur la radio ; étalonnage guidé et test des organes pas encore essayés
16. 🔧 Versions 0.11 à 0.19 (24/12/2026), flashées l'une après l'autre dans la radio et relues identiques : affichage plus rapide, réglages du module ExpressLRS et du récepteur depuis la radio, toute la télémétrie CRSF, étalonnage en deux temps (butées, puis neutres), page de test des organes à la disposition de la façade, correctifs du clavier, tension de l'accu lissée et étalonnable, saisie de texte au clavier, rythmes de la LED, dessin de l'écran Sharp revu (pictogrammes, trims au point près, gris par semis de points), quatorze types de modèles. Détail version par version, et ce qui a été confirmé à l'usage, dans `firmware/openroyal/app/README.md`
17. ⏳ Suite de l'essai sur la radio (enregistrement, menus, liaison avec un récepteur) ; cordon de la prise multifonction à fabriquer
18. ⏳ Lots 7 à 9 (hélicoptère, écolage, accu)
