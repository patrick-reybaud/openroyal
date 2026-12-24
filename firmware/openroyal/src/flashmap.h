/*
 * OpenRoyal - partage de la mémoire du MSP430F2618 entre le chargeur, l'application et les données.
 *
 * Seule définition de ces limites. Les scripts d'édition de liens (tools/gen_ld.py, boot/boot.ld.in), les Makefile
 * et les outils PC (tools/flashmap.py) lisent ce fichier : une ligne par valeur, en hexadécimal, sans suffixe.
 *
 *   0x01000-0x010BF  mémoire d'information, segments D, C et B : libres, jamais écrits par OpenRoyal
 *   0x010C0-0x010FF  segment A : étalonnage d'usine de TI (oscillateur, convertisseur), jamais écrit
 *   0x01100-0x030FF  RAM, 8 Ko ; ses deux premiers mots portent la demande faite au chargeur (voir plus bas)
 *   0x03100-0x0EFFF  application, partie basse : constantes, interruptions, code            48 896 octets
 *     0x0EFB8          descripteur de l'application : étendue et somme de contrôle (tools/add_crc.py)
 *     0x0EFC0          vecteurs de l'application, 32 mots ; le dernier est son point d'entrée
 *   0x0F000-0x0FFFF  chargeur : code, relais des interruptions, vecteur de reset              4 096 octets
 *   0x10000-0x19FFF  application, partie haute : code                                         40 960 octets
 *   0x1A000-0x1FFFF  réglages et modèles : 48 segments de 512 octets                          24 576 octets
 *
 * Pourquoi ce partage :
 * - le chargeur possède le segment du vecteur de reset et n'est jamais effacé par lui-même : une mise à jour
 *   interrompue laisse toujours un chargeur qui répond ;
 * - le processeur ne sait ranger que des adresses de 16 bits dans ses vecteurs : interruptions et constantes
 *   restent sous 64 Ko, le reste du code déborde au-dessus (modèle mémoire large) ;
 * - les données sont à la fin de la flash, loin du programme : le programme peut grossir de 40 Ko sans les
 *   déplacer, et une mise à jour ne les touche jamais.
 */
#ifndef FLASHMAP_H
#define FLASHMAP_H

#define MAP_RAM_START      0x1100
#define MAP_RAM_END        0x3100
#define MAP_APP_LOW_START  0x3100
#define MAP_APP_INFO       0xEFB8
#define MAP_APP_VECTORS    0xEFC0
#define MAP_BOOT_START     0xF000
#define MAP_APP_HIGH_START 0x10000
#define MAP_STORE_START    0x1A000
#define MAP_FLASH_END      0x20000

#define MAP_SEGMENT        0x200 /* segment d'effacement de la flash principale */

/* Point d'entrée de l'application : dernier mot de sa table de vecteurs. 0xFFFF : pas d'application. */
#define MAP_APP_ENTRY      (MAP_APP_VECTORS + 62)

/*
 * Descripteur de l'application, 8 octets en MAP_APP_INFO, écrit par tools/add_crc.py :
 *   +0  signature 0x524F (« OR »)
 *   +2  fin de la partie basse occupée (adresse exclue, paire)
 *   +4  taille de la partie haute occupée, en octets (paire)
 *   +6  CRC-16 (polynôme 0x1021, départ 0xFFFF) de la partie basse occupée, de la partie haute occupée, des
 *       vecteurs, puis des 6 premiers octets de ce descripteur
 * L'application le vérifie à la mise en marche ; le chargeur ne démarre qu'une application qui porte la signature.
 */
#define MAP_APP_MAGIC      0x524F

/*
 * Demande au chargeur : deux mots au début de la RAM, lus au reset. L'application y écrit BOOT_REQUEST_STAY puis
 * son complément avant de provoquer un reset pour rester dans le chargeur ; le chargeur y écrit BOOT_REQUEST_RUN
 * pour démarrer l'application même cordon branché. Toute autre valeur est ignorée. La RAM de l'application
 * commence donc 4 octets plus loin.
 */
#define MAP_BOOT_REQUEST   0x1100
#define BOOT_REQUEST_STAY  0xB007
#define BOOT_REQUEST_RUN   0x60A9

#endif
