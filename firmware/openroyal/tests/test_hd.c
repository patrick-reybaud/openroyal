/*
 * OpenRoyal - tests sur PC du dessin à la résolution de l'écran Sharp LS027B7DH01 (src/hd.c, src/gfx_hd.c).
 *
 * Chaque scène est rendue bande par bande, comme sur la radio, puis comparée point par point à un modèle écrit
 * indépendamment : surfaces et inversions sur un tableau de points, glyphes relus dans les données de la police,
 * glyphes doublés par l'algorithme EPX appliqué point par point, images relues dans leur format.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font_hd.h"
#include "gfx.h"
#include "hd.h"

#define LEFT 10 /* LCD_LEFT par défaut */
#define W 400
#define H 240

static unsigned checks;

static void check(const int condition, const char *const what, const long detail)
{
	++checks;
	if (!condition) {
		printf("ECHEC : %s (%ld)\n", what, detail);
		exit(1);
	}
}

static uint32_t random_state = 123456789U;
static int random_in(const int low, const int high) /* bornes comprises */
{
	random_state ^= random_state << 13;
	random_state ^= random_state >> 17;
	random_state ^= random_state << 5;
	return low + (int)(random_state % (uint32_t)(high - low + 1));
}

static unsigned char got[H][W], expected[H][W]; /* 1 = noir */

/* Rend la scène `draw` bande par bande et relève l'image obtenue */
static void render(void (*const draw)(void))
{
	for (unsigned band = 0; band < HD_BANDS; ++band) {
		hd_begin((uint8_t)band);
		draw();
		for (unsigned line = 0; line < HD_BAND_LINES; ++line)
			for (unsigned x = 0; x < W; ++x)
				got[band * HD_BAND_LINES + line][x] = !(hd_band[line * HD_LINE_PITCH + x / 8U] >> (7U - x % 8U) & 1U);
	}
}

static void compare(const char *const what, const long detail)
{
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x)
			check(got[y][x] == expected[y][x], what, detail * 1000000L + y * 1000L + x);
}

/* Modèle : point (x, y) de la zone visible */
static void model_point(const int x, const int y, const int operation)
{
	if (x < 0 || x >= HD_WIDTH || y < 0 || y >= H)
		return;
	unsigned char *const point = &expected[y][x + LEFT];
#if HD_SHADES
	/* Gris : un semis de points noirs qui tient aux colonnes et aux lignes de l'écran, posé sur ce qui est là. Un
	 * point sur deux en damier, ou un sur quatre en quinconce. */
	if (operation == HD_GREY) {
		if (((x + LEFT + y) & 1) == 0)
			*point = 1;
		return;
	}
	if (operation == HD_LIGHT) {
		if (((x + LEFT) & 3) == (y & 1 ? 2 : 0))
			*point = 1;
		return;
	}
#endif
	*point = operation == HD_BLACK ? 1 : operation == HD_WHITE ? 0 : !*point;
}

static void model_area(const int x, const int y, const int width, const int height, const int operation)
{
	for (int row = y; row < y + height; ++row)
		for (int column = x; column < x + width; ++column)
			model_point(column, row, operation);
}

/* ------------------------------------------------------------------ surfaces */

#define AREAS 40
static struct {
	int x, y, width, height, operation, frame;
} areas[AREAS];

static void draw_areas(void)
{
	for (unsigned index = 0; index < AREAS; ++index)
		if (areas[index].frame)
			hd_frame((int16_t)areas[index].x, (int16_t)areas[index].y, (int16_t)areas[index].width, (int16_t)areas[index].height,
			         (uint8_t)areas[index].frame);
		else
			hd_area((int16_t)areas[index].x, (int16_t)areas[index].y, (int16_t)areas[index].width, (int16_t)areas[index].height,
			        (uint8_t)areas[index].operation);
}

