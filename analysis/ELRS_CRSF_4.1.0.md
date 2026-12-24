# Protocole CRSF côté radiocommande pour un module TX ExpressLRS 4.1.0

> Note de lecture du 24/12/2026, faite pour OpenRoyal 0.12 (`firmware/openroyal/app/devices.c`). Elle décrit ce que
> fait le code public d'ExpressLRS 4.1.0, sans en recopier ; rien n'y a été vérifié sur un module. Les chemins
> cités sont ceux de la copie de travail du jour de la lecture : les sources se retrouvent sur le dépôt public
> d'ExpressLRS, au commit indiqué.

Référence établie à la lecture du code source ExpressLRS 4.1.0 (commit `a9d4a9cb5b`).
Aucun code n'est recopié : seuls le comportement et les formats d'octets sont décrits.

- Racine des sources (lecture seule) :
  `/private/tmp/claude-501/s/045786822825/scratchpad/elrs_src/x/ExpressLRS-a9d4a9cb5b5687c4c9d7e9e7fbdf44ad93651da6/src`
- Toutes les références `fichier:ligne` sont relatives à cette racine.
- Cible visée : GEPRC Nano 2.4 GHz PA100 (ESP8285 + SX1280 + PA), flashé en TX avec
  `--rx-as-tx internal`, version LBT (CE).
- La définition matérielle de la cible n'est **pas** dans l'archive des sources. Elle a été lue dans le
  paquet de la version 4.1.0 présent à côté :
  `/private/tmp/claude-501/s/045786822825/scratchpad/elrs/fw/firmware/hardware/targets.json` (lignes 2286-2303)
  et `/private/tmp/claude-501/s/045786822825/scratchpad/elrs/fw/firmware/hardware/RX/Generic 2400 PA.json`.
- Les trames d'exemple (annexe A) sont **calculées** à partir des formats décrits ici, pas capturées sur un module.
- Les points non établis par le code sont regroupés en annexe B et signalés dans le texte par « non établi ».

## 0. Conventions communes

### 0.1 Format d'une trame

| Octet | Contenu |
|---|---|
| 0 | synchro / adresse |
| 1 | longueur `L` = nombre d'octets qui suivent (type + charge utile + CRC) |
| 2 | type de trame |
| 3 … L | charge utile |
| L+1 | CRC8 |

Trame étendue (type ≥ 0x28) : l'octet 3 est l'adresse de destination, l'octet 4 l'adresse d'origine,
la charge utile commence à l'octet 5 (`include/crsf_protocol.h:156-178`).

- CRC8 : polynôme 0xD5, valeur initiale 0, sans réflexion ni XOR final, calculé du type (octet 2) jusqu'au
  dernier octet de charge utile (`include/crsf_protocol.h:9`, `lib/CRC/crc.cpp:3-30`,
  `lib/Handset/CRSFHandset.cpp:284`).
- Longueur totale maximale 64 octets, minimale 4 (`include/crsf_protocol.h:28-29`,
  `lib/Handset/CRSFHandset.cpp:272-278`). Donc `L` va de 2 à 62.
- Entiers multi-octets des trames décrites ici : gros-boutiste, sauf mention contraire.

### 0.2 Ce que la cible implique (lu dans le code et dans la définition matérielle)

| Élément | Valeur | Source |
|---|---|---|
| Plateforme | ESP8266/ESP8285, radio SX128X | `targets/esp8285-tx.ini:11-15` |
| Broches UART | `serial_rx` = 3, `serial_tx` = 1 (UART0 par défaut) | `Generic 2400 PA.json` |
| Duplex | intégral : `halfDuplex = (TX == RX)` est faux | `lib/Handset/CRSFHandset.cpp:59` |
| « rx-as-tx internal » | laisse `serial_rx` et `serial_tx` distincts ; seule la variante `external` recopie `serial_tx` dans `serial_rx` ; la DEL `led` devient `led_red` | `python/UnifiedConfiguration.py:53-61` |
| ESP8285 en TX | seule la variante `internal` est acceptée par le flasheur | `python/binary_configurator.py:229-235` |
| Puissance | `power_min` 0, `power_max` 3, `power_default` 3, `power_values` [-7,-6,-4,1] | `targets.json:2290-2297`, `Generic 2400 PA.json` |
| Nom de l'appareil | `GEPR Nano PA100` (15 caractères) | `targets.json:2288`, `python/binary_configurator.py:257` |
| Absents sur ESP8285 TX | ventilateur, sac à dos (backpack), I2C, écran, BLE, port USB secondaire, journal série | `include/target/Unified_ESP8285_TX.h:66-78`, `src/tx_main.cpp:1258-1269, 1297-1299` |
| Radio double | non (`radio_nss_2` absent) | `src/common.cpp:236-239` |
| Bouton | `button` = 0 : 3 appuis courts = appairage, appui long = puissance suivante (réglage par défaut) | `lib/CONFIG/config.cpp:754-764`, `lib/BUTTON/devButton.cpp:44-60` |

## 1. Liaison série avec la radiocommande

### 1.1 Paramètres physiques

- UART0, 8N1, **non inversé**, duplex intégral, broches par défaut (`lib/Handset/CRSFHandset.cpp:75-81` ; le
  commentaire du code dit « connection is full duplex uninverted »). Sur ESP32 l'inversion est essayée
  automatiquement, pas sur ESP8266.
- Aucune bascule de direction en duplex intégral : `transmitting` n'est armé que si `halfDuplex`
  (`lib/Handset/CRSFHandset.cpp:324-333`).

### 1.2 Choix du débit

Liste parcourue (`lib/Handset/CRSFHandset.cpp:42-44`) :

`400000, 115200, 5250000, 3750000, 1870000, 921600, 2250000`

- Sur ESP8266 il n'y a pas de mesure : `autobaud()` passe simplement à l'entrée suivante de la liste
  (`lib/Handset/CRSFHandset.cpp:540-545`). Le port est ouvert à 5250000 et l'index part de 6, donc le
  premier débit essayé est 400000, puis 115200.
- Le chien de garde `UARTwdt()` tourne par fenêtres de 1000 ms (`CRSFHandset.cpp:47, 547-606`). À chaque
  fin de fenêtre, si `trames CRC fausses >= trames bonnes` **ou** si la radiocommande n'est pas encore
  reconnue, le module change de débit (sauf en mode WiFi). Après un changement, la fenêtre suivante est
  raccourcie de 750 ms : le module reste donc environ **250 ms par débit** tant qu'il cherche, soit un
  tour complet de la liste en 1,75 s environ.
- La radiocommande est déclarée connectée dès la **première trame au CRC correct**, quel que soit son type
  (`CRSFHandset.cpp:201-215`).
- Remarque de lecture : `UARTwdtLastChecked` est initialisé à `millis() + 1000` et comparé par soustraction
  non signée ; tel qu'écrit, le premier contrôle passe donc dès le premier appel au lieu d'attendre 1 s.
  Sans conséquence pratique (non vérifié sur matériel).
- Conséquence pour la radiocommande : émettre en continu des trames valides à 115200 (ou 400000). Comme une
  fenêtre de recherche ne dure que 250 ms et qu'il faut strictement plus de trames bonnes que de fausses,
  une cadence d'au moins 50 trames/s est prudente (déduction, pas une constante du code).

### 1.3 Limite de cadence radio imposée par le débit

`getMinPacketInterval()` (`CRSFHandset.cpp:413-428`) :

| Débit | Duplex | Intervalle minimal | Cadence maximale |
|---|---|---|---|
| 115200 | simple | 5000 µs | 200 Hz |
| 115200 | intégral | 4000 µs | 250 Hz |
| 400000 | tous | 2000 µs | 500 Hz |
| autres | tous | 1 µs | aucune limite |

