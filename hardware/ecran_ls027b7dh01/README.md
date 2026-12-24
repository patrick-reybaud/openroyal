# Remplacement de l'écran par un Sharp LS027B7DH01 (2,7", 400 × 240)

Étude d'implantation mécanique v0.5 (01/12/2026) et projet KiCad v0.3 (schéma, PCB placé et routé, modèles 3D), du 06/12/2026.
Les cotes Sharp viennent de la figure 8-1 de la spec LCP-2110015A.

## Contenu

| Fichier | Rôle |
|---|---|
| `gen_plans.py` | source unique : tableau `PARAMS` (relevés, spec Sharp, hypothèses), contrôles géométriques, génération de tout le reste |
| `plans/index.html` | les 6 planches, le brochage de la nappe, le contrôle du FPC et de J2, le schéma, le PCB routé (planche 7 et vues 3D), la planche 1:1, le marquage, le modèle FreeCAD, l'éclairage, les contrôles et le tableau des paramètres |
| `plans/1_ecran_origine.svg` | écran d'origine : verre 64 × 47,3 × 2,7, PCB collé 64 × 35 × 1,6 à 10 du haut, nappe 7 c. soudée à 18 au-dessus du coude (y = 40), fenêtre 56 × 36,5 |
| `plans/2_implantation_ls027.svg` | verre Sharp et zone active face à la fenêtre |
| `plans/3_pcb_adaptateur.svg` | PCB adaptateur FR4 1,0 au contour du logement : face avant (verre, encoche FPC) et face arrière (J1, J2, zone composants) |
| `plans/4_gabarit_montage.svg` | gabarit de collage (outillage) et séquence de montage |
| `plans/5_coupes.svg` | coupes : fenêtre, empilage, passage du FPC, nappe ; volumes d'origine en grisé |
| `plans/6_nappe_brochage.svg` | nappe 7 c. : radio vue de dos, connecteur de la carte mère, côté des contacts, brochage, J1 |
| `plans/7_pcb_route.svg` | PCB routé vu de dos : pistes, vias, repères, signaux des connecteurs (produit par `gen_kicad.py`) |
| `plans/pcb_3d_*.png` | vues 3D de KiCad : dos, dos en perspective, FPC plié dans J2, face avant avec l'écran (produites par `gen_kicad.py`) |
| `plans/8_schema.svg` | schéma exporté par KiCad (produit par `gen_kicad.py`) |
| `plans/controle_1-1.pdf` | **planche A4 à l'échelle 1** : vue de face (verre, zone active, fenêtre, FPC déplié avec plis, bouche de J2 et bout, gabarit) et vue de dos (PCB, FPC replié jusqu'à J2, nappe jusqu'à J1), règles de 100 et 50 mm. Imprimer à 100 % |
| `kicad/pcb_adaptateur.kicad_pcb` | plan mécanique seul : contour avec l'encoche FPC ; repères d'angle du verre (F.SilkS) ; zone composants (B.Fab) ; enveloppes de J1 et J2 (B.CrtYd) ; logement, verre, zone active et fenêtre (Dwgs.User) |
| `kicad/gabarit_collage.kicad_pcb` | gabarit, prêt à fabriquer (contour seul, sans cuivre) |
| `gen_kicad.py` | génère le projet KiCad ci-dessous à partir de la géométrie de `gen_plans.py` : schéma, placement, routage, plans de masse, DRC, vues (Python de KiCad, module `pcbnew`) |
| `jlcpcb/` | dossier de fabrication : `_gerbers.zip`, `_bom.csv`, `_cpl.csv` (produit par `gen_kicad.py`, ou seul par `gen_kicad.py --jlc`) |
| `kicad/adaptateur_ls027/` | **projet KiCad** : schéma, symboles, empreinte FH34SRJ et modèles 3D des connecteurs, PCB 2 couches 1,0 placé et routé, plans de masse |
| `dxf/*.dxf` | mêmes contours en DXF R12 (mm), vue de face |
| `gen_freecad.py` | génère le projet FreeCAD ci-dessous (géométrie de `gen_plans.py`, PCB exporté par KiCad) |
| `freecad/ls027_ensemble.FCStd` | **projet FreeCAD** : feuille `Parametres`, coque (hypothèse), écran d'origine, LS027B7DH01 en couches avec FPC plié, adhésif, PCB routé et composants, nappe, gabarit, modèle tiers de contrôle |
| `freecad/*.step` | ensemble, écran seul (FPC plié compris) et PCB équipé, en STEP pour tout autre logiciel de CAO |
| `freecad/coupes_3d.svg`, `freecad/vue_*.png` | coupes A-A et B-B tirées du modèle 3D ; vues de face, de dos et en perspective |
| `freecad/ref/` | STEP du LS027B7DH01 de Greg Davill (CERN-OHL-P-2.0), source et mesures dans `SOURCE.md` |
| `../../tools/logo_electrocrea.py`, `../lib/logo_electrocrea/` | logo Electro Créa vectorisé (bobine + « ELECTRO CREA ») pour la sérigraphie, et empreintes KiCad de 4, 6 et 10 mm |

