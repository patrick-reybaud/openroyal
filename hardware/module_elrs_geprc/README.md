# Module HF ExpressLRS pour la baie de la Royal evo / ROYALpro

Carte qui prend la place du module HF Multiplex. **Tout est monté dessous** : les deux connecteurs de la baie
(6 points à gauche, 3 points à droite), un récepteur **GEPRC Nano ExpressLRS 2.4G PA100** utilisé en émetteur, son
alimentation 5 V et quelques composants CMS prévus pour être montés par JLCPCB. Le dessus est nu (plan de masse et
sérigraphie). Le câble d'antenne sort par le **bas** de la carte, pour ne pas gêner les manches.

**État : module monté dans la radio le 23/12/2026, encore en firmware récepteur** : voir « Passer le module de
récepteur en émetteur ». Carte version 0.3. Cotes et brochage de la baie relevés sur la radio le 06/12/2026 ;
montage mécanique validé le même jour sur le gabarit en papier de la v0.2. La carte ne reprend plus tout le contour
du module d'origine (64,5 × 40,5 mm), plus grand que nécessaire : elle en garde la largeur et la place des deux
connecteurs, **rabotée de 9 mm en haut et de 8 mm en bas, soit 64,5 × 23,5 mm**.
Schéma et carte passent les contrôles de KiCad (ERC : 0 erreur ; DRC : 0 violation, 0 liaison manquante, 0 écart
avec le schéma). Ce qui reste à contrôler avant de commander est listé plus bas.

La version 0.1 (cotes provisoires, connecteurs alignés) est conservée dans `archive/v0.1.zip`. La première v0.2
portait un inverseur optionnel sur le retour série (Q1, R7, R8, pont JP2) : retiré le 06/12/2026, quand le relevé de
la carte mère a montré qu'il ne servait à rien ; cet état est dans `archive/v0.2_avec_inverseur.zip`.
La v0.2 finale, au contour d'origine, celle du gabarit validé, est dans `archive/v0.2.zip`.

## Fichiers

| Fichier | Contenu |
|---|---|
| `module_elrs_geprc.kicad_pro` / `.kicad_sch` / `.kicad_pcb` | projet KiCad 10 |
| `module_elrs_geprc.pdf` | schéma |
| `module_elrs_geprc_pcb_dessus.pdf`, `_dessous.pdf` | cuivre et sérigraphie des deux faces (dessous vu en miroir) |
| `module_elrs_geprc_3d_dessus.png`, `_dessous.png` | vues 3D |
| `plans/index.html` | **plans d'implantation** : cotes, implantation vue de dessous, hauteurs, raccordement, carte routée, nomenclature, contrôles (planches aussi en `plans/*.svg`) |
| `plans/gabarit_1-1.pdf` | feuille A4 à l'échelle 1, à imprimer à 100 % : gabarit à découper pour l'essayer dans la baie, tracés des deux faces, règles de contrôle |
| `jlcpcb/` | dossier de fabrication : `_gerbers.zip`, `_bom.csv`, `_cpl.csv` |
| `build/` | netlist, fichiers Freerouting, rapports ERC et DRC |
| `../../tools/gen_module_elrs.py`, `gen_module_elrs_pcb.py`, `gen_module_elrs_plans.py` | générateurs du schéma, de la carte et des plans d'implantation |
| `../../tools/build_module_elrs.sh` | enchaîne tout : schéma, ERC, carte, routage, plans de masse, DRC, plans (PDF et HTML), dossier JLCPCB |

Le projet est **généré** : cotes et brochage sont en tête de `gen_module_elrs.py`, le placement dans
`gen_module_elrs_pcb.py` (table `PLACE`). Après modification, relancer `tools/build_module_elrs.sh`.
Une retouche faite à la main dans KiCad est perdue à la génération suivante. Freerouting ne donne pas deux fois
exactement le même tracé : relire le rapport DRC après chaque génération.
Pour ne changer que le marquage (logo Electro Créa sur le dessus, date sous le titre du dessous) sans rerouter :
`tools/build_module_elrs.sh --marquage`. Le logo vient de `tools/logo_electrocrea.py` ; sa place est fixée par
`LOGO_X`, `LOGO_Y`, `LOGO_H` dans `gen_module_elrs_pcb.py`, la date par `DATE` dans `gen_module_elrs.py`.

## Cotes

Carte vue de dessus, composants et connecteurs dessous (vus par transparence).

Relevé du 06/12/2026, sur le module d'origine :

| Élément | Cote relevée |
|---|---|
| Contour du module d'origine | 64,5 × 40,5 mm, épaisseur 1,6 mm |
| J1, 6 points au pas de 2,54 | à gauche, en colonne ; broche 1 en haut, à 4,5 mm du bord gauche et 14 mm du bord haut d'origine |
| J2, 3 points | à droite, en colonne ; entraxe avec J1 : 58 mm (soit 2 mm du bord droit) ; broche du haut à 18,5 mm du bord haut d'origine |

