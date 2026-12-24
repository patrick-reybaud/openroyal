/*
 * OpenRoyal - dessin des écrans sur l'écran Sharp LS027B7DH01 (LCD_LS027=1) : voir draw.h.
 *
 * Les coordonnées reçues sont celles de la grille de 132 x 64 unités ; tout est dessiné aux points de l'écran :
 *   texte           police de 14 x 28 au pas de 17 points (22 caractères sur la largeur), ligne de 30 points ;
 *   grand texte     la même police doublée et lissée, au pas de 34 points ;
 *   titres, textes centrés : centrés au point près sur les 380 points visibles, pas sur la grille ;
 *   courbes         segments continus de 2 points d'épaisseur.
 */
#include "draw.h"
#include "pictures_hd.h"
#include "../src/bits.h"
#include "../src/font_hd.h"

#if LCD_LS027

#define PITCH      17 /* pas des caractères */
#define TEXT_DOWN  1  /* cellule de 28 points dans la ligne de 30 */
#define TEXT_RIGHT 1  /* cellule de 14 points dans le pas de 17 */

#define PAGE_LINES 30 /* une ligne de texte */

static bool sampling;

/* Première ligne de points de la ligne de texte `page` */
static int16_t page_top(uint8_t page)
{
	int16_t top = 0;
	for (; page; --page)
		top = (int16_t)(top + PAGE_LINES);
	return top;
}

void draw_begin(const uint8_t step)
{
	sampling = false;
	hd_begin_in(step, page_top(DRAW_PAGE(step)), PAGE_LINES);
}

void draw_survey(const uint8_t page, const bool sample)
{
	sampling = sample;
	hd_survey(page_top(page), PAGE_LINES);
}

void draw_signature(uint16_t signature[2])
{
	hd_signature(signature);
}

bool draw_first_step(void)
{
	return sampling;
}

bool draw_row_visible(const uint8_t y)
{
	return hd_visible(gfx_hd_y(y), PAGE_LINES);
}

/*
 * Un texte entre dans la signature en une fois, par sa place et ses octets : son relevé ne parcourt pas ses glyphes.
 * `place` : son abscisse en points, ou une marque pour un texte centré, plus une marque par sorte de texte.
 * Rend vrai si le texte touche la bande en cours de dessin : c'est alors à l'appelant de dessiner ses glyphes, avec
 * hd_glyph_quiet.
 */
enum { PLACE_BIG = 0x1000, PLACE_CENTRED = 0x2000, PLACE_BIG_CENTRED = 0x3000, PLACE_HEADING = 0x4000, PLACE_FIXED = 0x5000 };

static bool text_seen(const uint16_t place, const int16_t top, const int16_t height, const char *const string,
                      const uint8_t limit)
{
	if (!hd_visible(top, height))
		return false;
	hd_note(place);
	hd_note((uint16_t)top);
	hd_note_text(string, limit);
	return hd_drawn(top, height);
}

/* Glyphes d'un texte dont le coin haut gauche de la première cellule est au point (x, y) */
static void glyphs(int16_t x, const int16_t y, const char *string, const uint8_t scale)
{
	for (; *string; x = (int16_t)(x + (scale > 1U ? 2 * PITCH : PITCH)))
		hd_glyph_quiet(font_hd_main, draw_next_glyph(&string), x, y, scale);
}

void draw_text(const uint8_t x, const uint8_t y, const char *const string)
{
	const int16_t top = (int16_t)(gfx_hd_y(y) + TEXT_DOWN), left = (int16_t)(gfx_hd_x(x) + TEXT_RIGHT);
	if (text_seen((uint16_t)left, top, (int16_t)FONT_HD_H, string, 0xffU))
		glyphs(left, top, string, 1U);
}

void draw_text_n(const uint8_t x, const uint8_t y, const char *string, uint8_t length)
{
	const int16_t top = (int16_t)(gfx_hd_y(y) + TEXT_DOWN);
	int16_t left = (int16_t)(gfx_hd_x(x) + TEXT_RIGHT);
	if (!text_seen((uint16_t)(left + PLACE_FIXED), top, (int16_t)FONT_HD_H, string, length))
		return;
	for (; length && *string; --length, ++string, left = (int16_t)(left + PITCH)) {
		const uint8_t code = (uint8_t)*string; /* texte de longueur fixe : ASCII seulement */
		hd_glyph_quiet(font_hd_main, code < 0x20U || code > 0x7eU ? DRAW_GLYPH_UNKNOWN : (uint8_t)(code - 0x20U), left, top,
		               1U);
	}
}

void draw_big(const uint8_t x, const uint8_t y, const char *const string)
{
	const int16_t top = gfx_hd_y(y), left = gfx_hd_x(x);
	if (text_seen((uint16_t)(left + PLACE_BIG), top, (int16_t)(2U * FONT_HD_H), string, 0xffU))
		glyphs(left, top, string, 2U);
}