L'intervalle comparé est `intervalle RF × nombre d'émissions` (`src/common.cpp:126-139`). Effets :

- à la connexion, la cadence mémorisée est remplacée par la plus rapide permise et **enregistrée**
  (`src/tx_main.cpp:722-738`) ;
- une écriture de « Packet Rate » trop rapide est ramenée à la cadence permise la plus proche et lève le
  drapeau critique « Baud rate too low » (`lib/tx-crsf/TXModuleParameters.cpp:629-666`) ;
- la liste d'options de « Packet Rate » laisse des libellés vides pour les cadences interdites
  (`TXModuleParameters.cpp:739-775`).

Tableau SX128X (`src/common.cpp:81-91`, libellés `TXModuleParameters.cpp:33-36`) :

| Index d'option | Libellé envoyé | Index interne | `rf_Mode` (0x14) | Intervalle RF | Émissions | Intervalle radiocommande | Paquet | Télémétrie « Std » | 115200 | 400000 |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | `50Hz(-115dBm)` | 9 | 21 | 20000 µs | 1 | 20000 µs | 4 voies | 1:16 | oui | oui |
| 1 | `100Hz Full(-112dBm)` | 8 | 23 | 10000 µs | 1 | 10000 µs | pleine résolution | 1:32 | oui | oui |
| 2 | `150Hz(-112dBm)` | 7 | 24 | 6666 µs | 1 | 6666 µs | 4 voies | 1:32 | oui | oui |
| 3 | `250Hz(-108dBm)` | 6 | 27 | 4000 µs | 1 | 4000 µs | 4 voies | 1:64 | oui | oui |
| 4 | `333Hz Full(-105dBm)` | 5 | 28 | 3003 µs | 1 | 3003 µs | pleine résolution | 1:128 | non | oui |
| 5 | `500Hz(-105dBm)` | 4 | 29 | 2000 µs | 1 | 2000 µs | 4 voies | 1:128 | non | oui |
| 6 | `D250(-104dBm)` | 3 | 30 | 1000 µs | 4 | 4000 µs | 4 voies | 1:128 | oui | oui |
| 7 | `D500(-104dBm)` | 2 | 31 | 1000 µs | 2 | 2000 µs | 4 voies | 1:128 | non | oui |
| 8 | `F500(-104dBm)` | 1 | 32 | 2000 µs | 1 | 2000 µs | 4 voies | 1:128 | non | oui |
| 9 | `F1000(-104dBm)` | 0 | 33 | 1000 µs | 1 | 1000 µs | 4 voies | 1:128 | non | non |

Valeur écrite ou lue pour « Packet Rate » = index d'option = `RATE_MAX - 1 - index interne`, avec
`RATE_MAX` = 10 (`TXModuleParameters.cpp:822-825, 989`, `include/common.h:288`).

### 1.4 Réception par le module

`handleInput()` (`CRSFHandset.cpp:234-299`) :

- Octet de synchro accepté pour **toute** trame venant de la radiocommande : **0xEE ou 0xC8**, sans
  distinction (`CRSFHandset.cpp:217-232`).
- Analyse en flux, sans temporisation entre octets ni silence exigé entre trames. Tampon de 64 octets, une
  trame traitée par passage de boucle principale.
- CRC faux : la trame annoncée est jetée en entier et comptée comme « mauvaise ».
- Trame de voies 0x16 : traitée sur le seul critère du type, **sans contrôle de longueur**
  (`lib/tx-crsf/TXModuleEndpoint.cpp:32-40`).

Trame de voies (`TXModuleEndpoint.cpp:91-160`, `include/crsf_protocol.h:11-26, 183-207`) :

| Octets | Contenu |
|---|---|
| 0 | 0xEE ou 0xC8 |
| 1 | 24 (classique) ou 25 (étendue ExpressLRS) |
| 2 | 0x16 |
| 3 … 24 | 16 voies de 11 bits, bit de poids faible en premier, voie 1 dans les bits les plus bas |
| 25 (si L = 25) | octet d'état : bit 0 = armé, bit 1 = « armer par la voie 5 » |
| dernier | CRC |

- Valeurs de voie : 172 = 988 µs, 992 = 1500 µs, 1811 = 2012 µs ; plage étendue 0 à 1984.
- Armement : avec L = 24, armé si voie 5 > 992. Avec une autre longueur, l'octet d'état décide : bit 1 à 1,
  la voie 5 décide ; bit 1 à 0, le bit 0 décide.
- L'état armé est transmis au récepteur dans un bit à part (`lib/OTA/OTA.cpp:129-134, 237`). Ce qu'il
  devient en sortie dépend du mode de commutateurs, voir 7.2 : en Wide et Hybrid il **remplace la voie 5**,
  qui ressort en tout ou rien.
- Il agit aussi sur : télémétrie « Race », puissance dynamique, refus de « Enable Rx WiFi », drapeau
  d'état bit 3.

### 1.5 Émission vers la radiocommande

- Le module **n'émet qu'en réaction à une trame valide reçue** : `handleOutput()` n'est appelé que depuis
  `handleInput()` après un CRC correct (`CRSFHandset.cpp:285-290`).
- En duplex intégral, au plus 128 octets sont écrits par trame reçue (`CRSFHandset.cpp:23, 323`). Au-delà,
  la trame en cours est **coupée** et sa suite part après la prochaine trame reçue
  (`CRSFHandset.cpp:335-360`). L'analyseur de la radiocommande ne doit donc pas réinitialiser sur un
  silence.
- File d'émission de 256 octets ; pleine, elle jette les trames les plus anciennes
  (`CRSFHandset.cpp:26-27, 119-129`, `lib/FIFO/FIFO.h` fonction `ensure`).
- Toute trame émise vers la radiocommande commence par **0xC8**, y compris celles construites avec une autre
  adresse en tête (`CRSFHandset.cpp:122-125`).
- Trames de plus de 64 octets : refusées (`CRSFHandset.cpp:112-117`).

### 1.6 Radiocommande plus lente que la cadence radio

- Chaque paquet radio reprend les **dernières valeurs de voies reçues** ; rien n'est perdu sauf de la
  latence (`src/tx_main.cpp:596-602`).
- À chaque paquet radio, si la dernière trame de la radiocommande date de plus d'un intervalle, le module
  force une resynchronisation : décalage recalculé et trame 0x3A renvoyée dès la trame suivante
  (`CRSFHandset.cpp:143-159`). Une radiocommande plus lente que la radio reçoit donc une trame 0x3A après
  presque chacune de ses trames.

### 1.7 Délais et perte de la radiocommande

| Condition | Effet | Source |
|---|---|---|
| Dernière trame **de voies** vieille de plus de 1 s (mode normal) | plus aucun paquet radio n'est émis, ni voies ni synchro ; le récepteur passe en sécurité | `src/tx_main.cpp:512-529` |
| Sur une fenêtre de 1 s : `mauvaises >= bonnes` (donc aussi 0 trame) | radiocommande déclarée perdue : horloge radio arrêtée, état `noCrossfire`, qualité de lien montante mise à 0, file d'émission vidée, reprise du balayage des débits | `CRSFHandset.cpp:557-586`, `src/tx_main.cpp:714-720` |
| Aucune trame de voies reçue depuis le démarrage mais horloge lancée | le module émet quand même, avec des voies à **0** (tableau initialisé à zéro, jamais remis à une valeur neutre côté TX) | `src/tx_main.cpp:512-516`, `src/common.cpp:187-188` |
| Première connexion | état `awaitingModelId` : pas d'émission radio tant qu'aucune commande « modèle » n'arrive, ou jusqu'à `DisconnectTimeoutMs` | `src/tx_main.cpp:673-675, 729-735, 784-789, 923-930` |
| Jamais de CRSF dans le délai `wifi-on-interval` après le démarrage | passage en mode WiFi, radio arrêtée, jusqu'au redémarrage | `lib/WIFI/devWIFI.cpp:1363-1367, 1409-1416, 1033-1052` |

- `DisconnectTimeoutMs` (`src/common.cpp:93-103`) : 2500 ms pour F1000, F500, D500, D250, 500 Hz, 333 Hz ;
  3000 ms pour 250 Hz ; 3500 ms pour 150 Hz et 100 Hz ; 4000 ms pour 50 Hz.
- Le délai WiFi vaut `wifi-on-interval` secondes ; absent des options il vaut -1, soit jamais
  (`lib/OPTIONS/options.cpp:177-178`). Sa valeur sur le module dépend des options de flashage (non établi).
  Une première connexion CRSF l'annule définitivement (`src/tx_main.cpp:724`).

## 2. Synchronisation de cadence (type 0x3A)

Trame émise par le module (`CRSFHandset.cpp:169-199`, `include/crsf_protocol.h:222-226`) :

| Octet | Valeur | Contenu |
|---|---|---|
| 0 | 0xC8 | synchro |
| 1 | 0x0D | longueur |
| 2 | 0x3A | type |
| 3 | 0xEA | destination |
| 4 | 0xEE | origine |
| 5 | 0x10 | sous-type « timing » |
| 6 … 9 | uint32 | intervalle attendu entre trames de voies, en dixièmes de microseconde |
| 10 … 13 | int32 | décalage, en dixièmes de microseconde |
| 14 | CRC | |

- Intervalle = `intervalle RF × émissions × 10` : 40000 pour 250 Hz ou D250, 200000 pour 50 Hz.
- Décalage = moyenne glissante du temps écoulé entre la réception d'une trame de la radiocommande et le
  paquet radio suivant, ×10, **moins 1000** (marge de 100 µs). Fenêtre de moyenne : nombre de paquets
  tenant dans 20 ms. Si la trame est en retard : `-(retard modulo intervalle) × 10`, puis moins 1000
  (`CRSFHandset.cpp:133-167`).
- Le temps de référence est mis à jour par **toute** trame valide, pas seulement les voies
  (`CRSFHandset.cpp:201-203`).
- Cadence : au plus une toutes les 200 ms, et seulement quand la file d'émission est vide ; envoi immédiat
  après un changement de cadence ou une trame en retard (`CRSFHandset.cpp:38, 139, 155, 172, 316-319`).
  C'est aussi la première trame émise après verrouillage du débit.
- **Le module fonctionne normalement si la radiocommande l'ignore** : il n'attend aucune réponse et émet
  toujours les dernières voies connues. Seule la latence varie.
- Le sens exact dans lequel EdgeTX applique le décalage n'est pas dans ce code (non établi).

## 3. Découverte des appareils

### 3.1 Requête 0x28

| Octet | Valeur |
|---|---|
| 0 | 0xC8 ou 0xEE |
| 1 | 0x04 |
| 2 | 0x28 |
| 3 | destination : 0xEE (module) ou 0x00 (diffusion) |
| 4 | origine, 0xEA |
| 5 | CRC |

- Le module répond si la destination est 0xEE ou 0x00 (`lib/CrsfProtocol/CRSFRouter.cpp:40-56`).
- En diffusion, la requête est aussi relayée par radio vers le récepteur si la liaison est établie ; il
  répond à son tour (`CRSFRouter.cpp:58, 61-87`).
- Une requête 0x28 efface les drapeaux d'erreur critique (`TXModuleParameters.cpp:332-335`).
- Le script Lua officiel (r18) envoie `0x28` avec destination 0x00 et origine 0xEA, chaque seconde tant
  qu'aucun appareil n'est connu (`lua/elrs.lua:11, 568-571`).

### 3.2 Réponse 0x29

`lib/CrsfProtocol/CRSFEndpoint.cpp:418-433`, `include/crsf_protocol.h:209-220`, confirmée par
`test/test_crsf/test_crsf.cpp:75-98`.

| Octets | Contenu |
|---|---|
| 0 | 0xC8 |
| 1 | longueur = `strlen(nom) + 19` |
| 2 | 0x29 |
| 3 | destination = origine de la requête |
| 4 | origine = 0xEE |
| 5 … | nom de l'appareil, terminé par 0x00 |
| +4 | numéro de série = 0x45 0x4C 0x52 0x53 (« ELRS ») |
| +4 | version matérielle = 0 |
| +4 | version logicielle, gros-boutiste |
| +1 | nombre de paramètres |
| +1 | version des paramètres = 0 |
| +1 | CRC |

- Version logicielle : un octet par nombre de la chaîne de version ; « 4.1.0 » donne `00 04 01 00`. Chaîne
  non analysable : `00 04 00 00` (`CRSFEndpoint.cpp:375-416`).
- Nombre de paramètres : 20 sur cette cible en LBT (section 7).
- Avec le nom `GEPR Nano PA100` : longueur 34, trame de 36 octets.

### 3.3 Adresse d'origine de la requête

- La réponse est toujours adressée à l'origine de la requête (`CRSFEndpoint.cpp:296-297, 431-432`).
- 0xEA et 0xEF sont déclarées d'avance comme joignables par le port de la radiocommande
  (`CRSFHandset.cpp:53-54`). Toute autre origine non nulle est apprise à la volée
  (`CRSFRouter.cpp:33-38`).
- **Aucune différence de comportement** entre 0xEA et 0xEF n'existe dans le code du module ni du
  récepteur. Seule différence annexe : la trame 0x3A est toujours adressée à 0xEA.
- Une trame étendue dont l'origine serait 0xEC, 0xC8 ou 0xEE fausserait le routage : l'adresse serait
  attribuée au port de la radiocommande. Utiliser toujours 0xEA.
- La trame 0x0B (battement) reçue ajoute à la table de routage l'adresse lue dans le 2e octet de sa charge
  utile et n'est pas relayée (`CRSFRouter.cpp:23-31`).

## 4. Lecture de paramètre (0x2C) et réponse (0x2B)

### 4.1 Requête

| Octet | Contenu |
|---|---|
| 0 | 0xC8 ou 0xEE |
| 1 | 0x06 |
| 2 | 0x2C |
| 3 | destination (0xEE module, 0xEC récepteur) |
| 4 | origine 0xEA |
| 5 | numéro de paramètre |
| 6 | numéro de morceau, à partir de 0 |
| 7 | CRC |

- Paramètre inexistant : **aucune réponse** (`CRSFEndpoint.cpp:347-361`). Numéros valides : 1 au nombre
  annoncé en 0x29.
- Le paramètre 0 existe : dossier racine nommé `HooJ`, dont la liste d'enfants donne les paramètres de
  premier niveau (`CRSFEndpoint.cpp:7-14, 279-284`).
- Lire le morceau 0 d'une commande la remet à l'état repos avec un texte vide
  (`CRSFEndpoint.cpp:353-358`).

### 4.2 Réponse

| Octet | Contenu |
|---|---|
| 0 | 0xC8 |
| 1 | `n + 6`, n = octets de données du morceau |
| 2 | 0x2B |
| 3 | destination = origine de la requête |
| 4 | origine = adresse de l'appareil |
| 5 | numéro de paramètre |
| 6 | morceaux restants après celui-ci |
| 7 … | n octets de données |
| dernier | CRC |

Découpage (`CRSFEndpoint.cpp:181-254`) :

- `tailleMax = taille maximale de paquet du port d'origine − 8`.
- Nombre de morceaux = `plafond(taille des données / tailleMax)`.
- Le morceau k porte les octets `k × tailleMax` à `k × tailleMax + n − 1` des données du paramètre.
- Un numéro de morceau au-delà du dernier produit une réponse au contenu indéfini.

