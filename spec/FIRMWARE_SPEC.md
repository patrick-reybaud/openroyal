# Spécification — firmware maison pour Royal evo 7 (« OpenRoyal »)

Version 0.2 — brouillon de travail. Base matérielle : `analysis/HARDWARE_MAP.md`.
Référence fonctionnelle : la ROYALpro 12 en V3.56, inventoriée dans `spec/FEATURES_ROYALPRO.md` (fonctions F-nnn).
Les exigences sont numérotées (EX-nn). Celles qui reposent sur une hypothèse matérielle non vérifiée portent la mention **[à valider]**
et renvoient au contrôle correspondant de `analysis/CONTINUITY_CHECKLIST.md`.

> **Radio à MSP430F2618 (depuis le 23/12/2026).** Cette spécification a été écrite pour le MSP430F149 d'origine.
> Sur la radio dont le microcontrôleur a été remplacé, trois parties ne s'appliquent plus telles quelles :
> les contraintes du §2 (116 Ko de flash et 8 Ko de RAM au lieu de 59 Ko et 2 Ko), le stockage du §9
> (48 segments de 0x1A000 à 0x1FFFF, 36 modèles au lieu de 17) et le flashage du §11 (chargeur maison de 0xF000
> à 0xFFFF, mise à jour par la prise multifonction). L'état réel est décrit dans `firmware/openroyal/README.md`,
> `firmware/openroyal/boot/README.md` et à la fin de `analysis/HARDWARE_MAP.md` ; le partage de la flash a une
> seule définition, `firmware/openroyal/src/flashmap.h`. Les exigences fonctionnelles (§3 à §8, §10) sont inchangées.

## 1. Objectif et périmètre

Remplacer le firmware de la Royal evo 7 (carte 4040370, MSP430F149) par un firmware libre qui :

1. pilote un module d'émission 2,4 GHz moderne par le protocole **CRSF** (ExpressLRS en cible principale) ;
2. affiche la **télémétrie** sur l'écran d'origine, avec alarmes sonores ;
3. offre les fonctions et la logique d'utilisation du dernier firmware de la lignée, la **ROYALpro 12 V3.56** :
   listes d'attribution, mixages libres, phases de vol, étalonnage des servos par courbe, chronomètres, modèles de base,
   réglage en vol par les digi-adjusteurs. L'inventaire complet et l'ordre de réalisation (lots 0 à 9) sont dans
   `spec/FEATURES_ROYALPRO.md`.

Hors périmètre : compatibilité avec les modules HF Multiplex, les fichiers de modèles Multiplex et le DataManager.
Hélicoptère (lot 7) et écolage (lot 8) viennent après la voilure fixe.

## 2. Contraintes matérielles

| Ressource | Disponible | Conséquence |
|---|---|---|
| Flash programme | 49 Ko (0x3E00–0xFFDF) si l'on garde la zone de données Multiplex ; 59 Ko au total | C compilé en `-Os`, pas de bibliothèque standard lourde, pas de virgule flottante |
| RAM | 2 048 o | pas d'image complète de l'écran (1 056 o) : rendu page par page (§6.6) |
| CPU | 8 MHz, 16 bits, multiplieur matériel | calculs en entiers 16/32 bits |
| Alimentation | MCU alimenté en permanence | le firmware **doit** gérer lui-même l'arrêt et la veille (§6.1) |

## 3. Sécurité de fonctionnement

