/*
 * OpenRoyal - écran du firmware de diagnostic : image de 132x64, SPI en écriture seule.
 *
 *   LCD_LS027=0   écran d'origine, contrôleur de la famille ST7565 ;
 *   LCD_LS027=1   Sharp LS027B7DH01 sur son adaptateur (ls027.c), à sa résolution de 400x240.
 *
 * Pas d'image complète en RAM (1 056 octets sur 2 048) : l'écran est une grille de texte 22x8,
 * et chaque ligne modifiée est convertie en points au moment de l'envoi.
 */
#include "board.h"
#include "font5x7.h"
#include "font_hd.h"
#include "gfx.h"
#include "ls027.h"
#include "st7565_spi.h"

#ifndef LCD_LS027
#define LCD_LS027 0
#endif

#define LCD_WIDTH  132U
#define CELL_WIDTH 6U

static char text[LCD_ROWS][LCD_COLS];
static uint8_t dirty; /* un bit par ligne */

/* Premier bit de `dirty`, ou LCD_ROWS si aucune ligne n'est modifiée */
__attribute__((unused)) static uint8_t take_dirty_row(void)
{
	if (!dirty)
		return LCD_ROWS;
	uint8_t row = 0;
	while (!(dirty & (1U << row)))
		++row;
	dirty &= (uint8_t)~(1U << row);
	return row;
}

static void text_clear(void)
{
	for (uint8_t row = 0; row < LCD_ROWS; ++row)
		for (uint8_t col = 0; col < LCD_COLS; ++col)
			text[row][col] = ' ';
	dirty = 0xffU;
}

void lcd_puts(const uint8_t row, uint8_t col, const char *string)
{
	if (row >= LCD_ROWS)
		return;
	for (; *string && col < LCD_COLS; ++string, ++col) {
		char symbol = *string;
		if (symbol >= 'a' && symbol <= 'z')
			symbol -= 'a' - 'A';
		if (symbol < 0x20 || symbol > 0x5f)
			symbol = '?';
		if (text[row][col] != symbol) {
			text[row][col] = symbol;
			dirty |= (uint8_t)(1U << row);
		}
	}
}

void lcd_put_u16(const uint8_t row, const uint8_t col, uint16_t value, const uint8_t digits)
{
	char buffer[6];
	uint8_t position = digits > 5U ? 5U : digits;
	buffer[position] = '\0';
	while (position) {
		buffer[--position] = (char)('0' + value % 10U);
		value /= 10U;
	}
	lcd_puts(row, col, buffer);
}

void lcd_put_s16(const uint8_t row, const uint8_t col, const int16_t value, const uint8_t digits)
{
	lcd_puts(row, col, value < 0 ? "-" : "+");
	lcd_put_u16(row, col + 1U, (uint16_t)(value < 0 ? -value : value), digits);
}

#if LCD_LS027
/* ------------------------------------------------------------------ Sharp LS027B7DH01
 * La grille de texte est dessinée à la résolution de l'écran, avec la police de 14 x 28 : 22 colonnes au pas de 17
 * points, 8 lignes de 30 points, soit 5 bandes de 6 lignes par ligne de texte. Les bandes sont redessinées à tour de
 * rôle ; l'écran ne reçoit que celles qui ont changé. */

void lcd_init(const uint8_t contrast)
{
	(void)contrast;
	ls027_start();
	text_clear();
}

void lcd_contrast(const uint8_t contrast)
{
	(void)contrast; /* pas de réglage de contraste sur cet écran */
}

void lcd_off(void)
{
	ls027_off();
}

bool lcd_busy(void)
{
	return ls027_busy();
}

void lcd_step(void)
{
	ls027_step();
}

void lcd_send_page(const uint8_t step, const uint8_t *const buffer)
{
	ls027_band(step, buffer);
}