Carte v0.3, rabotée de 9 mm en haut et de 8 mm en bas (`TRIM_TOP` et `TRIM_BOTTOM` dans `gen_module_elrs.py`).
Origine : coin haut gauche de la carte.

| Élément | Cote dans la carte |
|---|---|
| Contour | 64,5 × 23,5 mm, épaisseur 1,6 mm ; coins arrondis à 1 mm |
| J1 | broche 1 à 4,5 mm du bord gauche et 5 mm du bord haut |
| J2 | broche du haut à 2 mm du bord droit et 9,5 mm du bord haut |
| J3, module GEPRC | pastilles en haut du module : G à 55,3 mm du bord gauche et 4 mm du bord haut, puis 5V, T, R vers la gauche ; le module descend jusqu'à 20,1 mm du bord haut, soit 3,4 mm du bord bas |
| Prise UFL du module | en bas à gauche du module, du côté de la pastille R : 47,5 mm du bord gauche, 18 mm du bord haut |
| Collier du câble d'antenne | deux trous de 3,2 mm, entraxe 7,4 mm, axe à 3,9 mm du bord bas, centrés sur la largeur de la carte (28,55 et 35,95 mm du bord gauche) |

Ce qui fixe le rabotage : en haut, 4 mm entre le bord et l'axe des pastilles du module, pour la piste qui les
contourne ; en bas, les trous du collier, à tenir à l'écart de la LED D2.

Le pas du connecteur 3 points n'a pas été donné : il est supposé de 2,54 mm comme celui du 6 points.

## Brochages

### Baie, connecteur 6 points (J1)

| Broche | Relevé sur la carte mère | Net | Usage sur la carte |
|---|---|---|---|
| 1 (haut) | vers le microcontrôleur, par une résistance | `HF_TXD` | série radio → module, vers la pastille R par R1 (470 Ω) |
| 2 | vers le microcontrôleur et vers une broche de la prise DIN (3ᵉ en sens trigonométrique depuis le détrompeur du bas) | `HF_EN` | valide le 5 V (JP1) |
| 3 | + batterie, après l'interrupteur marche/arrêt | `VBAT` | alimentation |
| 4 | masse | `GND` | masse |
| 5 | vers le microcontrôleur, par une résistance ; côté microcontrôleur, un SOT23 marqué WT9 en dérivation vers la masse (protection, sans inversion) | `HF_RXD` | série module → radio, depuis la pastille T par R2 (470 Ω) |
| 6 | fil qui longe l'antenne d'origine ; rôle non établi | `HF_ANT` | non utilisée ; JP3 (ouvert) peut la mettre à la masse |

**Broches du microcontrôleur : levé par la mesure le 24/12/2026.** Sur la radio, lever P2.0 met le module sous
tension et ses octets arrivent sur P3.7 : le firmware avait raison pour HF_EN et HF_RXD. La broche 1 de la baie est
commune à P3.6 (émission série) et à P2.3 (PPM) : le firmware ne doit jamais les opposer, sous peine de reset
(`analysis/HARDWARE_MAP.md` § 4). Rappel de l'écart d'origine : le relevé donne P5.6 pour la broche 1, P4.0 pour la broche 2 et
P5.7 pour la broche 5, soit les pattes 50, 36 et 51 du boîtier. Le firmware, lui, pilote la baie par P3.6 (TXD1,
patte 34), P2.0 (HF_EN, patte 20) et P3.7 (RXD1, patte 35) : `analysis/HARDWARE_MAP.md` § 4, niveau « confirmé par
le code ». Ces trois pattes sont exactement 16 rangs avant celles du relevé, c'est-à-dire un côté du boîtier.
Le plus probable est donc un comptage parti du mauvais coin, et non une erreur du désassemblage : P5.6 et P5.7
servent d'adresse au multiplexeur analogique, P4.0 n'est jamais pilotée. La carte est la même dans les deux cas.
C'est le firmware qui en dépend : avec P3.6 et P3.7, la liaison CRSF passe par l'USART1 comme prévu (EX-70).

### Baie, connecteur 3 points (J2)

Les trois broches sont reliées au plan de masse. Lecture retenue de la phrase du relevé (« ces 3 pins ne sont
reliées au GND ») : elles ne vont qu'à la masse, ce que disaient aussi les forums. Si elles se révèlent en l'air sur
la carte mère, la liaison à la masse de cette carte ne change rien.

### GEPRC Nano ExpressLRS 2.4G PA100 (J3)

| Broche de J3 | Pastille | Net |
|---|---|---|
| 1 (carrée) | G | `GND` |
| 2 | 5V | `+5V` |
| 3 | T, sortie série du module (GPIO1 de l'ESP8285) | `ELRS_TX` |
| 4 | R, entrée série du module (GPIO3) | `ELRS_RX` |

- Géométrie : 17 × 11 mm, quatre pastilles percées au pas de 2,54 mm sur un petit côté. Face ESP8285 :
  sérigraphie G, 5V, T, R de gauche à droite, pastilles en bas ; la pastille G est carrée. La prise UFL est sur
  l'autre face (SX1281 et amplificateur), au bout opposé aux pastilles, **du côté de R**.
  Brochage et coin de la prise UFL contrôlés sur le module le 07/12/2026 : le brochage lu sur les photos du
  fabricant était bon, mais j'y avais placé la prise UFL du côté de G, à tort. Sa cote exacte dans le coin (1,5 mm
  du grand côté, 2,1 mm du bout) reste lue sur photo.
