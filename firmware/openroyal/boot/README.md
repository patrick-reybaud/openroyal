# OpenRoyal — chargeur de démarrage du MSP430F2618

Le MSP430F149 d'origine portait le chargeur de Multiplex ; il est parti avec la puce. Celui-ci le remplace sur le
MSP430F2618 : il possède le vecteur de reset, démarre l'application, et permet de la mettre à jour par la prise
multifonction de la radio, sans sonde JTAG. Il sert aussi de passerelle entre cette prise et le module HF, pour
programmer le module ExpressLRS sans ouvrir la radio.

**État : écrit dans la radio par la sonde le 24/12/2026.** Sur la puce, il a fait ce qu'on en voit sans cordon :
interrupteur sur arrêt, il passe la main à l'application, qui se met en veille. Le dialogue par la prise
multifonction (mise à jour, passerelle vers le module) n'a tourné que dans le simulateur du microcontrôleur
(`../tools/msp430emu.c`), face à l'outil PC réel, voir « Ce qui est vérifié » : le cordon
(`hardware/cordon_pc_din/`) n'est pas fabriqué. Relevé par la sonde, radio éteinte et sans cordon : la ligne de
réception P3.5 est à l'état bas, donc pas de cordon vu ; à confirmer radio allumée (l'application doit démarrer
tout de suite, sans les 30 s d'attente LED allumée).

```
make                # ../build/boot/openroyal-boot.hex : 2,6 Ko sur les 4 Ko réservés
make -C .. test-boot    # l'essai sur PC, une minute
```

## Partage de la flash

Une seule définition, `../src/flashmap.h`, lue par les scripts d'édition de liens, les Makefile et les outils PC.

| Zone | Adresses | Taille | Contenu |
|---|---|---|---|
| Mémoire d'information D, C, B | 0x01000–0x010BF | 192 o | libre, jamais écrite par OpenRoyal |
| Mémoire d'information A | 0x010C0–0x010FF | 64 o | étalonnage d'usine de TI (oscillateur, convertisseur) : jamais écrite |
| RAM | 0x01100–0x030FF | 8 Ko | ses deux premiers mots portent la demande faite au chargeur |
| Application, partie basse | 0x03100–0x0EFFF | 48 896 o | constantes, routines d'interruption, code |
| – descripteur | 0x0EFB8 | 8 o | signature, étendue et somme de contrôle de l'application |
| – vecteurs | 0x0EFC0 | 64 o | table des vecteurs de l'application ; le dernier mot est son point d'entrée |
| **Chargeur** | 0x0F000–0x0FFFF | 4 096 o | code, relais des interruptions, vecteur de reset |
| Application, partie haute | 0x10000–0x19FFF | 40 960 o | code |
| Réglages et modèles | 0x1A000–0x1FFFF | 24 576 o | 48 segments de 512 o : réglages, mixages, 36 modèles, 10 de réserve |

Pourquoi ce partage :

- **Le chargeur est en haut de la flash basse**, avec le vecteur de reset, et n'efface jamais ses propres segments.
  Une mise à jour coupée en plein milieu laisse donc toujours un chargeur qui répond. Le chargeur Multiplex, lui,
  effaçait le segment du vecteur de reset et le réécrivait ensuite.
- **Les vecteurs d'interruption sont dans le segment du chargeur** : c'est le microcontrôleur qui le veut. Chaque
  interruption y arrive sur un relais d'une instruction, qui saute à l'adresse rangée dans la table de l'application
  (`start.S`). Coût : 3 cycles par interruption.
- **L'application occupe les deux côtés du chargeur.** Le processeur ne range que des adresses de 16 bits dans ses
  vecteurs : routines d'interruption et constantes restent sous 64 Ko, le reste du code déborde au-dessus. Elle est
  compilée en modèle mémoire large (adresses de 20 bits) : 1,2 Ko de plus que sur le MSP430F149 pour le même code, et
  91 Ko disponibles au lieu de 49,6.