**La taille de morceau dépend du débit et de la cadence radio, même en duplex intégral**
(`CRSFHandset.cpp:430-443`, `CRSFHandset.h:39`, `CRSFRouter.cpp:175-185`) :

- `octetsPériode = min(débit / 10 / (1000000 / intervalle) × 87 / 100, 128)` en division entière ;
- `taillePaquet = min(octetsPériode − max(octetsPériode / 2, 26), 64)`.

| Débit | Cadence | Taille de paquet | Données par morceau |
|---|---|---|---|
| 115200 | 250 Hz, D250 | 14 | **6** |
| 115200 | 150 Hz | 33 | 25 |
| 115200 | 100 Hz Full | 50 | 42 |
| 115200 | 50 Hz | 64 | 56 |
| 400000 | 500 Hz, D500, F500 | 35 | 27 |
| 400000 | 333 Hz Full | 52 | 44 |
| 400000 | 250 Hz et moins | 64 | 56 |

- Pendant l'appairage la cadence est 50 Hz : 56 octets par morceau.
- La taille change dès que la cadence change. Si le nombre de morceaux restants ne décroît pas de 1 comme
  attendu, reprendre au morceau 0 (c'est ce que fait le script Lua, `lua/elrs.lua:452-456`).
- Cas limite : si la cadence mémorisée est interdite au débit courant, la taille calculée est négative et
  devient une grande valeur non signée, le temps que la cadence soit corrigée après la connexion. Éviter de
  lire des paramètres dans les premiers instants suivant la connexion (déduction du code, non testé).
- Paramètres du récepteur : son port radio ne limite pas la taille, donc toujours 56 octets par morceau
  (`lib/CrsfProtocol/CRSFConnector.h:59`).

Tailles des paramètres de cette cible et nombre de requêtes selon la taille de morceau (calculé) :

| Paramètre | Octets | à 6 | à 25 | à 42 | à 56 |
|---|---|---|---|---|---|
| Packet Rate (115200) | 99 | 17 | 4 | 3 | 2 |
| Packet Rate (400000) | 160 | 27 | 7 | 4 | 3 |
| Telem Ratio | 72 | 12 | 3 | 2 | 2 |
| Pitmode | 144 | 24 | 6 | 4 | 3 |
| Dynamic | 46 | 8 | 2 | 2 | 1 |
| Band/Enable | 40 | 7 | 2 | 1 | 1 |
| Les 15 autres | 10 à 34 | 2 à 6 | 1 à 2 | 1 | 1 |

Total pour les 20 paramètres : environ 135 requêtes avec des morceaux de 6 octets, environ 25 avec des
morceaux de 56 octets. Les tailles varient un peu avec les chaînes dynamiques (unités, noms de dossiers,
version).

### 4.3 Données d'un paramètre (morceaux mis bout à bout)

En-tête commun (`CRSFEndpoint.cpp:188-197`) :

| Décalage | Contenu |
|---|---|
| 0 | numéro du dossier parent (0 = racine) |
| 1 | type sur les bits 0 à 6 ; **bit 7 = paramètre caché** (`crsf_protocol.h:149-151`) |
| 2 … | nom, terminé par 0x00 |

Suite selon le type (`CRSFEndpoint.cpp:115-179, 200-229`, `CRSFParameters.h`) :

| Type | Valeur | Suite des données |
|---|---|---|
| UINT8 | 0 | valeur (1), min (1), max (1), défaut (1) = 0, unité terminée par 0x00 |
| INT8 | 1 | même format, octets signés |
| UINT16 | 2 | valeur (2), min (2), max (2), défaut (2) = 0, unité terminée par 0x00 |
| INT16 | 3 | même format |
| FLOAT | 8 | **non sérialisé** : aucune réponse n'est émise |
| TEXT_SELECTION | 9 | options séparées par `;` et terminées par 0x00, valeur (1), min (1) = 0, max (1) = nombre d'options − 1, défaut (1) = 0, unité terminée par 0x00 |
| STRING | 10 | chaîne terminée par 0x00, sans octet de longueur maximale |
| FOLDER | 11 | liste des numéros des enfants (1 octet chacun, ordre croissant), terminée par **0xFF** |
| INFO | 12 | chaîne terminée par 0x00 |
| COMMAND | 13 | état (1), délai (1) = 200 en unités de 10 ms, texte terminé par 0x00 |

- Autres constantes définies mais inutilisées : UINT32 4, INT32 5, UINT64 6, INT64 7, VTX 15,
  OUT_OF_RANGE 127 (`crsf_protocol.h:129-147`).
- Dossier : le nom envoyé est le nom dynamique s'il existe (`CRSFEndpoint.cpp:167-179`).
- Sélection : une option vide (deux `;` consécutifs) est une valeur non sélectionnable ; le script Lua la
  saute (`lua/elrs.lua:110-114`).
- Sélection : l'unité s'affiche collée au libellé ; elle peut porter une information variable
  (` (1:64)`, ` (ID: 5)`).
- UINT16 et INT16 : la valeur est gros-boutiste ; min et max sont recopiés tels que déclarés. Aucun
  paramètre de ce type n'existe en 4.1.0, leur ordre d'octets est donc non établi.
- Seuls UINT8, TEXT_SELECTION, FOLDER, INFO et COMMAND sont réellement utilisés par le module et le
  récepteur.
- Flèches dans les libellés : 0xC0 (haut) et 0xC1 (bas) (`CRSFParameters.h:139-140`).

Exemples sur cette cible :

- Max Power : `06 09 "Max Power" 00 "10;25;50;100" 00 <valeur> 00 03 00 "mW" 00`
- Bind au repos : `00 0D "Bind" 00 00 C8 00`
- Dossier puissance : `00 0B "TX Power (100mW)" 00 07 08 09 FF`

## 5. Écriture de paramètre (0x2D)

### 5.1 Requête

| Octet | Contenu |
|---|---|
| 0 | 0xC8 ou 0xEE |
| 1 | 5 + taille de la valeur |
| 2 | 0x2D |
| 3 | destination |
| 4 | origine 0xEA |
| 5 | numéro de paramètre |
| 6 … | valeur |
| dernier | CRC |

Valeur selon le type (`CRSFEndpoint.cpp:302-340`) :

| Type | Valeur envoyée |
|---|---|
| UINT8, INT8, TEXT_SELECTION, COMMAND | 1 octet (index d'option, ou étape de commande) |
| UINT16, INT16 | 2 octets gros-boutiste |
| UINT32, INT32 | 4 octets gros-boutiste (aucun paramètre de ce type) |
| FOLDER, INFO, STRING | sans effet : aucun traitement associé |

### 5.2 Ce que fait le module ensuite

- **Paramètre ordinaire : le module ne répond rien.** La radiocommande doit relire.
- La valeur relue n'est à jour qu'après l'enregistrement en mémoire et l'évènement qui suit
  (`src/tx_main.cpp:792-826`, `lib/tx-crsf/devTXLUA.cpp:5-12`). Le script Lua attend 200 ms avant de relire
  (`lua/elrs.lua:683-688`).
- Écriture vers un paramètre inexistant ou en lecture seule : ignorée en silence.
- **Aucun contrôle de plage** sur la plupart des valeurs : n'écrire que des index d'options existantes et
  non vides.
- Deux numéros spéciaux côté module (`TXModuleEndpoint.cpp:74-86`) : 0 déclenche l'envoi de l'état 0x2E
  (section 6) ; 0x2E efface les drapeaux critiques.

Champs à relire après une écriture (le script Lua relit le dossier parent et tous les frères,
`lua/elrs.lua:663-689`) :

| Paramètre écrit | Effets annexes | Source |
|---|---|---|
| Packet Rate | toujours appliqué, même lié ; valeur éventuellement corrigée selon le débit ; « Switch Mode » ramené à 0 si la nouvelle cadence est en 4 voies et qu'il valait 2 ; options de « Switch Mode » changées ; unité de « Telem Ratio » changée ; liaison coupée puis rétablie ; taille de morceau changée | `TXModuleParameters.cpp:629-666, 822-825, 996-1004`, `src/tx_main.cpp:423-430, 505-507` |
| Telem Ratio | unité changée ; refusé en mode MAVLink | `TXModuleParameters.cpp:394-435, 695-709` |
| Switch Mode | accepté seulement si non lié ; sinon drapeau critique « Not while connected » | `TXModuleParameters.cpp:668-686` |
| Link Mode | accepté seulement si non lié ; MAVLink force télémétrie 1:2 et « Switch Mode » 1, et change les listes d'options | `TXModuleParameters.cpp:841-853, 992-1000`, `lib/CONFIG/config.cpp:562-576` |
| Model Match | si lié, envoie au récepteur son numéro de modèle (ou 0xFF si désactivé) ; unité changée | `TXModuleParameters.cpp:856-870` |
| Max Power, Dynamic | nom du dossier « TX Power (…) » changé | `TXModuleParameters.cpp:559-576` |
| Band/Enable, Channel, Pwr Lvl, Pitmode | nom du dossier VTX changé ; Channel, Pwr Lvl, Pitmode cachés ou montrés | `TXModuleParameters.cpp:450-461, 578-627` |

### 5.3 Commandes

Étapes (`CRSFParameters.h:23-32`) :

| Valeur | Nom | Sens | Émise par |
|---|---|---|---|
| 0 | repos | rien en cours | appareil |
| 1 | clic | lancer | radiocommande |
| 2 | exécution | en cours | appareil |
| 3 | demande de confirmation | attendre l'accord | appareil |
| 4 | confirmé | accord donné | radiocommande |
| 5 | annulation | arrêter | radiocommande |
| 6 | interrogation | demander l'état | radiocommande |

- Réponse à une écriture de commande : une trame **0x2B** du paramètre, avec le nouvel état, le délai 200
  (soit 2 s) et un texte (`CRSFEndpoint.cpp:125-130, 256-275`).
- Réponse en plusieurs morceaux : les morceaux suivants s'obtiennent en écrivant **6** jusqu'à ce que
  « morceaux restants » vaille 0 ; ce n'est qu'ensuite qu'une écriture de 6 interroge réellement la
  commande (`CRSFEndpoint.cpp:328-338`). Le compteur de morceaux est commun à tout l'appareil : toujours
  vider une réponse avant de passer à une autre commande.
- Le script Lua interroge avec 6 tous les `délai × 10 ms`, soit 2 s (`lua/elrs.lua:563-567`).

Commandes simples du module — Bind, Send VTx, Enable Rx WiFi (`TXModuleParameters.cpp:519-557`) :

| Écriture | Effet | Réponse |
|---|---|---|
| 0 à 4 | exécute l'action **à chaque fois** et mémorise l'instant | état 2, texte `Binding...`, `Sending...` ou `Not enabled` |
| 5 | aucun | état 0, texte vide |
| 6, plus de 2000 ms après le dernier clic | aucun | état 0, texte vide |
| 6, moins de 2000 ms après | aucun | **aucune réponse** |

L'état « exécution » est donc purement indicatif et dure 2 s, sans lien avec la fin réelle de l'action.

Enable WiFi (`TXModuleParameters.cpp:468-517`) :

| Écriture | Effet | Réponse |
|---|---|---|
| 1, récepteur lié | aucun | état 3, `Enter WiFi Update?` |
| 1, récepteur non lié | passage en mode WiFi | état 2, `WiFi Running...` |
| 4 | passage en mode WiFi | état 2, `WiFi Running...` |
| 5 | redémarrage 400 ms plus tard si le module est en WiFi | état 0, texte vide |
| 0, 2, 3, 6 | aucun | état et texte courants |

En mode WiFi la radio est arrêtée (`lib/WIFI/devWIFI.cpp:1039-1052`) ; le port CRSF reste servi et le
débit n'est plus remis en cause (`CRSFHandset.cpp:557`). Point d'accès : `ExpressLRS TX`, mot de passe
`expresslrs`, adresse 10.0.0.1 (`lib/OPTIONS/options.cpp:16-24`).

## 6. État ExpressLRS (0x2E)

- Déclencheur : une trame **0x2D adressée à 0xEE avec le numéro de paramètre 0** ; la valeur est ignorée
  (`TXModuleEndpoint.cpp:74-81`). Le script Lua l'envoie chaque seconde (`lua/elrs.lua:572-578`).
- Réponse (`TXModuleParameters.cpp:349-387`, `CRSFParameters.h:109-115`) :

| Octet | Contenu |
|---|---|
| 0 | 0xC8 |
| 1 | `10 + strlen(message)` |
| 2 | 0x2E |
| 3 | destination = origine de la requête |
| 4 | 0xEE |
| 5 | trames **mauvaises** reçues de la radiocommande sur la dernière fenêtre de 1 s (tronqué à 8 bits) |
| 6 … 7 | trames **bonnes** sur la même fenêtre, gros-boutiste |
| 8 | drapeaux |
| 9 … | message terminé par 0x00 |
| +1 | **un octet indéfini** (la taille est comptée un octet trop long) |
| dernier | CRC |

Lire le message jusqu'au 0x00 et non d'après la longueur.

Drapeaux (`lib/tx-crsf/TXModuleEndpoint.h:5-18`) :

| Bit | Sens | Message | Classe |
|---|---|---|---|
| 0 | liaison établie avec le récepteur | vide | état |
| 1 | réservé | vide | état |
| 2 | modèle non concordant (lié mais refusé par le récepteur) | `Model Mismatch` | avertissement |
| 3 | armé | `[ ! Armed ! ]` | avertissement |
| 4 | réservé | vide | avertissement |
| 5 | changement refusé car lié | `Not while connected` | critique |
| 6 | cadence réduite à cause du débit | `Baud rate too low` | critique |
| 7 | réservé | vide | critique |

- Le message est celui du bit levé de plus fort poids. Il est choisi **avant** la mise à jour des bits 0, 2
  et 3 de la même réponse : il peut avoir une requête de retard.
- Les bits critiques restent levés jusqu'à une trame 0x28 ou une écriture 0x2D sur le numéro 0x2E
  (`TXModuleParameters.cpp:322-335`, `TXModuleEndpoint.cpp:82-85`). Le bit 6 est aussi recalculé à chaque
  changement de cadence.
- Le script Lua bloque l'écran tant que les drapeaux dépassent 0x1F, puis envoie l'écriture sur 0x2E
  (`lua/elrs.lua:717-719, 761-762`).

## 7. Paramètres du module TX

### 7.1 Liste complète, dans l'ordre d'enregistrement

`TXModuleParameters.cpp:777-977` pour l'ordre et les conditions, `:15-307` pour les définitions.
Les numéros sont attribués dans l'ordre d'enregistrement : ils dépendent de la cible et des options.

| Nom envoyé | Type | Parent | Options / plage | Unité | Présent si | PA100 LBT |
|---|---|---|---|---|---|---|
| `RF Band` | sélection | racine | `<chiffres>MHz;2.4GHz` et `;X-Band` si deux radios | vide | LR1121 avec puissances dans les deux bandes | non |
| `Packet Rate` | sélection | racine | voir 1.3 | vide | radio présente | **1** |
| `Telem Ratio` | sélection | racine | `Std;Off;1:128;1:64;1:32;1:16;1:8;1:4;1:2;Race` | dynamique | radio présente | **2** |
| `Switch Mode` | sélection | racine | `Wide;Hybrid` ou `8ch;16ch Rate/2;12ch Mixed` | vide | hors « airport » | **3** |
| `Antenna Mode` | sélection | racine | `Gemini;Ant 1;Ant 2;Switch` | vide | deux radios | non |
| `Link Mode` | sélection | racine | `Normal;MAVLink` | vide | radio présente | **4** |
| `Model Match` | sélection | racine | `Off;On` | ` (ID: n)` | hors « airport » | **5** |
| `TX Power` (dossier) | dossier | racine | nom dynamique | | radio présente | **6** |
| `Max Power` | sélection | TX Power | tranche de `10;25;50;100;250;500;1000;2000` | `mW` | radio présente | **7** |
| `Dynamic` | sélection | TX Power | `Off;Dyn;AUX9;AUX10;AUX11;AUX12` | vide | radio présente | **8** |
| `Fan Thresh` | sélection | TX Power | `10mW;25mW;50mW;100mW;250mW;500mW;1000mW;2000mW;Never` | vide | broche de ventilateur | non |
| `100mW 2G4 CE LIMIT` | info | TX Power | valeur vide | | version CE | **9** |
| `VTX Administrator` (dossier) | dossier | racine | nom dynamique | | hors « airport » | **10** |
| `Band/Enable` | sélection | VTX | `Disabled;A;B;E;F;R;L` | vide | idem | **11** |
| `Channel` | UINT8 | VTX | 1 à 8 | vide | idem ; caché si bande 0 | **12** |
| `Pwr Lvl` | sélection | VTX | `-;1;2;3;4;5;6;7;8` | vide | idem ; caché si bande 0 | **13** |
| `Pitmode` | sélection | VTX | `Off;On;AUX1↑;AUX1↓;…;AUX10↑;AUX10↓` | vide | idem ; caché si bande 0 ou puissance 0 | **14** |
| `Send VTx` | commande | VTX | | | idem | **15** |
| `WiFi Connectivity` (dossier) | dossier | racine | | | toujours | **16** |
| `Enable WiFi` | commande | WiFi | | | toujours | **17** |
| `Enable Rx WiFi` | commande | WiFi | | | radio présente | **18** |
| `Enable Backpack WiFi` | commande | WiFi | | | sac à dos | non |
| `Enable VRx WiFi` | commande | WiFi | | | sac à dos | non |
| `Backpack` (dossier) | dossier | racine | | | sac à dos | non |
| `Backpack` | sélection | Backpack | `Off;On` | vide | broche d'activation | non |
| `DVR Rec` | sélection | Backpack | `Off;AUX1↑;…;AUX10↓` | vide | sac à dos ; caché si désactivé | non |
| `DVR Srt Dly`, `DVR Stp Dly` | sélection | Backpack | `0s;5s;15s;30s;45s;1min;2min` | vide | idem | non |
| `HT Enable` | sélection | Backpack | `Off;On;AUX1↑;…;AUX10↓` | vide | idem | non |
| `HT Start Channel` | sélection | Backpack | `EdgeTX;AUX1;…;AUX10` | vide | idem | non |
| `Telemetry` | sélection | Backpack | `Off;ESPNOW;WiFi` | vide | idem | non |
| `Version` | info | Backpack | version du sac à dos | | idem | non |
| `BLE Joystick` | commande | racine | | | ESP32 | non |
| `Bind` | commande | racine | | | radio présente | **19** |
| `<version> <domaine>` | info | racine | valeur = 6 caractères du commit | | toujours | **20** |

Sur le PA100 en LBT : **20 paramètres**. En version FCC, « CE LIMIT » disparaît : 19 paramètres et les
numéros suivants reculent d'un.

### 7.2 Détail des paramètres demandés

**Packet Rate** : voir 1.3. Enregistré par modèle. Défaut 250 Hz (`config.cpp:785-786`).

**Telem Ratio** (`include/common.h:22-34`, `TXModuleParameters.cpp:59, 394-435, 695-709`) :

| Index | Libellé | Sens |
|---|---|---|
| 0 | Std | rapport propre à la cadence (voir 1.3) |
| 1 | Off | pas de télémétrie : le module ne se déclare jamais lié |
| 2 … 8 | 1:128 … 1:2 | rapport fixe |
| 9 | Race | comme Std désarmé, comme Off armé |

- Unité : ` (1:n)` pour Std et Race, vide pour Off, ` (<débit>bps)` sinon.
- En mode MAVLink les options deviennent `;;;;;;;;1:2;` et l'écriture est refusée.

**Switch Mode** (`TXModuleParameters.cpp:61-64, 668-686, 996-1004`, `lib/OTA/OTA.cpp:552-600`) :

| Cadence | Index 0 | Index 1 | Index 2 |
|---|---|---|---|
| 4 voies | Wide : voies 1-4 sur 10 bits ; voie 5 = armé ; voies 6-12 sur 6 bits, une par paquet à tour de rôle | Hybrid : voies 1-4 sur 10 bits ; voie 5 = armé ; voies 6-11 sur 3 bits et voie 12 sur 4 bits, à tour de rôle | n'existe pas |
| pleine résolution | 8ch : voies 1-8 sur 10 bits à chaque paquet | 16ch Rate/2 : voies 1-8 et 9-16 en alternance | 12ch Mixed : voies 1-4 à chaque paquet, 5-8 et 9-12 en alternance |

- Modifiable seulement hors liaison. En mode MAVLink : `;Hybrid` ou `;16ch Rate/2;`.
- En Wide et Hybrid les voies 1-4 sont bornées à 988-2012 µs (`OTA.cpp:75-79, 125-127`) ; l'état armé
  sort en voie 5 et est recopié en voie 14 (`OTA.cpp:337-355`).
- En pleine résolution la voie 5 est une voie ordinaire sur 10 bits couvrant toute la plage étendue
  (`OTA.cpp:243-271, 461-464`). L'état armé sort en voie 14 en 8ch et 12ch, et nulle part en 16ch
  (`OTA.cpp:439-459`).
- Répartition lue dans les fonctions d'empaquetage et de dépaquetage (`OTA.cpp:154-291, 369-469`).

**Link Mode** : 0 Normal, 1 MAVLink ; modifiable seulement hors liaison.

**Antenna Mode** : n'existe qu'avec deux radios ; absent sur le PA100.

**Model Match** : 0 Off, 1 On. Unité ` (ID: n)`, n étant le numéro reçu par la commande « modèle »
(`TXModuleParameters.cpp:389-392`). Voir 8.5.

**Dossier TX Power** :

- Nom envoyé : `TX Power (<puissance>mW)`, suivi de ` Dyn` ou ` AUX9` à ` AUX12` avant la parenthèse si la
  puissance dynamique est active (`TXModuleParameters.cpp:559-576`). Exemple : `TX Power (100mW Dyn)`.
- **Max Power** : la liste complète est tronquée entre la puissance minimale et maximale de la cible
  (`CRSFEndpoint.cpp:16-43`, `TXModuleParameters.cpp:875-878`). Le maximum est en plus plafonné à 100 mW
  en version CE (`lib/POWERMGNT/POWERMGNT.h:89-99`).
  - PA100 : `10;25;50;100`, index 0 = 10 mW … 3 = 100 mW ; défaut 100 mW.
  - Valeur lue = niveau enregistré − niveau minimal ; l'écriture est bornée à la plage.
  - Le niveau est enregistré par modèle.
- **Dynamic** (`TXModuleParameters.cpp:113-118, 720-724`, `src/dynpower.cpp:69-257`) : 0 Off, 1 Dyn,
  2 à 5 = Dyn avec voie de forçage AUX9 à AUX12. Voie de forçage en position basse : puissance maximale
  réglée. Désarmé, la puissance dynamique repart du minimum (`src/tx_main.cpp:740-762`).
- **Fan Thresh** : absent sur ESP8285.
- **100mW 2G4 CE LIMIT** : simple rappel, valeur vide.
- En CE, l'écoute avant émission n'est active qu'au-dessus de 10 mW (`lib/LBT/LBT.cpp:73-80`).

**Dossier VTX Administrator** : nom `VTX Administrator` si la bande vaut 0, sinon
`VTX Admin (<bande>:<canal>[:<puissance>[:<pitmode>]])` (`TXModuleParameters.cpp:578-627`). Réglages
communs à tous les modèles. « Send VTx » envoie la configuration trois fois à 500 ms d'intervalle
(`lib/VTX/devVTX.cpp:111-183`). Tant que la bande n'est pas 0, le module émet des trames **0x7C en
diffusion, que la radiocommande reçoit aussi** (`devVTX.cpp:79-103`) : à ignorer.

**Dossier WiFi Connectivity** : « Enable WiFi » (voir 5.3) et « Enable Rx WiFi » (demande au récepteur de
passer en WiFi ; ignorée si armé, `src/tx_main.cpp:954-964`). Pas de BLE sur ESP8285.

**Bind** : voir 8.1.

**Info de version** : nom = version suivie du domaine, par exemple `4.1.0 CE_LBT`
(`lib/FHSS/FHSS.cpp:45-53, 190-215`) ; valeur = 6 premiers caractères du commit
(`python/elrs_helpers.py:9-36`). Les valeurs exactes dépendent de la compilation.

### 7.3 Réglages par modèle

64 jeux, un par numéro de modèle (`lib/CONFIG/config.h:34, 71-83`) : cadence, rapport de télémétrie,
puissance, mode de commutateurs, voie de forçage, puissance dynamique, concordance de modèle, antenne, mode
de liaison. Les réglages VTX sont communs.

## 8. Appairage, phrase d'appairage, numéro de modèle

### 8.1 Paramètre « Bind »

Écrire 1 appelle l'entrée en mode appairage (`TXModuleParameters.cpp:526-530`,
`src/tx_main.cpp:1005-1054`) :

1. arrêt de l'horloge radio ;
2. mise en file d'un message de 5 octets : 0x09 puis les **4 derniers octets** de l'identifiant du module ;
3. passage à la cadence d'appairage (50 Hz), fréquence fixe, sans saut ;
4. reprise de l'émission : paquets de voies et paquets de données alternés.

Sortie automatique après 26 paquets de données, environ 1 s (`src/tx_main.cpp:85-86, 1564-1578`), puis
retour à la cadence normale. Le récepteur doit déjà être en mode appairage ; il enregistre les 4 octets
(avec deux zéros devant) et quitte ce mode (`src/rx_main.cpp:913-928, 962-968, 1727-1731`).

### 8.2 Commande directe 0x32

Appairage (`TXModuleEndpoint.cpp:52-59`, `crsf_protocol.h:92-100`) :

| Octet | Valeur |
|---|---|
| 0 | 0xC8 ou 0xEE |
| 1 | 6 ou 7 (le code exige au moins 6) |
| 2 | 0x32 |
| 3 | 0xEE (ou 0x00) |
| 4 | 0xEA |
| 5 | 0x10 |
| 6 | 0x01 |
| 7 | CRC interne, facultatif |
| dernier | CRC de trame |

Sélection du modèle (`TXModuleEndpoint.cpp:60-69`) :

| Octet | Valeur |
|---|---|
| 0 | 0xC8 ou 0xEE |
| 1 | 7 ou 8 (longueur non contrôlée) |
| 2 | 0x32 |
| 3 | 0xEE (ou 0x00) |
| 4 | 0xEA |
| 5 | 0x10 |
| 6 | 0x05 |
| 7 | numéro de modèle |
| 8 | CRC interne, facultatif |
| dernier | CRC de trame |

- **Le CRC interne (polynôme 0xBA) n'est jamais vérifié par ExpressLRS** : le polynôme 0xBA n'apparaît
  nulle part dans les sources. Seul le CRC de trame compte. Il couvre, comme toujours, du type au dernier
  octet avant lui, CRC interne compris s'il est présent.
- Étendue du CRC interne selon la spécification CRSF et EdgeTX (de mémoire, **non établi par ce code**) :
  du type 0x32 au dernier octet de la commande, soit 5 octets pour l'appairage et 6 pour le modèle.
- La même commande d'appairage adressée à 0xEC met le **récepteur** en mode appairage
  (`lib/rx-crsf/RXEndpoint.cpp:56-59`).

### 8.3 Sans phrase d'appairage

- L'identifiant du module est alors son adresse MAC WiFi (`src/tx_main.cpp:1343-1362`).
- Seuls ses 4 derniers octets servent à la liaison (`lib/OTA/OTA.cpp:28-50`).
- L'appairage classique s'impose : récepteur en mode appairage, puis « Bind » sur le module.
- Le récepteur entre en mode appairage s'il n'est pas appairé, après 3 mises sous tension rapprochées, par
  son bouton, ou par sa commande (section 9) (`src/rx_main.cpp:1751-1765, 1796-1824`).

### 8.4 Phrase d'appairage par CRSF

Il n'existe **aucun paramètre** pour cela, mais le module accepte un message MSP encapsulé
(`lib/CrsfProtocol/RxTxEndpoint.cpp:10-97`, `lib/MSP/msptypes.h:28, 44-48`,
`lib/CONFIG/config.cpp:14-42, 829-836`).

Écriture, type 0x7C :

| Octet | Valeur |
|---|---|
| 0 | 0xC8 ou 0xEE |
| 1 | longueur |
| 2 | 0x7C |
| 3 | 0xEE |
| 4 | 0xEA |
| 5 | 0x30 |
| 6 | taille MSP = 1 + longueur des données |
| 7 | 0x2D (fonction) |
| 8 | sous-commande : 0x01 phrase, 0x00 identifiant brut |
| 9 … | phrase en clair, ou 6 octets d'identifiant |
| +1 | somme XOR MSP des octets 6 à fin des données (**non vérifiée**) |
| dernier | CRC de trame |

- Phrase : identifiant = 6 premiers octets du MD5 de `-DMY_BINDING_PHRASE="<phrase>"`.
- Phrase vide : identifiant nul, donc retour à l'adresse MAC au redémarrage.
- L'identifiant est écrit dans `options.json` et le module **redémarre 200 ms plus tard**.
- Phrase de 53 caractères au plus (limite des 64 octets de trame).
- Adressée à 0xEC et relayée par radio, la même trame règle le récepteur.

Lecture de l'identifiant, type 0x7A : octets 5 à 8 = `30 01 2D 00`. Réponse type 0x7B vers l'origine :
`30 07 2D 00 <6 octets> <XOR>` (`RxTxEndpoint.cpp:31-51`, `CRSFRouter.cpp:139-173`).

L'interface web règle le même identifiant, côté module par le fichier `options.json` (champ `uid`,
`lib/WIFI/devWIFI.cpp:237-240, 1223`, `lib/OPTIONS/options.cpp:63-67, 168-176`).

