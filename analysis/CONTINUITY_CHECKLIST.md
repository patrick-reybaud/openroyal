# Royal evo 7 — contrôles de continuité à faire sur la carte 4040370

But : confirmer ou corriger le schéma reconstitué (`hardware/royal_evo7/royal_evo7.pdf`).
Notez le résultat dans la colonne « Relevé » ; je mettrai le schéma et la spécification à jour.

## Précautions

- **Débranchez la batterie** avant tout contrôle de continuité : le processeur est alimenté en permanence,
  même interrupteur sur arrêt.
- Multimètre en mode continuité ou ohmmètre. Beaucoup de liaisons passent par une résistance série :
  notez la valeur lue plutôt que « pas de bip ».
- Repérage des broches du MSP430 (boîtier carré 64 broches) : la broche 1 est marquée par un point ;
  on compte dans le sens inverse des aiguilles d'une montre, 16 broches par côté
  (1–16, 17–32, 33–48, 49–64).

## A. Alimentation et horloge

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| A1 | Br. 62 et 63 ↔ masse batterie | continuité | référence de masse | |
| A2 | Br. 1 ↔ br. 64 | continuité (ou petite self/résistance) | alimentation MCU | |
| A3 | Br. 1 ↔ sortie d'un régulateur | continuité ; relever le marquage du régulateur | tension réelle du MCU (3,0 ou 3,3 V) | |
| A4 | Br. 52 / 53 ↔ quartz | continuité ; relever le marquage du quartz | 8 MHz attendu | |
| A5 | Br. 8 / 9 | libres, ou second quartz 32 kHz ? | usage de XIN/XOUT | |
| A6 | Br. 16 (P1.4) ↔ interrupteur M/A | liaison par pont de résistances vers le + commuté | détection marche/arrêt | |
| A7 | Br. 21 (P2.1) | vers un transistor proche d'un pont diviseur ? | validation de la mesure de tension | |
| A8 | Br. 17 (P1.5) | vers un transistor ou la broche de validation d'un régulateur ? | commande de veille | |
| A9 | Br. 6 (A7) | sortie d'un ampli relié à une résistance shunt en série avec la batterie ? | mesure de courant | |
| A10 | Br. 7 (VREF+) | condensateur vers la masse uniquement | référence 1,5 V | |