- **Les données sont tout au bout**, loin du programme : il peut grossir de 40 Ko sans les déplacer, et une mise à
  jour ne les touche jamais. La zone passe de 22 à 48 segments, soit 36 mémoires de modèles au lieu de 17, et 10
  segments libres pour réécrire sans avoir à effacer pendant l'émission.

## Ce qu'il fait à chaque reset

Le microcontrôleur est alimenté en permanence ; l'interrupteur de la radio n'est qu'une entrée, et l'application
provoque un reset à chaque mise en marche. Le chargeur passe donc à chaque fois, et décide ainsi :

1. demande laissée en RAM (0x1100, deux mots dont le second est le complément du premier) : `BOOT_REQUEST_STAY`,
   rester dans le chargeur ; `BOOT_REQUEST_RUN`, démarrer l'application même cordon branché ;
2. pas d'application (signature absente ou point d'entrée vierge) : rester ;
3. interrupteur sur arrêt : démarrer l'application, qui met la radio en veille ;
4. cordon PC branché, c'est-à-dire P3.5 à l'état haut pendant une milliseconde : rester. Si aucune demande
   valable n'arrive dans les 30 s, l'application est démarrée : une broche lue à tort à l'état haut retarde la mise
   en marche, elle ne bloque pas la radio. Après une première demande valable, le chargeur reste sans limite ;
5. sinon démarrer l'application.

C'est la règle du chargeur Multiplex : **cordon branché, on met en marche, et la radio attend**, LED allumée, écran
éteint. Tant qu'il ne reste pas, le chargeur ne touche qu'au chien de garde : l'application trouve le
microcontrôleur dans son état de reset.

Quand il reste, il règle l'horloge (quartz de 8 MHz, oscillateur interne à 8 MHz en secours), les ports comme le
faisait le chargeur d'origine (HF coupée, P2.1 à l'état bas, LED allumée ; relevé dans la sauvegarde du 1.40) et la
liaison série de la prise à 19 200 bauds. L'interrupteur remis sur arrêt le fait sortir. Sans application, il reste
quoi qu'il arrive : la radio consomme alors quelques milliampères en permanence, à ne pas laisser des semaines.

## Protocole

`protocol.h` ; l'outil PC est `tools/openroyal_flash.py`. Une demande du PC, une réponse de la radio :

```
demande : A5  commande  longueur (2)  données  CRC-16 (2)
réponse : 5A  état      longueur (2)  données  CRC-16 (2)
```

| Demande | Effet |
|---|---|
| `INFO` | version, identifiant de la puce, limites des zones, application présente ou non, état de l'horloge |
| `ERASE` adresse | efface le segment, contrôle qu'il est vierge |
| `WRITE` adresse, 1 à 256 octets | écrit, relit |
| `READ` adresse, nombre | rend les octets |
| `CRC` adresse, nombre | rend le CRC-16 de la zone |
| `BAUD` diviseur, modulation | change de débit ; sans demande valable au nouveau débit pendant 2 s, retour à 19 200 |
| `RUN` | démarre l'application |
| `MODULE` débit, octets | met le module HF sous tension, lui envoie les octets, rend ce qu'il répond en 300 ms |
| `BRIDGE` débit | relie la prise au module HF dans les deux sens ; on en sort par l'interrupteur |

Le chargeur n'efface et n'écrit que l'application et les données : ni lui-même, ni la mémoire d'information.
Il lit tout. Le débit commence à 19 200 bauds, que le chargeur d'origine utilisait dans les deux sens ; l'outil
demande ensuite 115 200 et y reste si l'échange passe, sinon revient à 19 200. Raison : vers le PC, le chargeur
d'origine n'émettait qu'à 19 200 bauds (le firmware d'origine sortait aussi une trame à 38 400 par la même broche),
à travers deux étages à transistors dont la bande passante n'est pas connue. Il recevait, lui, à 115 200.

