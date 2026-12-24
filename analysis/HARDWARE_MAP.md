# Royal evo 7 — carte matérielle (carte MPX 4040370, MSP430F149)

**Depuis le 23/12/2026, la radio de travail porte un MSP430F2618 à la place du MSP430F149** : même boîtier, même
brochage, donc tout ce document reste vrai broche pour broche. Ce qui change pour le firmware est à la fin :
« MSP430F2618 à la place du MSP430F149 ».

Source : désassemblage de `RoyPro7_3v56FR.bin` (ROYALpro 3.56, même carte que la Royal evo 7).
Schéma associé : `hardware/royal_evo7/royal_evo7.kicad_sch` (+ PDF). Contrôles à faire : `CONTINUITY_CHECKLIST.md`.

Niveaux de confiance :
- **C** = confirmé par le code (le firmware pilote ou lit cette broche de cette façon) ;
- **H** = hypothèse sur ce qui est branché derrière la broche (à vérifier sur la carte) ;
- **?** = aucune information dans le firmware.

## 1. Processeur et horloges

| Élément | Valeur | Conf. |
|---|---|---|
| MCU | MSP430F149, LQFP-64 ; 60 Ko flash (0x1100–0xFFFF), 256 o info (0x1000–0x10FF), 2 Ko RAM (0x0200–0x09FF) | C (marquage relevé) |
| Quartz XT2 (broches 52/53) | 8 MHz ; MCLK = SMCLK = 8 MHz en marche | C (bauds 19 200 / 115 200 / 38 400, PPM au pas de 0,5 µs, tick 64 Hz) |
| XIN/XOUT (broches 8/9) | non utilisé par le firmware | ? |
| Veille | XT2 arrêté, DCO /8, Timer A en débordement périodique | C |

## 2. Broches du MSP430F149