Régénérer après correction d'une cote : `python3 gen_plans.py`. Le script affiche ses contrôles (épaisseurs, fenêtre, pli du FPC, encoche, connecteurs).
Si la cote touche le PCB, relancer aussi `gen_kicad.py --force`, puis `gen_plans.py` pour reprendre la planche 7 et les vues 3D dans `index.html`.

## Repère

Vue de face (côté utilisateur), origine au coin haut-gauche du logement de l'écran d'origine (64 × 47,3), x vers la droite, y vers le bas.
La vue de derrière est le miroir : « 46 depuis le bord droit vu de derrière » vaut x = 46 vu de face.
La profondeur z part de la face avant du verre, qui est aussi celle de l'écran d'origine.

## Principe (v0.3) : le PCB cale le verre, sans entretoise

- **PCB adaptateur au contour du logement.** FR4 1,0, 63,8 × 47,1, soit 0,1 de jeu par côté et des angles R 0,5.
  Les bords du logement, plus hauts que l'écran d'origine, le positionnent. Le verre Sharp est collé sur sa face avant (adhésif transfert 0,058, type 3M 467MP).
- **Épaisseur.** Verre 1,64 + adhésif 0,058 + PCB 1,0 = 2,70, soit l'épaisseur de l'écran d'origine.
  Le verre est à la place de l'ancien, contre la fenêtre. Le dos du PCB tombe sur la face avant de l'ancien PCB.
  Le volume de l'ancien PCB (64 × 35 × 1,6, de y = 10 à 45) reçoit donc les composants et les connecteurs (hauteur ≤ 1,6). Les nappes soudées sont remplacées par des connecteurs.
- **Calage sur la fenêtre.** Le verre est centré en largeur et son haut est à 0,61 sous le haut du logement (`GY`).
  La zone active (y 2,61 → 37,89) est alors exactement centrée en hauteur dans la fenêtre (y 2,0 → 38,5), avec 0,61 en haut et en bas.
  En largeur, la fenêtre de 56 cache 1,4 de zone active de chaque côté : 380 × 240 points restent visibles.
- **FPC Sharp.** Il est centré sur la zone active (x = 32) et sort à 0,88 sous la face avant.
  Il est plié vers l'arrière à 0,8 du verre (R 0,6), passe dans une encoche de 10,47 de large ouverte sur le bord bas du PCB (fond à 0,4 sous le verre), puis remonte sur le dos du PCB jusqu'à J2.
  J2 est un Hirose FH34SRJ-10S-0.5SH(50) : double contact, 1,0 de haut, FPC 0,3 × 5,5 comme la queue Sharp (Sharp cite un SMK CFP-4510-0150F contacts dessus pour le FPC plié).