void lcd_task(void)
{
	static uint8_t band;
	if (ls027_busy()) {
		ls027_step();
		return;
	}
	/* Lignes de texte que la bande touche : une seule avec les bandes de 30 lignes, la même pour 5 bandes de 6 */
	const uint8_t lines_per_row = 30U;
	uint8_t row = 0;
	for (uint16_t first = (uint16_t)(band * HD_BAND_LINES); first >= lines_per_row; first = (uint16_t)(first - lines_per_row))
		++row;
	hd_begin(band);
	for (uint8_t col = 0; col < LCD_COLS; ++col)
		hd_glyph(font_hd_main, (uint8_t)(text[row][col] - 0x20), (int16_t)(4 + col * 17), (int16_t)(row * 30 + 1), 1U);
	ls027_band(band, hd_band);
	if (++band >= HD_BANDS)
		band = 0;
}

#else
/* ------------------------------------------------------------------ écran d'origine (ST7565) */

#define spi_write st7565_spi_write
#define spi_flush st7565_spi_flush

static void lcd_command(const uint8_t command)
{
	P3OUT &= ~P3_LCD_A0;
	P3OUT |= P3_LCD_CS;
	spi_write(command);
	spi_flush();
	P3OUT &= ~P3_LCD_CS;
}

static void delay_ms(uint16_t milliseconds)
{
	while (milliseconds--)
		__delay_cycles(F_CPU_HZ / 1000UL);
}

void lcd_contrast(const uint8_t contrast)
{
	lcd_command(0x81U);
	lcd_command(contrast & 0x3fU);
}

void lcd_init(const uint8_t contrast)
{
	st7565_spi_init(); /* SPI maître 3 fils, 8 bits, 500 kHz */

	P4OUT |= P4_LCD_RES;
	delay_ms(50U);
	lcd_command(0xe2U); /* reset logiciel */
	delay_ms(10U);
	lcd_command(0x2cU); /* alimentation interne, mise en route par étapes */
	delay_ms(10U);
	lcd_command(0x2eU);
	delay_ms(10U);
	lcd_command(0x2fU);
	delay_ms(10U);
	lcd_command(0x25U); /* rapport de résistances */
	lcd_contrast(contrast);
	lcd_command(0xc8U); /* sens de balayage des lignes */
	lcd_command(0xa0U); /* sens de balayage des colonnes */
	lcd_command(0xa6U); /* affichage normal (non inversé) */
	lcd_command(0xa2U); /* biais */
	lcd_command(0xa4U); /* points pilotés par la mémoire */
	lcd_command(0x40U); /* première ligne = 0 */

	text_clear();
	for (uint8_t row = 0; row < LCD_ROWS; ++row)
		lcd_task();
	lcd_command(0xafU); /* affichage en marche */
}

void lcd_off(void)
{
	lcd_command(0xaeU);
	spi_flush();
	P4OUT &= ~P4_LCD_RES;
	P3OUT &= ~(P3_LCD_A0 | P3_LCD_CS);
}

void lcd_send_page(const uint8_t page, const uint8_t *const columns)
{
	lcd_command(0xb0U | (page & 7U)); /* page */
	lcd_command(0x10U);               /* colonne 0, poids fort */
	lcd_command(0x00U);               /* colonne 0, poids faible */

	P3OUT |= P3_LCD_A0;
	P3OUT |= P3_LCD_CS;
	for (uint8_t x = 0; x < LCD_WIDTH; ++x)
		spi_write(columns[x]);
	spi_flush();
	P3OUT &= ~P3_LCD_CS;
}

void lcd_task(void)
{
	const uint8_t row = take_dirty_row();
	if (row >= LCD_ROWS)
		return;

	lcd_command(0xb0U | row); /* page */
	lcd_command(0x10U);       /* colonne 0, poids fort */
	lcd_command(0x00U);       /* colonne 0, poids faible */

	P3OUT |= P3_LCD_A0;
	P3OUT |= P3_LCD_CS;
	for (uint8_t col = 0; col < LCD_COLS; ++col) {
		const uint8_t *const glyph = font_glyphs[font_index[(uint8_t)text[row][col] - 0x20U]];
		for (uint8_t x = 0; x < 5U; ++x)
			spi_write(glyph[x]);
		spi_write(0);
	}
	for (uint8_t x = LCD_COLS * CELL_WIDTH; x < LCD_WIDTH; ++x)
		spi_write(0);
	spi_flush();
	P3OUT &= ~P3_LCD_CS;
}

bool lcd_busy(void)
{
	return false;
}

void lcd_step(void)
{
}

#endif
