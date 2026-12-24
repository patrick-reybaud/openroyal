# OpenRoyal — firmware complet

Firmware complet pour la Royal evo 7 : même logique d'utilisation que la ROYALpro (six menus appelés chacun par une
touche, écrans d'état que l'on fait défiler, réglage par les flèches ou un digi-adjusteur), avec une police, des
dessins, des textes, des tables de menus et un format de données propres au projet. Rien n'y est repris du firmware
Multiplex : la notice a servi de modèle pour l'organisation des écrans, pas pour leur contenu.

Types de modèles : avions (AVION, ACRO, HOTLINER, DELTA, EMPEN-V), planeurs (PLANEUR, 4-VOLETS, LANCE-MAIN),
multirotor ou tout engin à contrôleur de vol (MULTI), engins de surface (VOITURE, BATEAU, PELLETEUSE, VOILIER,
BAT.COURSE). Le MSP430F149 garde les douze types de la 0.17 (BASIC pour AVION, CHAR pour PELLETEUSE, sans les
deux derniers).

**État (version 0.19, 24/12/2026) : dans la radio à MSP430F2618, flashée par la sonde et relue identique. Vus sur
la radio au fil des versions : écran par le DMA, mélodie, mise en marche (écran de démarrage d'une seconde, écrans
d'attention), émission après ENTER sans redémarrage, page de test des organes (0.14). Attendent encore un retour à
l'usage : étalonnage en deux temps, correctifs du clavier, tension de l'accu, dessin de l'écran Sharp revu dans la
0.18, liaison avec un récepteur, et le reste de la liste « À contrôler au premier essai sur la radio ».**
**Version 0.11 (24/12/2026, dans la radio depuis la 0.12) : affichage plus rapide. Une bande n'envoie plus que ses
lignes utiles (66 ms au lieu de 75 en moyenne au banc), et deux options à essayer sur la radio, `LCD_SPI_DIV=4` et
`CPU_MHZ=12`, amènent cette moyenne à 46 ms (`../README.md`, « Ce qui cadence l'affichage »).**
**Version 0.12 (24/12/2026, dans la radio de 12 h 55 à 14 h 41) : intégration d'ExpressLRS. Réglages du module et du
récepteur depuis la radio (Setup, Liaison : Appareils, Phrase liaison), toute la télémétrie CRSF sur
quatre écrans. Vérifiée aux deux simulateurs face à un module simulé ; jamais face à un vrai module, celui de la
radio étant encore en firmware récepteur.**
**Dans la 0.12 aussi : page d'étalonnage refaite. Sur la radio (0.10), l'étalonnage en deux temps, neutres puis
butées, n'aboutissait pas et restait demandé à chaque mise en marche : relu par la sonde le 24/12/2026,
l'enregistrement des réglages n'avait jamais été réécrit (marque d'étalonnage absente). La page est maintenant un
écran de consigne puis un seul relevé, sans ordre ni sens imposé, où chaque ligne dit ce qu'il reste à faire de son
organe ; le neutre est pris à la validation. Vérifiée au simulateur PC, pas encore sur la radio.**
**Version 0.13 (24/12/2026, jamais flashée seule : dans la radio avec la 0.14) : clavier. Sur la radio (0.12), un appui bref sur une touche
en déclenchait d'autres : Servo donnait Chrono, Dossier ou la flèche du haut, Chrono donnait Dossier ou la flèche du
bas, Dossier donnait ENTER. Deux causes, corrigées dans `inputs.c`. L'anti-rebond comparait deux relevés (un toutes
les 10 ms) alors que la voie du clavier n'est convertie que toutes les 16 ms : six fois sur dix il comparait une
conversion à elle-même, et une seule mesure prise pendant que le contact s'établissait, plus basse que la tension de
la touche, validait la touche de cette tension-là. Et les codes étaient découpés à ras des tensions des touches : le
découpage est maintenant celui du firmware d'origine 3.56, 64 pas plus bas. Une touche est retenue sur deux
conversions distinctes et concordantes, puis reste retenue jusqu'au relâchement ; les croix de trim et les
interrupteurs suivent la même règle. Vérifiée par `../tests/test_inputs.c` au cadencement de la radio et aux
simulateurs, pas encore sur la radio.**
**Dans la 0.13 aussi : page « Test des organes » redessinée pour l'écran Sharp. Elle reprend la façade de la radio,
comme l'écran du firmware de diagnostic, mais aux points de l'écran (`ui_test.c`) : chaque organe y montre où il est
et ce qu'il a déjà fait, et le centre compte ceux qui restent. Manches et curseurs y sont suivis sur leur mesure
brute, sans l'étalonnage. Détail au point 7 de « À contrôler au premier essai sur la radio ». Vérifiée aux
simulateurs PC, pas encore sur la radio.**
**Version 0.14 (24/12/2026, dans la radio depuis 14 h 42) : tension de l'accu lissée et étalonnable. Jusqu'à la 0.13,
la tension affichée était une seule conversion du convertisseur, relue telle quelle toutes les 16 ms, avec le
coefficient du firmware d'origine : le dernier chiffre battait, et rien ne permettait de la recaler sur un
voltmètre. Elle est maintenant la moyenne de 16 conversions, lissée sur 2 s, et sa valeur affichée ne change que
si la mesure s'en écarte franchement (`../src/battery.h`). Elle s'étalonne dans Setup, Émetteur, « Tension accu » :
ENTER, amener la valeur affichée à celle du voltmètre (un cran = 0,01 V), ENTER ; REV/CLR pendant la saisie revient
au coefficient d'usine. Le coefficient s'enregistre à la fin des réglages, qui passent de 204 à 206 octets ; les
réglages d'une version antérieure se relisent sans rien perdre. Détail au point 8 de « À contrôler au premier essai
sur la radio ». Vérifiée par `../tests/test_battery.c` et aux simulateurs, pas encore sur la radio : le bruit réel
de la mesure n'y a jamais été relevé.**
**Dans la 0.14 aussi : la LED dit l'état de la liaison par son rythme. Fixe HF coupée ; clignotement régulier, une
demi-seconde sur deux, en émission sans récepteur ; un éclat bref toutes les deux secondes quand un récepteur
répond et que rien n'est à signaler ; clignotement rapide, quatre par seconde, si la liaison est établie mais que
sa qualité passe sous le seuil d'alarme ou que l'accu de la radio est faible (`led_run`, `app.c`). Jusqu'à la 0.13
elle était éteinte HF coupée et fixe liaison établie. Vérifiée au simulateur PC, pas encore sur la radio. Détail au
point 9 de « À contrôler au premier essai sur la radio ».**
**Dans la 0.14 aussi : saisie de texte au clavier, comme sur la ROYALpro (F-701). Jusqu'à la 0.13, pendant la saisie
d'un nom, de la phrase de liaison ou du code PIN, les six touches de menu gardaient leur rôle : une touche à lettres
ouvrait son menu au lieu d'écrire, et les caractères ne se choisissaient qu'en les faisant défiler. Sur le
MSP430F2618, les dix touches à légende écrivent maintenant, par appuis répétés : Setup ABC1, Control DEF2, Mixer
GHI3, Servo JKL4, Timer MNO5, Memory PQR6, touche des digi-adjusteurs STU7, REV/CLR VWX8, flèche haut YZ_9 (le
troisième appui donne l'espace), flèche bas /-#0 puis les autres signes. Le curseur avance seul après une seconde,
ou dès qu'on change de touche ; le digi-adjusteur gauche le déplace, le droit fait défiler le caractère sous le
curseur, comme avant ; ENTER termine, et s'il reste du texte à partir du curseur, REV/CLR l'efface ou ENTER le
garde. Nom : majuscule d'abord en début de texte et après un espace ; phrase de liaison : minuscules d'abord. Code
PIN : chaque touche écrit son chiffre. Le MSP430F149, dont la flash est pleine, garde la saisie par défilement
(`UI_TEXT_KEYS`, `ui.h`). Vérifiée au simulateur PC et dans celui du microcontrôleur, pas encore sur la radio ;
l'attribution des légendes de la rangée du bas vient de la notice et de l'ordre des codes du clavier : à confirmer
d'un coup d'œil sur la radio.**
**Version 0.15 (24/12/2026, dans la radio depuis 15 h 05) : mise en marche et page de test, d'après trois retours
de l'utilisateur sur la 0.14. 1. « Émission coupée » ne s'affiche plus à la mise en marche d'une radio déjà réglée :
ses réglages gardaient le HF-Check à ON, valeur d'usine jusqu'à la 0.13. Ce réglage a changé de bit (`SET_HF_CHECK`,
`app.h`) et l'ancien est ignoré : la radio émet dès la mise en marche, et la touche Setup tenue à la mise en marche
la fait démarrer sans émettre, comme sur l'original ; l'option « HF-Check » reste dans Setup, Liaison, à OFF.
2. Page Test des organes : seul le second ENTER fait sortir, comme l'écran le dit ; REV/CLR, qui sortait aussi, n'est
plus qu'une touche à tester. 3. Même page : la mesure brute du clavier au dernier appui, pour relever les tensions
des touches (Servo déclenche encore parfois Chrono) : « RET » sous le nombre du centre, la conversion qui a fait
retenir la touche ; « MIN » et « MAX » entre les curseurs E et F, les extrêmes de tout l'appui. Le MSP430F149 ne se
lie plus dans cet état du dépôt, à 6 octets près (le test du nouveau bit y est plus long).**
**Version 0.16 (24/12/2026, dans la radio de 15 h 17 à 17 h 13) : étalonnage des manches en deux temps, d'après le retour de
l'utilisateur sur la 0.14 (« tu as supprimé la calibration des milieux, le centre n'est pas forcément au milieu de
la course, il faut pouvoir étalonner parfaitement bien les courses »). Le relevé unique des 0.12 à 0.15 prenait pour
neutre la position des organes à l'instant d'ENTER, sans temps pour le poser ni rien pour le montrer, et le voulait
dans le tiers central de la course. La page relève maintenant les butées (« Butées 1/2 » : bornes, coche quand la
course entière est vue, où que l'organe repose), puis les neutres (« Neutres 2/2 » : le pavé est le neutre à sa
vraie place, sa position est donnée en pour cent de la course, et le neutre enregistré est la mesure lissée à
l'instant d'ENTER). La règle du tiers central est retirée de `calibration_axis` : il suffit de 250 pas de chaque
côté du neutre, à l'étalonnage comme au contrôle de mise en marche. Détail au point 6 de « À contrôler au premier
essai sur la radio ». Le MSP430F149 garde le relevé unique et se lie de nouveau, 20 octets libres. Vérifiée aux
simulateurs PC, pas encore sur la radio.**
**Version 0.17 (24/12/2026, dans la radio de 17 h 13 à 19 h 04, flashée par la sonde et relue identique ; rien n'en a été
rapporté par l'utilisateur sur le test des organes, le clavier ni la tension) : la page Test des organes tient compte de l'étalonnage,
d'après le retour de l'utilisateur sur la radio (« après avoir étalonné, je n'ai pas les manches au centre dans le
test des organes »). Depuis la 0.13, sur l'écran Sharp, le disque d'un manche était placé d'après la mesure brute,
le centre du cadre étant le milieu du convertisseur : un manche dont le neutre est à 1930 était montré 7 points sous
la croix, étalonné ou non. Quand l'étalonnage est fait et cohérent, manches et curseurs sont maintenant montrés à
leur place étalonnée, celle dont la radio se sert : disque sur la croix au neutre, au bord du cadre en butée, pavé
d'un curseur à mi-hauteur à son cran. Sans étalonnage, ou avec un étalonnage refusé à la mise en marche, la page
garde la mesure brute. Les butées atteintes restent jugées sur la mesure brute. Détail au point 7 de « À contrôler
au premier essai sur la radio ». Vérifiée au simulateur PC (capture `test_organes_neutre`), pas encore sur la
radio.**
**Dans la 0.17 aussi : clavier, d'après les mesures de l'utilisateur sur la radio (page Test des organes, touche
Servo, qui déclenchait encore parfois Chrono). Contact établi, Servo donne 2688 ou 2689 d'un appui à l'autre : c'est
le milieu exact de son code (10,5 x 256), à 192 pas du seuil de Chrono et 64 de celui de Mixage. Le découpage est
donc bon et ne change pas. Mais pendant trois appuis qui ont donné Servo, la mesure la plus basse a été 2614, 2538
et 2394, cette dernière dans la plage de Chrono (2240 à 2495) : le contact de cette touche est résistif, sa tension
rejoint lentement celle de la touche. Deux conversions de suite prises pendant cette montée concordaient à 64 pas
près et faisaient retenir Chrono. L'écart admis passe à 16 pas (`PAD_STABLE`, `inputs.c`) : une tension qui monte de
plus d'un pas par milliseconde n'est plus retenue, une mesure établie, qui ne bouge que d'un pas ou deux, l'est
comme avant. Ce que le firmware ne peut pas distinguer : un appui léger et tenu, dont la mesure reste posée dans la
plage d'une autre touche ; le remède est alors le contact lui-même (pastille de la touche et pistes à nettoyer).
`../tests/test_inputs.c` rejoue ce contact résistif (cas 14) : il donnait Chrono avant, Servo maintenant. Vérifiée
par ce test et aux simulateurs, pas encore sur la radio ; le bruit de mesure des dix autres touches et des croix de
trim n'a pas été relevé : si une touche ou un trim répond moins bien qu'avant, c'est ici qu'il faut regarder.**
**Dans la 0.17 enfin, pour la même touche, côté convertisseur (`MUX_PRESAMPLE`, `../src/hal.c`, MSP430F2618
seulement) : la sortie du multiplexeur est convertie deux fois de suite et seule la seconde mesure est gardée. La
voie du clavier est en haute impédance et n'est échantillonnée que 48 µs, juste après la mesure du courant
(0,25 V) : le condensateur du convertisseur tirait le nœud vers le bas et un contact de quelques centaines de
kilo-ohms n'avait pas le temps de le remonter (2636 lu pour 2688 : 170 kΩ environ ; 2394 : 380 kΩ). La première
conversion amène ce condensateur près de la tension du nœud, la seconde le tire trois fois moins. C'est ce qui
réduit le cas laissé ouvert ci-dessus, la mesure posée dans la plage d'une autre touche. La place dans la séquence
vient de la voie 9, convertie une fois au lieu de deux ; manches et curseurs gardent leurs emplacements, leur
filtre et, vérifié dans le simulateur du microcontrôleur, leurs valeurs. À voir sur la radio : sur Servo, MIN et
RET de la page Test plus proches de 2688. Effet de bord possible : la tension de l'accu passe par le même
multiplexeur et peut lire un peu plus haut ; un coefficient « Tension accu » étalonné avant serait à refaire.**
**Version 0.18 (24/12/2026, dans la radio de 19 h 04 à 22 h 04, flashée par la sonde et relue identique, 70 554
octets ; seul retour de l'utilisateur : le pictogramme de l'empennage en V à reprendre, voir la 0.19) : dessin de l'écran Sharp revu, à la demande de
l'utilisateur (« revois le logo servo, reprends le logo de Multiplex », « équilibre les tailles des logos »,
« retravaille l'aliasing des trims », « une interface plus fine au niveau des contrastes »). Tout ce qui suit ne
concerne que le MSP430F2618 avec l'écran Sharp (`UI_FINE`, `draw.h`), sauf les types de modèles
(`MODEL_TYPES_MORE`, `../src/model.h`), qui valent aussi avec l'écran d'origine ; le MSP430F149 ne change pas d'un
octet.
— Touches de menu : six pictogrammes de 22 points (`menu_icons_hd`, `tools/gen_pictures_hd.py`) à la place des
glyphes de 12 points de la police, dans le titre des menus et sur le clavier de la page de test. Chacun montre le
sujet de la légende gravée sur sa touche : clé en diagonale, manche, somme, servo vu de côté avec ses pattes et son
palonnier, chronomètre, dossier ouvert. Ce sont des dessins du projet, tracés par le générateur ; rien n'est repris
des fichiers de Multiplex.
— Types de modèles : tous redessinés par le même générateur (formes calculées huit fois plus fin, puis ramenées
aux points de l'écran), rognés et centrés dans leur case. Le multirotor est carré, le lancé-main n'a plus le plot
qui passait pour un défaut, la voiture est un coupé de profil, le bateau une vedette. BASIC s'appelle AVION, CHAR
devient PELLETEUSE (mêmes chenilles par le mixage renommé CHENILL+, plus tourelle, flèche, balancier et godet sur
les voies 3 à 6), VOILIER et BAT.COURSE s'ajoutent (gouvernail et gaz sur toute la course du manche, sans neutre
central : treuil des voiles, ou moteur sans marche arrière). Pas de tricoptère ni d'hexacoptère : avec un
contrôleur de vol, ils ont les mêmes voies que MULTI, seul le dessin changerait.
— Gris : l'écran n'a que du noir et du blanc, point par point ; `HD_GREY` et `HD_LIGHT` (`../src/hd.h`) posent
un semis d'un point sur deux ou d'un sur quatre. Ils servent à la glissière des trims, à la partie vide de la
jauge de l'accu, à la ligne d'un digi-adjusteur libre et à la course déjà vue pendant l'étalonnage.
— Barres de trim : dessinées aux points de l'écran, trois points par cran exactement, graduées tous les cinq
crans, curseur noir à index blanc. Sur la grille, un cran valait une ou deux unités selon sa place. Jauges du
moniteur des servos et courses de l'étalonnage : au point près aussi, cadre d'un point.
— Nom du propriétaire : montré en entier s'il tient à côté du nom de la phase, sinon par mots entiers
(« REYBAUD » et non plus « REYBAUD Pat »).
Mesuré au banc : le relevé de l'écran d'état passe de 1,53 à 0,98 ms, son dessin de 7,0 à 7,9 ms par ligne de
texte. Vérifié par les tests du dessin (les deux gris, dans les deux découpages en bandes), par
`tests/test_mixer.c` (nouveaux types) et par le simulateur (curseur de trim, nom du propriétaire, un pictogramme
différent par type). Rien n'a été vu sur la radio : le rendu des gris sur l'écran réel, en particulier, reste à
juger.**
**Version 0.19 (24/12/2026, dans la radio depuis 22 h 04, flashée par la sonde et relue identique, 70 516 octets ;
rien n'en a encore été rapporté par l'utilisateur) : pictogramme de l'empennage en V redessiné, à la
demande de l'utilisateur après la 0.18 (« reprend le logo empennage en V »). C'était le seul dessin vu de
l'arrière : un V posé sur le trait de l'aile, qui ne se lisait pas comme un avion. Il devient le planeur vu de
dessus, comme ses voisins, avec à la queue deux plans en flèche vers l'arrière et pas de dérive : la silhouette
d'un empennage papillon vu d'en haut (`draw_vtail`, `tools/gen_pictures_hd.py`). Essayés et écartés : le V dressé
derrière l'aile (se lit comme une ancre ou une flèche vers le bas) et la vue de trois quarts en perspective
(illisible à cette taille). Seul ce dessin change, sur le MSP430F2618 avec l'écran Sharp ; le MSP430F149 ne change
pas d'un octet. Le choix de la vue est le mien : l'utilisateur n'a pas dit ce qu'il reprochait à l'ancien.**
Les versions 0.2 à 0.8 ont tourné sur la radio avec le MSP430F149 d'origine (écrans, menus, mémoires) ; la liaison
avec un module HF n'y a jamais été essayée.

```
make              # ../build/app/openroyal-app.hex pour le MSP430F2618 : 62,9 Ko de flash sur 89, 6,9 Ko de RAM sur 8
                  # pour l'écran Sharp LS027B7DH01 (défaut) ; make LCD=st7565 pour l'écran d'origine
                  # le descripteur de l'application (étendue, somme de contrôle) y est ajouté par ../tools/add_crc.py
make MCU=f149     # pour la carte d'origine, dans ../build/app-f149/ : 47,1 Ko sur 49,6, 1 686 o de RAM sur 2 048
make WATCHDOG=1   # variante avec chien de garde, dans ../build/app-wdt/ (voir « Limites »)
make sim          # simulateur PC : scénarios, vérifications, écrans de 400 × 240 dans ../build/app/ecrans/*.png
make sim LCD=st7565   # le même, avec le dessin de l'écran d'origine : 132 × 64 dans ../build/app/ecrans_st7565/
make sim MCU=f149     # le même, dans la configuration de la carte d'origine (17 mémoires, bandes de 6 lignes)
make bench        # banc de mesure : le firmware de la radio dans le simulateur du microcontrôleur, à cycles comptés
                  # (../tools/msp430emu.c, faux matériel bench/bench_hal.c) : durées du calcul, des relevés, du
                  # dessin et de l'envoi, et pour chaque touche du scénario le temps jusqu'à l'image complète ;
                  # DATA=memoires.hex pour les réglages et modèles d'une radio ; résultat dans ../build/bench/
make demo         # mémoires de démonstration : ../build/demo/openroyal-demo.hex (voir scripts/README.md)
make font         # régénère font_ui.c, icons.c et pictures_hd.c depuis tools/gen_*.py (pictures_hd : Pillow requis)
```

Sur le MSP430F2618, l'application est lancée par le chargeur de `../boot` et partage la flash avec lui selon
`../src/flashmap.h` : partie basse 0x3100–0xEFFF (constantes, interruptions, code), partie haute 0x10000–0x19FFF
(code), réglages et modèles en 0x1A000–0x1FFFF. L'éditeur de liens remplit la partie basse puis déborde dans la
haute. Sur le MSP430F149, l'image occupe 0x3E00–0xFFFD, entrée rangée en 0xFFFC : le chargeur d'origine et le
vecteur de reset ne sont pas touchés, et la limite avec les données est `PROGRAM_START` dans `platform.h`.

Écran : voir « Écran : d'origine ou Sharp LS027B7DH01 » et « Ce que le MSP430F2618 apporte à l'affichage » dans
`../README.md` (options `LCD`, `LCD_ROTATE`, `LCD_LEFT`, `LCD_SPI_DIV`, `LCD_DMA`, `CPU_MHZ`, dessin à la résolution
du LS027, polices, rendu par bandes, rafraîchissement par signatures, envoi par le DMA, ce qui cadence l'affichage). Les écrans ont la même organisation
sur les deux écrans ; sur le LS027, tout est dessiné en 380 × 240 points.

## Ce qui est fait

| Domaine | Contenu |
|---|---|
| Entrées | touches, interrupteurs G à P, croix de trim, digi-adjusteurs (rotation et appui), anti-rebond, répétition ; étalonnage des manches et curseurs ; modes de pilotage 1 à 4. Table des organes alignée sur le relevé fait sur la radio le 22/11/2026 |
| Attribution | 5 listes globales : un organe (avec inversion) par fonction de commande et par interrupteur logique ; sélection d'un organe en le manœuvrant |
| Chaîne de commande | celle de `../src/mixer.c`, appelée à la cadence d'émission ; contrôle des gaz à la mise en marche et au changement de modèle ; trims par phase avec bips de neutre et de butée |
| Mémoires | 36 modèles en flash sur le MSP430F2618 (17 sur le MSP430F149), un par segment, en-tête signé et CRC-16 ; sélection, copie, effacement, nouveau modèle depuis un modèle de base. Les enregistrements ne dépendent pas de leur place : ceux d'une radio se reprennent sur l'autre (`tools/openroyal_store.py`) |
| Enregistrement | par tranches de moins d'une milliseconde, sans suspendre l'émission ; l'ancienne version n'est mise au rebut qu'après relecture de la nouvelle ; les effacements sont faits HF coupée ou à l'arrêt |
| Mixages libres | 14 définitions globales modifiables (nom, 5 parts : source, interrupteur, mode, 2 sens) |
| Menus | Setup, Commande, Mixage, Servo, Timer, Mémoire ; courbe d'expo et courbe de servo tracées à côté des réglages ; menu Commande limité aux fonctions qui ont un organe ; moniteur et test de servos |
| Réglage en vol | une valeur numérique du modèle s'attache à un digi-adjusteur (touche des digi-adjusteurs dans un menu) ; à l'écran d'état, la même touche libère ou verrouille le réglage |
| Code PIN | menus consultables, modifications verrouillées tant que le code n'est pas saisi ; trims et réglage en vol restent libres |
| Saisie de texte (MSP430F2618) | noms, phrase de liaison et code PIN au clavier, comme sur un téléphone : les dix touches à légende écrivent par appuis répétés (ABC1 à PQR6 sur les touches de menu ; STU7, VWX8, YZ_9 et /-#0 sur la rangée du bas, ENTER excepté), le digi-adjusteur gauche déplace le curseur, le droit fait défiler le caractère, ENTER termine |
| Huit écrans | modèle (pictogramme du type, chronomètre, phase), phase de vol, chronomètres, émetteur, liaison (qualité, niveaux et rapport signal sur bruit dans les deux sens, antenne, cadence radio, puissance en mW, pires valeurs), vol (accu de bord, éléments, altitude, variomètre, mode), GPS (position, cap, vitesse et son maximum, heure), capteurs (assiette, vitesse air, régimes, températures). Les trois derniers gardent les dernières valeurs après une perte de liaison. Sept sur le MSP430F149, sans l'écran des capteurs |
| Chronomètres | fenêtre, somme, intervalle, temps du modèle, compteur de l'émetteur ; préalarmes sonores |
| Liaison | un fil par sens vers le module (MSP430F2618), 115 200 bauds ; trame CRSF des 16 voies à 50, 100, 150 ou 250 Hz ; toute la télémétrie CRSF du modèle ; alarmes ; HF-Check ; numéro de modèle annoncé au module à sa mise en route et à chaque fois qu'il revient (il l'attend pour émettre, et garde ses réglages par numéro de modèle) ; demande d'appairage. La liaison n'est tenue pour établie que si le récepteur répond (qualité non nulle) : un module ExpressLRS envoie ses statistiques même seul |
| Module et récepteur (MSP430F2618) | Setup, Liaison, Appareils : le module, le récepteur et les autres appareils CRSF se décrivent eux-mêmes ; leurs paramètres se lisent, se règlent et leurs commandes se lancent depuis la radio, comme avec le script Lua d'ExpressLRS sur une radio EdgeTX (cadence radio, télémétrie, mode des voies, puissance maximale et dynamique, « model match », WiFi, appairage ; côté récepteur : protocole, puissance de télémétrie, mémoire d'appairage...). Rien n'est propre à une version du module : ce qu'il annonce est montré ; la puissance d'émission se règle là (module, TX Power, Max Power). « Phrase liaison » : la phrase se saisit sur la radio et part vers le module ou le récepteur, qui en tire son identifiant comme à sa programmation ; elle n'est pas gardée par la radio. État du module sur la ligne « Retour » : trames reçues de la radio, bonnes/rejetées, « C » si un récepteur est lié ; ses avertissements dans le titre |
| Modèles de base | quatorze types en quatre familles (douze sur le MSP430F149) ; chaque famille propose sa liste d'attribution (MOTEUR, PLANEUR, MULTI, SURFACE) et son ordre de voies. MULTI : voies directes A E T R, trims neutralisés, armement et mode de vol sur des interrupteurs. Engins de surface : gaz à neutre central (marche arrière), dont la coupure et le contrôle ramènent au neutre, sauf VOILIER et BAT.COURSE (toute la course du manche, ralenti en bas). PELLETEUSE (CHAR sur le MSP430F149) : deux moteurs mélangés par le mixage CHENILL+, puis quatre voies directes |
| Démarrage | écran de démarrage d'une seconde : nom du firmware, version, modèle en service, propriétaire. Pas d'autotest à attendre : au bout de 0,3 s, seuls sont faits les contrôles qui ne prennent pas de temps, et rien n'est dit quand tout va bien. Sinon chaque défaut a son écran d'attention, qui nomme ce qui est en cause et attend ENTER : mémoire en service illisible (celle qui la remplace est dite), mesure d'un manche collée à une butée du convertisseur, touche autre que Setup tenue depuis la mise en marche, étalonnage jamais fait ou axe inutilisable. Les curseurs E et F ne sont pas contrôlés en butée, leur course y va. Réglages d'usine et accu faible sont seulement dits sur l'écran de démarrage. Rien n'est émis avant la fin. Une touche abrège l'écran, pas les contrôles. La somme de contrôle du programme se calcule en tâche de fond dès la mise en marche (6 s environ, 1 ms toutes les 10 ms) : fausse, elle est annoncée par un écran d'attention, puis reste en alerte sur l'écran d'état ; la page Mesures la montre et la refait |
| Sans émission | mise en marche touche Setup tenue (0,3 s) : « Sans émission HF » à l'écran de démarrage, puis « HF OFF » à l'écran d'état. Aucune émission, ni HF-Check ni contrôle des gaz, jusqu'à l'arrêt de la radio |
| Accueil | écrans « ATTENTION » en plein écran pour le contrôle des gaz et avant d'émettre, avec le nom du modèle ; assistant de création qui montre le pictogramme du type choisi, dans un cadre sous son nom |
| Pictogrammes | un par type de modèle, dessinés pour montrer ce qui distingue le type : ailerons et pare-brise de l'AVION, aile trapézoïdale et verrière de l'ACRO, aile en flèche du HOTLINER, élevons et dérives de bout d'aile du DELTA, grande aile du PLANEUR, bord de fuite coupé en quatre du 4-VOLETS, poutre fine et aile elliptique du LANCE-MAIN, quatre rotors en carré du MULTI ; VOITURE, BATEAU, PELLETEUSE, VOILIER et BAT.COURSE de profil, tournés vers la droite. L'EMPEN-V est le planeur vu de dessus comme les autres, avec deux plans en flèche à la queue et pas de dérive (écran Sharp, MSP430F2618 ; l'écran d'origine et le MSP430F149 gardent la vue de l'arrière). Écran Sharp : case de 90 × 60 points, dessins rognés et centrés (`tools/gen_pictures_hd.py`), plus les six pictogrammes de 22 points des touches de menu ; écran d'origine : 32 × 16 points (`tools/gen_icons.py`). Planche de relecture de chacun par `--png planche.png` |
| Écrans d'état | sur le principe de la notice : ligne des digi-adjusteurs avec cadenas, modèle, jauge d'accu, quatre barres de trim placées autour de l'écran là où sont les manches. Chaque barre montre le trim de la fonction que son manche pilote. Écran Sharp (MSP430F2618) : barres dessinées à ses points, 3 points par cran, glissière grise graduée tous les cinq crans ; partie vide de la jauge d'accu et ligne d'un digi-adjusteur libre en gris ; nom du propriétaire par mots entiers |
| Interface | police 5 × 7 complète du projet : minuscules, accents du français, pictogrammes de menus ; points de conduite vers les sous-menus ; titres centrés entre deux filets, sans inversion ; ligne sélectionnée inversée sur 9 points, texte centré (un point vide au-dessus et au-dessous) ; clic très discret à chaque cran de digi-adjusteur (trois impulsions de 40 µs, avec « Sons : Tout ») ; mélodie de trois notes à la mise en marche |
| LED d'état | un rythme par état : fixe HF coupée, clignotement régulier (0,5 s sur 1 s) en émission sans récepteur, éclat bref de 64 ms toutes les 2 s liaison établie, clignotement rapide (4 par seconde) liaison établie avec une alarme de qualité de liaison ou d'accu de la radio. MSP430F149 : pas de rythme d'alarme, la flash est pleine |
| Énergie | arrêt par l'interrupteur avec enregistrement, alarme et coupure sur accu faible ; tension de l'accu lissée, étalonnable sur un voltmètre (Setup, Émetteur, Tension accu ; pas sur le MSP430F149) |

Première mise en marche d'un MSP430F149 : la zone 0x1200–0x3DFF contient encore les modèles Multiplex. Le firmware
n'y écrit rien avant deux validations successives sur un écran d'avertissement (EX-103). Seuls les segments qui ne
portent pas un enregistrement OpenRoyal valide sont alors effacés. Sur un MSP430F2618 neuf, la zone est vierge.

## Ce que le simulateur vérifie

`make sim` enchaîne plus de 90 vérifications et échoue à la première qui ne passe pas :

- première mise en marche sur une zone occupée, réglages d'usine, HF-Check, contrôle des gaz ;
- mise en marche : aucune trame émise avant la fin ; touche Setup tenue, pas d'émission ensuite, même après ENTER
  et un changement de modèle ; touche relâchée trop tôt, mise en marche ordinaire en une seconde ; chaque défaut
  (étalonnage jamais fait, axe inutilisable, manche en butée, touche tenue, modèle illisible) retient son écran
  d'attention jusqu'à ENTER, deux défauts demandent deux ENTER ; curseurs en butée, pas de défaut ; une touche
  abrège l'écran mais pas les contrôles ; somme de contrôle du programme en tâche de fond, programme altéré
  annoncé quand elle aboutit, refaite par la page Mesures ;
- étalonnage guidé : butées puis neutres, chacun après sa consigne ; butées refusées tant qu'un axe n'a pas vu sa
  course entière (manche poussé d'un seul côté, curseur monté puis ramené à son cran), acceptées où que reposent
  les organes ; neutres refusés tant qu'un organe repose sur une butée ou vient à peine d'être posé, acceptés hors
  du milieu de la course ; rien n'est perdu d'un refus ; réglages intacts si l'on quitte la page par une touche de
  menu, enregistrement dès la validation ; sur le MSP430F149, le relevé unique ;
- test des organes : axes, interrupteurs, touches (celles des menus comprises), croix de trim et digi-adjusteurs
  cochés à mesure, trims du modèle inchangés, sortie par un second ENTER ; sur l'écran Sharp, la façade de la radio
  dessinée aux points de l'écran (captures `test_organes*`) ;
- chaîne de commande, trims, navigation et saisie dans les six menus, création et changement de modèle ;
- réglage en vol, menu dynamique, code PIN ;
- leviers à 2 positions (N, P, I, K) : chacun change bien la valeur lue, dans le sens de l'écran du firmware de
  diagnostic ;
- assistant de création : un pictogramme différent pour chacun des types (quatorze, douze sur le MSP430F149) ;
- barre de trim de l'écran Sharp : le curseur est à 9 points du neutre pour trois crans, son voisin sur le sien ;
- nom du propriétaire : entier s'il tient, sinon coupé entre deux mots ;
- création d'un multirotor et d'une voiture : voies, armement, trims neutralisés, marche avant et arrière,
  trim de direction par la croix placée sous le manche ;
- télémétrie décodée, trame de numéro de modèle ;
- arrêt puis remise en marche : tout est retrouvé depuis la flash ;
- **coupure d'alimentation** à chacun des 310 points d'un enregistrement, effacements compris : on retrouve
  toujours l'ancienne version ou la nouvelle, et la zone reste utilisable ;
- **100 000 actions au hasard** (touches, digi-adjusteurs, interrupteurs, trims, manches), sous contrôle des accès
  mémoire : aucune sortie hors bornes, aucun réglage hors plage, stockage intact à la fin.

Ce test au hasard a trouvé un défaut réel, corrigé depuis : un appui et une rotation du digi-adjusteur dans la même
passe ouvraient la saisie sur la mauvaise ligne.

## Ce que le simulateur du microcontrôleur vérifie (MSP430F2618)

En plus de `make sim`, qui compile le firmware pour le PC, le binaire de la radio lui-même est exécuté
(`../tools/msp430emu.c`, voir `../README.md`) :

- `make bench DATA=…` : avec les réglages et modèles repris de l'ancienne puce, les 19 écrans du scénario sont
  identiques au point près à ceux du MSP430F149, avec le DMA, sans lui (`LCD_DMA=0`), et une fois retournés avec
  `LCD_ROTATE=1` ;
- `make -C .. test-complet` : l'image complète derrière le chargeur. Horloge sur le quartz, base de temps et
  convertisseur par interruptions relayées, écran, ENTER, HF en service, 100 trames CRSF par seconde toutes
  valables, arrêt par l'interrupteur, veille, réveil, redémarrage par le chargeur. Puis le même binaire face à un
  module ExpressLRS simulé (`--module-elrs`, les réponses de `sim/fake_devices.h`) : Setup, Liaison, Appareils, le
  module est trouvé, ses 16 paramètres lus, sa puissance abaissée d'un cran, sans un octet perdu pendant que
  l'écran se dessine. Le compte rendu donne aussi le point le plus bas atteint par la pile.

Cet essai a trouvé un défaut présent depuis la première version : `link_send` construisait la trame des voies dans
une variable locale, puis la confiait à `hf_uart_send`, qui l'émet par interruption après le retour de la fonction.
Les octets partaient d'une pile déjà réutilisée : six trames sur dix étaient fausses. La trame est maintenant
statique. Le simulateur PC ne pouvait pas le voir, il copie la trame à l'appel.

## À contrôler au premier essai sur la radio

Premier flashage fait le 24/12/2026. Vus sur la radio ce jour-là : le démarrage (écran, mélodie, durée de
l'autotest), donc l'horloge et l'envoi de l'image par le DMA dans leurs grandes lignes. Les points suivants
restent à regarder de près.

- **Sonde** : fait le 24/12/2026. Firmware de la sonde mis à jour (l'ancien lisait `MSP430 (FFFF)`), puce
  annoncée `MSP430F26x (F26F)`, somme de contrôle de l'étalonnage d'usine juste, `selftest` réussi, les trois
  zones écrites et relues identiques, mémoire d'information inchangée. État de la puce avant et après :
  `sauvegardes/dumps/f2618_neuf_avant_premier_flash` et `f2618_apres_premier_flash_0.9`.
- **Démarrage** : vu par la sonde, radio éteinte. Le quartz de 8 MHz est en service, sans défaut d'oscillateur ;
  l'interrupteur est lu sur arrêt et le firmware se met en veille aussitôt. À la mise en marche, l'écran doit
  s'allumer tout de suite : LED allumée et écran éteint pendant 30 s voudraient dire que le chargeur croit voir
  le cordon de la prise multifonction.
- **Horloge** : l'écran de démarrage doit durer une seconde et la mélodie avoir sa hauteur habituelle. Trop lent
  ou trop grave : le processeur est resté sur l'oscillateur interne à son réglage de reset (étalonnage d'usine
  absent et quartz non démarré). La page Mesures dit quel oscillateur est en service.
- **Écran par le DMA** : image complète, sans ligne manquante en bas de chaque ligne de texte (la dernière ligne
  d'une trame dépend des 16 bits de remplissage et du relâchement de la sélection). En cas de défaut : essayer
  `LCD_SPI_DIV=8`, puis `LCD_DMA=0` pour revenir à l'envoi par le programme, et le dire.
- **Lignes utiles** (depuis le 24/12/2026, dans la radio depuis la 0.12) : une bande ne part plus entière, seulement
  de sa première à sa dernière ligne non blanche. Défaut à guetter : un reste de l'écran précédent en haut ou en
  bas d'une ligne de texte, qui disparaîtrait au renvoi d'office (8 s au plus). Le simulateur PC compare l'écran
  à l'image complète après chaque action et n'en trouve pas.
- **Affichage rapide** (`make CPU_MHZ=12 LCD_SPI_DIV=4`, vérifié dans le simulateur seulement) : au banc, un menu
  entier en 60 ms au lieu de 90. À regarder : la page Mesures doit dire « Quartz+osc. » (processeur sur
  l'oscillateur interne à 12 MHz, périphériques sur le quartz) ; l'écran de démarrage dure toujours une seconde
  et la mélodie garde sa hauteur, puisque la base de temps et le buzzer restent sur le quartz ; l'image reste
  stable à 2 MHz (sinon `LCD_SPI_DIV=5`, 1,6 MHz, ou revenir à 6) ; les mesures des manches ne bougent pas plus
  qu'avant (le convertisseur passe de MCLK / 2 à SMCLK / 2, soit les mêmes 4 MHz). `CPU_MHZ=16` demande 3,3 V
  au moins, la tension nominale de la carte, donc sans marge : mesurer d'abord la tension entre la broche 1 ou 64
  et la masse, radio en marche (jamais relevée ; le 3,2 V des notes est celui du rail des périphériques). Le gain
  sur 12 MHz est faible.
- **Enregistrement** : changer un réglage, éteindre, rallumer. Le firmware attend la fin de la trame d'écran avant
  d'écrire en flash, et l'écran attend la fin de l'enregistrement. Constaté par la sonde le 24/12/2026 (0.10) :
  le modèle en service (mémoire 04) a été réenregistré deux fois par le firmware, séquence 7 puis 9, sans segment
  au rebut laissé derrière ; écriture et effacement marchent donc sur le MSP430F2618. L'enregistrement des réglages,
  lui, n'avait pas bougé (séquence 8) : aucun étalonnage n'avait été validé, voir le point 6 plus bas.
- **Mémoires reprises** : les 7 modèles de l'ancienne puce aux mémoires 3 à 9. L'étalonnage des manches repris
  est inutilisable sur trois axes (relevé par la sonde le 24/12/2026 : manche gauche vertical sans effet, manche
  gauche horizontal et curseur F d'un seul côté) : la version 0.10 le demande à chaque mise en marche tant qu'il
  n'a pas été refait par la page guidée, Setup, Émetteur, Étalonnage.
- **Liaison** : voir `hardware/module_elrs_geprc/README.md` ; le module est encore en firmware récepteur. Une fois
  en émetteur, à voir sur la radio, rien de tout cela n'ayant encore tourné face à un vrai module (version 0.12,
  vérifiée au simulateur PC et au simulateur du microcontrôleur seulement) : Setup, Liaison, Appareils trouve le
  module en moins de 2 s ; ses réglages se lisent (une vingtaine, lentement à 250 Hz de cadence radio, où le module
  répond par morceaux de 6 octets à 115 200 bauds : essayer alors `HF_BAUD=400000`) ; « Max Power » (module, TX Power) change bien la
  puissance (écran Liaison : mW) ; la phrase de liaison saisie fait redémarrer le module (2 à 4 s sans module, puis
  il revient) et le récepteur programmé avec la même phrase se lie ; « Erreurs CRC » reste à 0.
- **Mise en marche** (0.15) : sans touche tenue, la radio doit émettre après l'écran de démarrage, sans « Émission
  coupée » ; touche Setup tenue pendant la mise en marche, « Sans émission HF » puis « HF OFF » à l'écran d'état,
  et rien n'est émis jusqu'à l'arrêt.
- **Mesures du clavier** (0.15, page Test des organes) : appui franc sur chacune des onze touches, noter RET, MIN
  et MAX ; puis appuis brefs et légers sur Servo, en notant la touche qui s'allume et les trois nombres quand le
  défaut sort. Des touches saines donnent trois nombres presque égaux, espacés d'environ 256 d'une touche à l'autre.
  Relevé le 24/12/2026 pour Servo, appuis qui ont donné la bonne touche (MIN, MAX) : 2614 et 2689, 2394 et 2636,
  2538 et 2688 ; RET souvent 2688. Les dix autres touches restent à relever. À regarder avec la 0.17 : Servo en
  appuis brefs ne doit plus donner Chrono ; aucune touche ni aucun trim ne doit répondre moins bien qu'avant.
- **Saisie au clavier** (0.14, jamais vue sur la radio) : Mémoire, Propriétés, Nom, ENTER, puis taper un nom avec
  les touches à lettres. Aucune touche ne doit ouvrir un menu ; chaque légende doit donner ses lettres, en
  particulier la rangée du bas (STU7 sur la touche des digi-adjusteurs, VWX8 sur REV/CLR, YZ_9 sur ▲, /-#0 sur ▼,
  d'après la notice) ; deux lettres de la même touche demandent d'attendre une seconde entre les deux ; le
  digi-adjusteur gauche déplace le curseur, le droit change le caractère ; ENTER pose « Effacer fin? REV/CLR »
  quand il reste du texte derrière le curseur. ▲ et ▼ se répètent si on les tient plus d'une demi-seconde : appuis
  brefs. Même essai dans Setup, Liaison, Phrase liaison, et pour le code PIN (Setup, Utilisateur).

0. **Écran Sharp LS027B7DH01** (15/12/2026, MSP430F149 : le dessin à la résolution de l'écran est net et centré
   sur la radio) :
   - image à l'endroit ; sinon recompiler avec `LCD_ROTATE=1` ;
   - image centrée, bords gauche et droit visibles dans la fenêtre ; sinon `LCD_LEFT=n` (10 par défaut, un point
     vaut 0,147 mm ; augmenter décale l'image vers la droite) ;
   - pas de ligne manquante ni décalée ; si l'image est instable, ralentir la liaison (`LCD_SPI_DIV=8` : 1 MHz,
     `16` : 500 kHz) ;
   - pas de scintillement ni d'image fantôme après quelques minutes (inversion COM) ;
   - écran blanc puis éteint à l'arrêt de la radio, image correcte à la remise en marche ;
   - réactivité : au banc, sur le MSP430F2618 à 1,33 MHz, la nouvelle sélection est complète 40 ms après l'appui
     et un écran entier en 0,1 à 0,13 s ; sur la radio à MSP430F149 (15/12/2026, version 0.5) : « beaucoup
     mieux », encore un peu lent, lignes vues en cours de dessin quand on navigue vite ;
   - menu Setup, Émetteur, Mesures : durées maximales. Au banc, un calcul des voies dure 3,5 ms et un pas d'écran
     au plus 5 ms (dessin d'une ligne de texte entière), sans compter les interruptions ;
   - pile : 1,4 Ko libres sur le MSP430F2618 depuis la version 0.12 (la table des paramètres des appareils prend
     1,4 Ko de RAM), pour 366 octets utilisés au plus dans les trois scénarios de `make test-complet` et au banc
     (mesuré par le simulateur du microcontrôleur, interruptions comprises).
1. **Digi-adjusteurs** : un cran doit déplacer le curseur d'une ligne. Si un cran en vaut deux ou quatre, le
   décodage en quadrature de `../src/hal.c` compte les fronts et non les crans.
2. **Touches** (0.13, après le défaut vu sur la radio le 24/12/2026 en 0.12 : un appui bref sur Servo, Chrono ou
   Dossier déclenchait d'autres touches). À refaire dans la page Test des organes : appuis brefs et répétés sur
   chaque touche, Servo surtout ; chaque appui ne doit allumer que sa touche. Si une touche répond mal ou pas du
   tout, relever sa mesure par la sonde, touche tenue (`pads[2].raw` de `inputs.c`, dernière conversion de la voie
   du clavier) : le découpage des codes est celui du firmware d'origine 3.56, les tensions réelles de ce clavier
   n'ont jamais été relevées. Le code 8 reste rattaché à Mémoire en attendant ce relevé. Même chose pour les croix
   de trim : un appui bref donne un pas, les deux touches d'un axe tenues 0,13 s ramènent le trim au neutre.
   Relevé du 24/12/2026 (0.15, page Test) : Servo lit 2688 contact franc, soit (code + 0,5) x 256, et jusqu'à 2394
   contact mou. Depuis la 0.17 (écart admis de 16 pas, sortie du multiplexeur convertie deux fois) : refaire des
   appuis brefs et légers sur Servo et lire MIN, MAX et RET ; ils doivent se resserrer vers 2688, et Chrono ne
   plus sortir. Relever aussi une touche saine (Chrono, attendue vers 2432) et la tension de l'accu affichée,
   comparée à un voltmètre.
3. **Appui des digi-adjusteurs**, interrupteurs J et O : encore des suppositions dans `inputs.c`.
4. **Mise en marche** : l'écran de démarrage dure une seconde, puis viennent les écrans d'attention s'il y a
   lieu. La somme de contrôle du programme doit aboutir en 6 s environ (Setup, Émetteur, Mesures : « Prog. OK »).
   Relevé au banc : une tranche de 64 octets coûte 0,9 ms à `ui_input` ; si la boucle en souffre, réduire
   `CRC_SLICES_START` dans `boot.c`. Vu sur la radio le 24/12/2026 en version 0.9.1 : somme de contrôle juste,
   réglages, modèle et accu sans défaut.
5. **Durées** : menu Setup, Émetteur, Mesures affiche les durées maximales d'un calcul des voies et d'un tour de
   boucle. L'objectif de la spécification est moins de 3 ms pour le calcul.
6. **Étalonnage** des manches avant tout essai de commande (Setup, Émetteur, Étalonnage). Deux temps, annoncés
   chacun par un écran de consigne :
   - **Butées 1/2.** Chaque manche va dans ses quatre coins, chaque curseur d'un bout à l'autre, dans l'ordre
     qu'on veut. La jauge de chaque ligne garde la mémoire du relevé : un pavé à la place de l'organe, entre deux
     bornes qu'il pousse devant lui et qui restent aux butées atteintes (échelle fixe : tout le convertisseur pour
     un curseur, 1344 à 2752 pour un manche). La ligne dit « bouger » tant que la course entière n'est pas vue
     (750 pas pour un manche, 3000 pour un curseur), puis elle est cochée ; où l'organe repose n'a pas
     d'importance. Six coches : « Butées vues : ENTER ».
   - **Neutres 2/2.** Les bornes sont en place. Manches lâchés ; manche des gaz et curseurs E et F posés à la
     main là où doit être leur zéro, en général leur cran du milieu. Le pavé montre le neutre à sa vraie place,
     et la ligne sa position en pour cent de la course, 50 % au milieu exact. Le neutre n'a pas à être au milieu :
     une ligne est cochée dès que l'organe repose à 250 pas au moins de chaque butée. Six coches : « Neutres
     posés : ENTER », et le neutre enregistré est la mesure lissée à cet instant.
   Un ENTER donné trop tôt nomme le premier organe qui reste. REV/CLR revient d'un écran, puis quitte sans rien
   changer ; une touche de menu quitte de même. Sur le MSP430F149, faute de flash, ni consigne, ni bornes : un
   seul relevé, où le neutre est la position à l'instant d'ENTER (`UI_CALIBRATION_GUIDE`, `ui.h`).
   À regarder sur la radio : que les coches tiennent, organes lâchés ; que la jauge suit le sens de chaque
   organe ; que les pour cent ne tremblent pas de plus d'une unité, organes posés ; et que le curseur F a ses
   deux moitiés (l'étalonnage repris de l'ancienne puce ne lui en connaissait qu'une).
   Versions d'avant. 0.10 : neutres puis butées ; elle n'acceptait l'étalonnage que si, au premier ENTER, le
   manche des gaz et les curseurs étaient au milieu de leur course, et ne le disait presque pas : sur la radio,
   l'étalonnage n'aboutissait pas. 0.12 à 0.15 : un seul relevé, le neutre étant la position à l'instant d'ENTER
   et devant tomber dans le tiers central de la course ; l'utilisateur n'avait aucun temps pour poser ses neutres,
   et rien ne les lui montrait.
7. **Test des organes** (Setup, Émetteur, Test organes). Sur l'écran Sharp, la page reprend la façade de la
   radio, comme l'écran du firmware de diagnostic, mais dessinée aux points de l'écran (`ui_test.c`) : les deux
   digi-adjusteurs dans les coins, les interrupteurs G à P à leur place, les deux manches, les curseurs E et F
   entre eux, les croix de trim et le clavier en bas ; au centre, le nombre d'organes qui n'ont pas encore répondu
   (39 au départ), puis « TOUT OK ». Chaque organe montre où il est et ce qu'il a déjà fait : un levier a un pavé
   à sa position et un point dans les positions déjà vues, sa lettre passe en réserve quand il les a toutes
   vues ; un manche a un disque à sa place et, sur chaque côté de son cadre, une butée qui s'épaissit quand elle
   est atteinte ; une touche est pleine tant qu'elle est enfoncée, puis reste en réserve avec un liseré ; un
   digi-adjusteur a un repère qui tourne avec lui, un anneau épaissi quand il a tourné, un point au centre quand
   il a été enfoncé. Depuis la 0.17, manches et curseurs sont montrés à leur place étalonnée quand l'étalonnage
   est fait et cohérent : manche lâché, le disque couvre la croix de son cadre, et il touche le bord en butée ; le
   pavé d'un curseur est à mi-hauteur à son cran. Un disque à côté de la croix, manche lâché, dit que l'étalonnage
   est à refaire. Sans étalonnage (jamais fait, ou refusé à la mise en marche), ils sont montrés d'après leur
   mesure brute, centre du cadre au milieu du convertisseur : la page sert quand même à chercher une panne. Les
   butées atteintes sont toujours jugées sur la mesure brute. Sortie par un second ENTER, et par lui seul.
   À regarder sur la radio : manches lâchés après un étalonnage, les deux disques sont-ils sur leur croix, et y
   restent-ils sans trembler ; touchent-ils le bord du cadre aux quatre butées.
   Sur l'écran d'origine (`LCD=st7565`), la page reste la liste d'avant : chaque organe manœuvré passe en
   surbrillance, le titre compte ceux qui restent.
   C'est là que se vérifient les suppositions du point 3 : interrupteurs J et O, appui des digi-adjusteurs. À
   regarder sur la radio : le sens de chaque levier (J et O vers le centre de la radio = première case), le côté
   des digi-adjusteurs, et que le disque d'un manche poussé à fond s'arrête près du bord du cadre sans le toucher.
8. **Tension de l'accu** (0.14). À regarder sur la radio : que le dernier chiffre de la tension, sur l'écran
   d'état, ne batte plus, HF coupée puis en émission ; qu'elle suive en quelques secondes une vraie variation
   (mise en route de la HF, accu changé). Puis l'étalonner : voltmètre sur l'accu, radio en marche dans l'état où
   elle sert (HF en émission), Setup, Émetteur, Tension accu, ENTER, amener la valeur à celle du voltmètre,
   ENTER. Le coefficient est borné à 25 % de part et d'autre de celui d'usine : si la valeur refuse d'aller
   jusqu'à celle du voltmètre, ce n'est plus un écart de composants, le dire. Le noter : c'est le premier relevé
   du pont diviseur de cette carte (`analysis/HARDWARE_MAP.md`, voie 7 du multiplexeur). Un seul point
   d'étalonnage : la mesure est supposée proportionnelle ; le vérifier à une autre tension si une alimentation
   réglable est sous la main. Si le dernier chiffre bouge encore, les trois réglages sont dans
   `../src/battery.h` : `BATTERY_SMOOTH_SHIFT` (4 : lissage sur 4 s), `BATTERY_HYSTERESIS`, `BATTERY_JUMP`.
9. **LED d'état** (0.14). À regarder sur la radio : fixe tant que rien n'est émis (HF-Check en attente, ou mise
   en marche touche Setup tenue) ; clignotement régulier, une demi-seconde sur deux, dès l'émission et tant
   qu'aucun récepteur ne répond ; un éclat bref toutes les deux secondes une fois le récepteur lié. Le sens
   d'allumage de la LED n'a jamais été mesuré (P2.2 au niveau haut = allumée, repris du chargeur d'origine,
   point D5 de `analysis/CONTINUITY_CHECKLIST.md`) : une LED éteinte HF coupée, ou allumée avec de brèves
   extinctions une fois lié, voudrait dire que le sens est inversé (`led_set`, `../src/hal.c`), le dire. Si
   l'éclat se voit mal en plein jour, l'allonger : `led_masks` dans `app.c`, 0x0780 pour 128 ms. Le rythme
   rapide se provoque en montant « Alarme LQ » (Setup, Liaison) au-dessus de la qualité de liaison affichée.
10. **Dessin de l'écran Sharp** (0.18). À regarder sur la radio : les gris (glissière des trims, partie vide de
   la jauge de l'accu, ligne des digi-adjusteurs, course vue de l'étalonnage) se lisent-ils comme un gris, ou
   comme un grouillement de points ? Le curseur de trim se voit-il assez en plein jour, avance-t-il d'un pas
   régulier à chaque cran ? Les six pictogrammes du titre des menus et du clavier de la page de test se
   reconnaissent-ils, le servo surtout ? Les dessins des types de modèles (Mémoire, Nouveau modèle, tourner le
   type) : le multirotor carré, la voiture, la pelleteuse, le voilier et le bateau de course. Le nom du
   propriétaire à droite de la phase n'est plus coupé au milieu d'un mot. Si un gris gêne, il se retire en un
   endroit (`HD_GREY`, `HD_LIGHT` dans `ui_status.c` et `draw_hd.c`) sans toucher au reste.

## Ce qui reste à faire

- Hélicoptère (lot 7), écolage et simulateur (lot 8), capacité de l'accu (lot 9). Un hélicoptère à contrôleur
  de vol peut déjà se piloter avec le type MULTI, sans courbes de pas ni de gaz.
- Seuil réglable d'un organe utilisé comme interrupteur (F-112), copie de phase, sorties « Headset ».
- Cadence des trames calée sur le module (trame de synchronisation 0x3A, aujourd'hui ignorée : seule la latence
  varie), paramètres de type nombre à virgule ou texte (aucun module ExpressLRS n'en a), relecture de
  l'identifiant du module pour contrôler une phrase.
- Les trois comportements de la chaîne de commande à confronter à l'original (expo, part à point mort, part à offset).

## Limites connues

- **Chien de garde** : livré en option (`WATCHDOG=1`), pas dans le firmware par défaut. Son échéance est de 4,1 ms
  au plus sur ce processeur : il ne peut être activé qu'après mesure des durées sur la radio, sinon il redémarrerait
  la radio en boucle. Le redémarrage reprend l'émission sans HF-Check ni contrôle des gaz.
- **Effacement** : effacer un segment suspend le processeur une quinzaine de millisecondes. Cela n'arrive en
  émission que s'il ne reste plus de segment vierge, soit après plusieurs enregistrements dans la même séance.
- À 250 Hz, la période (4 ms) est du même ordre qu'un tour de boucle : cadence à mesurer avant de s'y fier.
- Les commandes vers le module (numéro de modèle, appairage) suivent la description publique du protocole et n'ont
  pas été essayées sur un module.
- Les réglages communs ne sont pas doublés comme le prévoit EX-102 ; l'écriture sûre les protège d'une coupure.
- Le test de servos laisse leur valeur aux servos dont la source est la fonction Gaz.
- Noms de modèles en ASCII, sans accents.
- Écran LS027 : la ligne « Contraste » du menu Setup, Émetteur reste affichée mais n'a pas d'effet. Une image
  entièrement nouvelle s'affiche en 0,1 à 0,13 s sur le MSP430F2618 (0,15 à 0,3 s sur le MSP430F149), ligne
  sélectionnée d'abord. Flash libre : 41 Ko sur le MSP430F2618, 2,6 Ko sur le MSP430F149.
- MSP430F2618 : l'écran n'est pas rafraîchi pendant un enregistrement en flash (une ou deux dixièmes de seconde, à la
  sortie d'un réglage) : rien dans la notice ne dit que le DMA et une écriture en flash peuvent se chevaucher.
- MSP430F2618 : rien dans le firmware ne demande encore au chargeur de rester (mise à jour sans cordon branché à la
  mise en marche) ni ne met le module HF sous tension sans émettre ; les deux passent par le chargeur et l'outil PC.
- MSP430F149 : le test des organes (façade animée) n'est plus dans ce firmware depuis la 0.8, il est dans le
  firmware de diagnostic (`./scripts/flash.sh diag`) ; son retrait a rendu 2,8 Ko au programme. Sur le
  MSP430F2618, la façade est revenue avec l'écran Sharp (`ui_test.c`, 2,4 Ko).
- MSP430F149 seulement. Pour plus de place encore : une mémoire de modèle rendue au programme donne 512 octets (`PROGRAM_START` de
  `platform.h` et `STORE_MODELS` de `store.h`, rien d'autre à changer). Écarté le 15/12/2026 : le chargeur d'origine
  n'écrit que des zones entières, et un programme commençant avant 0x3E00 déborde sur sa zone de données ; une mise
  à jour par la prise DIN devrait alors effacer et réécrire les réglages et modèles à chaque fois
  (`analysis/FIRMWARE_NOTES.md`, « Protocole du chargeur »). Avec le programme en 0x3E00, elle ne les touche pas.
- Chien de garde (`WATCHDOG=1`) avec le LS027 : inutilisable en l'état. Un pas d'écran doit tenir dans les 4,1 ms
  de l'échéance, et le banc en mesure de 4,7 ms (dessin d'une ligne de texte, MSP430F2618) à 6 ms (calcul d'une
  courbe, MSP430F149).
- Une radio déjà initialisée par une version précédente garde ses anciennes listes d'attribution 3 et 4 :
  Setup, Attribution, choisir la liste, « Valeurs d'usine » les remplace par MULTI et SURFACE.

## Fichiers

| Fichier | Rôle |
|---|---|
| `platform.h` | ce que le firmware attend du matériel (réalisé par `../src/hal.c`, `../src/uart_hf.c`, `target.c` ou `sim/sim.c`) |
| `../src/battery.h` | tension de l'accu : lissage, lecture stable, coefficient d'étalonnage ; fonctions communes à la radio, au simulateur et aux tests |
| `inputs.c` | organes → touches, interrupteurs logiques, fonctions de commande ; table des organes |
| `store.c` | enregistrements en flash, par tranches |
| `app.c` | réglages, modèles, chaîne de commande, trims, chronomètres, sons, liaison |
| `telemetry.c` | télémétrie du modèle : GPS et son heure, variomètre, altitude, vitesse air, assiette, régimes, températures, éléments d'accu, mode de vol ; pires valeurs de liaison ; puissance et cadence en clair ; commandes vers le module |
| `devices.c` | appareils CRSF (MSP430F2618) : découverte, lecture par morceaux et réglage de leurs paramètres, commandes, état d'un module ExpressLRS, phrase de liaison. Sans matériel : trames reçues en entrée, trames à émettre en sortie |
| `ui_devices.c` | page « Appareils » : liste des appareils, dossiers et paramètres, réglage d'une valeur, écran d'une commande en cours |
| `ui.c`, `ui_menus.c`, `ui_status.c` | moteur de menus, tables des menus, écrans d'état |
| `draw.c`, `font_ui.c`, `icons.c` | lecture des chaînes, nombres, jauges, communs aux deux écrans ; dessin au point pour l'écran d'origine, au-dessus de `../src/gfx.c` ; police 5 × 7 et pictogrammes 32 × 16 générés |
| `draw_hd.c`, `pictures_hd.c` | dessin à la résolution du LS027, au-dessus de `../src/hd.c` : texte, grand texte lissé, titres, courbes, jauges et courses au point près ; pictogrammes générés des types de modèles (case de 90 × 60) et des six touches de menu (22 × 22). `pictures_hd_f149.c` : les pictogrammes de la 0.17, figés, pour le MSP430F149 |
| `boot.c` | écran de démarrage, contrôles de mise en marche et leurs écrans d'attention, mise en marche sans émission, somme de contrôle du programme en tâche de fond |
| `main.c`, `target.c` | boucle principale ; écran, flash des données (au-dessus de 64 Ko sur le MSP430F2618), HF, chien de garde, étendue du programme pour sa somme de contrôle |
| `screen.c` | rafraîchissement de l'écran, un pas par tour de boucle : une page par pas sur l'écran d'origine ; sur le LS027, relevé de chaque ligne de texte, dessin et envoi des seules lignes dont la signature a changé, dans deux tampons sur le MSP430F2618 |
| `bench/bench_hal.c` | faux matériel du banc de mesure (`make bench`) : horloge, organes au repos, scénario de touches |
| `sim/sim.c`, `sim/capture.h` | simulateur et vérifications ; capture de l'écran, 132 × 64 ou 400 × 240 |
| `sim/fake_devices.h` | faux module ExpressLRS et faux récepteur, aux réponses relevées dans ExpressLRS 4.1.0 ; sert au simulateur PC et au simulateur du microcontrôleur (`--module-elrs`) |
| `tools/demo_models.c` | outil PC : convertit les modèles d'une sauvegarde du firmware d'origine 1.40 et fabrique la zone des réglages et modèles de l'un ou l'autre microcontrôleur ; n'entre pas dans le firmware |
| `tools/` | `gen_font_ui.py` (police 5 × 7), `gen_icons.py` (pictogrammes 32 × 16 des types de modèles), `gen_pictures_hd.py` (pictogrammes du LS027 : types de modèles et touches de menu, décrits en formes et calculés huit fois plus fin), planche de relecture par `--png` ; `planche.py` (planche d'écrans pour relecture) |
