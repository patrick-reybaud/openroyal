# Fonctions de la ROYALpro 12 (V3.56) et portage dans OpenRoyal

Référence fonctionnelle du firmware maison : le dernier firmware de la lignée Royal evo, la **ROYALpro 12 en V3.56**.
Sources : notice ROYALpro (2008, V2.60), notice du module HFM4 M-LINK (ajouts V3.xx), textes du binaire
`RoyPro12_3v56FR.bin`. Détail des sources dans `reference/manuals/README.md`. Les renvois « § » visent la notice ROYALpro.

**Principe retenu** : mêmes fonctions et même logique d'utilisation que la ROYALpro 12, sur la carte de l'evo 7, avec
une liaison CRSF à la place des modules HF Multiplex. Les limites de la gamme (7, 9 ou 12 voies) étaient des constantes
de compilation : OpenRoyal gère **16 voies**, soit autant que la ROYALpro M-LINK.

## Décisions

| Décision | Signification |
|---|---|
| **Repris** | même fonction, mêmes réglages, mêmes plages |
| **Adapté** | même service rendu, réalisé autrement (CRSF, flash, écran) |
| **Abandonné** | propre aux modules HF ou au logiciel PC Multiplex, sans objet ici |
| **Plus tard** | prévu, après les lots principaux |

État : ✅ écrit et testé sur PC · 🔧 en partie · ⏳ à faire. Sur la radio, seul le firmware de diagnostic du lot 0 a tourné (22/11/2026).
Les lots 2 à 6 sont réunis dans le firmware complet `firmware/openroyal/app/` : l'état détaillé par fonction ci-dessous
n'a pas encore été repris ligne à ligne, le résumé par lot fait foi.

## Lots de réalisation

| Lot | Contenu | État |
|---|---|---|
| 0 | Mise en route du matériel : écran, entrées, veille, CRSF d'essai | 🔧 tourne sur la radio : démarrage par le chargeur, LED et écran vus ; entrées, veille et CRSF à contrôler |
| 1 | **Chaîne de commande voilure fixe** : commandes, phases de vol, mixages libres, servos | ✅ `src/mixer.c`, `src/templates.c` |
| 2 | Entrées : calibration, modes 1 à 4, listes d'attribution, trims au clavier, contrôle des gaz | 🔧 `app/inputs.c`, simulé sur PC ; table des organes alignée sur le relevé du 22/11/2026, seuil d'organe proportionnel à faire |
| 3 | Mémoires : enregistrement en flash, sélection, copie, effacement, nouveau modèle | 🔧 `app/store.c`, `app/app.c`, simulé sur PC, coupures d'alimentation comprises |
| 4 | Interface : 4 écrans d'état, 6 menus, saisie de texte, réglage en vol par digi-adjusteur | 🔧 `app/ui*.c`, simulé sur PC : menus, réglage en vol, menu dynamique, code PIN ; copie de phase à faire |
| 5 | Liaison : voies CRSF en vol, télémétrie à l'écran, alarmes, appairage et puissance du module | 🔧 voies, télémétrie (liaison, accu, altitude, vario, GPS), alarmes, numéro de modèle et appairage dans `app/` ; puissance du module à faire |
| 6 | Chronomètres et sons | 🔧 `app/app.c`, simulé sur PC |
| 7 | Hélicoptère | ⏳ |
| 8 | Écolage, simulateur, mode contrôle par câble | ⏳ |
| 9 | Gestion de l'accu (capacité restante, autonomie) | ⏳ dépend du matériel de l'evo |

