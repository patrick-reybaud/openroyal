/*
 * OpenRoyal - dessin des écrans : voir draw.h. Ce fichier porte ce qui est commun aux deux écrans (lecture des
 * chaînes, nombres, jauge), puis le dessin pour l'écran d'origine ; celui de l'écran Sharp est dans draw_hd.c.
 */
#include "draw.h"
#include "font_ui.h"
#include "icons.h"
#if LCD_LS027
#include "../src/font_hd.h"
#define ACCENTS FONT_HD_ACCENTS
#define ICONS   FONT_HD_ICONS
#define LATIN1  font_hd_latin1
#else
#define ACCENTS FONT_UI_ACCENTS
#define ICONS   FONT_UI_ICONS
#define LATIN1  font_ui_latin1
#endif

/* Glyphe d'un code Latin-1 hors ASCII : lettre accentuée dessinée, sinon la lettre sans accent */
static uint8_t latin1_glyph(const uint8_t code)
{
	static const char plain[] = "AAAAAA?CEEEEIIII?NOOOOO?OUUUUY??aaaaaa?ceeeeiiii?nooooo?ouuuuy?y";
	for (uint8_t index = 0; index < ACCENTS; ++index)
		if (LATIN1[index] == code)
			return (uint8_t)(95U + index);
	return code >= 0xc0U ? (uint8_t)(plain[code - 0xc0U] - 0x20) : DRAW_GLYPH_UNKNOWN;
}

/* Lit le caractère suivant d'une chaîne UTF-8 limitée au Latin-1 et rend son glyphe */
uint8_t draw_next_glyph(const char **const string)
{
	const uint8_t code = (uint8_t)*(*string)++;
	if ((code == 0xc2U || code == 0xc3U) && **string) {
		const uint8_t second = (uint8_t)*(*string)++;
		return latin1_glyph(code == 0xc3U ? (uint8_t)(second | 0x40U) : second);
	}
	if (code >= 1U && code <= ICONS)
		return (uint8_t)(95U + ACCENTS + code - 1U);
	return code < 0x20U || code > 0x7eU ? DRAW_GLYPH_UNKNOWN : (uint8_t)(code - 0x20U);
}

uint8_t text_cells(const char *string)
{
	uint8_t count = 0;
	while (*string) {
		(void)draw_next_glyph(&string);
		++count;
	}
	return count;
}

uint8_t format_number(char *const buffer, const int16_t value, const uint8_t decimals)
{
	char reversed[8];
	uint8_t count = 0;
	uint16_t rest = (uint16_t)(value < 0 ? -value : value);
	do {
		reversed[count++] = (char)('0' + rest % 10U);
		rest /= 10U;
		if (count == decimals)
			reversed[count++] = '.';
	} while (rest || count <= decimals || (decimals && count == decimals + 1U)); /* un chiffre avant la virgule */
	if (value < 0)
		reversed[count++] = '-';
	for (uint8_t i = 0; i < count; ++i)
		buffer[i] = reversed[count - 1U - i];
	buffer[count] = '\0';
	return count;
}

void draw_number(const uint8_t x, const uint8_t y, const int16_t value, const uint8_t width, const uint8_t decimals)
{
	if (!draw_row_visible(y))
		return; /* hors de la tranche : inutile de convertir le nombre */
	char buffer[9];
	const uint8_t length = format_number(buffer, value, decimals);
	draw_text((uint8_t)(x + (length < width ? (uint8_t)((width - length) * CELL_W) : 0U)), y, buffer);
}

#if !UI_FINE /* écran Sharp en dessin fin : jauge et course sont dessinées à ses points, dans draw_hd.c */
void draw_gauge(const uint8_t x, const uint8_t y, const uint8_t width, int16_t value)
{
	if (!draw_row_visible(y))
		return;
	const uint8_t middle = (uint8_t)(x + width / 2U);
	if (value > 1024)
		value = 1024;
	if (value < -1024)
		value = -1024;
	const int16_t reach = (int16_t)(((int32_t)value * (width / 2U - 1U)) / 1024);
	gfx_rect(x, y, width, 5U);
	if (reach >= 0)
		gfx_fill(middle, (uint8_t)(y + 1U), (uint8_t)(reach + 1), 3U);
	else
		gfx_fill((uint8_t)(middle + reach), (uint8_t)(y + 1U), (uint8_t)(1 - reach), 3U);
}

void draw_travel(const uint8_t x, const uint8_t y, const uint8_t width, const uint16_t low, const uint16_t at,
                 const uint16_t high)
{
	if (!draw_row_visible(y))
		return;
	/* De gauche à droite dans le cadre : la borne basse (2 unités), le pavé (3), la borne haute (2), chacun à sa
	 * place dans la largeur qui reste. À la même place, ils se touchent : le pavé pousse les bornes devant lui. */
	const uint8_t room = (uint8_t)(width - 9U);
	gfx_rect(x, y, width, 5U);
	gfx_fill((uint8_t)(x + 1U + ((uint16_t)(low * room) >> 10U)), (uint8_t)(y - 1U), 2U, 7U);
	gfx_fill((uint8_t)(x + 3U + ((uint16_t)(at * room) >> 10U)), (uint8_t)(y + 1U), 3U, 3U);
	gfx_fill((uint8_t)(x + 6U + ((uint16_t)(high * room) >> 10U)), (uint8_t)(y - 1U), 2U, 7U);
}
#endif

#if !LCD_LS027
/* ------------------------------------------------------------------ écran d'origine : une unité = un point */

static uint8_t band_top;

void draw_begin(const uint8_t page)
{
	band_top = (uint8_t)(page * 8U);
	gfx_begin(page);
}