| Br. | Port | Net (schéma) | Sens | Rôle | Conf. |
|---|---|---|---|---|---|
| 1, 64 | DVCC, AVCC | +3V3_MCU | – | alimentation permanente | C |
| 62, 63 | AVSS, DVSS | GND | – | masse | C |
| 59 | P6.0/A0 | AN_STICK_H2 | ana | manche, axe horizontal | C (axe) / H (quel manche) |
| 60 | P6.1/A1 | AN_STICK_V1 | ana | manche, axe vertical | C / H |
| 61 | P6.2/A2 | AN_STICK_H1 | ana | manche, axe horizontal | C / H |
| 2 | P6.3/A3 | AN_STICK_V2 | ana | manche, axe vertical | C / H |
| 3 | P6.4/A4 | AN_SLIDER_2 | ana | curseur | C (gain « curseur ») / H (lequel) |
| 4 | P6.5/A5 | AN_SLIDER_1 | ana | curseur | C / H |
| 5 | P6.6/A6 | MUX_COM | ana | sortie du multiplexeur 8 voies | C |
| 6 | P6.7/A7 | I_SENSE | ana | courant batterie (réf. interne 1,5 V) | C (usage) / H (shunt + ampli) |
| 7 | VREF+ | VREF_1V5 | – | référence interne 1,5 V activée | C |
| 10 | VeREF+ | VEREF_P | – | non utilisé | ? |
| 11 | VREF-/VeREF- | AN_EXTRA | ana | 7ᵉ entrée analogique (voie ADC n° 9) | C (échantillonnée) / H (ce qui y est relié) |
| 12, 13, 19 | P1.0, P1.1, P1.7 | P1_x_NC | sortie 0 | jamais modifiées | H (non connectées) |
| 14 | P1.2 | RC_SENSE | E/S | mesure d'une résistance par temps de décharge RC | C (mesure) / H (touches de manche en option) |
| 15 | P1.3/TA2 | TRAINER_IN | entrée | capture PPM écolage (front montant) | C |
| 16 | P1.4 | PWR_SW_SENSE | entrée IT | haut = interrupteur sur marche ; réveil sur front montant | C |
| 17 | P1.5 | SLEEP_CTRL | sortie | bas en marche, haut en veille | C (niveaux) / H (coupe une alim. périphérique) |
| 18 | P1.6/TA1 | DIN_PPM_OUT | sortie | PPM vers la prise multifonction (élève / simulateur) | C (PPM) / H (broche de la prise) |
| 20 | P2.0 | HF_EN | E/S | haut = HF active ; relue en entrée pour détecter le module | C |
| 21 | P2.1 | VBAT_MEAS_EN_N | sortie | bas en marche, bas pendant la mesure de tension à l'arrêt | C (niveaux) / H (valide le pont diviseur) |
| 22 | P2.2 | LED | sortie | clignotement rythmé par le tick 64 Hz | C (clignote) / H (LED d'état HF) |
| 23 | P2.3/TA1 | HF_PPM | sortie | PPM vers le module HF (modules sans liaison série) | C |
| 24, 25 | P2.4, P2.5 | ENC1_B, ENC1_A | entrée IT | digi-adjusteur n° 2 (quadrature) | C |
| 26, 27 | P2.6, P2.7 | ENC0_B, ENC0_A | entrée IT | digi-adjusteur n° 1 (quadrature) | C |
| 28 | P3.0 | LCD_A0 | sortie | LCD : 0 = commande, 1 = donnée | C |
| 29 | P3.1/SIMO0 | LCD_SI | sortie | LCD : données SPI | C |
| 30 | P3.2 | LCD_CS | sortie | LCD : haut pendant chaque envoi | C (niveaux) / H (CS, polarité) |
| 31 | P3.3/UCLK0 | LCD_SCL | sortie | LCD : horloge SPI, 500 kHz | C |
| 32 | P3.4/UTXD0 | DIN_TXD | sortie | trame série des voies à 38 400 bauds ; sinon niveau fixe | C (émission) / H (broche de la prise) |
| 33 | P3.5/URXD0 | DIN_RXD_DET | E/S | lue au réveil : haut = PC branché ; sinon sortie à 0 | C (lecture) / H (câblage) |
| 34 | P3.6/UTXD1 | HF_TXD | sortie | série vers le module HF | C |
| 35 | P3.7/URXD1 | HF_RXD | entrée | série depuis le module HF | C |
| 36, 37, 39–42 | P4.0, P4.1, P4.3–P4.6 | P4_x_NC | sortie 0 | jamais modifiées | H (non connectées) |
| 38 | P4.2/TB2 | BUZZER | sortie | signal carré (Timer B), fréquence = note | C (signal) / H (étage de commande) |
| 43 | P4.7 | LCD_RES_PWR | sortie | haut avant l'init LCD, bas à l'arrêt ; va aussi à la pastille RESET de l'empreinte mémoire (relevé du 15/12/2026) | C (niveaux) / H (reset ou alim.) |
| 44–48 | P5.0–P5.4 | P5_x_NC | sortie 0 | jamais modifiées ; rejoignent l'empreinte non peuplée d'une mémoire série (relevé du 15/12/2026) | C (firmware) / relevé (pistes) |
| 49, 50, 51 | P5.5, P5.6, P5.7 | MUX_A, MUX_B, MUX_C | sortie | adresse du multiplexeur (voie = P5.7 P5.6 P5.5) | C |
| 54–58 | TDO, TDI, TMS, TCK, RST | JTAG_* | – | JTAG | C (fonction MCU) / ? (connecteur) |

## 3. Multiplexeur analogique 8 voies (sur A6)

L'adresse avance d'un cran à chaque cycle de conversion ; chaque voie est donc lue une fois tous les 8 cycles.
Les voies 0 à 6 portent des **échelles de résistances** : la tension lue est convertie en un code de 0 à 15,
puis filtrée (deux lectures identiques).

| Voie | Net | Contenu | Conf. |
|---|---|---|---|
| 0 | SW_LADDER_0 | interrupteurs 3 positions **G** (bits 0-1) et **J** (bits 2-3) | C (décodage) / H (lettres) |
| 1 | SW_LADDER_1 | **I** (bit 0), touche **H** (bit 1), emplacement **K** (bit 2), bit 3 : touche | C / H |
| 2 | SW_LADDER_2 | interrupteurs 3 positions **L** (bits 0-1) et **O** (bits 2-3) | C / H |
| 3 | SW_LADDER_3 | **N** (bit 0), touche **M** (bit 1), emplacement **P** (bit 2), bit 3 : touche | C / H |
| 4 | TRIM_LADDER_L | croix de trim **gauche** : code 3 ou 9 = axe horizontal, 6 ou 12 = axe vertical | C (codes) / H (côté, sens) |
| 5 | TRIM_LADDER_R | croix de trim **droite**, mêmes codes | C / H |
| 6 | KEYPAD_LADDER | clavier : une touche à la fois, codes 1 à 15 ; répétition automatique sur les codes 5 et 6 (flèches) | C |
| 7 | VBAT_SW_DIV | tension batterie après l'interrupteur, via pont diviseur | C |

Détail du décodage, relevé sur le firmware 1.40 de la radio (routines 0xECE4, 0x8050, 0x7EBC) et recoupé avec le 3.56 :

- **Voies 0 à 3** : la mesure est comparée à 15 seuils (table 0x7374 du 1.40) pour donner un code de 0 à 15.
  Un 3 positions occupe 2 bits : 2 = +100 %, 1 = −100 %, 3 = milieu (le 3.56 accepte aussi 0). Un 2 positions occupe
  1 bit : 0 = +100 %, 1 = −100 %. Les bits 1 et 3 des voies 1 et 3 sont inversés par le firmware : ce sont des
  touches, à 1 au repos. Le bit 3 déclenche le bip de touche : c'est sans doute l'appui sur le digi-adjusteur du
  même coin (**H**, à confirmer).
- **Lettres** : le firmware range les organes dans l'ordre G J I H K, puis L O N M P (`geberbuchstaben.h` du
  DataManager) ; c'est aussi l'ordre de lecture des voies 0-1 puis 2-3. Chaque coin de la radio forme un module :
  deux 3 positions, un 2 positions, une touche, un emplacement optionnel. La notice place la touche H à droite :
  le coin droit serait donc sur les voies 0-1 et le coin gauche sur les voies 2-3 (**H**).