static void test_areas(void)
{
	for (int round = 0; round < 60; ++round) {
		memset(expected, 0, sizeof expected);
		for (unsigned index = 0; index < AREAS; ++index) {
			areas[index].x = random_in(-30, HD_WIDTH + 10);
			areas[index].y = random_in(-20, H + 10);
			areas[index].width = random_in(round % 3 ? 1 : 0, round % 2 ? 60 : 420);
			areas[index].height = random_in(round % 3 ? 1 : 0, round % 2 ? 40 : 260);
			areas[index].operation = random_in(0, HD_SHADES ? 4 : 2);
			areas[index].frame = random_in(0, 4) == 0 ? random_in(1, 3) : 0;
			const int x = areas[index].x, y = areas[index].y, width = areas[index].width, height = areas[index].height;
			if (areas[index].frame) {
				const int t = areas[index].frame;
				if (width < 2 * t || height < 2 * t) { /* contour plus épais que la zone : cas écarté */
					areas[index].frame = 0;
					areas[index].operation = HD_BLACK;
					model_area(x, y, width, height, HD_BLACK);
					continue;
				}
				model_area(x, y, width, t, HD_BLACK);
				model_area(x, y + height - t, width, t, HD_BLACK);
				model_area(x, y, t, height, HD_BLACK);
				model_area(x + width - t, y, t, height, HD_BLACK);
			} else
				model_area(x, y, width, height, areas[index].operation);
		}
		render(draw_areas);
		compare("surfaces, contours et inversions", round);
	}
#if HD_SHADES
	/* Densité des deux gris sur une zone pleine, et raccord de deux zones voisines : le semis ne recommence pas */
	for (int shade = HD_GREY; shade <= HD_LIGHT; ++shade) {
		memset(expected, 0, sizeof expected);
		areas[0].x = 7, areas[0].y = 11, areas[0].width = 120, areas[0].height = 80;
		areas[1].x = 127, areas[1].y = 11, areas[1].width = 93, areas[1].height = 80;
		areas[0].operation = areas[1].operation = shade;
		areas[0].frame = areas[1].frame = 0;
		for (unsigned index = 2; index < AREAS; ++index)
			areas[index].width = areas[index].height = areas[index].frame = 0;
		model_area(7, 11, 213, 80, shade);
		render(draw_areas);
		compare("gris sur deux zones voisines", shade);
		long black = 0;
		for (int y = 11; y < 91; ++y)
			for (int x = 7 + LEFT; x < 220 + LEFT; ++x)
				black += got[y][x];
		check(shade == HD_GREY ? black == 213L * 80 / 2 : black >= 213L * 80 / 4 - 40 && black <= 213L * 80 / 4 + 40,
		      "densité du gris", black);
		for (int y = 11; y < 90; ++y)
			for (int x = 7 + LEFT; x < 219 + LEFT; ++x)
				check(!(got[y][x] && got[y][x + 1]) && !(got[y][x] && got[y + 1][x]), "deux points gris voisins", y * 1000L + x);
	}
#endif
}

/* ------------------------------------------------------------------ glyphes */

/* Glyphe relu dans les données de la police : points de la cellule, jusqu'à 16 x 32 */
static void model_glyph_cell(const uint16_t *const index, const unsigned glyph, unsigned char cell[32][16])
{
	memset(cell, 0, 32 * 16);
	const uint16_t *word = font_hd_data + index[glyph];
	const uint16_t *const end = font_hd_data + index[glyph + 1U];
	unsigned row = *word & 0xffU;
	const unsigned left = *word >> 8;
	for (++word; word < end; ++word)
		for (unsigned count = (*word & 15U) + 1U; count; --count, ++row)
			for (unsigned bit = 0; bit < 12U; ++bit)
				if (*word & (0x8000U >> bit)) {
					check(row < 32U && left + bit < 16U, "glyphe hors de sa cellule", (long)glyph);
					cell[row][left + bit] = 1;
				}
}

static int cell_at(unsigned char cell[32][16], const int x, const int y)
{
	return x >= 0 && x < 16 && y >= 0 && y < 32 && cell[y][x];
}

#define GLYPHS 30
static struct {
	const uint16_t *index;
	unsigned glyph;
	int x, y, scale;
} glyphs[GLYPHS];

static void draw_glyphs(void)
{
	for (unsigned index = 0; index < GLYPHS; ++index)
		hd_glyph(glyphs[index].index, (uint8_t)glyphs[index].glyph, (int16_t)glyphs[index].x, (int16_t)glyphs[index].y,
		         (uint8_t)glyphs[index].scale);
}