### 8.5 Numéro de modèle et concordance

- Le numéro reçu sélectionne le jeu de réglages (`src/tx_main.cpp:772-790`, `config.cpp:815-827`). Si le
  jeu change, les réglages radio sont réappliqués.
- La commande fait aussi sortir de l'attente `awaitingModelId` : **l'émission radio démarre aussitôt**.
- **Numéro borné à 0-63 par construction, sans contrôle** : au-delà, l'index sort du tableau de 64 jeux.
  À partir de 100, l'unité de « Model Match » déborde aussi son tampon.
- ESP8266 : le numéro n'est pas conservé après un redémarrage (la sauvegarde n'existe que sur ESP32,
  `TXModuleEndpoint.cpp:14-28, 65-67`). Le renvoyer à chaque connexion.
- Concordance activée : le dernier octet d'identifiant des paquets de synchro est combiné par XOR avec
  `(~numéro) & 0x3F` (`src/tx_main.cpp:411-415`, `lib/OTA/OTA.h:27`). Le récepteur compare avec son propre
  numéro (`src/rx_main.cpp:1074-1076`) ; en cas d'écart il ne sort pas les voies et le module lève le bit 2.
- Le numéro du récepteur n'est écrit que par l'écriture de « Model Match » **pendant la liaison** : numéro
  courant si On, 0xFF si Off. Particularité : numéro 63 côté module avec concordance active équivaut à un
  récepteur sans concordance.

