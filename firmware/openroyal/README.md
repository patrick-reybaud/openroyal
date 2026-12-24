# OpenRoyal — firmware maison de la Royal evo / ROYALpro

Ce dossier contient trois programmes pour la carte MPX 4040370 :

| Programme | Dossier | Rôle |
|---|---|---|
| chargeur | `boot/` | MSP430F2618 seulement : démarre l'application, la met à jour par la prise multifonction, relie cette prise au module HF (`boot/README.md`) |
| firmware de diagnostic | `src/` | pilote le matériel et affiche toutes les entrées brutes (ce document) |
| firmware complet | `app/` | menus, mémoires de modèles, liaison CRSF (`app/README.md`) |

## Deux microcontrôleurs

La carte d'origine porte un MSP430F149. Le 23/12/2026, celui de la radio de travail a été remplacé par un
**MSP430F2618**, de même boîtier et de même brochage. Les sources se compilent pour l'un ou l'autre (`MCU=f2618`,
le défaut, ou `MCU=f149`) ; ce qui change est décrit dans `src/mcu.h` :

| | MSP430F149 | MSP430F2618 |
|---|---|---|
| Flash | 60 Ko ; programme 49,6 Ko, 17 modèles | 116 Ko ; programme 91 Ko, 36 modèles (`src/flashmap.h`) |
| RAM | 2 Ko | 8 Ko |
| Chargeur | Multiplex, en 0x1000 | OpenRoyal, en 0xF000 (`boot/`) |
| Liaisons série | USART0 (écran), USART1 (module HF) | USCI_B0 (écran), USCI_A1 (module HF), USCI_A0 (prise multifonction) |
| Envoi à l'écran Sharp | par le programme, 2 ms par bande de 6 lignes | par le contrôleur DMA, sans le processeur |
| Dessin | 40 bandes de 6 lignes | 8 bandes de 30 lignes, deux tampons |
| Liaison CRSF | alternat sur un fil | un fil par sens (`HF_WIRES`) |

**État du MSP430F2618 : chargeur et mémoires dans la radio depuis le 24/12/2026, écrits par la sonde et relus
identiques ; firmware complet 0.19 depuis le même jour à 22 h 04 (les versions 0.10 à 0.19 y ont été flashées
l'une après l'autre ce jour-là ; le détail de chacune est dans `app/README.md`).** Vu sur la radio : démarrage sur
le quartz de 8 MHz sans défaut d'oscillateur, veille interrupteur sur arrêt, écran (envoi par le DMA) et mélodie de
démarrage normaux, mise en marche conforme, émission après ENTER sans redémarrage, page de test des organes.
Restent à confirmer à l'usage : étalonnage en deux temps, enregistrement, menus, liaison avec le module passé en
émetteur, chargeur par la prise multifonction (liste dans `app/README.md`).
Point ouvert : des redémarrages en rafale comptés radio éteinte, sonde branchée, peut-être dus au seul branchement
d'essai (à refaire sonde débranchée). Le firmware complet, le firmware de diagnostic et le chargeur tournent aussi dans un simulateur
du microcontrôleur écrit pour cela (`tools/msp430emu.c`), qui exécute les binaires tels quels.

### Ce que le MSP430F2618 apporte à l'affichage

L'écran Sharp garde son image : seules les lignes de texte qui changent lui sont renvoyées. Sur le MSP430F149, une
ligne de texte était dessinée en 5 passes (5 bandes de 6 lignes, faute de RAM), chacune envoyée octet par octet
par le programme. Sur le MSP430F2618 :

- **Une ligne de texte se dessine en une passe**, dans un tampon de 30 lignes : la scène n'est parcourue qu'une
  fois au lieu de cinq.
- **Le tampon est rangé comme la trame de l'écran** (commande, adresse de chaque ligne, points, remplissage) : il
  part tel quel, sans recopie.