void draw_text_centered(const uint8_t y, const char *const string)
{
	const int16_t top = (int16_t)(gfx_hd_y(y) + TEXT_DOWN);
	if (text_seen(PLACE_CENTRED, top, (int16_t)FONT_HD_H, string, 0xffU))
		glyphs((int16_t)((HD_WIDTH - (int16_t)text_cells(string) * PITCH) / 2 + TEXT_RIGHT), top, string, 1U);
}

void draw_big_centered(const uint8_t y, const char *const string)
{
	const int16_t top = gfx_hd_y(y);
	if (text_seen(PLACE_BIG_CENTRED, top, (int16_t)(2U * FONT_HD_H), string, 0xffU))
		glyphs((int16_t)((HD_WIDTH - (int16_t)text_cells(string) * 2 * PITCH) / 2), top, string, 2U);
}

/* Les zones qui touchent un bord de la grille vont jusqu'au bord de l'écran */
void draw_invert(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t height)
{
	const int16_t left = x ? gfx_hd_x(x) : 0;
	const int16_t right = x + width >= GFX_WIDTH ? HD_WIDTH : gfx_hd_x((uint8_t)(x + width));
	const int16_t top = gfx_hd_y(y);
	hd_area(left, top, (int16_t)(right - left), (int16_t)(gfx_hd_y((uint8_t)(y + height)) - top), HD_INVERT);
}

void draw_point(const uint8_t x, const uint8_t y)
{
	hd_area(gfx_hd_x(x), (int16_t)(gfx_hd_y(y) + 1), 2, 2, HD_BLACK);
}

/* Notés en une fois, et parcourus seulement pour la bande qu'ils touchent : une ligne de menu en porte une
 * quinzaine, et elle est repassée pour chacune de ses bandes */
void draw_leader(uint8_t from, const uint8_t to, const uint8_t y)
{
	const int16_t top = (int16_t)(gfx_hd_y(y) + 1);
	if (!hd_visible(top, 2))
		return;
	hd_note((uint16_t)(from + 0x6000U));
	hd_note(to);
	hd_note((uint16_t)top);
	if (!hd_drawn(top, 2))
		return;
	for (; from + 4U < to; from = (uint8_t)(from + 4U))
		hd_area_quiet(gfx_hd_x(from), top, 2, 2, HD_BLACK);
}

void draw_picture(const uint8_t x, const uint8_t y, const uint8_t picture)
{
	const uint8_t *const data = pictures_hd[picture];
	int16_t left = (int16_t)(gfx_hd_x(x) + 1), top = gfx_hd_y(y);
#if UI_FINE
	/* Dessin rogné à son encombrement : centré dans sa case de 90 x 60 points */
	const uint8_t width = data[0] & 0x80U ? (uint8_t)((data[0] & 0x7fU) << 1U) : data[0];
	left = (int16_t)(left + ((int16_t)PICTURE_HD_WIDTH - width) / 2);
	top = (int16_t)(top + ((int16_t)PICTURE_HD_HEIGHT - data[1]) / 2);
#endif
	hd_picture(data, left, top);
}

#if UI_FINE
/* 22 points dans la ligne de titre de 30 : centré sur les filets du titre (RULE_DOWN) */
void draw_menu_icon(const uint8_t menu)
{
	hd_picture(menu_icons_hd[menu], 3, 4);
}

/*
 * Jauge et course dessinées aux points de l'écran. Sur la grille, une valeur avançait par pas d'une unité, soit trois
 * points d'un coup, et pas toujours le même nombre : la barre battait autour d'une valeur fixe et sautait en
 * marches. Ici la longueur est calculée en points, le cadre a un point d'épaisseur, et le neutre est un trait qui
 * dépasse du cadre.
 */
#define GAUGE_OUT 2 /* le trait de neutre et les bornes dépassent le cadre d'autant, en haut et en bas */

void draw_gauge(const uint8_t x, const uint8_t y, const uint8_t width, int16_t value)
{
	const int16_t top = gfx_hd_y(y), tall = (int16_t)(gfx_hd_y((uint8_t)(y + 5U)) - top);
	if (!hd_visible(top, tall))
		return;
	const int16_t left = gfx_hd_x(x), wide = (int16_t)(gfx_hd_x((uint8_t)(x + width)) - left);
	const int16_t half = (int16_t)((wide - 3) / 2); /* points de course de chaque côté du trait de neutre */
	const int16_t middle = (int16_t)(left + 1 + half);
	if (value > 1024)
		value = 1024;
	if (value < -1024)
		value = -1024;
	const int16_t reach = (int16_t)(((int32_t)value * half) / 1024);
	hd_frame(left, (int16_t)(top + GAUGE_OUT), wide, (int16_t)(tall - 2 * GAUGE_OUT), 1U);
	hd_area(middle, top, 1, tall, HD_BLACK);
	if (reach > 0)
		hd_area((int16_t)(middle + 1), (int16_t)(top + GAUGE_OUT + 2), reach, (int16_t)(tall - 2 * GAUGE_OUT - 4), HD_BLACK);
	else if (reach < 0)
		hd_area((int16_t)(middle + reach), (int16_t)(top + GAUGE_OUT + 2), (int16_t)-reach, (int16_t)(tall - 2 * GAUGE_OUT - 4),
		        HD_BLACK);
}

