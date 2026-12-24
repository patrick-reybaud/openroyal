#ifndef FONT5X7_H
#define FONT5X7_H
#include <stdint.h>

/* Glyphes 5 colonnes x 7 lignes, bit 0 = ligne du haut. ASCII 0x20..0x5F ; les minuscules passent en majuscules. */
extern const uint8_t font_index[64];
extern const uint8_t font_glyphs[][5];

#endif
