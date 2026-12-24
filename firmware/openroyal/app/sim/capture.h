/*
 * OpenRoyal - capture de l'écran sur PC, pour le simulateur et l'outil des mémoires de démonstration.
 * L'image est dessinée tranche par tranche comme sur la radio, puis relevée point par point dans le tampon de rendu :
 * 132 x 64 pour l'écran d'origine, 400 x 240 pour l'écran Sharp (les 10 points de chaque bord sont cachés par le
 * boîtier).
 */
#ifndef CAPTURE_H
#define CAPTURE_H

#include <stdio.h>
#include <string.h>
#include "../draw.h"

#if LCD_LS027
#define SCREEN_W 400U
#define SCREEN_H 240U
#define SCREEN_LEFT 10U /* LCD_LEFT par défaut de ../src/hd.c */
#else
#define SCREEN_W GFX_WIDTH
#define SCREEN_H GFX_HEIGHT
#endif

static unsigned char screen[SCREEN_H][SCREEN_W]; /* 1 = point noir */

/* Relève la tranche qui vient d'être dessinée */
static void capture_step(const unsigned step)
{
#if LCD_LS027
	for (unsigned line = 0; line < HD_BAND_LINES; ++line)
		for (unsigned x = 0; x < SCREEN_W; ++x)
			screen[step * HD_BAND_LINES + line][x] = !(hd_band[line * HD_LINE_PITCH + x / 8U] >> (7U - x % 8U) & 1U);
#else
	for (unsigned x = 0; x < GFX_WIDTH; ++x)
		for (unsigned bit = 0; bit < 8U; ++bit)
			screen[step * 8U + bit][x] = (gfx_page_buffer[x] >> bit) & 1U;
#endif
}

/* Point noir ou non à la position (x, y) de la grille de 132 x 64 unités : sur l'écran Sharp, au milieu de l'unité */
static inline bool capture_lit(const unsigned x, const unsigned y)
{
#if LCD_LS027
	return screen[gfx_hd_y((uint8_t)y) + 1][SCREEN_LEFT + (unsigned)gfx_hd_x((uint8_t)x) + 1U];
#else
	return screen[y][x];
#endif
}

/* Copie dans `out`, mis à zéro ailleurs, la zone de l'écran donnée en unités de la grille */
static inline void capture_copy(unsigned char out[SCREEN_H][SCREEN_W], const unsigned x, const unsigned y,
                                const unsigned width, const unsigned height)
{
#if LCD_LS027
	const unsigned left = SCREEN_LEFT + (unsigned)gfx_hd_x((uint8_t)x), right = SCREEN_LEFT + (unsigned)gfx_hd_x((uint8_t)(x + width));
	const unsigned top = (unsigned)gfx_hd_y((uint8_t)y), bottom = (unsigned)gfx_hd_y((uint8_t)(y + height));
#else
	const unsigned left = x, right = x + width, top = y, bottom = y + height;
#endif
	memset(out, 0, SCREEN_H * SCREEN_W);
	for (unsigned row = top; row < bottom; ++row)
		memcpy(&out[row][left], &screen[row][left], right - left);
}

static inline void capture_write(FILE *const file)
{
	fprintf(file, "P1\n%u %u\n", SCREEN_W, SCREEN_H);
	for (unsigned y = 0; y < SCREEN_H; ++y) {
		for (unsigned x = 0; x < SCREEN_W; ++x)
			fputc(screen[y][x] ? '1' : '0', file);
		fputc('\n', file);
	}
}

#endif
