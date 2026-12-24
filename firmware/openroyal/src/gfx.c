/*
 * OpenRoyal - dessin page par page : voir gfx.h.
 */
#include "gfx.h"
#include "font3x5.h"

#if !LCD_LS027 /* écran Sharp : voir gfx_hd.c */

uint8_t gfx_page_buffer[GFX_WIDTH];
static uint8_t page_top; /* première ligne de la page courante */

void gfx_begin(const uint8_t page)
{
	page_top = (uint8_t)(page * 8U);
	for (uint8_t x = 0; x < GFX_WIDTH; ++x)
		gfx_page_buffer[x] = 0;
}

/* Bits de la page courante couverts par les lignes y .. y + height - 1 (0 si aucune) */
static uint8_t row_mask(const uint8_t y, const uint8_t height)
{
	const uint8_t bottom = (uint8_t)(y + height); /* exclue */
	if (bottom <= page_top || y >= (uint8_t)(page_top + 8U))
		return 0;
	const uint8_t first = y > page_top ? (uint8_t)(y - page_top) : 0U;
	const uint8_t last = bottom < (uint8_t)(page_top + 8U) ? (uint8_t)(bottom - page_top) : 8U; /* exclue */
	return (uint8_t)((uint8_t)(0xffU << first) & (uint8_t)(0xffU >> (8U - last)));
}

void gfx_fill(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t height)
{
	const uint8_t mask = row_mask(y, height);
	if (!mask)
		return;
	for (uint8_t column = x; column < (uint8_t)(x + width) && column < GFX_WIDTH; ++column)
		gfx_page_buffer[column] |= mask;
}

void gfx_rect(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t height)
{
	gfx_fill(x, y, width, 1U);
	gfx_fill(x, (uint8_t)(y + height - 1U), width, 1U);
	gfx_fill(x, y, 1U, height);
	gfx_fill((uint8_t)(x + width - 1U), y, 1U, height);
}

static uint8_t glyph_of(const char symbol)
{
	if (symbol >= '0' && symbol <= '9')
		return (uint8_t)(symbol - '0');
	if (symbol >= 'A' && symbol <= 'Z')
		return (uint8_t)(symbol - 'A' + 10);
	switch (symbol) {
	case ' ': return FONT3X5_SPACE;
	case '.': return FONT3X5_SPACE + 1U;
	case ':': return FONT3X5_SPACE + 2U;
	case '-': return FONT3X5_SPACE + 3U;
	case '=': return FONT3X5_SPACE + 4U;
	case '+': return FONT3X5_SPACE + 5U;
	default:  return FONT3X5_UNKNOWN;
	}
}

void gfx_text(uint8_t x, const uint8_t y, const char *string)
{
	if (!row_mask(y, 5U)) {
		return;
	}
	for (; *string && x + 3U <= GFX_WIDTH; ++string, x = (uint8_t)(x + 4U)) {
		const uint8_t *const glyph = font3x5_glyphs[glyph_of(*string)];
		for (uint8_t column = 0; column < 3U; ++column) {
			const uint8_t bits = glyph[column];
			gfx_page_buffer[x + column] |= y >= page_top ? (uint8_t)(bits << (y - page_top))
			                                             : (uint8_t)(bits >> (page_top - y));
		}
	}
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