/* De gauche à droite dans le cadre : la borne basse (3 points), le pavé (7), la borne haute (3), chacun à sa place
 * dans la largeur qui reste. À la même place, ils se touchent : le pavé pousse les bornes devant lui. Entre les deux
 * bornes, la course déjà vue est grisée. */
#define TRAVEL_END  3
#define TRAVEL_KNOB 7

void draw_travel(const uint8_t x, const uint8_t y, const uint8_t width, const uint16_t low, const uint16_t at,
                 const uint16_t high)
{
	const int16_t top = gfx_hd_y(y), tall = (int16_t)(gfx_hd_y((uint8_t)(y + 5U)) - top);
	if (!hd_visible((int16_t)(top - GAUGE_OUT), (int16_t)(tall + 2 * GAUGE_OUT)))
		return;
	const int16_t left = gfx_hd_x(x), wide = (int16_t)(gfx_hd_x((uint8_t)(x + width)) - left);
	const uint16_t room = (uint16_t)(wide - 2 - 2 * TRAVEL_END - TRAVEL_KNOB);
	const int16_t low_x = (int16_t)(left + 1 + (int16_t)(((uint32_t)low * room) >> 10U));
	const int16_t at_x = (int16_t)(left + 1 + TRAVEL_END + (int16_t)(((uint32_t)at * room) >> 10U));
	const int16_t high_x = (int16_t)(left + 1 + TRAVEL_END + TRAVEL_KNOB + (int16_t)(((uint32_t)high * room) >> 10U));
	hd_frame(left, top, wide, tall, 1U);
	hd_area((int16_t)(low_x + TRAVEL_END), (int16_t)(top + 1), (int16_t)(high_x - low_x - TRAVEL_END), (int16_t)(tall - 2),
	        HD_LIGHT);
	hd_area(low_x, (int16_t)(top - GAUGE_OUT), TRAVEL_END, (int16_t)(tall + 2 * GAUGE_OUT), HD_BLACK);
	hd_area(high_x, (int16_t)(top - GAUGE_OUT), TRAVEL_END, (int16_t)(tall + 2 * GAUGE_OUT), HD_BLACK);
	hd_area((int16_t)(at_x - 1), (int16_t)(top + 2), TRAVEL_KNOB + 2, (int16_t)(tall - 4), HD_WHITE);
	hd_area(at_x, (int16_t)(top + 3), TRAVEL_KNOB, (int16_t)(tall - 6), HD_BLACK);
}
#endif

#define RULE_GAP  8  /* espace entre le texte et chaque filet, en points */
#define RULE_DOWN 14 /* les filets passent à mi-hauteur des majuscules */

void draw_heading(const uint8_t left, const char *const string)
{
	if (!hd_visible(0, PAGE_LINES))
		return;
	const int16_t width = (int16_t)(text_cells(string) * PITCH - (PITCH - (int16_t)FONT_HD_W));
	const int16_t from = left ? gfx_hd_x(left) : 0;
	int16_t x = (int16_t)((HD_WIDTH - width) / 2);
	if (x < from + 2 * RULE_GAP)
		x = (int16_t)(from + RULE_GAP); /* titre trop long pour être centré : collé au pictogramme, sans filet à gauche */
	else
		hd_area(from, RULE_DOWN, (int16_t)(x - RULE_GAP - from), 2, HD_BLACK);
	if (text_seen((uint16_t)(x + PLACE_HEADING), TEXT_DOWN, (int16_t)FONT_HD_H, string, 0xffU))
		glyphs(x, TEXT_DOWN, string, 1U);
	const int16_t end = (int16_t)(x + width + RULE_GAP);
	hd_area(end, RULE_DOWN, (int16_t)(HD_WIDTH - end), 2, HD_BLACK);
}

/* Hauteur d'une valeur de -64 à +64 en points : height * half / 64, arrondi vers zéro. La division par 64 est une
 * multiplication par 4 dont on garde l'octet de poids fort (bits.h), sur la valeur absolue. */
