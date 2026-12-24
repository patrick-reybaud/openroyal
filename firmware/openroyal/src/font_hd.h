/*
 * OpenRoyal - polices de l'écran Sharp LS027B7DH01, à sa résolution (tools/gen_font_hd.py).
 * Lettres dérivées de Terminus Font (licence SIL OFL 1.1), pictogrammes propres au projet.
 */
#ifndef FONT_HD_INCLUDED
#define FONT_HD_INCLUDED
#include <stdint.h>

#define FONT_HD_W 14U /* cellule de la police principale */
#define FONT_HD_H 28U
#define FONT_HD_SMALL_W 10U
#define FONT_HD_SMALL_H 18U

/* Police principale : ASCII 0x20..0x7E, puis lettres accentuées, puis pictogrammes (codes 1 à 13 des chaînes) */
#define FONT_HD_ACCENTS 17U
#define FONT_HD_ICONS   13U
/* Petite police : 0-9, A-Z, puis espace . : - = + ? */
#define FONT_HD_SMALL_SPACE   36U
#define FONT_HD_SMALL_UNKNOWN 42U

/* Glyphe n d'une police : mots font_hd_data[index[n]] à font_hd_data[index[n + 1]] exclu. Premier mot : première
 * ligne encrée (octet bas) et première colonne encrée (octet haut). Mots suivants : 12 bits de points, celui de
 * gauche en poids fort, et dans les 4 bits bas le nombre de lignes identiques - 1. */
extern const uint16_t font_hd_data[];
extern const uint16_t font_hd_main[];
extern const uint16_t font_hd_small[];
extern const uint8_t font_hd_latin1[FONT_HD_ACCENTS];

#endif