## 1. Émetteur et mise en marche (§ 9, 10)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-001 | Choix de la langue à la première mise en marche | Adapté | 4 | ⏳ | français d'abord ; table de textes séparée pour ajouter l'anglais si la flash le permet |
| F-002 | Contrôle des gaz à la mise en marche et au changement de mémoire : gaz bloqués au ralenti tant que la commande n'y est pas, levée par REV/CLR ou par la coupure | Repris | 2 | 🔧 | le blocage est dans le moteur (`throttle_hold`) ; la détection reste à écrire |
| F-003 | HF-Check : confirmation avant d'émettre | Adapté | 5 | ⏳ | confirmation avant d'activer le module (EX-04), en option, désactivée dans les réglages d'usine depuis le 24/12/2026 : la radio émet dès la fin de l'écran de démarrage, comme l'original avec un module 2,4 GHz ; depuis la 0.15 une radio réglée avant fait de même, son ancien réglage étant ignoré (`SET_HF_CHECK` a changé de bit) ; mise en marche sans émission, touche Setup tenue (EX-04b) |
| F-004 | Choix du canal HF, touche L à la mise en marche | Abandonné | – | – | sans objet en 2,4 GHz |
| F-005 | Scanner de bande, contrôle du canal occupé | Abandonné | – | – | idem |
| F-006 | Appairage (touche L à la mise en marche, « BINDING! ») — V3.xx | Adapté | 5 | ⏳ | commande d'appairage CRSF envoyée au module |
| F-007 | Essai de portée à puissance réduite (touche F, « RANGE! », bip toutes les 10 s) — V3.xx | Adapté | 5 | ⏳ | puissance minimale du module + bip de rappel |
| F-008 | LED : fixe sans émission, clignotante en émission | Repris | 0 | 🔧 | EX-51 ; en émission, le rythme dit en plus si un récepteur répond : régulier sans récepteur, éclat bref toutes les 2 s liaison établie, rapide en alarme |
| F-009 | Écran d'état 1 : digi-adjusteurs, modèle, tension, nom du propriétaire, temps d'utilisation, trims | Repris | 4 | ⏳ | |
| F-010 | Écran d'état 2 : phase de vol active et son interrupteur | Repris | 4 | ⏳ | |
| F-011 | Écran d'état 3 : chronomètres | Repris | 4 | ⏳ | |
| F-012 | Écran d'état 4 : type, version, liaison, tension, charge, autonomie, compteur d'heures | Adapté | 4 | ⏳ | la ligne « canal / modulation » devient l'état de la liaison CRSF |
| F-013 | Trim numérique en croix, ±20 crans, répétition après 0,5 s, bips distincts au neutre et en butée, remise au neutre par appui simultané | Repris | 2 | 🔧 | le calcul est fait ; la gestion des touches reste à écrire |
| F-014 | Trim centré (aucun effet en butée) et mémorisé par phase de vol | Repris | 1 | ✅ | |
| F-015 | Affichage des trims en jauges, 6 présentations au choix | Adapté | 4 | ⏳ | une présentation d'abord |
| F-016 | Message « Memory Error » au contrôle des données | Repris | 3 | ⏳ | EX-07 |