- **Montage** : barrette 4 points soudée au module, enfichée par le dessous de la carte et soudée dessus.
  La face sérigraphiée G 5V T R est contre la carte, la prise UFL reste visible côté carte mère.
  Vu de dessus à travers la carte : pastilles en haut, dans l'ordre R, T, 5V, G de gauche à droite ; la prise UFL
  est en bas à gauche du module, vers le bord bas de la carte. La sérigraphie des deux faces reprend ce repérage.
- GPIO : cible ExpressLRS « GEPRC Nano 2.4GHz PA100 RX », fichier `Generic 2400 PA.json` (`serial_rx` 3,
  `serial_tx` 1, bouton sur GPIO0, LED sur GPIO16), version minimale 3.3.0.
- Caractéristiques constructeur : 0,7 g, ESP8285 + SX1281, TCXO, 5 V, antenne sur prise IPEX1, 100 mW.
  Le courant consommé n'est pas publié.

## Principe

- **Alimentation** : broche 3 → F1 (fusible réarmable 0,75 A) → D1 (Schottky, inversion de polarité) → U1
  AP63205WU, abaisseur à 5 V fixe. Un abaisseur plutôt qu'un régulateur linéaire, qui dissiperait près de 1 W à
  accu plein. D2 (verte) signale le 5 V.