Une mise à jour (`openroyal_flash.py flash`) efface d'abord le dernier segment de la partie basse de l'application,
celui du descripteur et des vecteurs, et l'écrit en dernier, après vérification de tout le reste. Entre les deux, la
radio n'a pas d'application valable et reste dans le chargeur : interrompue, la mise à jour se recommence.

## Ce qui est vérifié, et comment

`make -C .. test-boot` (`../tests/test_boot.py`) : le binaire du chargeur tourne dans le simulateur du MSP430F2618,
sa liaison série reliée à un pseudo-terminal, à la cadence réelle ; l'outil PC lui parle comme à la radio.

- prise de contact ; horloge sur le quartz ; refus de démarrer une application absente ;
- refus d'effacer ou d'écrire le chargeur, le vecteur de reset, la mémoire d'information, hors de la flash ;
- mise à jour complète à 115 200 bauds (98 segments en 16 s), relue ; seconde mise à jour sans rien à écrire ;
- mise à jour interrompue : pas d'application valable, le chargeur ne la démarre pas, la reprise aboutit ;
- réglages et modèles écrits puis relus à l'identique, application intacte ;
- démarrage de l'application cordon branché ; sans cordon, l'application démarre seule ; cordon vu mais PC muet,
  elle démarre au bout de 30 s ;
- passerelle : 12 000 octets d'une traite, revenus identiques d'un module simulé qui renvoie ce qu'il reçoit ;
- aucun octet perdu par le chargeur (le simulateur compte un octet non lu avant l'arrivée du suivant).

`make -C .. test-complet` : l'image complète (chargeur, réglages, application avec sa vraie couche matérielle) :
mise en marche, relais des interruptions, arrêt par l'interrupteur, veille, réveil, redémarrage par le chargeur.

Deux défauts ont été trouvés ainsi et corrigés : la passerelle lisait son débit dans un tampon déjà recouvert par
la réponse, et l'application émettait sa trame CRSF depuis une variable locale (`../app/app.c`).

## Ce qui n'est pas vérifié

Le simulateur est écrit d'après les notices de TI (SLAU144, SLAS541, SLAU320). Ce qu'elles ne disent pas, ou que
j'ai mal lu, ne se verra que sur la radio :

1. **Horloge.** La carte n'a pas de quartz 32 kHz, et la notice dit qu'un défaut d'oscillateur retient le
   processeur sur l'oscillateur interne. Le chargeur met ACLK sur l'oscillateur lent interne, ce qui devrait lever
   ce défaut ; la notice ne le dit pas en toutes lettres. Dans tous les cas le processeur tourne à 8 MHz à 1 % près
   et la liaison série sur le quartz. `openroyal_flash.py info` affiche ce que le chargeur a constaté.
2. **Niveaux et débit de la prise.** Le cordon n'existe pas encore ; voir `hardware/cordon_pc_din/README.md`.
3. **Détection du cordon.** P3.5 doit se lire à l'état bas sans cordon. C'était le cas avec le chargeur d'origine,
   qui appliquait la même règle sur la même broche. Signe du contraire : sans cordon, la radio reste 30 s LED
   allumée et écran éteint avant de démarrer.
4. **Écriture en flash** : cadence (SMCLK / 22 = 364 kHz) et durées viennent de la fiche technique.

## Fichiers

| Fichier | Rôle |
|---|---|
| `boot.c` | décision au reset, horloge, liaison série, flash, passerelle |
| `start.S` | point d'entrée, relais des interruptions, table des vecteurs |
| `protocol.h` | protocole, commun au chargeur et à l'outil PC (qui le lit) |
| `boot.ld.in` | édition de liens ; les adresses viennent de `../src/flashmap.h` |
| `../src/flashmap.h` | partage de la mémoire |
| `../tools/flashmap.py`, `../tools/gen_ld.py`, `../tools/add_crc.py` | lecture du partage, script d'édition de liens de l'application, descripteur |
| `../tests/test_boot.py` | essai sur PC |
| `tools/openroyal_flash.py` (racine du dépôt) | outil PC : mise à jour, réglages et modèles, passerelle, module ExpressLRS |