## 2. Menu Setup — réglages communs à tous les modèles (§ 14)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-100 | Sons : accu seul / + trim / + chronos / tout sauf mélodie / tout | Repris | 6 | ⏳ | |
| F-101 | Sortie « Headset » et réglage « Range » — V3.56 | Plus tard | – | – | connus seulement par les textes du binaire |
| F-102 | Alarme accu réglable 6,70 à 7,50 V | Repris | 0 | 🔧 | seuil fixe pour l'instant |
| F-103 | Capacité de l'accu, charge restante, auto-décharge, autonomie estimée | Repris | 9 | ⏳ | suppose la mesure de courant, à vérifier sur la carte evo (question Q9) |
| F-104 | Contraste −8 à +8 | Repris | 0 | 🔧 | réglable au digi-adjusteur dans le firmware de diagnostic |
| F-105 | **14 mixages libres définis globalement** : nom de 8 caractères, 5 parts, chacune avec source, interrupteur et mode | Repris | 1 | ✅ | définitions d'usine écrites ; le menu d'édition est au lot 4 |
| F-106 | 12 modes de part : symétrique, asymétrique, d'un seul côté, courbe à 2 points ; options « 2 sens », offset, point mort | Repris | 1 | ✅ | 8 modes de calcul + l'option « 2 sens » |
| F-107 | Interrupteur de part : ON, Mx1 à Mx3, OFF, Mx1N à Mx3N | Repris | 1 | ✅ | |
| F-108 | Sources de part prises avant le trim (« Prof.-Tr », « Gaz -Tr ») | Repris | 1 | ✅ | |
| F-109 | Sources « TrmAile. / TrmElev. / TrmRudd. » (trim seul) et « fixed » — V3.56 | Plus tard | 1 | ⏳ | connues seulement par les textes du binaire |
| F-110 | **5 listes d'attribution globales** (MOTEUR, PLANEUR, HELI + 2 libres) : chaque fonction de commande et chaque interrupteur logique reçoit un organe de la radio, avec position de repos ou position ON | Repris | 2 | ⏳ | |
| F-111 | Organes utilisables : manche, curseurs E et F, interrupteurs G à P, touches H et M (mode impulsion ou bascule), interrupteur supplémentaire | Repris | 2 | ⏳ | l'équipement réel de l'evo 7 reste à relever (Q6) |
| F-112 | Commande proportionnelle utilisée comme interrupteur, seuil réglable (§ 15.3) | Repris | 2 | ⏳ | |
| F-113 | Modes de pilotage 1 à 4 | Repris | 2 | ⏳ | |
| F-114 | Sélection rapide d'un organe en le manœuvrant | Repris | 4 | ⏳ | |
| F-115 | Écolage maître : 5 fonctions cédées une à une, touche « Teacher », formats M et U | Repris | 8 | ⏳ | par la prise multifonction (P1.3 en entrée) |
| F-116 | Écolage élève : signaux bruts des manches, sans trim ni mixage | Repris | 8 | ⏳ | sortie PPM sur P1.6 |
| F-117 | Écolage sans fil « M-Link » — V3.56 | Abandonné | – | – | propre au système M-LINK |
| F-118 | Code PIN : consultation libre, modification verrouillée | Repris | 4 | ⏳ | |
| F-119 | Nom du propriétaire, 16 caractères | Repris | 4 | ⏳ | |
| F-120 | Deux langues embarquées, chargées par le PC | Adapté | 4 | ⏳ | langues fixées à la compilation |

## 3. Menu Commande — réglages des fonctions de commande (§ 15)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-200 | Ailerons, profondeur, direction : trim, amplitude du cran (0,5 / 1,5 / 2,5 / 3,5 %), dual-rate 10–100 % sur interrupteur, course 0–100 % par phase, expo ±100 % par phase | Repris | 1 | ✅ | forme de la courbe d'expo à comparer à l'original |
| F-201 | Gaz : trim de ralenti en mode demi ou tout, expo, temporisation à la mise des gaz 0–6 s | Repris | 1 | ✅ | |
| F-202 | Coupure des gaz d'urgence sur touche | Repris | 1 | ✅ | prioritaire sur tous les mixages |
| F-203 | Aérofreins et volets : temporisation 0–6 s, valeur fixe par phase de vol | Repris | 1 | ✅ | |
| F-204 | Train : temporisation 0–6 s | Repris | 1 | ✅ | |
| F-205 | Crochet, frein, gyro, mélange, AUX1, AUX2 : transmis sans réglage | Repris | 1 | ✅ | |
| F-206 | Menu dynamique : seules les commandes utilisées sont listées ; courbe tracée à côté des réglages | Repris | 4 | ⏳ | |
| F-207 | Indicateurs « réglable en vol » et « propre à la phase » à côté de chaque valeur | Repris | 4 | ⏳ | |

## 4. Menu Mixage (§ 16)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-300 | Combi-Switch : ailerons ↔ direction, ±200 % par pas de 2 %, par phase, sur interrupteur | Repris | 1 | ✅ | |
| F-301 | Différentiel d'ailerons ±100 % par phase ; modes OFF, ON, +SPOILER | Repris | 1 | ✅ | sens à vérifier en pratique ; inversable par le signe, comme sur l'original |
| F-302 | Mixage de commande propre au modèle : source, destination, course par phase, interrupteur | Repris | 1 | ✅ | |
| F-303 | Réglage des mixages libres du modèle : 5 au plus, chacun utilisable sur plusieurs servos ; 2 valeurs par part | Repris | 1 | ✅ | |
| F-304 | Gyro sur voilure fixe : amortissement ou conservation de cap, sensibilité fixe ou par curseur, désensibilisation par le manche | Repris | 7 | ⏳ | réalisé avec l'hélicoptère |
| F-305 | Hélicoptère : 3 mixages de compensation vers les gaz, par phase | Repris | 7 | ⏳ | |
| F-306 | Hélicoptère : rotor arrière (offset, pas+, pas−, point zéro, différentiel) | Repris | 7 | ⏳ | |
| F-307 | Hélicoptère : plateau cyclique 3 ou 4 points, géométrie 90–150°, rotation virtuelle, renvoi | Repris | 7 | ⏳ | |
| F-308 | Hélicoptère : courbes de pas et de gaz à 5 points par phase, gaz mini, limiteur avec temporisation, mode régulateur, autorotation prioritaire | Repris | 7 | ⏳ | |