- **Validation (JP1)** : pont fermé côté `EN` d'origine, le 5 V n'existe que si la broche 2 de la baie est à l'état
  haut (R3 10 kΩ en série, R4 100 kΩ au rappel : une broche en l'air coupe le module). Pont déplacé côté `ON`,
  le 5 V est présent dès que la radio est allumée, pour les essais sur table.
- **Série radio → module** : broche 1 → R1 → pastille R. Le MSP430 et l'ESP8285 sont en 3,3 V, sans adaptation.
- **Série module → radio** : pastille T → R2 → broche 5, sans inversion. Sur la carte mère, cette broche va au
  microcontrôleur par 1 kΩ, avec une diode de protection vers la masse (voir « À vérifier », point 4).
- **JP3** (ouvert) : met la broche 6 à la masse. Sans objet en 2,4 GHz, prévu pour un essai.
- **J4** (non monté) : T, R et masse du module (de haut en bas), pour un adaptateur USB-série ou un analyseur
  logique. Les soudures de J1, J3 et J4, accessibles par le dessus, servent de points de mesure : la sérigraphie
  du dessus les nomme.
- **Antenne** : cordon UFL depuis le module vers une antenne 2,4 GHz fixée au boîtier. Il part vers le bas de la
  carte et un collier, passé dans les deux trous percés au milieu du bord bas, le maintient. Sur la carte rabotée,
  les trous sont presque à la hauteur de la prise UFL : le câble longe le bas de la carte, sous la LED D2, puis
  tourne d'un quart de cercle (rayon de 5 mm sur les plans) pour passer entre les trous et sortir par le bas.
- JP1, JP3 et la LED D2 sont sous la carte : pour changer un pont ou voir la LED, il faut sortir la carte de la baie.

Consommation côté accu : estimation de 0,2 à 0,3 A selon la tension et la puissance d'émission, **non mesurée**.

## Carte

- Sérigraphie en anglais sur les deux faces (« Royal evo / ROYALpro shield », « cable tie », « UFL side visible »…).
- Deux couches, 1,6 mm. Toutes les empreintes sont dessous ; les connecteurs et le module se soudent par le dessus.
  Aucun composant CMS dans l'emprise du module ni au-dessus de ses pastilles : R2 est à gauche de J4, le
  découplage C6 et C7 à droite du module, au-dessus de J2.
- Routage par Freerouting, **entièrement sur le dessous** : la couche du dessus lui est interdite. Le dessus est
  donc un plan de masse d'un seul tenant (91 % de la surface).
- Tout tient sur une couche au prix de deux détours : HF_EN passe sous le fusible F1, entre ses pastilles, pour
  franchir la ligne d'alimentation ; HF_RXD part de R2, traverse la carte vers la gauche au-dessus de la liaison
  série aller, puis contourne J1 par l'extérieur (environ 47 mm, sans conséquence à ces débits).
- Freerouting garde ses pistes loin du bord de la carte. Près du bord haut, le +5 V du découplage passe donc sous la
  pastille G du module et non au-dessus : par-dessus, le routage échouait une fois sur trois.
- Plan de masse sur le dessous aussi (75 %). Les deux plans sont reliés par une quarantaine de vias : un
  contre chaque pastille CMS de masse (condensateurs de l'abaisseur, U1, découplage du module…), une grille au pas
  de 6 mm, et un par îlot que le routage a isolé.
- Pastilles traversantes reliées aux plans par freins thermiques (soudure à la main), pastilles CMS en pleine
  liaison.
- Règles : pistes de 0,3 mm (0,5 mm pour l'alimentation), isolement 0,2 mm, vias de 0,8 / 0,4 mm, cuivre à 0,3 mm
  du bord. Elles tiennent dans les capacités standard de JLCPCB.

## Fabrication chez JLCPCB

Dossier `jlcpcb/`, produit par `tools/build_module_elrs.sh` :

| Fichier | À déposer |
|---|---|
| `module_elrs_geprc_gerbers.zip` | commande du circuit : 2 couches, 64,5 × 23,5 mm, 1,6 mm |
| `module_elrs_geprc_bom.csv` | assemblage, nomenclature (colonne « LCSC Part # ») |
| `module_elrs_geprc_cpl.csv` | assemblage, placement (face « Bottom » seulement) |

- Assemblage d'une seule face, **celle du dessous** (« Bottom ») : 18 composants, 12 références. Neuf sont dans la bibliothèque « basic ».
  Trois sont « extended » (frais de mise en place par référence) : U1 AP63205WU-7 (C2071056), L1 FNR4030S6R8MT
  (C167876), F1 BSMD1206-075-16V (C883128). Stock et type contrôlés sur le catalogue JLCPCB le 06/12/2026.
- Non montés par JLCPCB, à souder à la main : J1 (support 1×6), J2 (support 1×3), la barrette 1×4 du module,
  J4 si besoin. JP1 et JP3 sont des ponts de soudure, sans composant.
- Références de ces connecteurs, stock LCSC et cotes contrôlés le 07/12/2026. Supports de 8,5 mm de haut pour
  broches carrées de 0,64 mm, contacts dorés ; barrettes à broches de 6 mm, isolant de 2,54 mm, queues de 3 mm.

  | Pièce | Quantité | LCSC | Würth WR-PHD |
  |---|---|---|---|
  | support femelle 1×6 (J1) | 1 par carte | C54876728 (Shou Han PM2.54-1x6PZZ-H8.5) | 61300611821 |
  | support femelle 1×3 (J2) | 1 par carte | C54876675 (Shou Han PM2.54-1x3PZZ-H8.5) | 61300311821 |
  | barrette mâle 1×4 du module (J3), 1×3 de J4 | 1 + 1 par carte | C2337 (1×40 à recouper) | 61300411121, 61300311121 |
  | barrettes mâles 1×6 et 1×3 de la carte mère, si elles remplacent les lames d'origine | 1 + 1 par radio | C2337 | 61300611121, 61300311121 |

  J1 et J2 se prennent dans la même série : deux hauteurs différentes feraient pencher la carte. Barrette mâle sur
  la carte mère et support de 8,5 mm : le dessous de la carte ELRS est à 11 mm de la carte mère, le bout des queues
  non recoupées à 14,1 mm. Fiches Würth : https://www.we-online.com/catalog/datasheet/61300611821.pdf et
  https://www.we-online.com/catalog/datasheet/61300611121.pdf
- Numéro de commande : la carte ne lui réserve plus d'emplacement (texte `JLCJLCJLCJLC` retiré le 06/12/2026).
  À la commande, choisir l'option qui supprime le numéro de commande (« Remove Order Number ») ; sinon JLCPCB
  l'imprime où il veut.
- **Orientation contrôlée dans l'aperçu de placement de JLCPCB le 07/12/2026** : U1, D1 et D2 sont dans le bon
  sens. Le fichier de placement compte l'angle carte retournée pour la face du dessous ; le boîtier TSOT-23 de U1
  (AP63205WU-7, C2071056) demande une correction de 90° : avec les 180° habituels, il apparaissait tourné d'un
  quart de tour (`JLC_ROT` dans `gen_module_elrs_pcb.py`).
- Panier JLCPCB du 07/12/2026 : 5 circuits (minimum), finition HASL au plomb, sans marquage du numéro de
  commande, assemblage « Economic » de la face du dessous sur 2 cartes.

## À vérifier avant de commander

1. **Broches du microcontrôleur** (voir plus haut) : levé le 24/12/2026 par la mesure, 34 / 20 / 35 confirmées,
   la 34 partageant sa ligne avec la 23 (P2.3).
2. **Connecteurs** : les empreintes sont des supports femelles 2,54 mm pour broches carrées de 0,64 mm (perçage
   1,0 mm). Les notes de novembre décrivaient des lames plates d'environ 1,2 mm sur la carte mère : un support
   standard ne les accepte pas. À confirmer : type de contact réellement monté, pas du 3 points.
3. **Hauteurs** : sous la carte, le module sur sa barrette descend d'environ 6 mm et l'inductance L1 de 3 mm (un
   support 2,54 mm standard en fait 8,5). Dessus, il ne reste que les soudures de J1, J2 et de la barrette du module :
   les queues dépassent d'environ 1,5 mm si on ne les recoupe pas. À comparer à la place libre dans la baie.
   Barrette du module : queue courte (3 mm) dans le module, queue longue (6,1 mm) à travers la carte, recoupée
   au-dessus ; montée dans l'autre sens, 5 mm de broche dépassent sous le module, plus bas que les supports.
   Ces hauteurs sont dessinées planche 3 de `plans/index.html` ; l'épaisseur du module y est une hypothèse.
4. **Broche 5 de la baie : levé le 06/12/2026.** La résistance série (1 kΩ à l'ohmmètre) va droit au
   microcontrôleur ; un SOT23 a sa patte seule sur cette piste, une patte à la masse et la dernière sans piste
   visible. C'est le câblage d'une diode de protection en dérivation, pas d'un étage en série : **aucune
   inversion**, l'inverseur optionnel a donc été retiré de la carte.
   Marquage « WT9 » : le code W9 en SOT-23 désigne une Zener BZX84C4V3 (4,3 V) chez ON Semiconductor et une 5,1 V
   chez d'autres fabricants ; le T serait un code de date. Identification probable, non confirmée par une fiche.
   Débit du retour : une Zener de cette tension a jusqu'à 450 pF de capacité (valeur catalogue de la BZX84-C4V3).
   Avec 1 kΩ et R2 (470 Ω), la constante de temps est d'environ 0,66 µs : sans effet à 115 200 bauds (bit de
   8,7 µs), acceptable à 400 000 (bit de 2,5 µs), sans marge au-delà. R2 reste à 470 Ω.
5. **Sortie du câble d'antenne** : par le bas de la carte (demande du 06/12/2026). Vérifier que le câble, sous la
   carte, passe entre le module et la carte mère sans être pincé, et qu'il prend sans forcer le virage vers le
   collier : sur la carte rabotée, les trous ne sont que 1,6 mm plus bas que la prise UFL.
6. **Récepteur en émetteur** : levé le 23/12/2026 par lecture des sources d'ExpressLRS, voir la section suivante.
7. **Abaisseur** : contrôlé le 07/12/2026. 6,8 µH, 2 × 22 µF en sortie, au moins 10 µF en entrée et 100 nF
   d'amorçage sont les valeurs de la carte d'évaluation AP63205 de Diodes. Le schéma type de la fiche technique
   indique 4,7 µH ; à 1,1 MHz, l'ondulation de courant reste modérée avec l'une comme avec l'autre.

## Passer le module de récepteur en émetteur

Établi le 23/12/2026 par lecture des sources d'ExpressLRS (liens en fin de section). **Rien de ce qui suit n'a été
essayé sur le module.**

> **Relevé du 24/12/2026 sur le module monté dans la radio** (sa page WiFi, copie dans
> `sauvegardes/elrs/appareil_vu_20261224.txt`) : il s'annonce « DEEPSPACE 2.4GHz Nano 100mw RX », cible
> `UNIFIED_ESP32C3_2400_RX`, ExpressLRS 3.5.4, domaine ISM2G4, jamais appairé. C'est un **ESP32-C3**, pas le GEPRC
> Nano PA100 à ESP8285 pour lequel cette section a été écrite. Cible officielle : `deepspace.rx_2400.nano`
> (série sur les broches 20 et 21, quatre puissances de 10 à 100 mW, LED RVB). Ce qui change :
> - l'image est `firmware.bin`, **non compressée** (1,4 Mo) : la page refuse un `.gz` (« wrong magic byte ») ;
> - `./scripts/elrs_image.sh` vise cette cible par défaut ; une image faite pour le GEPRC ne doit pas lui être
>   envoyée ;
> - la page signale une cible différente (récepteur vers émetteur) : confirmer ;
> - les deux modes `internal` et `external` existent sur ESP32 ; `internal` (un fil par sens) reste celui de la baie ;
> - le débit série d'un émetteur à ESP32 est mesuré, non essayé à tour de rôle : rien à changer côté radio.

### Ce qu'il faut savoir

- ExpressLRS sait programmer un récepteur en émetteur depuis la version 3.5 (« Flash RX as TX »). Pour un récepteur
  à ESP8285 comme celui-ci, un seul mode existe : `internal`, **un fil par sens, sans inversion**. C'est le câblage
  de la baie. Le firmware est `Unified_ESP8285_2400_TX`, auquel l'outil ajoute le brochage de la cible
  `GEPRC Nano 2.4GHz PA100 RX` (`geprc.rx_2400.pa`).
- Version conseillée : **4.1.0**. La 4.2.0-RC1 perd ses réglages à l'extinction sur un récepteur à ESP8285 utilisé
  en émetteur (ticket 3925). Émetteur et récepteurs du modèle doivent avoir la même version majeure, la même phrase
  de liaison et le même domaine (`--lbt` pour l'Europe, des deux côtés).
- En émetteur, le module accepte la liaison CRSF à 400 000 ou 115 200 bauds (il essaie les débits à tour de rôle
  tant qu'il ne reçoit pas de trames valables) : OpenRoyal émet à 115 200 par défaut, `HF_BAUD=400000` au besoin.
  Il commence à émettre 2,5 à 4 s après la première trame, ou dès qu'il reçoit le numéro de modèle, qu'OpenRoyal
  envoie une demi-seconde après la mise en route de la HF. Il cesse d'émettre si les trames s'arrêtent plus d'une
  seconde.
- Puissance : 10, 25, 50 ou 100 mW, 100 mW par défaut. Ce circuit n'a ni mesure de température ni ventilateur, et
  un émetteur émet presque en continu là où un récepteur n'envoyait que sa télémétrie : commencer à 10 ou 25 mW et
  toucher le module. Un mainteneur du projet déconseille d'ailleurs cet usage (ticket 3155).

### Fabriquer l'image

L'image dépend de la phrase de liaison et du domaine : elle se fabrique avec les outils d'ExpressLRS.

- ExpressLRS Configurator (1.7.3 ou plus) : cible GEPRC Nano 2.4GHz PA100 RX, mode expert, option `RX_AS_TX` =
  `internal`, phrase de liaison, domaine ; « Build » donne `firmware.bin` et `firmware.bin.gz`.
- Ou le flasheur en ligne (https://expresslrs.github.io/web-flasher/) : même cible, case « Flash RX as TX ».
- Ou en ligne de commande, depuis l'archive `firmware.zip` de la version :
  `python3 flasher.pyz --target geprc.rx_2400.pa --rx-as-tx internal --lbt --phrase "<phrase>" --auto-wifi 60`
  (sans `--auto-wifi 60`, le module n'ouvrira plus son WiFi de lui-même).
- Le plus court, dans ce dépôt : `./scripts/elrs_image.sh --sans-phrase` (ou `./scripts/elrs_image.sh "<phrase>"`),
  qui fait la même chose avec l'archive officielle de la 4.1.0 et fixe la puissance de départ à 25 mW. Sans
  phrase dans l'image, elle se saisit ensuite sur la radio (plus bas, « Régler le module depuis la radio »).
  Image du 24/12/2026, sans phrase, pour le module DeepSpace monté :
  `sauvegardes/elrs/deepspace_rx_2400_nano_emetteur_4.1.0_lbt_25mW/firmware.bin`.

### Par le WiFi du module (le plus simple, sans cordon)

1. Mettre le module sous tension sans liaison radio pendant 60 s. Le firmware complet d'OpenRoyal suffit : HF en
   service, il lui envoie des trames que le firmware récepteur ignore. Autres moyens : le pont JP1 de la carte côté
   `ON`, ou `python3 tools/openroyal_flash.py module` par la prise multifonction.
2. Se connecter au réseau `ExpressLRS RX`, mot de passe `expresslrs`.
3. Page http://10.0.0.1/, onglet de mise à jour : envoyer **`firmware.bin.gz`** tel quel. Un fichier compressé
   n'est pas comparé à la cible en place, ce qui permet de passer du récepteur à l'émetteur ; un `.bin` nu
   demanderait une confirmation.
4. Le module redémarre et s'annonce `ExpressLRS TX`.

### Par la radio, sans le WiFi

La radio sert de passerelle entre la prise multifonction et le module (`firmware/openroyal/boot/README.md`). Il
faut le cordon de `hardware/cordon_pc_din/` et esptool (`python3 -m pip install esptool`).

```
python3 tools/openroyal_flash.py elrs firmware.bin
```

Radio éteinte, cordon branché, mise en marche : la radio reste dans son chargeur. L'outil met le module sous
tension, lui envoie à 420 000 bauds la demande CRSF qui fait passer un récepteur ExpressLRS dans le chargeur de
l'ESP8285 (`EC 04 32 62 6C 0A`, précédée des octets d'accord `07 07 12 20` et 32 × `55`), ouvre la passerelle à
115 200 bauds et lance esptool. `--module-baud 38400` si 115 200 ne passe pas par la prise. On sort de la
passerelle par l'interrupteur de la radio.

Cette demande n'est comprise que par le firmware **récepteur**, et seulement sans liaison radio. Une fois en
émetteur, le module n'a plus d'entrée logicielle dans son chargeur : tenir son bouton (GPIO0) enfoncé à la mise
sous tension, puis `openroyal_flash.py elrs firmware.bin --manual`.

### Mettre à jour le module plus tard

Depuis OpenRoyal 0.12, le WiFi du module se lance depuis la radio (plus bas). Sinon : en émetteur, le module
n'ouvre son WiFi de lui-même que s'il n'a reçu aucune trame CRSF depuis sa mise sous tension, pendant 60 s : il faut donc l'alimenter **sans que la radio émette**, par
`python3 tools/openroyal_flash.py module` (cordon branché) ou par JP1. Réseau `ExpressLRS TX`, même mot de passe,
même page. Avec un firmware 3.x, la page d'un émetteur à ESP8285 refuse le `.bin.gz` : le renommer en `.bin` sans
le décompresser.

### Régler le module depuis la radio (OpenRoyal 0.12)

Écrit le 24/12/2026 d'après le code d'ExpressLRS 4.1.0 (note de lecture : `analysis/ELRS_CRSF_4.1.0.md`) et vérifié
aux deux simulateurs, face à un module simulé. **Pas encore essayé sur le module**, qui est toujours en récepteur.

- **Setup, Liaison, Appareils** : le module (« GEPR Nano PA100 », une vingtaine de paramètres), et le récepteur dès
  qu'il est lié. Packet Rate (cadence radio), Telem Ratio, Switch Mode, Link Mode, Model Match, dossier TX Power
  (Max Power : 10, 25, 50, 100 mW, plafonné à 100 mW en Europe ; Dynamic), VTX Administrator, WiFi Connectivity,
  Bind. Les libellés sont ceux du module, en anglais.
- **Puissance** : Appareils, module, TX Power, Max Power (le raccourci « Puissance » de la 0.12, redondant, a été
  retiré). Le module retient cadence, télémétrie, puissance et mode des voies **par numéro de modèle** (64 jeux) :
  chaque mémoire d'OpenRoyal a donc ses réglages de module. Relevé sur la radio le 24/12/2026, module DeepSpace
  passé en émetteur 4.1.0 : il répond à 115 200 bauds (trames de synchronisation reçues, aucune erreur CRC), annonce
  250 Hz et 100 mW ; la puissance de départ de 25 mW mise dans l'image n'a pas été prise.
- **Setup, Liaison, Phrase liaison** : 6 à 20 caractères saisis sur la radio, puis « Vers le module ». Saisie au
  clavier depuis la version 0.14, comme sur un téléphone : Setup ABC1, Control DEF2, Mixer GHI3, Servo JKL4, Timer
  MNO5, Memory PQR6, touche des digi-adjusteurs STU7, REV/CLR VWX8, ▲ YZ_9 (troisième appui : espace), ▼ /-#0 et
  les autres signes. Appuis répétés pour avancer dans la touche, minuscules d'abord, le chiffre en quatrième ; le
  curseur avance seul après une seconde. Digi-adjusteur gauche : déplacer le curseur ; droit : faire défiler tous
  les caractères. ENTER termine (« Effacer fin? REV/CLR » s'il reste du texte après le curseur). La phrase est
  sensible à la casse. Le module en
  tire son identifiant (le même que si la phrase avait été donnée à sa programmation), l'enregistre et redémarre :
  2 à 4 s sans module. « Vers le récepteur » fait de même pour un récepteur déjà lié. La radio ne garde pas la
  phrase. Sans phrase, l'identifiant du module est son adresse MAC et il faut l'appairage classique : récepteur
  en mode appairage, puis Setup, Liaison, Appairage.
- **WiFi du module depuis la radio** : Appareils, module, WiFi Connectivity, Enable WiFi. Plus besoin d'alimenter le
  module sans trames pour le mettre à jour. REV/CLR arrête le WiFi, le module redémarre.
- **Débit série et cadence** : à 115 200 bauds le module refuse les cadences au-dessus de 250 Hz (elles
  n'apparaissent pas dans la liste) et, à 250 Hz, répond aux lectures par morceaux de 6 octets : la lecture de ses
  réglages demande alors environ 135 échanges au lieu de 25. À 50 ou 100 Hz, ou avec `HF_BAUD=400000`, elle est
  immédiate.
- **Voies** : dans les cadences qui ne sont pas « Full », seules les voies 1 à 4 sont en pleine résolution ; la voie
  5 ne porte qu'un bit (c'est l'armement d'ExpressLRS : voie 5 haute, module « armé »), les voies 6 à 12 ont de 8 à
  64 positions selon le mode. Un modèle à plus de quatre servos proportionnels demande « 100Hz Full » et le mode de voies « 8ch »
  ou « 12ch Mixed ».
- **Écran Liaison** : avec un module compilé pour l'Europe (LBT), le pourcentage de la ligne « Retour » est le
  taux de réussite de l'écoute avant émission, pas la qualité de la télémétrie.

### Sources

- Option `--rx-as-tx`, limitation de l'ESP8285 : `src/python/binary_configurator.py`, `src/python/UnifiedConfiguration.py`, PR 2826 — https://github.com/ExpressLRS/ExpressLRS
- Débits acceptés et démarrage de l'émission : `src/lib/Handset/CRSFHandset.cpp`, `src/src/tx_main.cpp`
- WiFi, mise à jour, fichier compressé : `src/lib/WIFI/devWIFI.cpp`, `src/lib/OPTIONS/options.cpp` ; https://www.expresslrs.org/quick-start/receivers/updating/
- Demande de passage en chargeur : `src/python/bootloader.py`, `src/python/BFinitPassthrough.py`, `src/lib/rx-crsf/RXEndpoint.cpp`
- Cible et puissances : https://github.com/ExpressLRS/targets (`targets.json`, `RX/Generic 2400 PA.json`)
- Chargeur de l'ESP8285, détection du débit : https://docs.espressif.com/projects/esptool/en/latest/esp8266/advanced-topics/serial-protocol.html
- Tickets : https://github.com/ExpressLRS/ExpressLRS/issues/3155 , https://github.com/ExpressLRS/ExpressLRS/issues/3925

## Conséquences pour le firmware OpenRoyal

- EX-71 (CRSF sur un seul fil, à l'alternat) n'a plus lieu d'être : la baie offre un fil par sens. Fait le
  23/12/2026 pour le MSP430F2618 (`HF_WIRES=2`, `src/uart_hf.c`) : la ligne d'émission est tenue au repos haut tant
  que la HF est en service, rendue au port quand elle est coupée, et la réception reste ouverte pendant l'émission.
- EX-72 (polarité) : la carte mère n'inverse pas le retour (relevé du 06/12/2026) et la carte ELRS non plus ;
  reste à valider à l'essai la polarité côté module. Débit : 115 200 ou 400 000 bauds, sans marge au-delà (« À vérifier »,
  point 4).
- EX-73 : HF_EN à l'état haut met le module sous tension, à l'état bas le coupe. La broche est commune avec la prise
  DIN : un cordon qui la tire à la masse coupe aussi la HF.
- En veille, le MSP430 reste alimenté alors que le module ne l'est plus : mettre HF_TXD à l'état bas (ou en entrée)
  et HF_EN à l'état bas, sinon la ligne série réalimente l'ESP8285 par sa broche R et décharge l'accu.
- Un ESP8285 dont la pastille R est tenue à l'état bas à la mise sous tension peut rester en mode chargeur :
  établir HF_TXD au repos haut juste avant de monter HF_EN.

## Connecteurs de la baie : recherches de novembre 2026

Relevé sur les photos du fil rc-network « M-Link in Royal evo umschaltbar einbauen » (2010), avant les mesures
sur la radio :

- **Type** : le connecteur gris Multiplex à lames plates dorées, vendu comme « MPX-Stecker / MPX-Buchse grau ».
  La carte mère porte les lames (mâle), le module porte les prises à fourches (femelle).
- **Références du commerce** : Muldental 70915 (fiche mâle grise 5 pôles) et 70955 (prise femelle grise 5 pôles) ;
  chez Multiplex, prise 5 pôles 78 7033 et fiche 5 pôles 78 7028, fiche 3 pôles 85218, prise 3 pôles 85221.
  Aucune référence de prise 6 pôles n'a été trouvée : deux auteurs de montages ont percé l'emplacement vide d'une
  prise 5 pôles pour y monter un contact pris sur une seconde prise.
- **Autre voie, envisagée par l'utilisateur** : dessouder le connecteur à lames de la carte mère et le remplacer
  par une barrette mâle 1×6 au pas de 2,54 mm. Les supports de cette carte conviennent alors tels quels, mais les
  modules Multiplex d'origine ne s'enfichent plus dans la radio.
- **Connecteur d'origine des modules** : sur les modules HFM3 et HFM4, la prise 6 points est un bloc noir à
  contacts à fourche dorés. Son fabricant n'est pas identifié (numéros relevés : 0687668, 0753372).
- **Brochage donné par le forum** (montage essayé en vol en 35 MHz) : 1 signal, 2 + commuté qui tombe à 0 quand la
  HF est coupée, 3 + batterie, 4 masse, 5 tension qui varie module en marche, 6 antenne 35 MHz. Il recoupe le
  relevé du 06/12/2026, broche pour broche.
- **3 points** : trois broches longues, qui se tordent facilement quand on change de module.

## Sources

- Fiche produit PA100 (photos des deux faces) : https://geprc.com/product/geprc-elrs-nano-2-4g-pa100-receiver/
- Notice GEPRC ELRS Nano : https://geprc.com/wp-content/uploads/2022/04/GEPRC_ELRS_Nano-Receiver-Manual.V1_2.pdf
- Cibles ExpressLRS : https://github.com/ExpressLRS/targets (`targets.json`, `RX/Generic 2400 PA.json`)
- Câblage et mode chargeur des récepteurs : https://www.expresslrs.org/quick-start/receivers/wiring-up/
- Débits acceptés par un émetteur ExpressLRS : https://github.com/ExpressLRS/ExpressLRS/discussions/2279
- Baie de la Royal evo, M-LINK commutable : https://www.rc-network.de/threads/m-link-in-royal-evo-umschaltbar-einbauen.203252/
- Connecteur 3 points : https://www.rc-network.de/threads/evo-9-pinbelegung-3er-pin-hf-modul.170755/
- Brochage d'origine (MC3010 + HFM3) : https://www.rc-network.de/threads/m-link-umschaltbar-einbauen.193090/
- PPM en 3,3 V sur la baie, firmware 1.4 : https://www.modelisme.com/forum/threads/module-frsky-2-4ghz.159557/
- Connecteur gris 5 pôles : https://www.voltmaster.de/MULDENTAL-70915-mpx-stecker-grau-5-polig
- Connecteurs MPX 3 et 4 pôles : https://shop.multiplex-rc.de/de/kabel-stecker-buchse/
- Références 78 7028 et 78 7033 pour le module HF : https://www.rclineforum.de/forum/board49-zubeh%C3%B6r-elektronik-usw/board50-fernsteuerungen-und-telemetrie/254869-multiplex-hf-modul-stecker/
- Prise 5 pôles à percer : https://www.rc-network.de/threads/jeti-duplex-tu-in-royal-evo-12.131442/