- **Nappe 7 c.** Elle part d'en haut et se coude en bas, comme à l'origine. J1, un Molex 200528-0070 (FFC pas 1,0, contacts dessous, verrou à l'avant, 1,9 de haut), a sa bouche vers le bas à y = 22,
  soit 18 au-dessus du coude (y = 40), comme la soudure d'origine.
  La nappe neuve est un FFC de type A (contacts du même côté), 203 mm, GCT 10-07-A-0203-C-4-08-4-T : il en faut 185,1 (180 d'origine + 3,5 engagés dans J1 + 1,6 de recul du dos du PCB), il reste 17,9 de mou à loger.
- **Pose du verre.** Un gabarit FR4 1,6, ouvert au verre + 0,1, sert d'outillage de collage. Il est retiré ensuite.
  Ses côtés et son bas sont ceux du PCB (alignés contre une équerre) ; il dépasse de 5 en haut, car il ne resterait que 0,41 de matière au-dessus du verre.
  La sérigraphie marque aussi les 4 coins du verre.

## Points ouverts (en rouge sur les plans)

- longueur du FPC : 13,6 lue à l'échelle sur la figure 8-1 (non cotée). Elle fixe la position de J2 (bouche à y = 36,98 pour L = 13,6 ; elle remonte de ce que L dépasse) : la mesurer sur l'écran ;
- fenêtre supposée centrée en largeur ;
- ce qui maintient l'écran d'origine par l'arrière : si un appui portait sur l'ancien PCB (z = 4,3), prévoir une cale, le dos du nouveau étant à 2,7 ;
- J1 fait 1,9 de haut, 0,3 de plus que le volume de l'ancien PCB : aucun FFC 7 c. pas 1,0 ≤ 1,6 n'existe chez les distributeurs (Swiclick GYFA1015, 1,5, en direct usine seulement). Vérifier la place derrière, ou souder la nappe comme à l'origine ;
- J1 : la bouche est placée côté verrou, à l'opposé des pastilles de signal. Le verrou est à l'avant d'après Molex (« Front Flip » sur la fiche de la série sœur 200529, 5,30 de profondeur dans le tableau de série), alors que la description de l'empreinte KiCad dit « BackFlip ». Le plan Molex 2005280070_sd n'a pas pu être lu : à vérifier pièce en main avant de commander le PCB, car l'ordre des contacts en dépend ;
- nappe neuve : 17,9 de mou avec 203 mm (la longueur standard en dessous, 178 mm, est trop courte de 7) ; longueur d'origine de 180 supposée mesurée de bout en bout ;
- J2 : contour du boîtier FH34SRJ déduit des cotes de référence du plan Hirose, à vérifier sur la pièce ;
- dessous de J1 et J2 : aucun cuivre au dos sous les boîtiers, faute d'avoir pu lire sur les plans si des contacts y affleurent. À lever si les plans l'autorisent ;
- 3,3 V du contact 7 : on ne sait pas s'il est coupé à l'arrêt de la radio. U1 ne consomme que si RES est haut.

Point levé le 06/12/2026 : la borne 1 du FPC Sharp est à droite, écran vu de face et FPC en bas (figure 8-1, vues « Display side up » et « Back side up »).
Le projet v0.2 la supposait à gauche : l'empreinte de J2 a été retournée (pastille n = borne n) et le script vérifie la position obtenue.

## Projet KiCad (v0.3, routé)

`kicad/adaptateur_ls027/adaptateur_ls027.kicad_pro`. ERC : 0 erreur. DRC avec contrôle de cohérence schéma/PCB, tous niveaux : 0 violation, 0 liaison non routée, 0 écart.
Générer : `/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3 gen_kicad.py`.
Le script refuse d'écraser un projet existant (PCB retouché dans KiCad) ; `--force` le régénère. `--sans-routage` s'arrête au PCB placé, `--sans-rendu` saute les vues 3D.

**Carte.** 2 couches, FR4 1,0 mm, cuivre 35 µm, finition HASL sans plomb (voir « Fabrication chez JLCPCB »).

**Marquage.** Au dos : logo Electro Créa (27,3 × 6, entre les rangées de vias de couture), « LS027 adapter v0.3 » et la date ; en face avant « LS027B7DH01 - adapter v0.3 ». Le gabarit porte le logo et « LS027 bonding jig » avec la date dans sa bande haute. Aucun texte en français sur les cartes. La date est `MARK_DATE` dans `gen_plans.py`. Isolement 0,15 ; pistes 0,2 (signaux) et 0,3 (alimentations, masse) ; vias 0,6 / 0,3 ; cuivre à 0,3 du bord.

- **Dos (B.Cu) :** tous les composants, toutes les pistes, et un plan de masse. Aucun via sur les signaux ni sur les alimentations.
- **Face avant (F.Cu) :** plan de masse plein contre le verre, sans piste. 14 vias relient les pastilles de masse à ce plan, 37 vias de couture relient les deux plans (grille de 8 mm).
- **Zones de règles :** pas de composant sous la nappe ni sous le FPC ; pas de cuivre au dos sous J1 et J2.

**Tracé.** Il est écrit dans `gen_kicad.py` (fonction `preroute`), en vue de face.

- Les quatre signaux quittent J1 par le haut, passent R2 à R5, contournent J1 par la gauche et descendent sur J2 : DISP à l'extérieur, puis SCS, SI, SCLK.
- La nappe donne CS avant SI et le FPC SI avant SCS : SCS passe entre les pastilles de R3, qui est en 0603 pour cela (0,33 d'isolement de chaque côté).
- +3,3 V et RES sont à l'intérieur du faisceau, d'où la place de U1 entre J2 et la nappe. Son 5 V rejoint les bornes 6 et 7 de J2 par le sud de J2, sous la queue du FPC (40 mm en 0,3).
- EXTCOMIN est pris entre DISP et SCS : R10 est dans ce couloir, et R11 (0603, non posée) enjambe DISP vers l'oscillateur en option.

**Freerouting.** Le routage automatique a été essayé (Freerouting 2.4.1 sans interface, profil séparé, masse exclue) : `gen_kicad.py --force --freerouting`.
Il donne 0 violation mais laisse 1 liaison non routée (le +5 V entre les bornes 6 et 7 de J2), avec 2 segments sur la face avant et 2 vias de signal.
Le tracé scripté est donc retenu. Freerouting reste appelé pour les liaisons que ce tracé laisserait : il n'y en a aucune.
À savoir : l'export Specctra de KiCad transmet toutes les zones de règles comme interdites aux pistes, même celles qui n'interdisent que les composants. Le script ne les pose donc qu'après l'export.

**Vue 3D.** La bibliothèque KiCad installée n'a de modèle ni pour le Molex 200528-0070 ni pour le FH34SRJ : leurs modèles sont dessinés par `gen_kicad.py` (`adaptateur_ls027.3dshapes/`, VRML pour la vue, STEP jumeau écrit par `gen_freecad.py` pour l'export STEP avec substitution). Ils ont la fente, les contacts (dessus et dessous pour J2), les pattes sur les pastilles, les pattes de maintien et le verrou.
L'empreinte LCD1 (`LS027B7DH01_assemblage_3D`, sans pastille, hors BOM et hors fichier de placement) porte l'écran collé en face avant, le FPC plié jusque dans J2 et la nappe neuve : ce sont `freecad/ls027b7dh01.step` et `freecad/nappe_neuve.step`, à générer d'abord avec `gen_freecad.py`.
Ordre de génération : `gen_kicad.py --force`, puis `gen_freecad.py` (interface), puis `gen_kicad.py --rendus` (vue d'ensemble, schéma, planche 1:1 et rendus 3D sans toucher au PCB), puis `gen_plans.py`.

| Repère | Rôle | Pièce |
|---|---|---|
| J1 | nappe 7 c. vers la carte mère, brochage relevé (ci-dessous) | Molex 200528-0070 (contacts dessous, verrou avant) |
| — | nappe neuve, FFC 7 c. pas 1,0, type A, 203 mm | GCT 10-07-A-0203-C-4-08-4-T |
| J2 | FPC du Sharp (brochage de la spec, tableau 4-1) | Hirose FH34SRJ-10S-0.5SH(50), empreinte dans `adaptateur_ls027.pretty` |
| U1, C1-C3, R1 | 5 V (VDD = VDDA) depuis le 3,3 V, validé par LCD_RES_PWR, tiré bas par R1 | TI TPS60150DRVR (WSON-6 2 × 2 × 0,8, 80 µA à vide) ; 4,7 µ / 1 µ / 4,7 µ |
| R2-R5 | 1 k en série sur SCLK, SI, SCS, DISP : limitent le courant si l'écran est éteint | 0402, sauf R3 en 0603 (SCS passe dessous) |
| R6, R7 | rappels à 0 de SCS et DISP au démarrage | 100 k |
| C4, C5, C6 | DISP 0,1 µ, VDDA 0,1 µ, VDD 1 µ (Sharp, figure 9-1) | 0402 |
| R8, R10 | 0 Ω : EXTMODE et EXTCOMIN à 0 V, inversion COM logicielle (bit M1, 0,5 à 10 Hz) | posés |
| R9, R11, U2, R12, C7, C8 | option matérielle : EXTMODE = 5 V, EXTCOMIN = oscillateur à trigger de Schmitt d'environ 1,4 Hz (1 MΩ, 1 µF) alimenté par le 5 V | non posés (DNP) ; SN74LVC1G14DCKR, courant à mesurer ; R11 en 0603 (DISP passe dessous) |
| TP1, TP2 | +5 V, GND | pastilles Ø 1,0, repérées en sérigraphie |

Liaison directe avec le MSP430 en 3,3 V : la spec Sharp donne VIH mini 2,7 V et VIL maxi 0,15 V. Tous les composants sont au dos (face B).
La face avant est un plan de masse sous le verre. Des zones interdites aux composants couvrent le FPC et la nappe couchés au dos.
J2 : la pastille n porte la borne n du FPC Sharp (1 SCLK à droite vue de face, donc à gauche vue de dos).

## Fabrication chez JLCPCB

Dossier `jlcpcb/`, écrit par `gen_kicad.py` (ou seul, sans toucher au PCB, par `gen_kicad.py --jlc`) :

| Fichier | Usage |
|---|---|
| `adaptateur_ls027_gerbers.zip` | circuit : 2 couches, 63,8 × 47,1 mm, 1,0 mm, perçages PTH et NPTH séparés |
| `adaptateur_ls027_bom.csv` | assemblage, nomenclature (colonne « LCSC Part # », table `LCSC` de `gen_kicad.py`) |
| `adaptateur_ls027_cpl.csv` | assemblage, placement (18 composants, face « Bottom » seulement) |

Références LCSC, type et stock contrôlés sur le catalogue JLCPCB le 06/12/2026 :

- basic : C19666 (4,7 µF 16 V 0603), C52923 (1 µF 25 V 0402), C1525 (100 nF 0402), C25741 (100 k 0402), C11702 (1 k 0402), C21190 (1 k 0603), C17168 (0 Ω 0402) ;
- extended : C6369987 (J1, Molex 2005280070), C324723 (J2, Hirose FH34SRJ-10S-0.5SH(50)), C182429 (U1, TPS60150DRVR).
- Non montés : les composants DNP de l'option matérielle (R9, R11, U2, R12, C7, C8), TP1 et TP2 (pastilles nues).

Commande (panier du 07/12/2026, 30,44 $ hors port, sérigraphie en anglais) : 5 circuits nus (minimum de fabrication), dont 2 assemblés (minimum de l'assemblage Economic).

- FR-4, 2 couches, 1,0 mm, vert, **HASL sans plomb**, « Mark on PCB » : Remove Mark.
- Assemblage **Economic**, face du dessous, trous d'outillage ajoutés par JLCPCB.
- Pourquoi pas l'ENIG : il exclut l'assemblage Economic. L'assemblage Standard ajoute des rails, car la carte fait moins de 70 mm, et leurs restes gêneraient l'ajustement dans le logement (0,1 mm de jeu par côté).
- Placement : J1 et J2 sont placés au centre de leurs pastilles (`JLC_PAD_CENTER`), car leur origine KiCad est décalée de 0,5 et 1,65 mm du corps. Contrôlé sur l'aperçu de JLCPCB : pattes sur les pastilles, broche 1 de J1, J2 et U1 du bon côté.
- À vérifier dans l'analyse DFM après commande : l'emplacement des trous d'outillage (zones sans composants) et le placement final.

## Projet FreeCAD (06/12/2026)

`freecad/ls027_ensemble.FCStd`, généré par `gen_freecad.py` :

- avec l'interface (couleurs et vues) : `/Applications/FreeCAD.app/Contents/MacOS/FreeCAD gen_freecad.py` ;
- sans interface (géométrie, contrôles, coupes et STEP) : `/Applications/FreeCAD.app/Contents/Resources/bin/freecadcmd gen_freecad.py`.

Le script régénère tout le dossier `freecad/` (sauf `ref/`). Il exporte d'abord le PCB routé avec `kicad-cli`, sur une copie du projet KiCad où J1 et J2 reçoivent un STEP jumeau de leur VRML.

**Repère FreeCAD.** X = x des plans ; Y = 47,3 − y, l'origine étant au coin bas-gauche du logement ; Z = −z, avec la face avant du verre à Z = 0 et l'écran tourné vers +Z. La vue « Dessus » est la vue de face.

**Paramètres.** La feuille `Parametres` reprend tout `PARAMS` de `gen_plans.py`, plus les hypothèses propres au 3D : coque, épaisseurs des couches, nappe. Les volumes simples suivent la feuille par des expressions : coque, écran d'origine, couches du verre, zone active, adhésif. Le FPC plié, la nappe, le PCB et le gabarit sont des formes fixes : relancer le script après une modification.

**Contrôles du script.**

- Aucune interférence, en dehors de trois cas attendus : le FPC dans J2, la nappe dans J1, et le raidisseur du FPC dans J2.
- PCB KiCad recalé sur les plans à 0,01 près.
- Un seul point « à voir » : J1 descend à z = 4,64, soit 0,34 derrière le dos du PCB d'origine (4,30). C'est le point ouvert déjà connu sur la hauteur de J1.

**Empilement du verre, corrigé avec le modèle de référence.** De l'avant vers l'arrière :

- polariseur 0,23 ;
- verre CF 0,7, plus petit : retrait de 0,3 en haut, 0,45 sur les côtés et 2,0 en bas ;
- verre TFT 0,6, aux cotes du verre (62,8 × 42,82) ;
- film arrière 0,11.

Le FPC est collé sur la face avant du verre TFT, dans la bande de 2,0 laissée libre en bas. On retrouve ainsi sa sortie à 0,23 + 0,7 − ½ FPC = 0,88, comme sur la figure 8-1.
L'ancienne lecture (verre de 0,6 devant) plaçait le FPC dans l'épaisseur du verre arrière. Les plans n'en dépendaient pas, sauf le détail de la planche 5, qui est corrigé.

**Modèles 3D de l'écran trouvés.**

- Greg Davill, CERN-OHL-P-2.0 : couches de verre, zone active, FPC en bloc. Il est rangé dans `ref/` et inséré caché dans le projet, recalé sur notre verre TFT. Écarts mesurés : 0,05 au plus sur le verre, le verre CF, la zone active et la largeur du FPC.
- Beepy (sqfmi, MIT) : un bloc de verre, la zone active et un FPC simplifié.
- Azumo : modèle de la version à éclairage frontal, sur formulaire.

Aucun ne modélise le FPC plié réel : celui du projet vient de la spec et du tracé des plans.

**Coque.** Elle est modélisée en hypothèse locale : face avant de 1,5 percée de la fenêtre 56 × 36,5, et bords de 1,2 autour du logement 64 × 47,3, profonds de 4,3. Rien de la coque Multiplex n'est publié (voir ci-dessous).

**Modèle 3D de la radio.** Aucun modèle complet de la Royal evo ou de la ROYALpro n'a été trouvé (Thingiverse, Printables, Sketchfab, GitHub ; recherches web pour MyMiniFactory, Cults3D et rc-network ; GrabCAD non vérifié). On ne trouve que des pièces partielles :

- l'adaptateur LCD ST7565 de sloped-soarer : https://github.com/sloped-soarer/Royal_Hardware (KiCad, sans licence). Son contour de carte devrait reprendre le logement de l'écran d'origine, à comparer avec nos relevés ;
- des pièces internes pour loger une QX7 dans une coque Royal evo : https://www.thingiverse.com/thing:2821992 (FreeCAD, CC BY-NC) ;
- une coque d'antenne de module et un accessoire de pupitre (STL), sans rapport avec la fenêtre.

Pour la coque avant, il faudra relever les cotes sur la radio (épaisseur autour de la fenêtre, profondeur et dépouille des bords du logement, appuis arrière, vis du cadre) ou la numériser.

## Éclairage (évaluation)

- **Rétroéclairage : non.** Le LS027B7DH01 est réflectif, « légèrement transmissif » : transmission de 0,25 % selon la spec. Il faudrait environ 12 000 cd/m² derrière pour 30 cd/m² devant, et le PCB est collé au dos du verre.
- **Éclairage frontal : possible, une seule voie propre.** Azumo (ex FLEx Lighting) vend le LS027B7DH01 avec un film guide de lumière de 0,05 mm collé en usine, sous une couche de protection.
  Les références 11103-01, -03 et -06 diffèrent par le côté où le film s'enroule et par la sortie de la queue LED. Digi-Key a en stock les 11103-03-A1 et 11103-06-A1.
  Sources : fiches Azumo 11103-06 (06/2024) et FLEx 12369-01_T4 (11103-xx).
  - **Lumière :** une LED, IF 10 mA typ. (25 maxi), VF environ 3,0 V, VR maxi 5 V. 6 à 75 mW, 21 cd/m² à 60 mW.
  - **Contraste allumé :** 14 sur la fiche Azumo 2024, 10 sur la fiche FLEx 2020.
  - **Épaisseur : 2,08 au lieu de 1,64 (+0,44).** Pour garder 2,70, il faudrait un PCB de 0,6 (2,08 + 0,058 + 0,6 = 2,74). Sinon, le dos recule de 0,44.
  - **Longueur : 64,4 au lieu de 62,8.** Le film s'enroule autour d'un petit côté (environ 1,6 à 1,8 de plus). Cela fait 0,4 de trop pour le logement de 64 : il faut reprendre le logement de ce côté.
    Le verre se décale alors d'environ 0,8, ce qui reste dans la marge de 1,4 entre la zone active et la fenêtre.
  - **Queue LED :** 2 contacts au pas de 1,00, larges de 0,80, sur une languette d'environ 2,6 à 3,3. Elle se branche sur un ZIF 4 contacts au pas de 1,0 (Molex 503480-0400, 52745-0497, 54550-0471, 54548-0471, 505110-0492), ou se soude.
    Elle sort sur le grand côté du FPC Sharp, à environ 7 du bout, longue d'environ 29.
  - **À obtenir avant de commander :** le plan est « préliminaire ». Il faut le CAD Azumo (formulaire sur la page produit) pour la variante, le côté de l'enroulement et la sortie de la queue.
    Il faut aussi confirmer le contenu : Digi-Key classe la pièce en « Optical Film », mais les fiches décrivent un écran Sharp avec le film collé.

  Côté électronique, une résistance depuis le 3,3 V ne laisse qu'environ 0,3 V de marge sur VF : le courant varierait trop.
  Mieux vaut alimenter la LED depuis le +5 V (environ 200 Ω pour 10 mA), commutée par un MOSFET N en PWM. La pompe TPS60150 fournit 140 mA, donc assez.
- **Guide DIY (PMMA gravé + LED latérales) : déconseillé.** Il ajoute 0,5 à 1 mm, la lame d'air fait chuter le contraste d'environ 14 à environ 3, et il faut s'attendre à des points chauds. La spec Sharp impose aussi de protéger le driver de grille de la lumière.

## Raccordement électrique

Brochage de la nappe relevé le 01/12/2026 sur le connecteur LCD de la carte mère (partie gauche de la carte, radio vue de dos, capot retiré).
Ce connecteur est vertical, la nappe s'y insère en force, et ses contacts sont sur la paroi côté haut de la radio. Le contact 1 est celui de gauche.

| Contact | Signal | MSP430F149 | Sur l'adaptateur |
|---|---|---|---|
| 1 | GND | — | VSS, VSSA |
| 2 | A0 | broche 28, P3.0 | DISP |
| 3 | SI | broche 29, P3.1 | SI |
| 4 | CS | broche 30, P3.2 | SCS |
| 5 | SCL | broche 31, P3.3 | SCLK |
| 6 | RES | broche 43, P4.7 | validation de la pompe 5 V |
| 7 | 3,3 V | — | entrée de la pompe 5 V |

Avec une nappe de type A et un J1 à contacts dessous, bouche vers le bas, la pastille n de J1 porte le contact n (`gen_kicad.py` le vérifie).
Avec une nappe de type D (contacts opposés), il faudrait un connecteur à contacts dessus et l'ordre s'inverserait.

Les 7 fils d'origine suffisent : SCL → SCLK, SI → SI, CS → SCS (actif haut, comme l'origine), A0 → DISP, RES → validation de la pompe de charge 5 V.
Le 3,3 V de la nappe alimente la pompe de charge U1 (TPS60150). Par défaut, EXTMODE et EXTCOMIN sont reliés à VSS : l'inversion COM passe par le bit M1.
Le tableau détaillé est dans `plans/index.html`.

## Firmware (15/12/2026)

Écran monté et raccordé le 15/12/2026. Le pilote est `firmware/openroyal/src/ls027.c`, compilé par défaut (`LCD=ls027`) dans le firmware de diagnostic et dans le firmware complet ; description dans `firmware/openroyal/README.md`.

- **Sur la radio :** le pilote a affiché l'écran de diagnostic le 15/12/2026, dans sa première version (image de 132 × 64 étirée). Le dessin à la résolution de l'écran, écrit le même jour, est vérifié sur PC seulement.
- **Dessin :** tout est dessiné aux points de l'écran, sur les 380 × 240 visibles : texte en 14 × 28 (22 caractères sur 8 lignes), grands caractères lissés, traits de 2 points, pictogrammes redessinés. L'image est rendue par bandes de 6 lignes ; seules les lignes de texte qui changent sont redessinées et envoyées (0,1 s pour un déplacement de curseur, 0,2 à 0,3 s pour un écran entier, mesurés au banc).
- **Liaison :** SPI à 1,33 MHz (la spec donne 1 MHz typ., 2 MHz maxi, états d'horloge de 200 ns mini ; avec R2-R5 de 1 kΩ en série, 2 MHz ne garde qu'une marge de 10 à 20 % sur ces états : option `LCD_SPI_DIV=4`, à essayer avant de l'adopter), donnée posée un demi-cycle avant le front montant. L'USART du MSP430 envoie le bit de poids fort en premier : la commande porte M0 dans son bit 7 et l'adresse de ligne est envoyée bits retournés.
- **Inversion COM** par M1 toutes les 500 ms (fCOM = 1 Hz, pour 0,5 à 10 Hz admis).
- **Mise en marche :** RES à 1 (5 V), 20 ms, effacement (M2), 50 ms, DISP à 1. **Arrêt :** effacement, 50 ms, DISP à 0, 50 ms, RES à 0.
- **Options si le montage diffère des plans :** `LCD_ROTATE=1` (image tournée d'un demi-tour), `LCD_LEFT=n` (points cachés à gauche, 10 par défaut pour une fenêtre centrée).