## 5. Menu Servo (§ 17)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-400 | Attribution libre de chaque sortie à une fonction ou à un mixage | Repris | 1 | ✅ | 16 sorties |
| F-401 | Étalonnage par courbe à 2, 3 ou 5 points, inversion, trim de servo ; la course réglée n'est jamais dépassée | Repris | 1 | ✅ | |
| F-402 | Pendant l'étalonnage, touche F : tous les servos de la même fonction vont au point réglé | Repris | 4 | ⏳ | |
| F-403 | Format d'impulsion UNI ou MPX par sortie | Abandonné | – | – | le récepteur fixe les impulsions |
| F-404 | Passage automatique en PPM 12 voies | Abandonné | – | – | |
| F-405 | Moniteur de servos, en jauges ou en chiffres | Repris | 4 | ⏳ | |
| F-406 | Test de servos automatique, durée réglable | Repris | 4 | ⏳ | |

## 6. Menu Timer (§ 18)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-500 | Temps d'utilisation par modèle, compté seulement en émission | Repris | 6 | ⏳ | champ prévu dans le modèle |
| F-501 | Chronomètre fenêtre : part au premier basculement, ne s'arrête pas avant l'alarme | Repris | 6 | ⏳ | |
| F-502 | Chronomètre somme : compte ou décompte, état mémorisé à l'arrêt | Repris | 6 | ⏳ | |
| F-503 | Chronomètre intervalle : repart à chaque déclenchement | Repris | 6 | ⏳ | |
| F-504 | Préalarmes sonores distinctes par chronomètre (1, 2 ou 3 bips) | Repris | 6 | ⏳ | |
| F-505 | Compteur d'heures de l'émetteur | Repris | 6 | ⏳ | |
| F-506 | Remise à zéro de tous les chronomètres par REV/CLR | Repris | 6 | ⏳ | |

## 7. Menu Mémoire (§ 19)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-600 | 15, 20 ou 36 mémoires selon la version | Adapté | 3 | ⏳ | 17 modèles, un par segment de flash de 512 o (§ 9 de la spécification) |
| F-601 | Sélectionner, copier, effacer, avec confirmations | Repris | 3 | ⏳ | |
| F-602 | Nouveau modèle : modèle de base, ordre des servos, mode, liste d'attribution | Repris | 3 | 🔧 | création depuis un modèle de base écrite (`model_from_template`) |
| F-603 | Modèles de base BASIC, ACRO, HOTLINER, DELTA, PLANEUR, 4-VOLETS | Repris | 1 | ✅ | |
| F-604 | Modèles de base HELImec. et HELIccpm | Repris | 7 | ⏳ | |
| F-605 | Ordres de servos MPX-UNI, FUTABA, JR | Repris | 1 | ✅ | |
| F-606 | Ordre de servos M-PCM | Abandonné | – | – | propre aux récepteurs M-PCM |
| F-607 | 4 phases de vol : 13 noms au choix, verrouillage, copie, interrupteur principal et interrupteur 3 positions | Repris | 1 | 🔧 | calcul et verrouillage faits ; copie et menu au lot 4 |
| F-608 | Passage progressif d'une phase à l'autre : immédiat, 1, 2 ou 4 s | Repris | 1 | ✅ | |
| F-609 | Propriétés : nom de 16 caractères, mode, liste d'attribution | Repris | 3 | ⏳ | |
| F-610 | Modulation PPM / M-PCM, « Shift », « Coding » | Abandonné | – | – | |
| F-611 | Enregistrement des positions de fail-safe depuis l'émetteur | Adapté | 5 | ⏳ | le fail-safe se règle sur le récepteur ExpressLRS (EX-08) |
| F-612 | Fast Response 14 ms / 21 ms — V3.xx | Adapté | 5 | ⏳ | cadence CRSF réglable (EX-80) |
| F-613 | « Reset Sensor » — V3.56 | Adapté | 5 | ⏳ | remise à zéro des minima et maxima de télémétrie |

