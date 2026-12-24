#ifndef FONT3X5_H
#define FONT3X5_H
#include <stdint.h>

/* Glyphes 3 colonnes x 5 lignes, bit 0 = ligne du haut. Ordre : 0-9, A-Z, puis espace . : - = + ? */
#define FONT3X5_SPACE 36U
#define FONT3X5_UNKNOWN 42U
extern const uint8_t font3x5_glyphs[][3];

#endif