## 9. Paramètres du récepteur

### 9.1 Routage

- Adresse du récepteur : **0xEC** (`lib/rx-crsf/RXEndpoint.cpp:13-16`). Le module relaie aussi vers 0xC8,
  le contrôleur de vol (`lib/tx-crsf/TXOTAConnector.cpp:8-13`).
- Condition : **liaison établie**. Sinon la trame est **jetée sans réponse**
  (`TXOTAConnector.cpp:60-63`).
- « Liaison établie » = un paquet de télémétrie reçu récemment (`src/tx_main.cpp:899-931`). Donc impossible
  avec « Telem Ratio » sur Off, ni en Race une fois armé.
- Trame de 65 octets au plus ; une en cours d'envoi plus une file de 256 octets, les plus anciennes étant
  jetées si elle déborde (`TXOTAConnector.cpp:64-90`, `include/telemetry_protocol.h:10-13`).
- Transport montant : 5 octets par paquet en 4 voies, 10 en pleine résolution, au plus un paquet sur deux,
  chaque morceau acquitté par un paquet de télémétrie (`src/tx_main.cpp:567-602`,
  `lib/StubbornSender/stubborn_sender.cpp`).
- Pendant un envoi le module demande au récepteur un rapport de télémétrie de 1:2
  (`src/tx_main.cpp:336-353, 591-594`).