- **Voies 4 et 5** : code = (mesure + 0x5A) / 256. Codes 3 et 6 : le trim diminue ; 9 et 12 : il augmente ;
  5 et 10 : les deux touches d'un axe ensemble (retour au neutre). La table qui attribue les trims selon le mode de
  pilotage (0xFE66 du 3.56) donne à la voie 4 les deux trims qui vont ensemble sur le manche gauche en mode 1
  puis en mode 2, si les réglages du modèle sont rangés dans l'ordre ailerons, profondeur, direction, gaz :
  la voie 4 serait donc la croix gauche (**H**).
- **Voie 6** : code = mesure / 256, 0 = aucune touche (1.40, routine 0x7EBC). Touche = code − 1 dans la table des
  touches du firmware (3.56 : 0x4728) : codes 2 à 6 pour la rangée du bas, **7 pour Mémoire**, 9 à 13 pour Timer,
  Servo, Mixage, Commande, Setup. Le code 8 n'est pas une touche de cette radio (le 3.56 y range un retour au menu
  racine) : que Mémoire donne 7 et non 8 est donc voulu.
- **Découpage du 3.56** (0x705C à 0x706A, relu le 24/12/2026) : il ajoute 0x40 avant de prendre l'octet de poids
  fort, pour le clavier comme pour les trims, soit code = (mesure + 64) / 256 au clavier et (mesure + 154) / 256
  aux trims. Le 1.40 découpait 64 pas plus haut, à ras des tensions des touches. OpenRoyal suit le 3.56 depuis
  la 0.13.
- **Anti-rebond d'origine** : dans l'interruption du convertisseur, un code n'est retenu que si deux conversions de
  suite de la même voie le donnent (3.56 : 0x706E) ; la tâche du clavier (16 Hz, 0xD174) ne donne qu'un événement
  par appui, à la première passe où le code n'est pas nul, et n'en redonne pas avant un retour à 0.
- Avant de lire les voies 4, 5 et 6, le firmware 1.40 force brièvement à 0 le nœud commun du multiplexeur
  (broche P6.6 passée en sortie) : ces échelles sont en circuit ouvert au repos. Il convertit aussitôt après avoir
  rendu la broche (routine 0x74C6 : échantillonnage de 96 périodes du convertisseur, 24 µs à 4 MHz) : contact
  franc, la tension d'une touche s'établit donc en quelques microsecondes.
- **Constaté sur la radio le 24/12/2026** (OpenRoyal 0.12, page Test des organes) : un appui bref sur Servo
  donnait aussi Chrono, Dossier ou la flèche du haut ; Chrono donnait Dossier ou la flèche du bas ; Dossier
  donnait ENTER. Toujours une touche de code inférieur : pendant que le contact s'établit ou se défait, la mesure
  est plus basse que la tension de la touche. Les mesures brutes de chaque touche restent à relever.
- **Relevé du 24/12/2026 sur la touche Servo** (OpenRoyal 0.15, mesure brute affichée par la page Test) : 2688
  ou 2689 contact franc, soit (code + 0,5) × 256 : les tensions des touches sont au milieu des codes du 1.40, et le
  découpage du 3.56 leur laisse 192 pas en dessous pour 64 au-dessus. Pendant d'autres appuis, la même touche a lu
  2636 au mieux et 2394 au pire : son contact est résistif. La voie est en haute impédance ; le convertisseur
  l'échantillonne 48 µs juste après la mesure du courant (A7, 0,25 V), son condensateur d'échantillonnage tire le
  nœud vers le bas et le contact doit le remonter dans ce délai. Ordre de grandeur : 2636 pour un contact de
  170 kΩ, 2394 pour 380 kΩ (90 pF au total, supposition). D'où, dans OpenRoyal 0.17, la double conversion de la
  sortie du multiplexeur (`MUX_PRESAMPLE`, `firmware/openroyal/src/hal.c`). Le remède matériel reste le nettoyage
  de la pastille et des pistes de cette touche.

Sur la Royal evo 7, une partie des interrupteurs n'est sans doute pas montée (carte commune aux 7/9/12 voies).

Tension batterie : `V (en 10 mV) = lecture × 0,383` (pleine échelle 15,68 V). Seuils du firmware d'origine :
arrêt automatique sous 6,06 V, « batterie chargée » au-dessus de 8,60 V, alarme réglable à partir de 6,50 V.
Ce coefficient est celui du firmware d'origine : ni les résistances du pont ni le rapport réel n'ont été relevés sur
la carte. OpenRoyal 0.14 le rend réglable sur la radio (Setup, Émetteur, Tension accu : on y donne la tension lue au
voltmètre) ; le coefficient obtenu, lu dans les réglages (`battery_gain`, 25090 = × 0,383), sera le premier relevé
de ce pont. **H** tant que ce relevé n'est pas fait.

## 4. Module HF (baie arrière)

Quatre signaux logiques : HF_EN (P2.0), HF_PPM (P2.3), HF_TXD (P3.6), HF_RXD (P3.7), plus l'alimentation.

Séquence d'origine à la mise en marche :
1. HF_EN mise à 1, puis relue en entrée : si elle retombe à 0, aucun module n'est présent.
2. À 19 200 bauds, la radio envoie `v` ; le module répond par une chaîne d'identification.
   Le chiffre qui suit le `V` de la version décide du type : `1` ou `2` = module à synthèse (PPM), `3` et plus = M-LINK (série).