static void test_glyphs(void)
{
	const unsigned main_count = 95U + FONT_HD_ACCENTS + FONT_HD_ICONS, small_count = 43U;
	unsigned char cell[32][16];
	for (int round = 0; round < 80; ++round) {
		memset(expected, 0, sizeof expected);
		for (unsigned index = 0; index < GLYPHS; ++index) {
			const int small = random_in(0, 3) == 0;
			glyphs[index].index = small ? font_hd_small : font_hd_main;
			glyphs[index].glyph = (unsigned)random_in(0, (int)(small ? small_count : main_count) - 1);
			glyphs[index].scale = small ? 1 : random_in(1, 2);
			/* entièrement dans la zone visible en largeur : le rendu écarte un glyphe qui en sort */
			glyphs[index].x = random_in(0, HD_WIDTH - 16 * glyphs[index].scale);
			glyphs[index].y = random_in(-40, H + 10);
			model_glyph_cell(glyphs[index].index, glyphs[index].glyph, cell);
			for (int y = 0; y < 32; ++y)
				for (int x = 0; x < 16; ++x) {
					if (glyphs[index].scale == 1) {
						if (cell[y][x])
							model_point(glyphs[index].x + x, glyphs[index].y + y, HD_BLACK);
						continue;
					}
					/* EPX : E au centre, B dessus, H dessous, D à gauche, F à droite */
					const int e = cell_at(cell, x, y), b = cell_at(cell, x, y - 1), h = cell_at(cell, x, y + 1);
					const int d = cell_at(cell, x - 1, y), f = cell_at(cell, x + 1, y);
					int quarter[4] = {e, e, e, e};
					if (b != h && d != f) {
						quarter[0] = d == b ? d : e;
						quarter[1] = b == f ? f : e;
						quarter[2] = d == h ? d : e;
						quarter[3] = h == f ? f : e;
					}
					for (int part = 0; part < 4; ++part)
						if (quarter[part])
							model_point(glyphs[index].x + 2 * x + (part & 1), glyphs[index].y + 2 * y + (part >> 1), HD_BLACK);
				}
		}
		render(draw_glyphs);
		compare("glyphes", round);
	}
	/* toute la police tient dans ses cellules : 14 x 28 et 10 x 18 */
	for (unsigned glyph = 0; glyph < main_count; ++glyph) {
		model_glyph_cell(font_hd_main, glyph, cell);
		for (int y = 0; y < 32; ++y)
			for (int x = 0; x < 16; ++x)
				check(!cell[y][x] || (x < (int)FONT_HD_W && y < (int)FONT_HD_H), "glyphe plus grand que sa cellule", (long)glyph);
	}
	for (unsigned glyph = 0; glyph < small_count; ++glyph) {
		model_glyph_cell(font_hd_small, glyph, cell);
		for (int y = 0; y < 32; ++y)
			for (int x = 0; x < 16; ++x)
				check(!cell[y][x] || (x < (int)FONT_HD_SMALL_W && y < (int)FONT_HD_SMALL_H), "petit glyphe plus grand que sa cellule",
				      (long)glyph);
	}
}

/* ------------------------------------------------------------------ images et traits */

static uint8_t picture[400];
static int picture_x, picture_y;
static int strokes[20][3];

static void draw_pictures(void)
{
	hd_picture(picture, (int16_t)picture_x, (int16_t)picture_y);
	for (unsigned index = 0; index < 20U; ++index)
		hd_stroke((int16_t)strokes[index][0], (int16_t)strokes[index][1], (int16_t)strokes[index][2]);
}