- **Le contrôleur DMA l'envoie** : il fournit un octet à l'USCI_B0 chaque fois qu'elle en demande un, et ne prend au
  processeur que quelques cycles par octet. `ls027_send_lines` rend la main en 0,15 ms ; les 9,4 ms d'une trame de
  30 lignes (à 1,33 MHz) s'écoulent pendant que le programme calcule les voies et dessine la ligne suivante.
- **Seules les lignes utiles partent** : le haut et le bas d'une ligne de texte sont le plus souvent blancs, et ce
  qui est blanc dans la bande dessinée comme à l'écran n'est pas renvoyé (`lines_due`, `app/screen.c`). La trame
  commence à la première ligne due et s'arrête à la dernière.
- **Deux tampons** : la ligne suivante se dessine dans l'un pendant que l'autre part.
- **Image tournée d'un demi-tour sans calcul** (`LCD_ROTATE=1`) : le DMA lit le tampon à reculons et l'USCI envoie le
  bit de poids faible en premier.
- Le processeur étendu décale de plusieurs bits en une instruction, et le multiplieur matériel sert comme avant.

Mesuré au banc (`make -C app bench`), même scénario de touches, même puce, liaison à 1,33 MHz, de l'appui de la
touche à la dernière ligne changée à l'écran :

| | Envoi par le programme (`LCD_DMA=0`) | Envoi par le DMA (défaut) |
|---|---|---|
| Menu entier remplacé | 237 ms | 96 ms |
| Curseur déplacé d'une ligne | 73 ms | 40 ms |
| Écran avec courbe | 338 ms | 123 ms |

Ces durées comprennent 15 ms d'anti-rebond et le calcul des voies (3 ms toutes les 10 ms) ; elles datent d'avant la
0.13, où une touche est retenue sur deux conversions distinctes de sa voie, soit 16 à 42 ms : compter une quinzaine
de millisecondes de plus. Les 19 écrans du
scénario sont identiques au point près dans les deux cas, et identiques à ceux du MSP430F149. Les interruptions de
la radio ne sont pas comptées au banc.

`LCD_DMA=0` garde l'ancien envoi sur le MSP430F2618 : c'est le repli si le DMA posait un problème sur la radio.

### Ce qui cadence l'affichage, et les deux options qui l'accélèrent

Avec le DMA, c'est la liaison vers l'écran qui donne le rythme : 30 lignes font 1 562 octets, soit 9,4 ms à
1,33 MHz, quand leur dessin en prend 3 à 5. Trois leviers, mesurés au banc le 24/12/2026 sur le même scénario
(de l'appui à la dernière ligne changée ; moyenne des 15 derniers appuis du scénario, puis trois cas) :

| | Moyenne | Menu entier remplacé | Curseur déplacé | Écran avec courbe |
|---|---|---|---|---|
| Avant (bandes entières) | 75 ms | 96 ms | 36 à 40 ms | 121 ms |
| Lignes utiles seulement (défaut) | 66 ms | 87 à 94 ms | 36 ms | 117 ms |
| + `LCD_SPI_DIV=4` (écran à 2 MHz) | 59 ms | 72 à 85 ms | 32 à 35 ms | 107 ms |
| + `CPU_MHZ=12` seul | 60 ms | 81 à 87 ms | 33 ms | 90 ms |
| + `LCD_SPI_DIV=4 CPU_MHZ=12` | 46 ms | 59 à 64 ms | 27 ms | 69 ms |
| + `LCD_SPI_DIV=4 CPU_MHZ=16` | 44 ms | 60 à 61 ms | 26 ms | 65 ms |

- **`LCD_SPI_DIV=4`** : la liaison à 2 MHz, limite de la spécification de l'écran (voir « Liaison »). Seule, elle
  rapporte peu : à 8 MHz le dessin et le calcul des voies deviennent alors ce qui retarde la bande suivante.
- **`CPU_MHZ=12`** (ou 16) : le processeur sur l'oscillateur interne, à son réglage d'usine de 12 ou 16 MHz, le
  quartz de 8 MHz restant l'horloge de tous les périphériques (`src/board.h`, `clock_init` dans `src/hal.c`). Le
  MSP430F2618 n'a ni boucle à verrouillage de phase ni multiplicateur d'horloge : c'est son seul moyen de dépasser
  le quartz sans le changer. L'oscillateur interne n'est juste qu'à 1 % près, ce qui ne gêne pas : base de temps,
  débit CRSF, écran, flash, buzzer et chien de garde restent comptés sur le quartz. Le calcul des voies passe de
  2,9 à 1,9 ms, et la cadence des trames CRSF, 94 Hz à 8 MHz dans le simulateur, remonte à 98,5 Hz.
  Tension d'alimentation minimale donnée par la fiche technique : 2,7 V pour 12 MHz, **3,3 V pour 16 MHz**. 3,3 V
  est la tension nominale de la carte : 16 MHz y est donc à la limite, sans marge, et la tension aux broches du
  microcontrôleur n'a pas été mesurée (le seul relevé du projet, 3,2 V à une décimale dans
  `analysis/HARDWARE_MAP.md`, est pris sur le rail commuté des périphériques ; à 3,2 V la fiche n'autoriserait que
  15,3 MHz environ). `CPU_MHZ=16` n'apporte presque rien de plus que 12 : essayer 12 MHz d'abord, et ne retenir 16
  qu'après avoir mesuré 3,3 V au moins entre la broche 1 ou 64 et la masse, radio en marche. La compilation le
  rappelle par un avertissement. Le chargeur (`boot/`) reste à 8 MHz.