3. Commandes de réglage : `?`, `+`, `-` (fréquence), puis `a` (démarrage), `b` (appairage) ou `r` (test de portée).
4. Module PPM : les broches série sont libérées, le PPM sort sur P2.3.
   Module série : passage à 115 200 bauds, une trame de voies par cycle, télémétrie en retour.

Votre module FM à synthèse actuel relève du cas « PPM + dialogue 19 200 bauds pour la fréquence ».

**Mesuré sur la radio le 24/12/2026** (MSP430F2618, sonde JTAG, module ExpressLRS sur sa carte d'adaptation) :

- **HF_PPM (P2.3) et HF_TXD (P3.6) sont la même ligne**, celle de la broche 1 de la baie. P2.3 mise en entrée lit
  exactement le niveau imposé par P3.6, dans les deux sens ; ligne libre, les deux lisent un niveau haut.
- **Les deux en sortie à des niveaux opposés : la puce se réinitialise**, module alimenté ou non. Cause inscrite
  par la puce : sa broche RST/NMI (RSTIFG seul, ni PORIFG ni WDTIFG). Le chemin jusqu'à cette broche n'est pas
  établi. Avec P2.3 tenue en sortie à l'état haut (état repris du firmware d'origine), une trame série suffisait :
  reset après 4 octets émis, à chaque fois. Ligne libre, ou ligne basse sans opposition : aucun reset.
  D'où la règle du firmware : une seule des deux broches tient la ligne à la fois (`hf_line_handover`,
  `firmware/openroyal/src/uart_hf.c`), ce que décrit aussi le point 4 ci-dessus pour le firmware d'origine.
- **HF_EN est bien P2.0** : la lever met le module sous tension (sa ligne série monte en moins de 160 ms).
  **HF_RXD est bien P3.7** : les octets du module arrivent sur l'USCI_A1 (329 au démarrage du module).
  L'écart de comptage du relevé du 06/12/2026 (plus bas) est donc levé pour ces deux pattes.
- **Reset de fin de veille** : l'écriture sans mot de passe dans WDTCTL lève WDTIFG (IFG1 = 0x83 relevé), comme
  une expiration du chien de garde. Le firmware distingue les deux par une marque en RAM (`power_woke`).

## 5. Prise multifonction

| Fonction | Broche MCU | Conf. |
|---|---|---|
| Sortie PPM (élève, simulateur) | P1.6 | C |
| Sortie série 38 400 bauds (copie de la trame des voies) | P3.4 | C |
| Entrée PPM écolage | P1.3 | C |
| Détection d'un PC au réveil | P3.5 | C |
| Liaison PC (DataManager, mise à jour) | hors du binaire analysé | voir FIRMWARE_NOTES.md §2 |

Hypothèse à vérifier : P1.6 et P3.4 aboutissent à la même broche de sortie de la prise, P1.3 et P3.5 à la même broche d'entrée.

Brochage (15/12/2026, wiki rc-network recoupé avec les relevés des 21/11 et 06/12) : 1 = + accu direct, 2 = + accu
commuté, 3 = masse, 4 = signal à double sens (émission série, PPM, entrée écolage), 5 = HF_EN, 6 = libre,
7 = réception série (P3.5). Prise vue de l'extérieur, détrompeur en bas, sens horaire : 6, 1, 4, 2, 5, 3, 7.
Détail et cordon PC : `hardware/cordon_pc_din/README.md`.

## 6. Alimentation

- Le MSP430 est alimenté **en permanence** par la batterie. Radio éteinte, il dort, se réveille périodiquement,
  mesure le courant sur A7 et tient à jour un compteur de capacité (mAh). **C**
- L'interrupteur marche/arrêt n'est qu'une entrée (P1.4) ; il commute aussi un rail « batterie commutée »
  mesuré sur la voie 7 du multiplexeur. **C** pour les mesures, **H** pour le câblage.
- À l'arrêt, le firmware sauvegarde ses réglages en flash, éteint LCD, buzzer et HF, puis attend que le rail commuté
  soit retombé avant de dormir.

## 7. Écran

Contrôleur de la famille ST7565 (jeu de commandes reconnu), 132 × 64 points, 8 pages de 132 octets,
liaison SPI en écriture seule à 500 kHz. Contraste réglé par commande logicielle.

## 8. Autres points

- Le firmware d'origine manque de RAM au point d'utiliser des registres inutilisés du Timer B
  (TBCCR1, 3, 4, 5, 6) comme variables. Pour un firmware maison, la RAM est la ressource critique.
- Mémoire d'information (0x1000–0x10FF) : contient au moins le zéro du capteur de courant (0x1000),
  le type d'émetteur (0x1003 = nombre de voies), un texte (0x1004…) et un indicateur de variante matérielle (0x1015).
  **À sauvegarder et à ne jamais effacer.**


## Carte evo et carte ROYALpro : ce que dit Multiplex

La carte matérielle ci-dessus est tirée du firmware ROYALpro 3.56. La note de mise à niveau du constructeur
(`reference/manuals/5356_upgrade-royal-evo-royal-pro--de.pdf`) précise ce qui suit.