static void test_pictures(void)
{
	for (int round = 0; round < 60; ++round) {
		memset(expected, 0, sizeof expected);
		const int mirrored = round & 1;
		const int half = random_in(10, 45), height = random_in(1, 70);
		picture_x = random_in(-20, HD_WIDTH - 60);
		picture_y = random_in(-30, H - 20);
		uint8_t *out = picture;
		*out++ = (uint8_t)(mirrored ? half | 0x80 : half);
		*out++ = (uint8_t)height;
		for (int row = 0; row < height;) {
			int lines = random_in(1, 16);
			if (row + lines > height)
				lines = height - row;
			const int spans = random_in(0, 4);
			*out++ = (uint8_t)(spans | (lines - 1) << 4);
			int start = 0;
			for (int span = 0; span < spans; ++span) {
				start += random_in(0, 4);
				const int length = random_in(1, 6);
				*out++ = (uint8_t)start;
				*out++ = (uint8_t)length;
				model_area(picture_x + start, picture_y + row, length, lines, HD_BLACK);
				if (mirrored)
					model_area(picture_x + 2 * half - start - length, picture_y + row, length, lines, HD_BLACK);
				start += length;
			}
			row += lines;
		}
		for (unsigned index = 0; index < 20U; ++index) {
			strokes[index][0] = random_in(-5, HD_WIDTH + 5);
			strokes[index][1] = random_in(-10, H + 10);
			strokes[index][2] = random_in(-10, H + 10);
			const int top = strokes[index][1] < strokes[index][2] ? strokes[index][1] : strokes[index][2];
			const int bottom = strokes[index][1] < strokes[index][2] ? strokes[index][2] : strokes[index][1];
			model_area(strokes[index][0], top, 2, bottom - top + 2, HD_BLACK);
		}
		render(draw_pictures);
		compare("images et traits", round);
	}
}

/* ------------------------------------------------------------------ relevé et signature */

#define ZONE_LINES 30
#define ZONES      (H / ZONE_LINES)

static struct {
	int kind, a, b, c, d, e;
} scene[12];
static unsigned scene_count;

static void draw_scene(void)
{
	for (unsigned i = 0; i < scene_count; ++i)
		switch (scene[i].kind) {
		case 0: hd_area((int16_t)scene[i].a, (int16_t)scene[i].b, (int16_t)scene[i].c, (int16_t)scene[i].d, (uint8_t)scene[i].e); break;
		case 1: hd_glyph(font_hd_main, (uint8_t)scene[i].c, (int16_t)scene[i].a, (int16_t)scene[i].b, (uint8_t)scene[i].e); break;
		case 2: hd_frame((int16_t)scene[i].a, (int16_t)scene[i].b, (int16_t)(scene[i].c + 5), (int16_t)(scene[i].d + 5), 2); break;
		case 3: hd_disc((int16_t)scene[i].a, (int16_t)scene[i].b, (uint8_t)(scene[i].c % 20), (uint8_t)scene[i].e); break;
		default: hd_glyph(font_hd_small, (uint8_t)(scene[i].c % (FONT_HD_SMALL_UNKNOWN + 1U)), (int16_t)scene[i].a, (int16_t)scene[i].b, 1U); break;
		}
}

static void random_scene(void)
{
	scene_count = (unsigned)random_in(1, 12);
	for (unsigned i = 0; i < scene_count; ++i) {
		scene[i].kind = random_in(0, 4);
		scene[i].a = random_in(0, W - 40);
		scene[i].b = random_in(0, H - 1);
		scene[i].c = random_in(1, 94);
		scene[i].d = random_in(1, 40);
		scene[i].e = scene[i].kind == 1 ? random_in(1, 2) : random_in(0, 2);
	}
}

static void zone_signatures(uint16_t out[ZONES][2])
{
	for (int zone = 0; zone < ZONES; ++zone) {
		hd_survey((int16_t)(zone * ZONE_LINES), ZONE_LINES);
		draw_scene();
		hd_signature(out[zone]);
	}
}