Les deux options sont vérifiées dans le simulateur seulement (`make test-complet CPU_MHZ=12 LCD_SPI_DIV=4`) : le
défaut reste 8 MHz et 1,33 MHz tant qu'elles n'ont pas été vues sur la radio.

Niveau d'optimisation, mesuré sur le même banc pour le firmware entier : `-O2` donne 2,5 % sur l'affichage et 11 %
sur le calcul des voies pour 9,7 Ko de plus ; `-O3`, 5 % et 20 % pour 30 Ko (81 Ko au banc, pour 90 disponibles) ;
`-Ofast` est `-O3` plus des libertés sur les nombres à virgule flottante, dont le firmware ne se sert pas. Le
firmware reste donc en `-Os`, `src/hd.c` en `-O2` : la place existe sur le MSP430F2618, mais le gain est faible à
côté de celui des deux options ci-dessus.

## Ce que fait le firmware de diagnostic

Première étape du plan de validation de `spec/FIRMWARE_SPEC.md` : un firmware de mise en route qui pilote le matériel
et affiche toutes les entrées brutes. Sur le MSP430F149, **il a tourné sur la radio à partir du 22/11/2026**
(démarrage par le chargeur d'origine, LED, écran, relevé des organes).

- Horloge sur le quartz 8 MHz, tick de 1 ms, chien de garde arrêté dès le démarrage (il sera activé plus tard, EX-03).
- **Extinction et veille** : interrupteur sur arrêt pendant 100 ms → HF coupée, écran éteint, sorties à l'état de veille du firmware d'origine, sommeil profond ; réveil et redémarrage complet au retour de l'interrupteur. Extinction aussi si la batterie reste sous 6,00 V pendant 5 s.
- Écran d'origine (ST7565) ou Sharp LS027B7DH01, au choix à la compilation : grille de texte 22 × 8 et dessin graphique, rendus par tranches à la résolution de l'écran choisi.
- Acquisition : 7 entrées analogiques filtrées, courant batterie, 8 voies du multiplexeur, toutes les 2 ms.
- Digi-adjusteurs en quadrature ; le n° 1 règle le contraste en direct (écran d'origine, écran de texte).
- Buzzer (bip au démarrage), LED clignotante.
- CRSF : construction de la trame des 16 voies, analyse des trames reçues (statistiques de liaison, batterie).
  Émission **désactivée par défaut** ; `make CRSF_ENABLE=1` envoie les 4 axes de manche à 100 Hz pour un essai sur table.

## Écran : d'origine ou Sharp LS027B7DH01

Le firmware se compile pour l'un des deux écrans, par la variable `LCD` (les mêmes options valent pour `app/`) :

| Option | Écran |
|---|---|
| `LCD=ls027` (défaut) | Sharp LS027B7DH01 (400 × 240, à mémoire) sur l'adaptateur de `hardware/ecran_ls027b7dh01/` |
| `LCD=st7565` | écran d'origine, 132 × 64, contrôleur de la famille ST7565 |
| `LCD_ROTATE=1` | LS027 : image tournée d'un demi-tour, si elle apparaît tête en bas |
| `LCD_LEFT=n` | LS027 : points cachés par le boîtier à gauche de l'image, 0 à 20 (défaut 10 : image centrée dans la fenêtre) |

Un firmware compilé pour le mauvais écran n'affiche rien d'utilisable, sans risque pour l'écran.

### Dessin à la résolution du LS027

Les écrans gardent leur organisation (22 caractères sur 8 lignes, mêmes emplacements), mais tout est dessiné aux
points de l'écran, sur les 380 × 240 visibles dans la fenêtre du boîtier :

| Élément | Sur le LS027 |
|---|---|
| Texte | police de 14 × 28 points au pas de 17, ligne de 30 points ; minuscules, accents du français, majuscules accentuées |
| Grand texte (chronomètres, titres d'accueil) | la même police doublée, diagonales lissées au point près (algorithme EPX) |
| Étiquettes de la vue de diagnostic | petite police de 10 × 18 points |
| Traits, cadres, filets | 2 points d'épaisseur |
| Courbes (expo, servo) | tracé continu, 24 valeurs reliées par des segments |
| Pictogrammes des menus | redessinés en 12 points de large |
| Pictogrammes des types de modèles | redessinés en 90 × 60 points |
| Vue de diagnostic | vrais cercles pour les digi-adjusteurs et les touches |

Les écrans placent leurs éléments sur une grille de 132 × 64 unités, celle de l'écran d'origine : le même code
d'interface sert aux deux écrans. `src/gfx_hd.c` et `app/draw_hd.c` convertissent les unités en points (une cellule de
texte de 6 unités = 17 points, une ligne de 8 unités = 30 points) et dessinent chaque élément à la résolution de
l'écran ; `src/gfx.c` et `app/draw.c` font le dessin au point pour l'écran d'origine.

**Polices.** Lettres, chiffres et signes viennent de Terminus Font gras (28 et 18 points), de Dimitar Toshkov
Zhekov, sous licence SIL Open Font License 1.1 : `tools/fonts/` contient les deux fichiers d'origine et le texte de
la licence, `tools/gen_font_hd.py` en tire `src/font_hd.c`. Les pictogrammes sont des dessins propres au projet.
Sur l'écran d'origine, la police 5 × 7 reste celle du projet.

**Rendu.** Pas d'image complète en RAM (12 000 octets) : l'image est découpée en bandes, et la scène est redessinée
pour chaque bande dans un tampon (`src/hd.c`). L'écran garde son image : seul ce qui change lui est envoyé. Sur le
MSP430F149, 40 bandes de 6 lignes, un tampon de 300 octets, une bande envoyée en 2 ms au tour de boucle suivant ;
sur le MSP430F2618, 8 bandes de 30 lignes, deux tampons de 1 562 octets, envoi par le DMA (voir plus haut).

**Ce qui change.** Envoyer une bande coûte plus que la dessiner, et dessiner coûte déjà : le firmware complet
(`app/screen.c`) ne dessine donc que ce qui a changé. L'écran est parcouru ligne de texte par ligne de texte (8
« pages » de 30 lignes). Pour chacune, un relevé fait passer l'interface sans rien dessiner : chaque primitive qui
touche la page note ses arguments dans une signature de 32 bits (`hd_survey`, `hd_signature`). Signature inchangée :
page suivante. Sinon ses 5 bandes sont dessinées et envoyées, sauf une bande blanche que l'écran montre déjà
blanche (MSP430F2618 : sa bande de 30 lignes, réduite aux lignes qui ne sont pas blanches des deux côtés). Un tour d'écran inchangé coûte 8 relevés de 0,3 à 1 ms ; une page par seconde est renvoyée d'office. Le
firmware de diagnostic, plus simple, compare une empreinte des points de chaque bande (`ls027_band`).

Après une touche, la ligne sélectionnée est redessinée la première, puis l'écran de haut en bas : c'est elle que
l'œil suit. Le curseur que montre une ligne de menu est relevé une fois pour ses 5 bandes : un digi-adjusteur qui
le déplace entre deux bandes ne laisse pas une ligne à moitié sélectionnée.

**Durées sur le MSP430F149**, mesurées au banc (`make -C app bench MCU=f149`) avec les réglages d'une radio en CRSF
100 Hz, à partir de l'appui d'une touche, dont 15 ms d'anti-rebond (16 à 42 ms depuis la 0.13). À 1,33 MHz : curseur déplacé en 70 à 100 ms, écran
entièrement nouveau en 170 à 330 ms. À 2 MHz : la nouvelle sélection est complète à 36 ms et l'ancienne effacée à
60 ms, un écran entier prend 140 à 300 ms. Le premier dessin (signatures absentes, décalages en boucle de
bibliothèque) donnait 140 à 870 ms et 350 à 800 ms. Limite du matériel : une ligne de texte, c'est 1 500 octets à
envoyer, soit 6 ms à 2 MHz, plus son dessin par un processeur à 8 MHz dont le calcul des voies prend un tiers.
Compilation : `-Os` partout, sauf le module de dessin `src/hd.c` en `-O2` (412 octets pour 11 % de temps de dessin en
moins, écrans identiques au banc). Le firmware entier en `-O2` ferait 62 Ko pour 49,6 Ko de flash. Le calcul des voies
reste en `-Os` : `-O2` y gagnerait 16 % pour 3,5 Ko, mais c'est le code qui pilote le modèle et le banc n'en contrôle
pas les sorties. Essai sans suite : une liste d'affichage rejouée pour les bandes d'une même ligne (1 Ko pour 12 %). Sur un MSP430, tout décalage de plusieurs bits est une
boucle : `src/bits.h` regroupe ceux qui restent sur le trajet d'un point ou d'une voie.

**Liaison** (`src/ls027.c`). SPI à 1,33 MHz (`LCD_SPI_DIV=6` ; 4 donne 2 MHz, limite de l'écran, 11 % de mieux sur
un écran entier à 8 MHz et 23 % avec `CPU_MHZ=12`, à n'adopter qu'après essai : les signaux passent par 1 kΩ en série) sur l'USART0 par la nappe d'origine : P3.2 → SCS, P3.0 (A0) → DISP, P4.7
(RES) → validation du 5 V de l'écran. Séquences de mise sous tension et d'arrêt de la spécification Sharp
(effacement, puis DISP). Inversion COM par le bit M1, toutes les 500 ms. Cet écran n'a pas de contraste : le
réglage est sans effet.

**Vérifications sur PC.** `make test` compare le rendu, point par point, à un modèle écrit indépendamment
(surfaces, glyphes, glyphes doublés, images), puis fait tourner le pilote face à un modèle de l'écran écrit d'après
la spécification Sharp (trames, adresses, image obtenue, séquences d'alimentation, inversion COM, délais de SCS),
dans les deux sens de montage. `make preview` et `make -C app sim` écrivent les écrans en 400 × 240.

**Sur la radio.** Le pilote a affiché l'écran de diagnostic sur le LS027 le 15/12/2026, dans sa première version
(image de 132 × 64 étirée). Le dessin à la résolution de l'écran n'a pas encore été essayé sur la radio : voir
« À contrôler » dans `app/README.md`.

## Chaîne de commande (lot 1 du portage ROYALpro)

`src/mixer.c` reprend le calcul de la ROYALpro pour la voilure fixe : réglages des commandes par phase de vol (expo,
course, dual-rate, trim centré), fondu entre phases, temporisations, Combi-Switch, mixage de commande, coupure des gaz,
mixages libres à 5 parts, différentiel, courbe d'étalonnage de chaque servo. `src/templates.c` contient les cinq mixages
prédéfinis et les six modèles de base. Détail et état de chaque fonction : `spec/FEATURES_ROYALPRO.md`.

Ce code est **testé sur PC** (`make test`, une centaine de vérifications) et compilé pour le MSP430 (5,7 Ko), mais il
n'est **pas encore appelé** par `main.c` : il lui manque la couche d'entrées (lot 2), qui dépend du relevé des touches
et interrupteurs sur la radio.

## Écran de diagnostic

Par défaut, une **vue graphique de la façade** (`src/diagview.c`) : chaque organe est dessiné à sa place et bouge
en direct. Aperçu sur PC, sans la radio : `make preview` → `build/host/diag_repos.png` et `diag_actif.png`.

```
 (digi) L           BAT 07.42            G (digi)     coins : digi-adjusteurs et interrupteurs,
 O ▭      N         M6=04              I      ▭ J     à leur place sur la façade
 M ○   ┌──────┐     RAW 1124     ┌──────┐   ○ H       centre : dernière voie du multiplexeur qui a
 P ▯   │  ▪   │  E ▮ 2047 ▮ F    │   ▪  │   ▯ K               changé, son code, sa mesure brute
       └──────┘     2047         └──────┘             manches, curseurs E et F (mesures brutes)
 H 2047      ✚   ▫▫▫▫▫▫   ✚      H 2047               croix de trim, clavier (2 rangées)
 V 2047          ▫▫▭▭▫▫          V 2047               mesures brutes des manches
```

Disposition relevée sur une photo de la façade. L, N, G, I, P et K basculent d'avant en arrière : dessinés
verticaux. O et J, sur les côtés du boîtier, basculent de gauche à droite : dessinés horizontaux.
Pendant un appui sur le clavier, le texte du centre donne le minimum et le maximum de la mesure brute.

- Interrupteur 3 positions : curseur à un bout, au milieu ou à l'autre bout. 2 positions : à un bout ou à l'autre.
  Touche (M, H) : rond qui se remplit. Digi-adjusteur : repère qui tourne d'un pas par cran, centre plein à l'appui.
- Touche de trim ou du clavier enfoncée : case pleine.

Le point de chaque manche est mis à l'échelle sur la plage observée depuis la mise en marche : il faut amener
une fois les manches en butée pour qu'il parcoure toute la case.

**Vérifié sur la radio** (relevé du 22/11/2026, `analysis/HARDWARE_MAP.md`) : manches, curseurs, croix de trim,
interrupteurs, touches M et H, digi-adjusteurs, codes de 9 touches du clavier sur 11.
P est monté à l'envers de K (relevé sur la radio) : son levier est en bas quand le bit vaut 0.
**Reste à relever** : mesures brutes de la 4ᵉ et de la 6ᵉ touche de la rangée du haut
du clavier. Tout se corrige dans les tables en tête de `src/diagview.c`.

`make DIAG_TEXT=1` donne l'ancien écran de texte, avec toutes les mesures brutes à la fois (dont X9 et I7) :

```
OPENROYAL 0.1   7.42V      tension batterie
H1 2047 V1 2047            manches : A2, A1
H2 2047 V2 2047                      A0, A3
S1 2047 S2 2047            curseurs : A5, A4
X9 0000 I7 0123 LQ---      broche 11, courant (A7), qualité de liaison
M0 0000 1 0000 2 0000      voies 0 à 2 du multiplexeur (interrupteurs)
M3 0000 4 0000 5 0000      voies 3 à 5
M6 0000 E+000 +000         voie 6 (clavier), compteurs des deux digi-adjusteurs
```
Valeurs sur 0–4095. Sur cet écran, le digi-adjusteur n° 1 règle le contraste.

## Compiler

```
make                       # firmware de diagnostic pour le MSP430F2618 : build/f2618/openroyal.hex
make MCU=f149              # pour la carte d'origine : build/stub/openroyal.hex, entrée rangée en 0xFFFC
make MCU=f149 LAYOUT=standalone   # carte d'origine, sans chargeur : écrit aussi le vecteur de reset 0xFFFE
make CRSF_ENABLE=1         # avec émission CRSF d'essai
make DIAG_TEXT=1           # écran de diagnostic en texte au lieu de la vue graphique
make LCD=st7565            # pour l'écran d'origine (défaut : LCD=ls027)
make LCD_DMA=0             # MSP430F2618 : envoi à l'écran par le programme
make -C boot               # chargeur du MSP430F2618 : build/boot/openroyal-boot.hex
make preview               # aperçu sur PC de la vue graphique : build/host/ (132 × 64) et build/host/ls027/ (400 × 240)
make test                  # tests sur PC : CRSF, chaîne de commande, dessin (deux géométries) et pilote du LS027
make test-boot             # le chargeur dans le simulateur, face à l'outil de mise à jour (une minute)
make test-complet          # l'image complète de la radio dans le simulateur
```
Compilateur : GCC MSP430 de TI, installé dans `toolchain/` (binaires Intel, exécutés via Rosetta).
Firmware de diagnostic avec le LS027 : 12,1 Ko de flash et 3,6 Ko de RAM sur le MSP430F2618 (11,5 Ko et 880 octets
sur le MSP430F149). Les objets sont rangés par jeu d'options (`obj-…`) : changer d'option ne demande pas de
`make clean`.

Sur le MSP430F2618, le firmware de diagnostic prend la place de l'application, derrière le chargeur :
`./scripts/flash.sh diag`, ou `./scripts/update.sh diag` par la prise multifonction.

### Le simulateur du microcontrôleur

`tools/msp430emu.c` exécute les images `.hex` de la radio en comptant les cycles. Pour le MSP430F2618, il simule le
processeur étendu, la flash et son verrou, les défauts d'oscillateur, l'USCI_B0 et le DMA qui l'alimente, l'écran
Sharp (qui refuse une trame mal formée ou une sélection relâchée trop tôt), les deux liaisons série, le Timer A, le
convertisseur et leurs interruptions, le reset par le chien de garde et la veille. Trois usages :

- `make -C app bench` : durées (dessin, envoi, calcul) et délai d'affichage après chaque touche d'un scénario ;
- `make test-complet` : l'image complète, derrière le chargeur, de la mise en marche à l'arrêt et au réveil ;
- `make test-boot` : le chargeur, sa liaison série reliée à un pseudo-terminal, face à l'outil PC.

Il est écrit d'après les notices de TI : il vérifie que le programme fait ce que la notice demande, pas que la
notice a été bien lue. Durées des instructions : tableaux 4-8 à 4-19 de la notice de la famille.

## Fichiers

| Fichier | Rôle |
|---|---|
| `src/mcu.h`, `src/flashmap.h` | choix du microcontrôleur ; partage de la mémoire du MSP430F2618 |
| `boot/` | chargeur du MSP430F2618 (`boot/README.md`) |
| `src/board.h` | broches et interfaces des modules |
| `src/hal.c` | horloges, ports, tick, ADC et multiplexeur, encodeurs, buzzer, extinction |
| `src/lcd.c`, `src/font5x7.c` | écran du firmware de diagnostic (grille de texte, écran d'origine ou LS027) ; la police est générée par `tools/gen_font.py` |
| `src/ls027.c`, `src/ls027.h` | écran Sharp LS027B7DH01 : liaison, alimentation, envoi d'une bande par le programme ou par le DMA (`ls027_send`), d'une partie de bande par le DMA (`ls027_send_lines`), ou seulement si son empreinte a changé (`ls027_band`) |
| `src/st7565_spi.h` | liaison SPI de l'écran d'origine, sur l'un ou l'autre microcontrôleur |
| `src/hd.c`, `src/hd.h` | dessin à la résolution du LS027, bande par bande : surfaces, glyphes, glyphes doublés, disques, images ; relevé d'une zone sans la dessiner et signature |
| `src/bits.h` | décalages sans boucle (octet de poids fort, quartets, rotation), en assembleur sur le MSP430 et en C sur PC |
| `tools/msp430emu.c` | simulateur du MSP430F149 et du MSP430F2618 à cycles comptés (voir « Le simulateur du microcontrôleur ») |
| `tools/flashmap.py`, `tools/gen_ld.py`, `tools/add_crc.py` | MSP430F2618 : lecture du partage de la mémoire, script d'édition de liens de l'application, descripteur et somme de contrôle |
| `src/gfx_hd.c` | les fonctions de `gfx.h` pour le LS027 : unités de la grille converties en points |
| `src/font_hd.c`, `tools/gen_font_hd.py`, `tools/fonts/` | polices du LS027, générées depuis Terminus Font (OFL 1.1) ; pictogrammes des menus |
| `src/gfx.c`, `src/font3x5.c` | écran d'origine : dessin page par page (pas d'image complète en RAM), petite police des étiquettes |
| `src/diagview.c` | vue graphique de la façade : tables des organes et dessin, sans dépendance matérielle |
| `src/crsf.c` | protocole CRSF, sans dépendance matérielle |
| `src/uart_hf.c` | liaison série vers le module HF : USART1 ou USCI_A1, un fil par sens ou alternat |
| `src/model.h` | données d'un modèle (294 o), définitions des mixages libres |
| `src/mixer.c`, `src/mixer.h` | chaîne de commande, sans dépendance matérielle |
| `src/templates.c` | mixages prédéfinis et modèles de base |
| `src/main.c` | écran de diagnostic et boucle principale |
| `tests/test_crsf.c`, `tests/test_mixer.c` | tests sur PC |
| `tests/test_battery.c` | test de la mesure de tension de l'accu (`src/battery.h`) : bruit, mise en marche, variations, étalonnage |
| `tests/preview_diag.c`, `tools/pbm2png.py` | aperçu sur PC de la vue graphique |
| `tests/test_hd.c` | test du dessin à la résolution du LS027, face à un modèle point par point |
| `tests/test_ls027_driver.c`, `tests/host/msp430.h` | test de bout en bout du pilote LS027 (envoi par le programme) : le pilote réel, compilé sur PC avec de faux registres, face à un modèle de l'écran qui décode les trames |
| `tests/test_boot.py` | essai du chargeur dans le simulateur, face à l'outil PC |

## Limites connues

- Les seuils de décodage des touches et interrupteurs ne sont pas encore écrits : il faut d'abord les relevés de l'écran de diagnostic.
- Pas de calibration des manches, de mixage, de modèles ni de stockage en flash.
- Le coefficient de tension batterie est celui du firmware d'origine, non vérifié sur votre carte. La mesure est
  lissée (`src/battery.h`) ; elle ne s'étalonne que dans le firmware complet (`app/` : Setup, Émetteur, Tension accu).
- Écran d'origine : contraste par défaut 0x0F, réglable de 0x09 à 0x19 par le digi-adjusteur n° 1 : valeurs du firmware d'origine 1.40
  (routines 0xE2D8 et 0xE274). Une première version démarrait à 0x20 et rendait l'écran entièrement noir.