- Réponses du récepteur : prioritaires dans sa file de télémétrie (`lib/rx-crsf/RXOTAConnector.cpp:63-66`),
  morceaux de 56 octets, relayées telles quelles à la radiocommande.
- Le script Lua attend 5 s par requête vers un appareil distant, contre 0,5 s pour le module
  (`lua/elrs.lua:579-583`). Les débits réels dépendent de la cadence et du rapport (non chiffrés par le
  code).

### 9.2 Liste

`lib/rx-crsf/RXParameters.cpp:515-609` pour l'ordre, `:23-202` pour les définitions.

| Nom envoyé | Type | Parent | Options / plage | Unité | Présent si |
|---|---|---|---|---|---|
| `Protocol` | sélection | racine | `CRSF;Inverted CRSF;SBUS;Inverted SBUS;SUMD;DJI RS Pro;HoTT Telemetry;MAVLink;DisplayPort;GPS` | vide | toujours |
| `Protocol2` | sélection | racine | `Off;CRSF;Inverted CRSF;SBUS;Inverted SBUS;SUMD;DJI RS Pro;HoTT Telemetry;Tramp;SmartAudio;DisplayPort;GPS` | vide | ESP32 avec second port |
| `SBUS failsafe` | sélection | racine | `No Pulses;Last Pos` | vide | toujours |
| `Target SysID` | UINT8 | racine | 1 à 255 | vide | toujours ; caché hors MAVLink |
| `Source SysID` | UINT8 | racine | 1 à 255 | vide | toujours ; caché hors MAVLink |
| `Ant. Mode` | sélection | racine | `Antenna A;Antenna B;Diversity` | vide | broche de commutation d'antenne |
| `Ant. Group` | sélection | racine | `External;Builtin` | vide | broche de groupe d'antenne |
| `Tlm Power` | sélection | racine | tranche de la liste de puissances, puis `MatchTX ` | `mW` | puissance min ≠ max |
| `Team Race` (dossier) | dossier | racine | | | toujours |
| `Channel` | sélection | Team Race | `AUX2;…;AUX12` | vide | toujours |
| `Position` | sélection | Team Race | `Disabled;1/Low;2;3;Mid;4;5;6/High` | vide | toujours |
| `Output Mapping` (dossier) | dossier | racine | | | sorties PWM |
| `Output Ch` | UINT8 | Output Mapping | 1 à 16 | vide | sorties PWM |
| `Input Ch` | UINT8 | Output Mapping | 1 à 16 | vide | sorties PWM |
| `Output Mode` | sélection | Output Mapping | `50Hz;60Hz;100Hz;160Hz;333Hz;400Hz;10kHzDuty;On/Off` puis options selon la broche | vide | sorties PWM |
| `Invert` | sélection | Output Mapping | `Off;On` | vide | sorties PWM |
| `Set Failsafe Pos` | commande | racine | | | sorties PWM |
| `Bind Storage` | sélection | racine | `Persistent;Volatile;Returnable;Administered` | vide | toujours |
| `Enter Bind Mode` ou `Return Model` | commande | racine | | | toujours |
| `Model Id` | info | racine | `Off` (255) ou le numéro en décimal | | toujours |
| `<version> <domaine>` | info | racine | 6 caractères du commit | | toujours |