- Lors du passage d'une evo en ROYALpro, **la carte mère n'est pas changée** : le firmware ROYALpro tourne sur la carte evo.
  C'est une confirmation indépendante que l'affectation des broches relevée ici vaut pour la carte 4040370.
- Les manches à touches de la ROYALpro **ne sont pas utilisables** sur une carte evo : les entrées correspondantes
  manquent ou diffèrent. Les voies du multiplexeur qui lisent ces touches sont donc à considérer comme non câblées
  tant que l'écran de diagnostic n'a pas montré le contraire.
- Les **consignes de charge de l'evo restent en vigueur** après la mise à niveau : le circuit de charge n'est pas celui
  de la ROYALpro. La mesure du courant de l'accu sur A7, que le firmware 3.56 utilise pour compter les mAh, est
  à vérifier sur la carte evo (question Q9 de la spécification).

## Relevés sur la carte

### 22/11/2026 — écran de diagnostic graphique (firmware OpenRoyal), organes actionnés un par un

| Organe | Relevé |
|---|---|
| Manche gauche | horizontal sur **A0**, mesure croissante vers la gauche ; vertical sur **A1**, croissante vers le haut |
| Manche droit | horizontal sur **A2**, mesure croissante vers la droite ; vertical sur **A3**, croissante vers le bas |
| Curseurs | E (gauche) sur A5, F (droite) sur A4, mesure croissante vers le haut |
| Course des manches | nettement plus petite que la plage 0–4095 de la mesure (valeurs en butée à relever) |
| Croix de trim | voie 4 = croix gauche, voie 5 = croix droite ; codes 3 = gauche, 9 = droite, 6 = bas, 12 = haut |
| Interrupteurs L, N, G, I, K | voie, bits et sens conformes au tableau du § 3 |
| Interrupteurs P et K | voie et bit conformes ; basculent d'avant en arrière. Sens : aucun écart signalé pour K (levier en haut quand le bit vaut 0, comme I et N) ; **P à l'inverse** (levier en bas quand le bit vaut 0), signalé sur la radio le 22/11/2026. Les tables `src/diagview.c` et `app/inputs.c` portent ce sens |
| Touches M et H | conformes : bit à 0 quand la touche est enfoncée |
| Interrupteurs O et J | voie et bits conformes ; basculent de gauche à droite. Les deux modules de coin sont montés en miroir : le même code correspond à la bascule vers le centre de la radio |
| Digi-adjusteurs | gauche = P2.4/P2.5, droit = P2.6/P2.7 ; sens de comptage correct ; appui sur le bit 3 des voies 3 (gauche) et 1 (droite), aucun écart signalé |
| Clavier, rangée du haut | de gauche à droite : codes 13, 12, 11, 10, 9, 7. La 4ᵉ touche (Servo) donne un code qui change pendant l'appui (de 5 à 10) ; la 6ᵉ donne 7 là où la suite ferait attendre 8. Mesures brutes à relever (minimum et maximum affichés pendant l'appui) |
| Clavier, rangée du bas | de gauche à droite : codes 2, 3, 4 (ENTER), 5 (▲), 6 (▼) |

### 21/11/2026 — autour de la broche 6 (A7) et de la prise multifonction (suivi de pistes, à confirmer)

Trois boîtiers SOT23, notés ici T1 à T3 ; leur nature (transistors ?) n'est pas établie.

```
 broche 32 (P3.4) ──► base T3 ; émetteur T3 à la masse ; collecteur T3 ──► base T2
 collecteur T2 ──┬── résistance ──► broche de la prise DIN (voir correction ci-dessous)
                 └── base T1
 collecteur T1 ──► broche 15 (P1.3, PPM écolage)
 émetteur T1 ── R ──┬── R ── moins batterie
                    └── 1 kΩ ──┬── broche 6 (A7)
                               └── condensateur
```

- Correction du même jour : la base de T1 rejoint, entre autres, par une résistance la **3e broche de la prise en
  comptant dans le sens horaire**, prise vue de l'extérieur (côté où l'on branche le câble), et non la broche centrale.
  Point de départ du comptage à préciser.
- T1 porte le marquage « 5B » : BC807-25, transistor **PNP**. Le relevé a été fait avec le brochage réel du SOT23
  (patte seule = collecteur, bas gauche = base, bas droite = émetteur) : il est donc à prendre tel quel.
- Hypothèse qui rend l'ensemble cohérent : **l'émetteur de T1 est sur le +3,3 V**. T1 est alors le récepteur de la
  ligne de la prise (ligne à l'état bas → T1 conduit → broche 15 à l'état haut), et le pont de résistances va du
  +3,3 V au moins batterie : son point milieu donne à A7 la tension du shunt décalée vers le positif.
  À vérifier : continuité entre l'émetteur de T1 et la broche 1 ou 64 du microcontrôleur.