static void test_signatures(void)
{
	static unsigned char first[H][W];
	uint16_t before[ZONES][2], after[ZONES][2];
	unsigned changed_zones = 0, same_zones = 0;
	for (int round = 0; round < 1500; ++round) {
		random_scene();

		/* un relevé ne dessine rien et ne touche pas au tampon */
		memset(hd_band, 0x5a, HD_BAND_BYTES);
		zone_signatures(before);
		for (unsigned i = 0; i < HD_BAND_BYTES; ++i)
			check(hd_band[i] == 0x5a, "un relevé ne dessine pas", round);
		check(!hd_drawing(), "hd_drawing faux pendant un relevé", round);

		/* image de référence, bande par bande, zone = bande */
		render(draw_scene);
		memcpy(first, got, sizeof first);

		/* dessin avec la zone d'une ligne de texte : mêmes points, et la signature du relevé à chaque bande */
		for (unsigned band = 0; band < HD_BANDS; ++band) {
			const int zone = (int)(band * HD_BAND_LINES) / ZONE_LINES;
			uint16_t signature[2];
			hd_begin_in((uint8_t)band, (int16_t)(zone * ZONE_LINES), ZONE_LINES);
			check(hd_drawing(), "hd_drawing vrai pendant un dessin", round);
			draw_scene();
			hd_signature(signature);
			check(signature[0] == before[zone][0] && signature[1] == before[zone][1], "signature du dessin = celle du relevé",
			      round * 100L + band);
			for (unsigned line = 0; line < HD_BAND_LINES; ++line)
				for (unsigned x = 0; x < W; ++x)
					check(first[band * HD_BAND_LINES + line][x] == !(hd_band[line * HD_LINE_PITCH + x / 8U] >> (7U - x % 8U) & 1U),
					      "dessin par zone = dessin par bande", round * 100L + band);
		}

		/* une primitive retouchée : toute zone dont les points changent change de signature */
		const unsigned victim = (unsigned)random_in(0, (int)scene_count - 1);
		switch (random_in(0, 4)) {
		case 0: scene[victim].a += random_in(0, 1) ? 1 : -1; break;
		case 1: scene[victim].b += random_in(0, 1) ? 1 : -1; break;
		case 2: scene[victim].c = scene[victim].c % 94 + 1; break;
		case 3: scene[victim].d = scene[victim].d % 40 + 1; break;
		default: scene[victim].kind = (scene[victim].kind + 1) % 5; break;
		}
		if (scene[victim].a < 0)
			scene[victim].a = 0;
		if (scene[victim].b < 0)
			scene[victim].b = 0;
		zone_signatures(after);
		render(draw_scene);
		for (int zone = 0; zone < ZONES; ++zone) {
			const int same_points = !memcmp(first[zone * ZONE_LINES], got[zone * ZONE_LINES], (size_t)ZONE_LINES * W);
			const int same_signature = before[zone][0] == after[zone][0] && before[zone][1] == after[zone][1];
			check(same_points || !same_signature, "points changés sans changement de signature", round * 100L + zone);
			if (same_points)
				++same_zones;
			else
				++changed_zones;
		}
	}
	check(changed_zones > 700U && same_zones > 700U, "le test couvre des zones changées et inchangées", (long)changed_zones);
}

/* Signature d'un texte : des changements qui se compensent dans une somme pondérée (« 121 » devenu « 202 », deux
 * caractères échangés) changent la signature ; et hd_blank ne dit blanc que d'un tampon blanc */
static void test_text_notes(void)
{
	char text[24], other[24];
	for (int round = 0; round < 300000; ++round) {
		const int length = random_in(3, 22);
		for (int i = 0; i < length; ++i)
			text[i] = (char)random_in(0x21, 0x7e);
		text[length] = '\0';
		memcpy(other, text, sizeof other);
		const int at = random_in(0, length - 3), kind = random_in(0, 3);
		if (kind == 0) { /* +1, -2, +1 */
			other[at] = (char)(other[at] + 1);
			other[at + 1] = (char)(other[at + 1] - 2);
			other[at + 2] = (char)(other[at + 2] + 1);
		} else if (kind == 1) { /* deux voisins échangés */
			other[at] = text[at + 1];
			other[at + 1] = text[at];
		} else if (kind == 2) { /* +d, -d à distance */
			const int delta = random_in(1, 9);
			other[at] = (char)(other[at] + delta);
			other[at + 2] = (char)(other[at + 2] - delta);
		} else
			other[random_in(0, length - 1)] ^= (char)(1 << random_in(0, 6));
		uint16_t first[2], second[2];
		hd_survey(0, 30);
		hd_note_text(text, 0xffU);
		hd_signature(first);
		hd_survey(0, 30);
		hd_note_text(other, 0xffU);
		hd_signature(second);
		if (memcmp(text, other, sizeof text))
			check(first[0] != second[0] || first[1] != second[1], "textes différents, même signature", round * 10L + kind);
	}
	hd_begin(0);
	check(hd_blank(), "tampon blanc après hd_begin", 0);
	for (unsigned index = 0; index < HD_BAND_BYTES; ++index)
		for (unsigned bit = 0; bit < 8U; ++bit) {
			hd_band[index] ^= (uint8_t)(1U << bit);
			check(!hd_blank(), "un point noir : tampon non blanc", (long)index);
			hd_band[index] ^= (uint8_t)(1U << bit);
		}
}