- **Tlm Power** : index 0 = puissance minimale du récepteur ; le dernier index, `MatchTX `, suit la
  puissance du module (`RXParameters.cpp:502-513, 565-570, 641-646`).
- **Bind Storage** : 0 conservé, 1 perdu à l'extinction, 2 prêt restituable, 3 appairage par l'interface
  web seulement — dans ce dernier cas le mode appairage est **refusé** (`src/rx_main.cpp:1661-1664`).
- **Enter Bind Mode** : toute écriture de 0 à 4 répond état 2 `Entering...` ; l'entrée effective, 200 ms
  plus tard, n'a lieu qu'à l'écriture de **6**, qui répond état 0 (`RXParameters.cpp:599-605`). La liaison
  est alors perdue. Si le récepteur est en prêt, la commande s'appelle `Return Model` et le rend inerte.
- **Set Failsafe Pos** : 1 répond état 3 `Set failsafe to curr?` ; 4 enregistre les positions courantes et
  répond état 2 `Setting failsafe` ; toute autre valeur répond état 0 (`RXParameters.cpp:476-500`).
- **Model Id** : lecture seule ; se règle par « Model Match » du module (8.5) ou par l'interface web, qui
  borne à 0-63 (`lib/WIFI/devWIFI.cpp:660-662`).
- **Protocol** : le changement reconfigure le port série du récepteur 100 ms plus tard.

## 10. Télémétrie vers la radiocommande

### 10.1 Trames produites par le module