bool draw_first_step(void)
{
	return band_top == 0U;
}

bool draw_row_visible(const uint8_t y)
{
	return y < band_top + 8U && y + 8U > band_top;
}

/* Place dans la page courante une colonne de `bits` (bit 0 en haut) dont le haut est à la ligne y */
static uint8_t band_bits(const uint16_t bits, const uint8_t y)
{
	if (y >= band_top) {
		const uint8_t down = (uint8_t)(y - band_top);
		return down < 8U ? (uint8_t)(bits << down) : 0U;
	}
	const uint8_t up = (uint8_t)(band_top - y);
	return up < 16U ? (uint8_t)(bits >> up) : 0U;
}

static void put_glyph(const uint8_t x, const uint8_t y, const uint8_t glyph)
{
	if (x + 5U > GFX_WIDTH)
		return;
	for (uint8_t column = 0; column < 5U; ++column)
		gfx_page_buffer[x + column] |= band_bits(font_ui[glyph][column], y);
}

void draw_text(uint8_t x, const uint8_t y, const char *string)
{
	if (y >= band_top + 8U || y + 7U <= band_top)
		return;
	for (; *string; x = (uint8_t)(x + CELL_W))
		put_glyph(x, y, draw_next_glyph(&string));
}

void draw_text_n(uint8_t x, const uint8_t y, const char *string, uint8_t length)
{
	if (y >= band_top + 8U || y + 7U <= band_top)
		return;
	for (; length && *string; --length, ++string, x = (uint8_t)(x + CELL_W)) {
		const uint8_t code = (uint8_t)*string; /* texte de longueur fixe : ASCII seulement */
		put_glyph(x, y, code < 0x20U || code > 0x7eU ? DRAW_GLYPH_UNKNOWN : (uint8_t)(code - 0x20U));
	}
}

void draw_big(uint8_t x, const uint8_t y, const char *string)
{
	if (y >= band_top + 8U || y + 14U <= band_top)
		return;
	for (; *string && x + 10U <= GFX_WIDTH; x = (uint8_t)(x + 12U)) {
		const uint8_t *const glyph = font_ui[draw_next_glyph(&string)];
		for (uint8_t column = 0; column < 5U; ++column) {
			uint16_t tall = 0;
			for (uint8_t bit = 0; bit < 7U; ++bit)
				if (glyph[column] >> bit & 1U)
					tall |= (uint16_t)(3U << (2U * bit));
			const uint8_t bits = band_bits(tall, y);
			gfx_page_buffer[x + 2U * column] |= bits;
			gfx_page_buffer[x + 2U * column + 1U] |= bits;
		}
	}
}

void draw_invert(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t height)
{
	uint16_t rows = height >= 16U ? 0xffffU : (uint16_t)((1U << height) - 1U);
	const uint8_t mask = band_bits(rows, y);
	if (!mask)
		return;
	for (uint8_t column = x; column < x + width && column < GFX_WIDTH; ++column)
		gfx_page_buffer[column] ^= mask;
}

void draw_picture(const uint8_t x, const uint8_t y, const uint8_t picture)
{
	if (y >= band_top + 8U || y + 16U <= band_top)
		return;
	const uint16_t *const columns = model_pictures[picture];
	for (uint8_t column = 0; column < PICTURE_WIDTH && x + column < GFX_WIDTH; ++column)
		gfx_page_buffer[x + column] |= band_bits(columns[column], y);
}

/* Un point par colonne : `count` vaut alors `size` */
void draw_curve(const uint8_t x, const uint8_t y, const uint8_t size, const int8_t *const heights, const uint8_t count)
{
	const int16_t middle = (int16_t)(y + size / 2U);
	for (uint8_t column = 0; column < count; ++column)
		draw_point((uint8_t)(x + column), (uint8_t)(middle - (heights[column] * (int16_t)(size / 2U)) / 64));
}

#define RULE_GAP 3U /* espace entre le texte et chaque filet */

void draw_heading(const uint8_t left, const char *const string)
{
	const uint8_t cells = text_cells(string);
	const uint8_t width = cells ? (uint8_t)(cells * CELL_W - 1U) : 0U; /* sans l'espace qui suit le dernier glyphe */
	uint8_t x = width < GFX_WIDTH ? (uint8_t)((GFX_WIDTH - width) / 2U) : 0U;
	if (x < left + 2U * RULE_GAP)
		x = (uint8_t)(left + RULE_GAP); /* titre trop long pour être centré : collé au pictogramme, sans filet à gauche */
	else
		gfx_fill(left, TITLE_Y + 3U, (uint8_t)(x - RULE_GAP - left), 1U);
	draw_text(x, TITLE_Y, string);
	const uint8_t end = (uint8_t)(x + width + RULE_GAP);
	if (end + 2U < GFX_WIDTH)
		gfx_fill(end, TITLE_Y + 3U, (uint8_t)(GFX_WIDTH - end), 1U);
}

void draw_text_centered(const uint8_t y, const char *const string)
{
	draw_text((uint8_t)((GFX_WIDTH - text_cells(string) * CELL_W) / 2U), y, string);
}

void draw_big_centered(const uint8_t y, const char *const string)
{
	draw_big((uint8_t)((GFX_WIDTH - text_cells(string) * 12U) / 2U), y, string);
}

void draw_leader(uint8_t from, const uint8_t to, const uint8_t y)
{
	for (; from + 4U < to; from = (uint8_t)(from + 4U))
		draw_point(from, y);
}

void draw_point(const uint8_t x, const uint8_t y)
{
	if (x < GFX_WIDTH && y >= band_top && y < band_top + 8U)
		gfx_page_buffer[x] |= (uint8_t)(1U << (y - band_top));
}

#endif