static int16_t curve_height(const int8_t height, const int16_t half)
{
	if (half > 127)
		return (int16_t)(((int16_t)height * half) / 64); /* hors de toute taille d'écran : calcul direct */
	const bool down = height < 0;
	uint16_t product = (uint16_t)((down ? (uint8_t)(0U - (uint8_t)height) : (uint8_t)height) * (uint16_t)half);
	product = (uint16_t)(product + product);
	product = (uint16_t)(product + product);
	const int16_t points = high_byte(product);
	return down ? (int16_t)-points : points;
}

/* Les hauteurs sont reliées par des segments : pour chaque colonne de points, la hauteur est interpolée entre les
 * deux valeurs qui l'encadrent, et un trait vertical la relie à celle de la colonne précédente.
 * La courbe est redessinée pour chaque bande de l'écran : un segment qui ne touche pas la bande en cours de dessin
 * (hd_drawn) est sauté sans parcourir ses colonnes. La hauteur de sa dernière colonne, d'où part le premier trait du segment suivant, n'est
 * alors calculée (une division) que si ce segment suivant est dessiné. */
void draw_curve(const uint8_t x, const uint8_t y, const uint8_t size, const int8_t *const heights, const uint8_t count)
{
	const int16_t left = gfx_hd_x(x), top = gfx_hd_y(y);
	if (!hd_visible(top, (int16_t)(gfx_hd_y((uint8_t)(y + size)) - top)))
		return;
	/* hd_stroke ne note rien : la courbe entre dans la signature par ce qui la définit */
	hd_note((uint16_t)(x + 0x7000U));
	hd_note(y);
	hd_note(size);
	for (uint8_t index = 0; index < count; ++index)
		hd_note((uint8_t)heights[index]);
	if (!hd_drawing())
		return;
	const int16_t wide = (int16_t)(gfx_hd_x((uint8_t)(x + size)) - left - 2);
	const int16_t half = (int16_t)((gfx_hd_y((uint8_t)(y + size)) - top - 2) / 2);
	const int16_t middle = (int16_t)(top + half);
	const int16_t step = (int16_t)(wide / (int16_t)(count - 1U)); /* points de l'écran entre deux valeurs */
	if (step < 1)
		return; /* plus de valeurs que de colonnes : aucun écran n'en est là, et la boucle ci-dessous ne finirait pas */
	int16_t column = left, previous = 0;
	int16_t to = curve_height(heights[0], half);
	bool skipped = false; /* le segment précédent a été sauté : `previous` reste à calculer */
	int16_t skipped_from = 0, skipped_climb = 0, skipped_way = 0;
	for (uint8_t index = 0; index + 1U < count; ++index) {
		const int16_t from = to;
		to = curve_height(heights[index + 1U], half);
		/* Valeur absolue et sens calculés ici, une fois par segment : dans la boucle des colonnes, le compilateur
		 * en ferait un décalage de 15 bits par colonne, soit une boucle de bibliothèque */
		int16_t climb = (int16_t)(to - from), way = 1;
		if (climb < 0) {
			climb = (int16_t)-climb;
			way = -1;
		}
		const int16_t last = (int16_t)(index + 2U == count ? step : step - 1); /* le dernier segment va jusqu'au bout */

		/* Lignes que les traits du segment peuvent toucher : de la plus haute à la plus basse de ses deux extrémités
		 * et du point d'où part son premier trait (à défaut de le connaître, le début du segment sauté, qui l'encadre) */
		const int16_t start = skipped ? skipped_from : previous;
		int16_t highest = from > to ? from : to, lowest = from > to ? to : from;
		if (index) {
			if (start > highest)
				highest = start;
			if (start < lowest)
				lowest = start;
		}
		if (!hd_drawn((int16_t)(middle - highest), (int16_t)(highest - lowest + 2))) {
			skipped = true;
			skipped_from = from;
			skipped_climb = climb;
			skipped_way = way;
			column = (int16_t)(column + last + 1);
			continue;
		}
		if (skipped) {
			/* Dernière colonne du segment sauté, la colonne step - 1 : son début + sens * (montée * (step - 1) / step) */
			const int16_t reached = (int16_t)(((int32_t)skipped_climb * (step - 1)) / step);
			previous = (int16_t)(from - skipped_way * (skipped_climb - reached));
			skipped = false;
		}
		int16_t part = 0; /* montée * i / step, tenu à jour par additions */
		int16_t rest = 0;
		for (int16_t i = 0; i <= last; ++i, ++column) {
			const int16_t height = (int16_t)(from + part);
			hd_stroke(column, (int16_t)(middle - height), (int16_t)(middle - (index || i ? previous : height)));
			previous = height;
			rest = (int16_t)(rest + climb);
			while (rest >= step) {
				rest = (int16_t)(rest - step);
				part = (int16_t)(part + way);
			}
		}
	}
}

#endif