## 8. Fonctions transversales (§ 11, 20)

| # | Fonction ROYALpro | Décision | Lot | État | Remarques |
|---|---|---|---|---|---|
| F-700 | Six touches d'accès direct aux menus, navigation par touches ou digi-adjusteurs | Repris | 4 | ⏳ | |
| F-701 | Saisie de texte « comme sur un téléphone » | Repris | 4 | 🔧 | MSP430F2618 : `text_keys` (`app/ui.c`), noms, phrase de liaison et code PIN, simulé sur PC ; le MSP430F149 garde le défilement, faute de flash |
| F-702 | **Réglage en vol** : presque toute valeur peut être attachée à un digi-adjusteur, verrouillée ou libérée par la touche F | Repris | 4 | ⏳ | |
| F-703 | Télémétrie M-LINK : tension du récepteur, capteurs (m/s, km/h, tr/min, % carburant, % LQI, mAh), alarmes — V3.xx | Adapté | 5 | 🔧 | mêmes grandeurs tirées des trames CRSF ; décodage liaison et batterie écrit |
| F-704 | Mode contrôle par câble, sans émission (« DSC CABLE ») | Plus tard | 8 | ⏳ | |
| F-705 | Sortie pour simulateur de vol | Repris | 8 | ⏳ | même sortie PPM que l'écolage élève |
| F-706 | Sauvegarde et mise à jour par le DataManager | Abandonné | – | – | sauvegarde par la sonde JTAG ; un transfert série propre au projet pourra suivre |
| F-707 | MULTInaut — V3.56 | Abandonné | – | – | |
| F-708 | Arrêt, veille, extinction sur accu vide | Repris | 0 | 🔧 | |

## Écarts volontaires par rapport à la ROYALpro

- **16 sorties** au lieu de 7, 9 ou 12.
- **Huit modèles de base de plus** que la notice : EMPEN-V, LANCE-MAIN, MULTI (voies directes pour un contrôleur de vol),
  VOITURE, BATEAU, PELLETEUSE (CHAR jusqu'à la 0.17, et toujours sur le MSP430F149), VOILIER et BAT.COURSE (0.18,
  MSP430F2618). Ils amènent deux options de modèle (gaz à neutre central, trims neutralisés), un sixième mixage
  prédéfini (CHENILL+, ex CHAR+) et deux listes d'attribution (MULTI, SURFACE). Testés sur PC : `tests/test_mixer.c`.
- **Tous les mixages prédéfinis sont chargés dans chaque modèle neuf** : passer d'un empennage en croix à un empennage en V
  se fait en changeant l'attribution de deux servos, comme le décrit la notice (§ 21.1).
- Valeurs par défaut des parts de mixage : parts de pilotage à 100 %, parts de compensation à 0. La notice ne donne pas
  toutes les valeurs d'usine.
- Les fichiers de modèles Multiplex (`.roy`, `.rop`) ne sont pas relus : les modèles sont à recréer.

## Points à confronter à l'original

Le moteur du lot 1 suit la description de la notice. Trois comportements ne sont pas décrits assez précisément et
devront être comparés au firmware d'origine (désassemblage ou essai sur une ROYALpro) :

1. la forme exacte de la courbe d'expo (ici : mélange linéaire–cubique) ;
2. la part « avec point mort » : ici la course est rétablie en butée ; l'original la laisse peut-être réduite ;
3. la part « d'un seul côté avec offset » : ici `offs` est la position au repos et `cou` la position en butée.
