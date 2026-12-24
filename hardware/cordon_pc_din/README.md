# Cordon PC pour la prise multifonction (USB-série)

Sert à joindre le chargeur de la radio par la prise DIN, pour mettre à jour le firmware sans la sonde JTAG,
sauvegarder les réglages et modèles, et programmer le module HF. **Jamais fabriqué ni essayé sur cette radio**
(23/12/2026).

Le chargeur n'est plus celui de Multiplex : avec le MSP430F2618, c'est celui de `firmware/openroyal/boot/`, qui
utilise les mêmes broches et la même règle d'entrée (cordon branché, puis mise en marche). L'outil PC existe :
`tools/openroyal_flash.py`, `./scripts/update.sh`. Tout a été essayé sur PC contre le chargeur simulé ; rien de ce
qui est électrique ne l'a été.

![Schéma de câblage](cordon_pc_din.svg)

## Câblage

| Prise DIN | Rôle côté radio | Adaptateur USB-série 3,3 V |
|---|---|---|
| 3 | masse | GND |
| 4 | émission série (P3.4 par T3 et T2) | RXD |
| 7 | réception série (P3.5) | TXD, par une résistance de 1 kΩ |
| 1, 2, 5, 6, centre | voir ci-dessous | rien |

Les broches 5 V et 3,3 V de l'adaptateur ne se branchent pas : la radio a son accu.

Matériel : une fiche DIN mâle 7 broches (270°), un adaptateur USB-série à niveaux 3,3 V (CP2102, FT232…),
du câble 3 conducteurs, une résistance de 1 kΩ.

## Brochage de la prise

Prise vue de l'extérieur, détrompeur en bas, en tournant dans le sens horaire depuis le détrompeur :
**6, 1, 4, 2, 5, 3, 7**. C'est aussi ce que l'on voit sur la fiche mâle côté soudures ; les numéros sont en général
moulés sur la fiche.

| Broche | Fonction | Source |
|---|---|---|
| 1 | + accu direct (charge) | wiki |
| 2 | + accu quand la radio est en marche | wiki |
| 3 | masse | wiki |
| 4 | signal à double sens : émission série, PPM, entrée écolage | wiki + relevé du 21/11/2026 (3ᵉ broche en sens horaire, vers T1) |
| 5 | coupe le module HF si reliée à la masse (HF_EN) | wiki + relevé du 06/12/2026 (3ᵉ broche en sens trigonométrique) |
| 6 | non utilisée | wiki |
| 7 | réception série ; lue à la mise en marche, état haut = PC présent | wiki + code du chargeur (P3.5) |

Les deux relevés de pistes faits sur la carte tombent sur les broches 4 et 5 du wiki : le brochage est donc recoupé
pour ces deux-là. Les broches 1, 2, 3 et 7 viennent du wiki seul.

## Pourquoi ce câblage

- Le chargeur règle sa liaison série sur P3.4 (émission) et P3.5 (réception), 19 200 bauds 8N1 au départ, puis
  115 200 si l'outil constate que ce débit passe dans les deux sens (sinon il reste à 19 200). Il tient HF_EN à
  l'état bas : pas d'émission HF pendant une mise à jour, la broche 5 reste libre.
- Le cordon série du wiki (deux transistors BC546, port RS232) inverse deux fois : la liaison est donc en TTL non
  inversé, repos à l'état haut, ce que fournit directement un adaptateur USB-série.
- La résistance de 1 kΩ : OpenRoyal en marche tient P3.5 en sortie à 0. Un cordon branché radio allumée mettrait
  la sortie de l'adaptateur en opposition ; la résistance limite le courant à 3 mA. Le cordon série du wiki attaque
  cette broche à travers 10 kΩ, la radio s'en accommode donc.

## À contrôler au voltmètre avant de brancher l'adaptateur

Pointe noire sur la broche 3.

| Mesure | Attendu | Si ce n'est pas le cas |
|---|---|---|
| Broche 1, radio éteinte | tension de l'accu | le comptage est parti du mauvais côté |
| Broche 2, radio éteinte puis en marche | 0 V, puis tension de l'accu | idem |
| Broche 4, radio en marche | 3,6 V au plus | au-delà de 5 V : pont diviseur (10 kΩ en série, 10 kΩ vers la masse) avant RXD |
| Broche 7, radio en marche | proche de 0 V | ne pas brancher, relever le circuit |

Le niveau haut de la broche 4 dépend du rail qui alimente T2, non relevé. Le cordon USB du wiki s'y branche en
direct, mais il n'a été essayé que sur Cockpit MM et Cockpit SX.

Point ouvert : le cordon série du wiki tire la broche 7 vers la tension de l'accu. Si la radio divise ce signal
avant P3.5, 3,3 V peuvent ne pas suffire à être lus comme un état haut. Signe : la radio démarre normalement malgré
le cordon. Remède : adaptateur en 5 V, ou étage à transistor comme sur le wiki.

## Entrée en mode chargeur

1. Radio éteinte, brancher le cordon sur la radio et l'adaptateur sur le PC (sa sortie TXD doit être à l'état haut
   avant la mise en marche).
2. Mettre la radio en marche : LED rouge, écran éteint. Le chargeur attend.
3. Remettre l'interrupteur sur arrêt fait sortir du chargeur.

Ensuite : `./scripts/update.sh` (mise à jour), `python3 tools/openroyal_flash.py info` (premier contrôle : il
affiche la version du chargeur et l'état de son horloge). Protocole : `firmware/openroyal/boot/README.md`.

## Ce qui reste incertain côté radio

- **Débit vers le PC.** P3.4 attaque la prise à travers deux étages à transistors (T3, T2). Le chargeur d'origine
  n'y émettait qu'à 19 200 bauds, le firmware d'origine à 38 400 : rien ne dit que 115 200 y passe. L'outil
  l'essaie et se replie de lui-même ; une mise à jour complète prend alors une à deux minutes au lieu de 16 s.
- **Ports en mode chargeur.** Le nouveau chargeur les règle comme l'ancien (relevé dans la sauvegarde du 1.40) :
  P2.0 et P2.1 à l'état bas, LED allumée, P1.5 laissée en entrée.
- **Passerelle vers le module HF** : à 115 200 bauds dans les deux sens, même réserve ; `--module-baud 38400` sinon.

## Sources

- https://wiki.rc-network.de/wiki/Multiplex_DatenkabelRoyalPro — brochage, cordon série à transistors, mise en route
- https://wiki.rc-network.de/wiki/Multiplex_USB_PC_Kabel — cordon USB à CP2102 (broches 3, 4, 7)
- https://wiki.rc-network.de/wiki/Multiplex_RoyalPro_LS_Kabel — broche 4 en entrée écolage, à collecteur ouvert
- `analysis/FIRMWARE_NOTES.md` (chargeur), `analysis/HARDWARE_MAP.md` § 5 et relevés des 21/11 et 06/12/2026