## B. Manches et curseurs

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| B1 | Br. 61 (A2) ↔ curseur d'un potentiomètre de manche | axe horizontal — noter manche gauche ou droit | affectation des manches | |
| B2 | Br. 60 (A1) ↔ potentiomètre | axe vertical — noter le manche | | |
| B3 | Br. 59 (A0) ↔ potentiomètre | axe horizontal — l'autre manche | | |
| B4 | Br. 2 (A3) ↔ potentiomètre | axe vertical — l'autre manche | | |
| B5 | Br. 4 (A5) ↔ curseur latéral | noter lequel (E ou F) | | |
| B6 | Br. 3 (A4) ↔ curseur latéral | l'autre | | |
| B7 | Extrémités des potentiomètres | masse d'un côté ; de l'autre l'alim. MCU ou un rail commandé par P1.5 ? | alimentation des potentiomètres | |
| B8 | Br. 11 (VeREF-) | reliée à quoi ? (connecteur d'option, masse…) | 7ᵉ entrée analogique | |
| B9 | Br. 14 (P1.2) | condensateur + connecteur vers un manche ? | mesure RC (touches de manche) | |

## C. Multiplexeur, interrupteurs, clavier

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| C1 | Br. 5 (A6) ↔ un circuit 16 broches | relever son marquage (4051 attendu) ; br. 3 du 4051 = commun | type du multiplexeur | |
| C2 | Br. 49 (P5.5) ↔ 4051 br. 11 (A) | continuité | adressage | |
| C3 | Br. 50 (P5.6) ↔ 4051 br. 10 (B) | continuité | | |
| C4 | Br. 51 (P5.7) ↔ 4051 br. 9 (C) | continuité | | |
| C5 | 4051 br. 4 (Y7) | pont diviseur vers le + batterie commuté ; relever les deux résistances | échelle de la tension batterie | |
| C6 | 4051 br. 2 (Y6) | vers le clavier (réseau de résistances) | clavier | |
| C7 | 4051 br. 13, 14, 15, 12 (Y0–Y3) | vers les connecteurs d'interrupteurs ; noter quel interrupteur va où | affectation des interrupteurs | |
| C8 | 4051 br. 1 et 5 (Y4, Y5) | vers les touches proches des digi-adjusteurs ? | touches annexes | |
| C9 | Chaque touche du clavier | résistance entre Y6 et masse touche enfoncée — relever la valeur par touche | table des touches | |

## D. Digi-adjusteurs, buzzer, LED

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| D1 | Br. 26 / 27 (P2.6, P2.7) ↔ un encodeur | noter lequel (gauche/droit) | encodeur n° 1 | |
| D2 | Br. 24 / 25 (P2.4, P2.5) ↔ l'autre encodeur | | encodeur n° 2 | |
| D3 | Commun des encodeurs | masse ou alim. ? résistances de tirage ? | polarité | |
| D4 | Br. 38 (P4.2) ↔ buzzer | direct ou via transistor | commande du buzzer | |
| D5 | Br. 22 (P2.2) ↔ LED | via résistance ; anode ou cathode côté MCU ? | polarité de la LED | |

## E. Écran

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| E1 | Br. 29 (P3.1) ↔ connecteur LCD | donnée série (SI) | | |
| E2 | Br. 31 (P3.3) ↔ connecteur LCD | horloge (SCL) | | |
| E3 | Br. 28 (P3.0) ↔ connecteur LCD | A0 | | |
| E4 | Br. 30 (P3.2) ↔ connecteur LCD | sélection — direct ou via inverseur ? | polarité CS | |
| E5 | Br. 43 (P4.7) ↔ connecteur LCD | reset, ou transistor d'alimentation du LCD ? | rôle de P4.7 | |
| E6 | Référence de la dalle / du flex | relever tout marquage | contrôleur exact | |

## F. Baie du module HF

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| F1 | Br. 20 (P2.0) ↔ connecteur HF | noter le n° de broche du connecteur | HF_EN | |
| F2 | Br. 23 (P2.3) ↔ connecteur HF | | PPM | |
| F3 | Br. 34 (P3.6) ↔ connecteur HF | résistance série ? | TXD | |
| F4 | Br. 35 (P3.7) ↔ connecteur HF | résistance série ? | RXD | |
| F5 | Autres broches du connecteur HF | + batterie commuté, masse, autre ? | alimentation du module | |
| F6 | Tension sur la broche + du connecteur, radio en marche | tension batterie (≈ 7,2 V) | compatibilité du module 2,4 GHz | |

### F bis. Relevé broche par broche des deux connecteurs de la baie (observation du 22/11/2026)

La baie porte deux connecteurs mâles : un de **3 broches** à droite (noté J3) et un de **6 broches** plus à gauche
(noté J6), carte mère vue de face. Le pas attendu est de 2,54 mm. Numérotation retenue : de gauche à droite dans cette
même orientation ; noter ce qui se trouve en haut de la carte (tube d'antenne ?) pour lever toute ambiguïté.

Module HF retiré. Colonnes 2 à 4 : batterie débranchée, à l'ohmmètre (noter la valeur lue, pas seulement « bip »).
Colonnes 5 et 6 : batterie branchée, tension par rapport à la masse.

| Broche | ↔ MCU br. 20 / 23 / 34 / 35 (laquelle, quelle résistance) | ↔ masse (br. 62-63) | ↔ + batterie, ou autre (antenne, composant) | Tension radio à l'arrêt | Tension radio en marche |
|---|---|---|---|---|---|
| J6-1 | | | | | |
| J6-2 | | | | | |
| J6-3 | | | | | |
| J6-4 | | | | | |
| J6-5 | | | | | |
| J6-6 | | | | | |
| J3-1 | | | | | |
| J3-2 | | | | | |
| J3-3 | | | | | |

Relevé partiel du 06/12/2026 (affectation de chaque broche, sans les tensions) : `HARDWARE_MAP.md`, dernière note.
Il reste à recompter les pattes du microcontrôleur (20, 34, 35 attendues ; 36, 50, 51 notées) et à trouver la patte 23.

À établir en plus : la broche d'alimentation est-elle coupée par l'interrupteur seul, ou par HF_EN (br. 20) à travers
un transistor ? Relever le composant placé entre le + batterie et cette broche (marquage, boîtier) : il fixe le courant
disponible pour un module 2,4 GHz.

## G. Prise multifonction

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| G1 | Br. 18 (P1.6) ↔ prise | broche « signal sortie », valeur de la résistance | sortie PPM | |
| G2 | Br. 32 (P3.4) ↔ prise | même broche que G1 ? | hypothèse de la broche partagée | |
| G3 | Br. 15 (P1.3) ↔ prise | broche « signal entrée » | entrée écolage | |
| G4 | Br. 33 (P3.5) ↔ prise | même broche que G3 ? résistance de rappel à la masse ? | détection PC | |
| G5 | Broches de charge | diode, fusible, shunt ? | circuit de charge | |

## H. JTAG

| N° | Mesure | Attendu | Tranche | Relevé |
|---|---|---|---|---|
| H1 | Br. 54, 55, 56, 57, 58 | connecteur ou pastilles de test ; noter leur emplacement | accès JTAG | |
| H2 | Br. 58 (RST) | résistance de tirage + condensateur | circuit de reset | |

### H bis. Pastilles de test près du microcontrôleur (photo du 21/11/2026)

La carte porte une colonne de six pastilles rondes entre le microcontrôleur et le 74HC4051, à gauche de la vis et du
quartz : voir `analysis/photos/jtag_pastilles.png`, où elles sont repérées A à F de haut en bas. Leurs pistes
descendent vers la rangée de broches qui porte le JTAG. L'ordre n'est pas lisible avec certitude sur la photo :
il faut le relever, batterie débranchée, entre chaque pastille et les broches du microcontrôleur.

Repérage des broches : la rangée concernée est celle qui fait face aux pastilles. Elle va de la broche 64 (côté point
argenté de la carte) à la broche 49 (côté quartz). En comptant **depuis le côté quartz** : 6e = 54 (TDO), 7e = 55 (TDI),
8e = 56 (TMS), 9e = 57 (TCK), 10e = 58 (RST). Une aiguille tenue contre la pointe du multimètre aide à ne toucher qu'une broche.

| # | Pastille | Broche trouvée | Signal | Relevé |
|---|---|---|---|---|
| H2 | A (la plus éloignée du microcontrôleur) | | | |
| H3 | B | | | |
| H4 | C | | | |
| H5 | D | | | |
| H6 | E | | | |
| H7 | F (la plus proche du microcontrôleur) | | | |
| H8 | Point de masse retenu pour la sonde ↔ broches 62 et 63 (2e et 3e depuis le point argenté) | continuité | masse | |
| H9 | Tension entre la masse et la broche 1 ou 64 (les deux broches du coin au point argenté), radio alimentée | 3,0 à 3,6 V attendus | alimentation MCU | |

## I. Broches supposées libres

Vérifier qu'elles ne mènent nulle part : br. 12, 13, 19 (P1.0, P1.1, P1.7), 36, 37, 39–42 (P4), 10 (VeREF+).
Les br. 44–48 (P5.0–P5.4), avec la br. 43 (P4.7), rejoignent l'empreinte non peuplée d'une mémoire série près du
connecteur « KN-R » : tableau des pastilles et contrôles à l'ohmmètre dans `HARDWARE_MAP.md`, relevé du 15/12/2026.
Une broche libre est précieuse : elle peut servir de sortie de débogage dans le firmware maison.
