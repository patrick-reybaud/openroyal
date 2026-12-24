/*
 * OpenRoyal - les fonctions de gfx.h pour l'écran Sharp LS027B7DH01 (LCD_LS027=1), à la place de gfx.c.
 *
 * L'interface place ses éléments sur une grille de 132 x 64 unités, celle de l'écran d'origine, mais chacun est
 * dessiné aux points de l'écran : une unité vaut 17/6 de point en largeur (une cellule de texte de 6 unités = 17
 * points) et 15/4 en hauteur (une ligne de texte de 8 unités = 30 points). Un trait d'une unité d'épaisseur
 * devient un trait fin de 2 points, un contour aussi ; une surface garde ses proportions.
 */
#include "gfx.h"
#include "font_hd.h"
#include "hd.h"

#if LCD_LS027

#define RULE 2 /* épaisseur d'un trait, en points */

typedef union {
	uint16_t word;
	uint8_t byte[2]; /* octet de poids faible en premier, sur le MSP430 comme sur les PC de test */
} split_s;

/* Les deux conversions sont appelées pour chaque élément de chaque bande : elles lisent une table, sans multiplication
 * ni décalage (un décalage de plusieurs bits est une boucle sur le MSP430). */

/* Plafond de x / 6, pour x de 0 à 138 */
#define SIXTH(n) n, n, n, n, n, n
static const uint8_t sixth_up[] = {0,
	SIXTH(1),  SIXTH(2),  SIXTH(3),  SIXTH(4),  SIXTH(5),  SIXTH(6),  SIXTH(7),  SIXTH(8),
	SIXTH(9),  SIXTH(10), SIXTH(11), SIXTH(12), SIXTH(13), SIXTH(14), SIXTH(15), SIXTH(16),
	SIXTH(17), SIXTH(18), SIXTH(19), SIXTH(20), SIXTH(21), SIXTH(22), SIXTH(23)};

/* x unités -> points : 3 + partie entière de 17 x / 6, soit 3 x - plafond(x / 6). Les multiples de 6 tombent
 * exactement tous les 17 points, deux textes alignés sur la grille le restent donc au point près. */
int16_t gfx_hd_x(const uint8_t x)
{
	const int16_t triple = (int16_t)(3 + x + x + x);
	if (x < sizeof sixth_up)
		return (int16_t)(triple - sixth_up[x]);
	const split_s product = {.word = (uint16_t)((x + 5U) * 171U)}; /* (x + 5) / 6 = (x + 5) * 171 / 1024, exact ici */
	return (int16_t)(triple - (int16_t)(product.byte[1] >> 2));
}

/* Partie entière de 15 y / 4, pour y de 0 à 68 (au-delà, le résultat ne tient plus dans un octet) */
#define ROW(n)    (uint8_t)((n) * 15U / 4U)
#define ROW_4(n)  ROW(n), ROW((n) + 1U), ROW((n) + 2U), ROW((n) + 3U)
#define ROW_16(n) ROW_4(n), ROW_4((n) + 4U), ROW_4((n) + 8U), ROW_4((n) + 12U)
static const uint8_t row_top[] = {ROW_16(0U), ROW_16(16U), ROW_16(32U), ROW_16(48U), ROW_4(64U), ROW(68U)};

/* y unités -> points : partie entière de 15 y / 4 */
int16_t gfx_hd_y(const uint8_t y)
{
	if (y < sizeof row_top)
		return row_top[y];
	return (int16_t)(((int16_t)y * 15) >> 2);
}

void gfx_begin(const uint8_t page)
{
	hd_begin(page); /* ici une bande de l'écran, 0 à HD_BANDS - 1 */
}

void gfx_fill(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t height)
{
	int16_t top = gfx_hd_y(y);
	int16_t high = (int16_t)(gfx_hd_y((uint8_t)(y + height)) - top);
	if (height == 1U) { /* trait horizontal, au milieu de sa rangée d'unités */
		top = (int16_t)(top + 1);
		high = RULE;
	}
	if (!hd_visible(top, high))
		return; /* hors de la bande : inutile de calculer les abscisses */
	const int16_t left = gfx_hd_x(x);
	int16_t wide = (int16_t)(gfx_hd_x((uint8_t)(x + width)) - left);
	if (width == 1U) /* trait vertical */
		wide = RULE;
	hd_area(left, top, wide, high, HD_BLACK);
}

void gfx_rect(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t height)
{
	const int16_t top = gfx_hd_y(y), high = (int16_t)(gfx_hd_y((uint8_t)(y + height)) - top);
	if (!hd_visible(top, high))
		return;
	const int16_t left = gfx_hd_x(x);
	hd_frame(left, top, (int16_t)(gfx_hd_x((uint8_t)(x + width)) - left), high, RULE);
}

static uint8_t glyph_of(const char symbol)
{
	if (symbol >= '0' && symbol <= '9')
		return (uint8_t)(symbol - '0');
	if (symbol >= 'A' && symbol <= 'Z')
		return (uint8_t)(symbol - 'A' + 10);
	switch (symbol) {
	case ' ': return FONT_HD_SMALL_SPACE;
	case '.': return FONT_HD_SMALL_SPACE + 1U;
	case ':': return FONT_HD_SMALL_SPACE + 2U;
	case '-': return FONT_HD_SMALL_SPACE + 3U;
	case '=': return FONT_HD_SMALL_SPACE + 4U;
	case '+': return FONT_HD_SMALL_SPACE + 5U;
	default:  return FONT_HD_SMALL_UNKNOWN;
	}
}

/* Petite police : chaque caractère est placé à l'unité près (pas de 4 unités, comme la police 3 x 5 d'origine) */
void gfx_text(uint8_t x, const uint8_t y, const char *string)
{
	const int16_t top = gfx_hd_y(y);
	if (!hd_visible(top, (int16_t)FONT_HD_SMALL_H))
		return;
	for (; *string && x + 3U <= GFX_WIDTH; ++string, x = (uint8_t)(x + 4U))
		hd_glyph(font_hd_small, glyph_of(*string), gfx_hd_x(x), top, 1U);
}

void gfx_number(const uint8_t x, const uint8_t y, uint16_t value, const uint8_t digits)
{
	char buffer[6];
	uint8_t position = digits > 5U ? 5U : digits;
	buffer[position] = '\0';
	while (position) {
		buffer[--position] = (char)('0' + value % 10U);
		value /= 10U;
	}
	gfx_text(x, y, buffer);
}

#endif