/* Marges blanches : hd_margins compte les lignes blanches du haut et du bas, d'après les seuls points des lignes
 * (la place de l'adresse et du remplissage, entre deux lignes d'un tampon rangé comme la trame, ne compte pas) */
static void test_margins(void)
{
	uint8_t top, bottom;
	hd_begin(0);
	hd_margins(&top, &bottom);
	check(top == HD_BAND_LINES && bottom == HD_BAND_LINES, "tampon blanc : marges de toute la bande", top);
#if HD_LINE_GAP
	for (unsigned line = 0; line < HD_BAND_LINES; ++line)
		memset(hd_band + line * HD_LINE_PITCH + HD_LINE_BYTES, 0, HD_LINE_GAP);
	hd_margins(&top, &bottom);
	check(top == HD_BAND_LINES && bottom == HD_BAND_LINES, "octets entre les lignes : sans effet sur les marges", top);
#endif
	for (int round = 0; round < 200000; ++round) {
		hd_begin(0);
		const unsigned first = (unsigned)random_in(0, (int)HD_BAND_LINES - 1);
		const unsigned last = (unsigned)random_in((int)first, (int)HD_BAND_LINES - 1);
		/* Un point noir sur la première et sur la dernière ligne non blanches, d'autres entre les deux ou non */
		hd_band[first * HD_LINE_PITCH + (unsigned)random_in(0, (int)HD_LINE_BYTES - 1)] ^= (uint8_t)(1U << random_in(0, 7));
		hd_band[last * HD_LINE_PITCH + (unsigned)random_in(0, (int)HD_LINE_BYTES - 1)] &= (uint8_t)~(1U << random_in(0, 7));
		if (last > first && random_in(0, 1))
			hd_band[(unsigned)random_in((int)first, (int)last) * HD_LINE_PITCH + (unsigned)random_in(0, (int)HD_LINE_BYTES - 1)] = 0;
		hd_margins(&top, &bottom);
		check(top == first, "marge du haut : lignes blanches avant la première ligne dessinée", round);
		check(bottom == HD_BAND_LINES - 1U - last, "marge du bas : lignes blanches après la dernière", round);
		check(!hd_blank(), "bande non blanche", round);
	}
}

int main(void)
{
	/* grille de l'interface -> points : une cellule de 6 unités = 17 points, une ligne de 8 unités = 30 points */
	for (unsigned cell = 0; cell <= 22U; ++cell)
		check(gfx_hd_x((uint8_t)(cell * 6U)) == (int16_t)(3 + 17 * (int)cell), "abscisse d'une cellule de texte", cell);
	for (unsigned x = 0; x < 137U; ++x) {
		const int step = gfx_hd_x((uint8_t)(x + 1U)) - gfx_hd_x((uint8_t)x);
		check(step == 2 || step == 3, "une unité fait 2 ou 3 points de large", x);
		check(gfx_hd_x((uint8_t)x) == 3 + (int)(17U * x / 6U), "abscisse", x);
	}
	check(gfx_hd_x(GFX_WIDTH) == HD_WIDTH - 3, "la grille tient dans la zone visible, 3 points de marge", gfx_hd_x(GFX_WIDTH));
	for (unsigned row = 0; row <= 8U; ++row)
		check(gfx_hd_y((uint8_t)(row * 8U)) == (int16_t)(30 * (int)row), "ordonnée d'une ligne de texte", row);
	for (unsigned y = 0; y < 68U; ++y)
		check(gfx_hd_y((uint8_t)y) == (int)(15U * y / 4U), "ordonnée", y);

	test_areas();
	test_glyphs();
	test_pictures();
	test_signatures();
	test_text_notes();
	test_margins();

	/* les marges cachées par le boîtier restent blanches : déjà couvert par la comparaison de toute la largeur */
	printf("tests dessin LS027 : %u verifications passent\n", checks);
	return 0;
}