- Relevé suivant : l'émetteur de T1 rejoint bien, par un via, une piste distribuée à de nombreux endroits, mais ce
  n'est pas le +3,3 V du microcontrôleur. C'est donc une autre alimentation, à identifier par sa tension
  (radio en marche puis à l'arrêt).
- Cette piste alimente aussi l'écran et les résistances du clavier : c'est le **rail des périphériques**. Les échelles
  de résistances sont lues par le convertisseur, elles ne peuvent donc pas dépasser 3,3 V : il s'agit très probablement
  d'un 3,3 V commuté, coupé en veille. Candidat pour sa commande : P2.1 (broche 21), que le firmware tient à l'état
  bas en marche et pendant les mesures faites à l'arrêt ; sinon P1.5 (broche 17). À confirmer par la tension du rail
  en marche et à l'arrêt.
- Le rail des périphériques rejoint deux pattes (« 4 et 5 » selon le comptage du relevé) d'un boîtier à 6 pattes
  marqué « 43AAX ». Identification probable, non confirmée : MOSFET canal P de type 3443 (20 V, environ 4 A),
  dont les pattes 1, 2, 5 et 6 sont le drain, la 3 la grille et la 4 la source. Ce serait l'interrupteur du rail :
  source sur l'alimentation permanente, drain sur le rail, grille commandée à l'état bas par le microcontrôleur.
  À relever : où va la grille (patte 3), et si les quatre pattes de drain sont bien reliées entre elles.
- Établi : une broche de la prise est une ligne de signal à double sens. P3.4 l'attaque à travers T3 et T2,
  et elle revient sur P1.3 à travers T1.
- Ouvert : ce que mesure A7. Le firmware l'intègre comme un courant, avec un zéro mémorisé. Le relevé montre un filtre
  RC sur un pont dont un bout est au moins batterie, ce qui convient à une mesure sur shunt, mais l'autre bout est sur T1.
- À relever pour trancher : résistance entre le moins batterie et la masse (0 Ω ou shunt), marquage des trois SOT23,
  valeurs des deux résistances du pont.
- Mesures radio en marche : **3,2 V** sur l'émetteur de T1 (rail des périphériques), **0,247 V** au point milieu du
  pont relié à la broche 6. Rapport du pont : 0,247 / 3,2 = 1/13 environ. Sur la référence de 1,5 V du convertisseur,
  0,247 V donne une lecture d'environ 675 sur 4095 : c'est le point de repos de la mesure de courant, avec de la marge
  vers le bas pour la décharge (0,27 V sur le shunt) et beaucoup plus vers le haut pour la charge (1,36 V).
  L'écran de diagnostic du firmware maison devrait donc afficher I7 ≈ 675 au repos.

### 21/11/2026 — broche 11 (VREF−/VeREF−, voie 9 du convertisseur)

- Observation : aucune piste visible au départ de la broche 11, pas de via à proximité.
- Lecture proposée : la voie 9 du convertisseur n'est pas une entrée libre, c'est la référence basse. Une broche
  de ce type se relie normalement à la masse, ce qui peut se faire par une piste courte cachée sous le boîtier.
  Le firmware d'origine l'échantillonne comme les six autres entrées ; reliée à la masse, elle donnerait le zéro
  du convertisseur. Le nom « AN_EXTRA » et l'idée d'une septième entrée analogique sont donc à abandonner.
- Vérification sans toucher la broche : la valeur « X9 » de l'écran de diagnostic. Proche de 0 et stable : reliée à
  la masse. Instable : broche en l'air.

### 21/11/2026 — broche 14 (P1.2) et bornier vert « Kn-Tasten »

- Relevé : la broche 14 rejoint une résistance tirée au rail 3,2 V, puis une seconde résistance en série vers le
  bornier vert à deux vis, non utilisé sur cette radio.
- La sérigraphie « Kn-Tasten » signifie « touches de manche » (Knüppeltasten). C'est l'entrée prévue pour un manche
  à touches ou à interrupteur en option (notice ROYALpro § 20.6.5, « Sw. extra »). L'hypothèse tirée du firmware
  (mesure d'une résistance sur P1.2) est confirmée dans son principe.
- À relever si l'occasion se présente : où va la seconde vis du bornier (masse attendue), et la présence d'un
  condensateur sur ce nœud.
- Pour le firmware maison : entrée disponible pour un bouton ou un interrupteur supplémentaire.

### 06/12/2026 — baie HF : cotes et brochage des deux connecteurs

Relevé de l'utilisateur, module HF retiré, carte mère vue de face (broche 1 du 6 points en haut).

| Broche | Relevé | Lecture |
|---|---|---|
| 6 points, 1 | vers le microcontrôleur par une résistance (noté « P5.6 ») | HF_TXD, série radio → module |
| 6 points, 2 | vers le microcontrôleur (noté « P4.0 ») et vers une broche de la prise DIN, la 3ᵉ en sens trigonométrique depuis le détrompeur du bas | HF_EN |
| 6 points, 3 | + batterie après l'interrupteur marche/arrêt | alimentation du module |
| 6 points, 4 | masse | masse |
| 6 points, 5 | vers le microcontrôleur par une résistance, avec un SOT23 sur le trajet (noté « P5.7 ») | HF_RXD, série module → radio |
| 6 points, 6 | fil qui longe l'antenne d'origine | rôle non établi (antenne 35 MHz selon les forums) |
| 3 points, 1 à 3 | « ne sont reliées au GND » (phrase incomplète) | lu comme : reliées à la masse seulement ; à confirmer |

- **Écart à lever** : P5.6, P4.0 et P5.7 sont les pattes 50, 36 et 51. Le firmware pilote la baie par les pattes
  34 (P3.6), 20 (P2.0) et 35 (P3.7), chacune exactement 16 rangs plus tôt, soit un côté du boîtier LQFP-64.
  Lecture retenue : comptage parti du mauvais coin. À confirmer en recomptant depuis le repère de la patte 1.
  Si c'est bien cela, le tableau du § 2 et le § 4 sont confirmés tels quels, et HF_EN rejoint la prise DIN.
- HF_PPM (P2.3, patte 23) n'apparaît sur aucune broche du relevé : à chercher, peut-être sur la broche 1 par une
  seconde résistance.
- Cotes : module de 64,5 × 40,5 mm ; 6 points au pas de 2,54 mm, broche 1 à 4,5 mm du bord gauche et 14 mm du bord
  haut ; 3 points à 58 mm d'entraxe, broche du haut à 18,5 mm du bord haut.
- **Broche 5, complément du même jour** : la résistance série va droit à la patte du microcontrôleur. Le SOT23 a sa
  patte seule sur cette piste, côté microcontrôleur, une patte du côté double à la masse, la dernière sans piste
  visible ; marquage « WT9 ». Lecture : diode de protection en dérivation (Zener probable : W9 = BZX84C4V3 chez
  ON Semiconductor, 5,1 V chez d'autres), donc **aucune inversion sur HF_RXD**. Résistance série : 1 kΩ à
  l'ohmmètre ; avec la capacité de la diode (jusqu'à 450 pF), elle borne le débit du retour série (400 000 bauds
  au plus avec les 470 Ω de la carte ELRS). L'inverseur optionnel de la carte ELRS a été retiré.
- Suite donnée : carte `hardware/module_elrs_geprc/` v0.2.

### 15/12/2026 — broches 43 à 48 (P4.7, P5.0–P5.4) : empreinte non peuplée d'une mémoire série

Photo annotée : `photos/empreinte_dataflash_brochage.png`.

- Relevé : une empreinte CMS de 14 pastilles au pas de 0,65 mm (deux rangées de 7), sans composant, se trouve
  entre le microcontrôleur et le connecteur blanc « KN-R » (Knüppel rechts, manche droit). Boîtier relevé sur la
  carte : SSOP-14, JEDEC MO-150.
- Suivi de pistes sur photos (`photos/carte_cote_mcu.jpg` et vue rapprochée) : **six** pistes, et non cinq,
  partent des six broches du coin (43 à 48) et rejoignent l'empreinte. Deux autres pastilles vont à des vias.

| Pastille | Relié à | Signal d'une AT45DB011B en TSSOP-14 |
|---|---|---|
| 1 | br. 48, P5.4 | RDY/BUSY (sortie à drain ouvert) |
| 2 | br. 43, P4.7 | RESET (actif à l'état bas) |
| 3 | rien de visible (liaison avec la pastille 4 à vérifier) | WP |
| 4 | via | VCC |
| 5 | via | GND |
| 6 | br. 47, P5.3 (UCLK1) | SCK |
| 7 | br. 46, P5.2 (SOMI1) | SO |
| 8 | br. 45, P5.1 (SIMO1) | SI |
| 9 à 13 | rien | NC |
| 14 | br. 44, P5.0 (STE1) | CS |

  Pastille 1 : dans la rangée la plus éloignée du connecteur « KN-R », à l'extrémité opposée au microcontrôleur.
- Lecture : le câblage reproduit broche pour broche celui de la DataFlash Atmel **AT45DB011B en TSSOP-14**
  (fiche 1984J : 1 RDY/BUSY, 2 RESET, 3 WP, 4 VCC, 5 GND, 6 SCK, 7 SO, 8 SI, 9–13 NC, 14 CS), et les signaux
  d'horloge et de données tombent sur les fonctions SPI de l'USART1. L'emplacement est donc celui d'une mémoire
  série de 1 Mbit (512 pages de 264 octets), prévue par le constructeur et non montée sur cette radio.
- P4.7 n'est donc pas seulement la ligne « reset ou alimentation » de l'écran : elle porte aussi le RESET de
  cette mémoire. Haute en marche, basse à l'arrêt, ce qui convient aux deux.
- Le firmware d'origine 3.56 tient P5.0–P5.4 en sortie à 0 et n'y touche jamais : il n'utilise pas cette mémoire.
- L'USART1 sert à la liaison série du module HF (P3.6/P3.7) : une mémoire soudée ici se pilote broche par
  broche, pas par le SPI matériel.
- **À vérifier à l'ohmmètre, radio hors tension, avant toute soudure** : pastille 4 ↔ +3,3 V (br. 1 ou 64),
  pastille 5 ↔ masse (br. 62/63), pastille 2 ↔ br. 43, pastilles 1, 6, 7, 8, 14 ↔ br. 48, 47, 46, 45, 44,
  pastille 3 ↔ pastille 4 ; distance entre les deux rangées (bord intérieur à bord intérieur) : un TSSOP de
  4,4 mm de large (6,4 mm entre extrémités des pattes) demande 5,4 mm au plus.

## MSP430F2618 à la place du MSP430F149 (23/12/2026)

Remplacement fait par l'utilisateur. Comparaison des deux fiches techniques (SLAS272 et SLAS541, boîtier PM 64
broches) : **les 64 broches ont la même position et la même fonction de port**. Seules les fonctions secondaires
changent, et le firmware suit.

| Broches | MSP430F149 | MSP430F2618 | Conséquence |
|---|---|---|---|
| 28–31, P3.0–P3.3 | USART0 en SPI (STE0, SIMO0, SOMI0, UCLK0) | **USCI_B0** (UCB0STE, UCB0SIMO, UCB0SOMI, UCB0CLK) | écran : P3.1 et P3.3 inchangées, SPI par l'USCI_B0 |
| 32, 33, P3.4, P3.5 | USART0 en liaison série | **USCI_A0** (UCA0TXD, UCA0RXD) | prise multifonction : liaison série du chargeur, indépendante de l'écran |
| 34, 35, P3.6, P3.7 | USART1 | **USCI_A1** (UCA1TXD, UCA1RXD) | module HF |
| 44–47, P5.0–P5.3 | USART1 en SPI | **USCI_B1** (UCB1STE, UCB1SIMO, UCB1SOMI, UCB1CLK) | l'empreinte de mémoire série non peuplée tombe sur un SPI matériel libre (l'USART1 était pris par le module HF) ; ce SPI n'a pas de déclenchement DMA |
| 4, 5, 6, 10 | A5, A6, A7, VeREF+ | + sorties DAC12 | inutilisées ; A6 et A7 servent comme avant |
| 6, 51 | – | SVSIN, SVSOUT | surveillance de tension, arrêtée |
| 26, P2.6 | ADC12CLK | + DMAE0 | sans objet : digi-adjusteur n° 1 |
| 13 et 22 | chargeur d'usine (BSL) : P1.1 émission, P2.2 réception | les mêmes | P2.2 est la LED : le chargeur d'usine n'est pas utilisable sans fils ajoutés |

Ce que le MSP430F2618 a de plus :

| | MSP430F149 | MSP430F2618 |
|---|---|---|
| Flash principale | 60 Ko, 0x1100–0xFFFF | 116 Ko, 0x3100–0x1FFFF (adresses de 20 bits) |
| RAM | 2 Ko, 0x0200–0x09FF | 8 Ko, 0x1100–0x30FF |
| Mémoire d'information | 2 segments de 128 o | 4 segments de 64 o ; le segment A (0x10C0) porte l'étalonnage d'usine de l'oscillateur et du convertisseur, verrouillé à part |
| Processeur | 16 bits, 8 MHz | étendu : adresses de 20 bits, décalages de 1 à 4 bits en une instruction ; 16 MHz au plus à 3,3 V (15,3 MHz environ à 3,2 V, par interpolation de la fiche) |
| Contrôleur DMA | non | 3 canaux ; le canal 0 alimente le SPI de l'écran |
| Résistances de rappel des ports | non | oui (PxREN), inutilisées |
| Horloge | – | choix de la plage du quartz (XT2Sx) et oscillateur lent interne (VLO) |

Points d'attention, tous traités dans `firmware/openroyal/src/hal.c` et `boot/boot.c`. Vus sur la radio le 24/12/2026 : le quartz de 8 MHz en service sans défaut d'oscillateur, les interruptions relayées par le chargeur (base de temps, convertisseur, ports, USCI_A1 dans les deux sens), l'écran alimenté par le DMA. Le reste n'est pas vérifié :

- **Pas de quartz 32 kHz sur XIN/XOUT** (broches 8 et 9). Sur cette famille, l'oscillateur correspondant reste en
  défaut, et ce défaut retient le processeur sur l'oscillateur interne (notice SLAU144, § 5.2.7) : la boucle
  habituelle d'attente du quartz ne finirait jamais. Le firmware choisit l'oscillateur lent interne pour ACLK, ce
  qui arrête l'oscillateur 32 kHz, et règle d'abord l'oscillateur interne à 8 MHz d'après l'étalonnage d'usine,
  de sorte que le processeur tourne à 8 MHz dans tous les cas. Le quartz de 8 MHz demande la plage 3–16 MHz.
- **Mémoire d'information.** Celle du MSP430F149 portait le zéro du capteur de courant (0x1000 : 670), le type
  d'émetteur et le chargeur Multiplex ; elle est dans les sauvegardes. Celle du MSP430F2618 est vierge hors
  étalonnage d'usine, et OpenRoyal n'y écrit rien.
- **Interruptions** : toute la table est décalée (vecteurs de 0xFFC0 à 0xFFFE) et le chargeur relaie chaque vecteur
  vers l'application.
- **Tension** : la flash s'écrit à partir de 2,2 V (2,7 V sur le MSP430F149) ; consommation en marche à 8 MHz
  d'environ 4 mA d'après les courbes de la fiche.

Les identifiants des F241x et F261x sont identiques (0xF26F) : la sonde et les outils supposent un F2618. Un F2619
a une autre carte mémoire.