| Type | Quand | Source |
|---|---|---|
| 0x14 | toutes les `tlm-interval` ms, 240 par défaut, dans les états lié, non lié et attente de modèle | `src/tx_main.cpp:1382-1406, 1525-1534`, `lib/OPTIONS/options.cpp:182` |
| 0x3A | section 2 | |
| 0x29, 0x2B, 0x2E | en réponse | |
| 0x7B | réponse MSP (lecture d'identifiant) | `RxTxEndpoint.cpp:31-51` |
| 0x7C en diffusion | configuration VTX, si la bande n'est pas 0 | `lib/VTX/devVTX.cpp:79-103` |
| 0x02, 0x03, 0x07, 0x08, 0x0D, 0x1E, 0x21, 0x80 | seulement en mode MAVLink, par conversion | `lib/MAVLink/MAVLink.cpp` |

- Les trames **0x1C et 0x1D ne sont ni définies ni produites** dans cette version.
- Comme tout le reste, la trame 0x14 n'est écrite sur le port qu'à la réception de la trame suivante de la
  radiocommande.

### 10.2 Trames relayées depuis le récepteur

Toute trame CRSF reçue par radio est remise au routeur (`src/tx_main.cpp:1536-1561`) :

- type inférieur à 0x28 : diffusée vers la radiocommande (`CRSFRouter.cpp:61-87`). Types définis :
  0x02 GPS, 0x03 heure GPS, 0x07 variomètre, 0x08 batterie, 0x09 altitude barométrique, 0x0A vitesse air,
  0x0C régime, 0x0D température, 0x0E éléments, 0x1E attitude, 0x21 mode de vol, 0x80 ArduPilot ;
- type étendu : remis au port qui connaît la destination, donc à la radiocommande pour 0xEA ou 0xEF.

Le récepteur produit lui-même 0x08 ou 0x0E (tension mesurée) et 0x09 (baromètre) s'il en a le matériel
(`lib/AnalogVbat/devAnalogVbat.cpp:182-206`, `lib/Baro/devBaro.cpp:108-112`).

### 10.3 Statistiques de liaison 0x14

Trame : `C8 0C 14`, 10 octets, CRC ; 14 octets au total. La structure à 11 octets (second RSSI descendant)
existe mais seuls 10 sont envoyés (`CRSFRouter.cpp:118-124`, `crsf_protocol.h:394-411`).

| Octet de charge | Champ | Unité et origine |
|---|---|---|
| 0 | RSSI montant antenne 1 | dBm en **octet signé** (exemple 0xBA = −70) ; mesuré par le récepteur |
| 1 | RSSI montant antenne 2 | idem |
| 2 | qualité de lien montante | 0 à 100 % ; mesurée par le récepteur |
| 3 | rapport signal/bruit montant | dB signé |
| 4 | antenne active du récepteur | 0 ou 1 |
| 5 | mode RF | **valeur de l'énumération des cadences**, pas un index 0-n |
| 6 | puissance d'émission du module | index CRSF, puissance **instantanée** |
| 7 | RSSI descendant | dBm en octet signé ; mesuré par le module |
| 8 | qualité de lien descendante | % ; **en version CE : taux de succès de l'écoute avant émission**, pas la télémétrie |
| 9 | rapport signal/bruit descendant | dB signé |

Sources : `src/tx_main.cpp:137-166, 254-257, 503, 694-699`, `lib/POWERMGNT/POWERMGNT.cpp:284`.

- Le commentaire de l'en-tête annonce des RSSI « dBm × −1 », mais le code range bien la valeur négative.
- Rapport signal/bruit : valeur brute divisée par 4 sur SX1280 (`lib/SX1280Driver/SX1280.h:12`).
- Octet 8 hors CE : pourcentage des paquets de télémétrie attendus effectivement reçus.
- Après une perte de liaison, la qualité montante garde sa dernière valeur jusqu'à 3 s (d'autant moins
  qu'elle était basse) puis tombe à 0 (`src/tx_main.cpp:1386-1397`).

Index de puissance (`POWERMGNT.cpp:7-24`) :

| Index | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|---|
| mW | 0 | 10 | 25 | 100 | 500 | 1000 | 2000 | 250 | 50 |

Mode RF (`include/common.h:79-116`) : pour le 2,4 GHz, voir la colonne `rf_Mode` du tableau 1.3.
Autres valeurs définies : 20 (25 Hz), 22 (100 Hz), 25 (200 Hz), 26 (200 Hz 8 voies), 34 à 36 (FSK) ;
0 à 11 pour le 900 MHz ; 100 et 101 pour le double bande.

### 10.4 Constantes de `include/crsf_protocol.h`

Types de trame (lignes 54-90) :

| Valeur | Nom |
|---|---|
| 0x02 | GPS |
| 0x03 | GPS_TIME |
| 0x07 | VARIO |
| 0x08 | BATTERY_SENSOR |
| 0x09 | BARO_ALTITUDE |
| 0x0A | AIRSPEED |
| 0x0B | HEARTBEAT |
| 0x0C | RPM |
| 0x0D | TEMP |
| 0x0E | CELLS |
| 0x14 | LINK_STATISTICS |
| 0x16 | RC_CHANNELS_PACKED |
| 0x1E | ATTITUDE |
| 0x21 | FLIGHT_MODE |
| 0x28 | DEVICE_PING |
| 0x29 | DEVICE_INFO |
| 0x2B | PARAMETER_SETTINGS_ENTRY |
| 0x2C | PARAMETER_READ |
| 0x2D | PARAMETER_WRITE |
| 0x2E | ELRS_STATUS |
| 0x32 | COMMAND |
| 0x3A | HANDSET |
| 0x78 | KISS_REQ |
| 0x79 | KISS_RESP |
| 0x7A | MSP_REQ |
| 0x7B | MSP_RESP |
| 0x7C | MSP_WRITE |
| 0x80 | ARDUPILOT_RESP |

Sous-commandes (lignes 92-100) : 0x10 commande « RX » ; 0x01 appairage ; 0x05 sélection de modèle ;
0x10 sous-type « timing » de la trame 0x3A.

Adresses (lignes 108-125) :

| Valeur | Nom |
|---|---|
| 0x00 | BROADCAST |
| 0x10 | USB |
| 0x12 | BLUETOOTH_WIFI |
| 0x80 | TBS_CORE_PNP_PRO |
| 0x8A | RESERVED1 |
| 0xC0 | CURRENT_SENSOR |
| 0xC2 | GPS |
| 0xC4 | TBS_BLACKBOX |
| 0xC8 | FLIGHT_CONTROLLER (et octet de synchro) |
| 0xCA | RESERVED2 |
| 0xCC | RACE_TAG |
| 0xEA | RADIO_TRANSMITTER |
| 0xEC | CRSF_RECEIVER |
| 0xEE | CRSF_TRANSMITTER |
| 0xEF | ELRS_LUA |

## 11. Ce qu'il faut respecter pour ne pas perturber le module

1. Trames de 64 octets au plus ; synchro 0xC8 ou 0xEE ; CRC8 0xD5.
2. Émettre sans interruption : le module ne parle qu'en réponse, coupe la radio après 1 s sans trame de
   voies et repart en recherche de débit après une fenêtre de 1 s sans majorité de trames bonnes.
3. Commencer par des trames de voies : sans elles le module peut émettre des voies à 0.
4. Envoyer la commande « modèle » (0x32, 0x10, 0x05) dès la connexion : sinon 2,5 à 4 s sans émission.
   Numéro de 0 à 63 uniquement. La renvoyer à chaque reconnexion.
5. Origine toujours 0xEA.
6. Analyseur en flux côté radiocommande : une trame du module peut être coupée et reprise après la trame
   suivante de la radiocommande.
7. Ignorer les types inconnus : 0x3A, 0x7C en diffusion, télémétries diverses.
8. Une requête à la fois ; attendre la réponse avant la suivante. Aucun limiteur de cadence dans le code,
   mais la file d'émission (256 octets) et la file radio (256 octets) jettent les trames les plus anciennes.
9. Après une écriture : attendre environ 200 ms, relire le champ, ses frères et le dossier parent.
10. Lecture par morceaux : vérifier que « morceaux restants » décroît de 1 ; sinon reprendre à 0.
11. Ne jamais demander un morceau au-delà du dernier ; ne jamais écrire un index d'option absent ou vide.
12. Repérer les paramètres par leur nom : les numéros dépendent de la cible et de la version.
13. Commandes : écrire 1 pour lancer, 4 pour confirmer, 5 pour annuler, 6 pour interroger et pour obtenir
    les morceaux suivants d'une réponse.
14. Voie 5 = armement avec la trame de 24 octets ; la trame de 25 octets avec octet d'état permet de
    commander l'armement sans passer par la voie 5. Dans les cadences à 4 voies (Wide, Hybrid), la voie 5
    n'est de toute façon jamais transmise en proportionnel et les voies 6 à 12 sont à basse résolution :
    pour plus de 4 voies proportionnelles il faut une cadence « Full » (100 Hz Full à 115200).
15. RSSI en octets signés ; l'octet 8 de la trame 0x14 n'est pas une qualité de télémétrie en version CE.
16. « Enable WiFi » arrête la radio ; l'annulation redémarre le module. L'écriture de la phrase
    d'appairage redémarre aussi le module.
17. À 115200 et 250 Hz les morceaux ne font que 6 octets : la lecture complète des 20 paramètres demande
    environ 135 requêtes, contre 25 avec des morceaux de 56 octets (400000 bauds jusqu'à 250 Hz, ou
    115200 bauds à 50 Hz).

18. Ne pas envoyer au module d'autres trames non étendues que les voies (0x16) : tout type inférieur à
    0x28 qu'il ne traite pas est relayé par radio vers le récepteur et son contrôleur de vol
    (`lib/CrsfProtocol/CRSFRouter.cpp:48-58, 79-86`).
19. Établir le dialogue CRSF avant l'échéance du WiFi automatique si elle est configurée (voir 1.7) :
    sinon le module passe en WiFi et n'émet plus jusqu'au redémarrage.

## Annexe A. Trames d'exemple (calculées)

| Usage | Octets |
|---|---|
| Découverte en diffusion | `C8 04 28 00 EA 54` |
| Découverte du module | `C8 04 28 EE EA 97` |
| Lecture paramètre 1, morceau 0 | `C8 06 2C EE EA 01 00 86` |
| Lecture paramètre 0 (racine) | `C8 06 2C EE EA 00 00 8D` |
| Écriture paramètre 7 = 2 | `C8 06 2D EE EA 07 02 75` |
| Demande d'état 0x2E | `C8 06 2D EE EA 00 00 3B` |
| Effacement des drapeaux critiques | `C8 06 2D EE EA 2E 00 EC` |
| Appairage, sans CRC interne | `C8 06 32 EE EA 10 01 8E` |
| Appairage, avec CRC interne | `C8 07 32 EE EA 10 01 14 EB` |
| Modèle 0, avec CRC interne | `C8 08 32 EE EA 10 05 00 DC 4D` |
| Modèle 0, sans CRC interne | `C8 07 32 EE EA 10 05 00 6B` |
| Modèle 1, avec CRC interne | `C8 08 32 EE EA 10 05 01 66 09` |
| Modèle 3, avec CRC interne | `C8 08 32 EE EA 10 05 03 A8 C5` |
| Récepteur en mode appairage | `C8 06 32 EC EA 10 01 04` |
| Voies au neutre, 24 octets | `C8 18 16 E0 03 1F F8 C0 07 3E F0 81 0F 7C E0 03 1F F8 C0 07 3E F0 81 0F 7C AD` |
| Voies au neutre, 25 octets, désarmé | `C8 19 16 E0 03 1F F8 C0 07 3E F0 81 0F 7C E0 03 1F F8 C0 07 3E F0 81 0F 7C 00 49` |
| Lecture de l'identifiant (MSP) | `C8 09 7A EE EA 30 01 2D 00 2C 3F` |
| Phrase « my phrase » (MSP) | `C8 12 7C EE EA 30 0A 2D 01 6D 79 20 70 68 72 61 73 65 0F E2` |

Les CRC internes ci-dessus supposent l'étendue « du type au dernier octet de commande » (non établi, voir
8.2) ; ExpressLRS ne les vérifie pas.

## Annexe B. Points non établis par le code

1. Étendue du CRC interne 0xBA des commandes 0x32 : absent des sources, jamais vérifié par ExpressLRS.
2. Sens d'application du décalage de la trame 0x3A par la radiocommande : seul le calcul côté module est
   connu.
3. Options réellement flashées dans le module : phrase d'appairage, `wifi-on-interval`, `tlm-interval`,
   retouches éventuelles de `options.json` ou `hardware.json`.
4. Chaînes exactes de version et de commit du binaire officiel (dépendent de la compilation).
5. Capacité réelle des tampons UART de l'ESP8266 et comportement pendant les écritures en mémoire flash
   (bibliothèque Arduino, hors de l'archive).
6. Émissions du chargeur de démarrage de l'ESP8266 sur la broche TX à la mise sous tension (hors de
   l'archive).
7. Premier passage du chien de garde UART : analysé d'après l'arithmétique non signée, non essayé.
8. Débits réels des échanges de paramètres avec le récepteur.
9. Ordre d'octets de min et max pour UINT16 et INT16, et format FLOAT : types inutilisés en 4.1.0.
10. Fenêtre où la taille de morceau est fausse juste après la connexion, quand la cadence mémorisée dépasse
    la limite du débit : déduite du code, non essayée.
11. Seuil de 50 trames/s conseillé pour le verrouillage du débit : déduction, pas une constante du code.