| ID | Exigence |
|---|---|
| EX-01 | À l'arrêt (interrupteur sur arrêt), le firmware coupe HF, LCD et buzzer, puis passe en veille profonde. Consommation visée : celle du firmware d'origine (à mesurer avant modification). |
| EX-02 | Arrêt automatique sous un seuil de tension batterie (défaut 6,0 V pour 6 éléments NiMH, réglable), après alarme. |
| EX-03 | Chien de garde activé en marche ; un redémarrage par chien de garde relance la HF sans écran d'accueil (moins de 300 ms). |
| EX-04 | À la mise en marche, la HF n'est activée qu'après contrôle des gaz au ralenti et des interrupteurs en position sûre, ou confirmation explicite. |
| EX-05 | Les voies sont émises à cadence constante quoi que fasse l'interface (menus, écritures flash). Une écriture flash ne doit jamais suspendre l'émission plus d'une trame. |
| EX-06 | La zone 0x1000–0x11FF n'est jamais effacée ni écrite : elle contient le chargeur de démarrage d'origine, l'identité de l'appareil et ses constantes d'étalonnage. |
| EX-07 | Toute donnée lue en flash est protégée par une somme de contrôle ; une page invalide est ignorée, jamais interprétée. |
| EX-08 | Le fail-safe est celui du récepteur (réglé côté ExpressLRS) ; la radio n'émet aucune valeur de fail-safe de son propre chef. |
| EX-09 | Mise en marche (`app/boot.c`), depuis la version 0.10 : pas d'autotest à attendre. Les contrôles instantanés précèdent toute émission : mémoire en service lisible, mesure d'aucun manche collée à une butée du convertisseur, aucune touche autre que Setup tenue depuis la mise en marche, étalonnage des manches et curseurs fait et utilisable sur ses six axes. Chaque défaut a son écran d'attention, qui nomme ce qui est en cause et attend ENTER ; les curseurs, dont la course atteint les butées du convertisseur, ne sont pas contrôlés en butée ; réglages d'usine et accu faible sont seulement dits. La somme de contrôle du programme (CRC-16, rangé dans l'image à la compilation) se calcule en tâche de fond dès la mise en marche, sans la retarder : fausse, elle est annoncée par un écran d'attention et reste en alerte. |
| EX-04b | Mise en marche touche Setup tenue : la radio démarre sans émettre et n'émet pas avant d'avoir été éteinte, quels que soient les réglages (geste du firmware d'origine, notice Royal evo § 9.2.3). |

## 4. Architecture logicielle

```
 interruptions                boucle principale (coopérative)
 ─────────────                ───────────────────────────────
 Timer A  : tick 1 kHz ─────► ordonnanceur : tâches 500 Hz / 100 Hz / 20 Hz / 1 Hz
 ADC12    : fin de séquence ► entrées  → calibration → mixage → voies
 USART1   : RX/TX CRSF ─────► CRSF : trame voies (cadence fixe) + décodage télémétrie
 Port 2   : encodeurs ──────► interface : clavier, menus, écran (une page LCD par passage)
 Port 1   : interrupteur M/A► gestion d'énergie
```

- Langage C (C99), compilateur `msp430-elf-gcc` (`-mmcu=msp430f149 -Os`), débogage et flashage par `mspdebug` + sonde JTAG.
- Un module par périphérique, sans allocation dynamique. Le code de mixage et CRSF doit se compiler aussi sur PC pour les tests unitaires.

## 5. Budget mémoire (cible)

| Poste | RAM (o) | Flash (Ko) |
|---|---|---|
| Écran : tampon d'une page + grille de texte 22 × 8 | 132 + 176 | 3 (dont police 5 × 7) |
| Entrées : filtres, états, calibration | 96 | 3 |
| Modèle courant en RAM | 294 (mesuré) | – |
| Chaîne de commande, 16 voies | 96 | 5,7 (mesuré : 4,9 moteur + 0,8 modèles de base) |
| CRSF : tampons d'émission et de réception, télémétrie décodée | 64 + 64 + 64 | 4 |
| Interface et menus | 96 | 14 |
| Stockage flash | 32 | 2 |
| Pile | 256 | – |
| Marge | ≈ 680 | ≈ 17 |

La ROYALpro tient dans les mêmes 49 Ko avec deux langues : le périmètre est donc réaliste, mais le C compilé est moins
dense que le code d'origine. Si la flash vient à manquer, on réduit d'abord le nombre de mémoires de modèles
(chaque modèle retiré rend 512 o au programme), puis la seconde langue.

## 6. Pilotes

### 6.1 Énergie et horloges
| ID | Exigence |
|---|---|
| EX-10 | En marche : XT2 8 MHz pour MCLK et SMCLK. En veille : XT2 arrêté, DCO, réveil sur front montant de P1.4. |
| EX-11 | Détection de l'arrêt par P1.4 (interruption) confirmée par la tension du rail commuté (voie 7 du multiplexeur). |
| EX-12 | Séquence d'arrêt : HF_EN à 0 → sauvegarde des données modifiées → LCD et buzzer éteints → sorties à l'état de repos relevé sur le firmware d'origine (tables de veille) → veille. |
| EX-13 | **[à valider A7, A8]** P2.1 et P1.5 sont pilotées comme le fait le firmware d'origine (P2.1 bas en marche ; P1.5 bas en marche, haut en veille) tant que leur rôle n'est pas établi. |
| EX-14 | Compteur de capacité (mAh) par intégration du courant mesuré sur A7 : version 2. En version 1, la veille ne fait aucune mesure. |

### 6.2 Entrées analogiques
| ID | Exigence |
|---|---|
| EX-20 | Séquence ADC identique à l'origine : A2, A1, A0, A3, A5, A4, voie 9, A7 (réf. 1,5 V), A6 (multiplexeur) ; adresse du multiplexeur incrémentée à chaque séquence. |
| EX-21 | Cadence : une séquence toutes les 2 ms (500 Hz) ; chaque voie du multiplexeur est donc rafraîchie à 62,5 Hz. |
| EX-22 | Filtrage des manches : moyenne glissante donnant au moins 11 bits utiles, retard inférieur à 10 ms. |
| EX-23 | Calibration par axe : minimum, neutre, maximum ; zone morte réglable ; résultat en ±1024 = ±100 %. |
| EX-24 | **[à valider B1–B6]** Affectation des axes aux manches selon le mode de pilotage (1 à 4), sur le principe de la table d'origine. |
| EX-25 | Tension batterie : `V(10 mV) = lecture × 0,383` par défaut **[à valider C5]**, avec coefficient d'ajustement dans les réglages. Depuis la 0.14 (`src/battery.h`) : mesure moyennée sur 16 conversions puis lissée sur 2 s, un écart de plus de 0,2 V étant pris aussitôt ; valeur rendue avec une hystérésis d'un quart de centième de volt ; coefficient réglé sur la radio en donnant la tension lue au voltmètre (Setup, Émetteur, Tension accu), borné à ± 25 %, enregistré à la fin des réglages (0 : coefficient par défaut). |

### 6.3 Interrupteurs et clavier (multiplexeur)
| ID | Exigence |
|---|---|
| EX-30 | Voies 0 à 6 : conversion de la tension en code 0–15 par table de seuils, anti-rebond par deux conversions identiques. Une voie n'est convertie que toutes les 16 ms : ce sont deux conversions distinctes qui se comparent, pas deux lectures de la dernière. |
| EX-31 | Voies 0 et 2 : deux interrupteurs 3 positions chacune. Voies 1 et 3 : trois interrupteurs 2 positions et une touche chacune. |
| EX-32 | Voie 6 : clavier, une touche à la fois ; appui court, appui long (≥ 0,8 s), répétition automatique sur les touches de défilement. Une touche retenue le reste jusqu'au relâchement : une tension qui change pendant l'appui ne donne pas une autre touche. Même règle pour les croix de trim (voies 4 et 5). |
| EX-33 | **[à valider C7–C9]** Un écran de diagnostic affiche le code brut des 7 voies : il sert à établir la table des touches et des interrupteurs sur la radio réelle. |
| EX-34 | Seuils de la table EX-30 ajustables à la compilation ; valeurs initiales reprises du comportement d'origine. |

### 6.4 Digi-adjusteurs
| ID | Exigence |
|---|---|
| EX-40 | Décodage en quadrature par interruption sur P2.4–P2.7, un incrément par cran, sens configurable **[à valider D1–D3]**. |

### 6.5 Buzzer et LED
| ID | Exigence |
|---|---|
| EX-50 | Buzzer sur P4.2 par Timer B (sortie TB2), signal carré, fréquence 400 Hz – 4 kHz, séquences de notes non bloquantes. |
| EX-51 | LED sur P2.2, un rythme par état : fixe HF coupée ; clignotement régulier (0,5 s allumée, 0,5 s éteinte) en émission sans récepteur ; éclat bref (64 ms) toutes les 2 s, liaison établie et rien à signaler ; clignotement rapide (4 par seconde), liaison établie avec une alarme : qualité de liaison sous le seuil (EX-86) ou accu de la radio faible. Le MSP430F149 n'a pas le rythme d'alarme, faute de flash. Niveau haut = LED allumée **[à valider D5]**. |

### 6.6 Écran
| ID | Exigence |
|---|---|
| EX-60 | Initialisation ST7565 reprenant la séquence d'origine (reset logiciel, alimentation interne par étapes, rapport de résistances, contraste, sens de balayage, biais, affichage activé). |
| EX-61 | Signaux : SPI 500 kHz sur USART0, A0 sur P3.0, sélection sur P3.2 (haut pendant l'envoi), P4.7 à 1 avant l'initialisation **[à valider E4, E5]**. |
| EX-62 | Rendu par page, sans image complète en RAM : la scène est redessinée au point près pour chacune des 8 pages dans un tampon de 132 octets (`src/gfx.c`, `app/draw.c`). Texte 5 × 7 placé librement, grands chiffres, zones inversées, courbes et jauges. |
| EX-63 | Une seule page (132 octets) envoyée par passage de boucle ; seules les pages modifiées sont renvoyées. |
| EX-64 | Contraste réglable et mémorisé (écran d'origine). |
| EX-65 | Écran au choix à la compilation : écran d'origine (EX-60, EX-61) ou Sharp LS027B7DH01 sur l'adaptateur de `hardware/ecran_ls027b7dh01/` (`LCD=ls027`, défaut). Les écrans ont la même organisation ; chacun est dessiné à la résolution de l'écran choisi. |
| EX-66 | LS027 : tout est dessiné aux points de l'écran, sur les 380 × 240 visibles dans la fenêtre du boîtier : texte en 14 × 28 au pas de 17 points sur des lignes de 30 (22 × 8 caractères), grand texte doublé et lissé, traits de 2 points, courbes continues, pictogrammes redessinés. Les écrans placent leurs éléments sur la grille de 132 × 64 unités de l'écran d'origine, convertie en points au rendu. Marge gauche et demi-tour réglables à la compilation. |
| EX-67 | LS027 : SPI 1,33 MHz sur USART0 (2 MHz au plus), SCS sur P3.2, DISP sur P3.0, 5 V validé par P4.7. Mise sous tension : 5 V, effacement, DISP ; arrêt : effacement, DISP, 5 V. Inversion COM par le bit M1 à 1 Hz. **[à valider sur la radio]** |
| EX-68 | LS027 : rendu par bandes de 6 lignes dans un tampon de 300 octets. Seul ce qui change est dessiné et envoyé : chaque ligne de texte (30 lignes de points) a une signature de 32 bits de ce que l'interface y place, relevée sans dessiner ; quand elle change, ses 5 bandes sont dessinées et envoyées, une par passage de boucle, sauf une bande blanche déjà blanche à l'écran. Une ligne de texte est renvoyée d'office par seconde (toutes en 8 s). Objectif mesuré au banc : curseur déplacé à l'écran en 0,1 s, écran entier en 0,3 s. |
| EX-69 | LS027 : lettres et chiffres dérivés de Terminus Font (licence SIL OFL 1.1, fichiers d'origine et licence dans `firmware/openroyal/tools/fonts/`) ; pictogrammes propres au projet. |

## 7. Liaison HF : CRSF

### 7.1 Électrique
| ID | Exigence |
|---|---|
| EX-70 | USART1 (P3.6 TXD, P3.7 RXD), 8N1. Mise en route à **115 200 bauds** (diviseur 69) ; passage à 400 000 bauds (diviseur 20, exact) une fois vérifié que la réception par interruption tient la cadence (25 µs par octet, soit 200 cycles CPU). |
| EX-71 | Liaison CRSF sur un fil, en alternat : TXD et RXD réunis vers la broche de signal du module à travers une résistance série sur TXD ; le firmware libère TXD (broche en entrée) dès la fin de sa trame. Câblage à réaliser sur un adaptateur de baie **[à valider F1–F6]**. |
| EX-72 | Polarité : l'USART du MSP430 ne sait pas inverser le signal. Le module doit accepter un signal non inversé, sinon l'adaptateur comporte un inverseur. À valider sur le module choisi. |
| EX-73 | HF_EN (P2.0) : mise à 1 pour activer la HF, à 0 à l'arrêt. Son effet réel dans la baie est à établir (F1, F5). |
| EX-74 | Alimentation du module par le + batterie commuté de la baie ; le courant disponible est à mesurer avant de choisir la puissance d'émission. |

### 7.2 Protocole
| ID | Exigence |
|---|---|
| EX-80 | Trame des voies (type 0x16) : 16 voies sur 11 bits, émise à cadence fixe réglable 50 / 100 / 150 / 250 Hz (défaut 100 Hz). |
| EX-81 | Conversion : ±100 % (±1024 interne) → 172…1811, neutre 992 ; dépassement jusqu'à ±120 % borné à 0…1984. |
| EX-82 | Contrôle de trame : CRC-8 de polynôme 0xD5 ; toute trame reçue invalide est comptée et ignorée. |
| EX-83 | Télémétrie décodée : statistiques de liaison (0x14), batterie (0x08), GPS (0x02), variomètre (0x07), altitude barométrique (0x09), attitude (0x1E), mode de vol (0x21). Les autres types sont ignorés sans erreur. |
| EX-84 | Synchronisation de cadence demandée par le module (type 0x3A) : version 2. En version 1, cadence libre. |
| EX-85 | Réglage du module (puissance, cadence, appairage) par le protocole de paramètres CRSF : version 2. En version 1, ces réglages se font par l'interface Wi-Fi du module. |
| EX-86 | Perte de télémétrie : après 1 s sans statistiques de liaison, les valeurs sont affichées comme périmées et l'alarme de liaison se déclenche si elle est activée. |

## 8. Chaîne de commande

Reprise de la ROYALpro (notice § 11 et 14 à 17). Réalisée et testée sur PC pour la voilure fixe : `firmware/openroyal/src/mixer.c`.

```
 organes ──► liste d'attribution ──► fonctions de commande ──► réglages par phase ──► fondu entre phases
 (lot 2)     (mode 1 à 4, repos)     ailerons, profondeur,     expo, course, D/R,     0 / 1 / 2 / 4 s
                                     direction, gaz, …         trim, valeurs fixes
      ──► temporisations ──► Combi-Switch ──► mixage de commande ──► coupure des gaz
      ──► par servo : fonction directe ou mixage libre (5 parts) + différentiel ──► courbe du servo ──► voie CRSF
```

| ID | Exigence |
|---|---|
| EX-90 | 13 fonctions de commande (voilure fixe) : ailerons, profondeur, direction, gaz, aérofreins, volets, train, crochet, frein, gyro, mélange, AUX1, AUX2. Valeurs internes en ±1024 = ±100 %. |
| EX-91 | Par phase de vol (4 phases) : trim, course et expo des trois axes ; valeur fixe des aérofreins et des volets ; Combi-Switch ; différentiel ; course du mixage de commande. |
| EX-92 | Trim centré, ±20 crans de 0,5 / 1,5 / 2,5 / 3,5 % : plein effet au neutre, nul en butée. Trim de ralenti des gaz en mode « tout » ou « demi ». |
| EX-93 | Changement de phase progressif (0, 1, 2 ou 4 s) ; une phase verrouillée est refusée avec un signal sonore. |
| EX-94 | 14 mixages libres définis globalement (5 parts : source, interrupteur, mode), 5 utilisables par modèle, chacun sur autant de servos que voulu. Modes et options de la notice § 14.2.2. |
| EX-95 | Coupure des gaz et contrôle des gaz (EX-04) prioritaires sur tout mixage ; après une coupure, les gaz repartent du ralenti. |
| EX-96 | Par servo (16) : source, courbe d'étalonnage à 2, 3 ou 5 points, trim. L'entrée de la courbe est bornée à ±100 % : la course réglée n'est jamais dépassée. |
| EX-97 | Modèles de base BASIC, ACRO, HOTLINER, DELTA, PLANEUR, 4-VOLETS, dans les ordres de servos MULTIPLEX, Futaba et JR. |
| EX-98 | Tout le calcul en entiers. Les pourcentages se calculent sans division ; il n'en reste que pour les parts à point mort, les temporisations en cours et le fondu entre phases. Durée d'un passage à mesurer sur la radio : objectif moins de 3 ms à 8 MHz. |
| EX-99 | Cinq chronomètres (modèle, fenêtre, somme, intervalle, émetteur) selon la notice § 18 : lot 6. |

## 9. Stockage

La zone 0x1200–0x3DFF compte 22 segments d'effacement de 512 o. Un modèle occupe 310 o : **un modèle par segment**,
ce qui rend chaque écriture indépendante des autres données.

| ID | Exigence |
|---|---|
| EX-100 | Chaque segment porte un en-tête (signature propre au firmware maison, type, numéro, numéro de séquence, version de format) et un CRC-16. Un segment sans signature valide est tenu pour vide, jamais interprété. |
| EX-101 | Écriture sûre : la nouvelle version est écrite dans le segment de réserve et vérifiée ; l'ancien segment devient alors la réserve. À la lecture, la séquence la plus récente l'emporte. |
| EX-102 | Répartition : 17 modèles, 2 × 2 segments de réglages communs en double exemplaire (émetteur et définitions de mixages ; listes d'attribution), 1 réserve. |
| EX-103 | Avant la première écriture, le firmware refuse de démarrer si la zone contient des données Multiplex et propose de l'initialiser (l'image d'origine aura été sauvegardée par JTAG). |
| EX-104 | Les trims et l'état du chronomètre somme sont enregistrés à l'arrêt et au changement de modèle, pas à chaque modification. |

## 10. Interface utilisateur

Organisation de la ROYALpro : des écrans d'état que l'on fait défiler, et six menus appelés chacun par une touche.

| Écran d'état | Contenu |
|---|---|
| 1 | digi-adjusteurs, modèle, tension émetteur, propriétaire, temps d'utilisation, trims, **qualité de liaison** |
| 2 | phase de vol active et son interrupteur |
| 3 | chronomètres |
| 4 | version, état de la liaison CRSF, tension, charge et autonomie, compteur d'heures |
| 5 et 6 (ajoutés) | télémétrie : tension et courant de bord, capacité consommée, LQ et RSSI ; altitude, variomètre, GPS |

| Menu | Contenu |
|---|---|
| Setup | émetteur (sons, sécurité, accu, écran, calibration des manches, cadence CRSF), définition des mixages, attribution, écolage, utilisateur |
| Commande | réglages de chaque fonction de commande, seuils des commandes utilisées comme interrupteurs |
| Mixage | Combi-Switch, différentiel, mixage de commande, mixages libres du modèle |
| Servo | étalonnage, attribution, moniteur, test |
| Timer | modèle, fenêtre, somme, intervalle |
| Mémoire | sélection, copie, effacement, phases de vol, propriétés, nouveau modèle, liaison (appairage, puissance, télémétrie) |

Un écran de diagnostic (valeurs brutes, compteurs d'erreurs CRSF) reste accessible depuis le menu Setup.

Alarmes sonores distinctes : batterie émetteur basse, LQ sous seuil, perte de télémétrie, tension de bord basse, chronomètre.
L'affectation définitive des touches sera fixée après le relevé C9.

## 11. Flashage et retour arrière

| ID | Exigence |
|---|---|
| EX-110 | Avant toute écriture : dump JTAG complet de 0x1000–0xFFFF, archivé en deux exemplaires. |
| EX-111 | L'image du firmware maison occupe 0x3E00–0xFFFD. Son point d'entrée est placé à l'emplacement 0xFFFC, comme le fait le firmware d'origine. **Le vecteur de reset (0xFFFE) et la zone 0x1100–0x11FF ne sont pas modifiés** tant que le dump n'a pas montré ce qu'ils contiennent. |
| EX-112 | Si le dump confirme qu'un chargeur d'origine saute à l'adresse rangée en 0xFFFC, cette convention est conservée : le retour au firmware Multiplex reste possible par simple réécriture de 0x3E00–0xFFFD. |
| EX-113 | Si le fusible JTAG est grillé : étudier l'accès par le chargeur en ROM du MSP430 (broches P1.1 et P2.2 sur cette famille — à confirmer dans la documentation TI) avant toute autre tentative. |

## 12. Plan de validation

1. **Carte** : contrôles de continuité (liste dédiée), mesure de la tension du MCU et de la consommation en veille d'origine.
2. **Sonde** : lecture de l'identifiant JTAG, dump, relecture identique deux fois.
3. **Mise en route par étapes**, chacune avec un firmware de test minimal : LED → buzzer → écran → veille et réveil → ADC et multiplexeur (écran de diagnostic) → encodeurs → CRSF vers un module sur table → télémétrie.
4. **Essais au sol** : portée, tenue de la cadence d'émission pendant la navigation dans les menus et les sauvegardes, arrêt batterie basse, redémarrage par chien de garde.
5. **Premier vol** sur un modèle sans risque, fail-safe du récepteur vérifié moteur coupé.

## 13. Questions ouvertes

| # | Question | Levée par |
|---|---|---|
| Q1 | ~~Contenu de 0x1100–0x11FF et valeur du vecteur de reset~~ **Levée** : chargeur d'origine en 0x1000–0x11FF, reset en 0x101E, saut par 0xFFFC (`analysis/FIRMWARE_NOTES.md`) | dump du 22/11/2026 |
| Q2 | ~~Fusible JTAG intact ?~~ **Levée** : intact, mémoire lue deux fois à l'identique | dump du 22/11/2026 |
| Q3 | Brochage et alimentation de la baie HF ; rôle de HF_EN | contrôles F |
| Q4 | Polarité et mode alternat acceptés par le module ExpressLRS retenu | essai sur table |
| Q5 | Rôle de P1.5, P2.1, P1.2 et de la broche 11 | contrôles A7, A8, B8, B9 |
| Q6 | Table réelle des touches et des interrupteurs de la version 7 voies | écran de diagnostic (EX-33) |
| Q7 | Tension d'alimentation du MCU et rapport du pont de mesure batterie | contrôles A3, C5 |
| Q8 | Différences matérielles éventuelles entre la carte Royal evo 1.40 et la carte ROYALpro | comparaison du dump 1.40 avec ce document |
| Q9 | La carte evo mesure-t-elle le courant de l'accu (entrée A7) ? Multiplex indique que les consignes de charge de l'evo restent valables après passage en ROYALpro : le circuit diffère | écran de diagnostic (valeur I7), contrôle visuel de la carte |
| Q10 | Courbe d'expo, part « avec point mort » et part « avec offset » : comportement exact de l'original | désassemblage 3.56 ou essai comparatif |
| Q11 | Durée d'un passage de la chaîne de commande à 8 MHz | mesure sur la radio (EX-98) |
