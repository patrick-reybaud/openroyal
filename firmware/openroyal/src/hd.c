/*
 * OpenRoyal - dessin à la résolution de l'écran Sharp LS027B7DH01 : voir hd.h.
 *
 * Écrit pour le MSP430, dont les décalages de plusieurs bits sont des boucles (bits.h). Aucun n'est fait ici sur le
 * trajet d'un point, d'une ligne ou d'un glyphe : un motif se décale par une multiplication, les octets se lisent par
 * les fonctions de bits.h, et les points se doublent par une table.
 * Mesuré dans un émulateur qui compte les cycles : 84 ms de dessin par image en moyenne à 8 MHz, contre 152 ms avec
 * des décalages.
 */
/* Seul module compilé pour la vitesse et non pour la taille : 412 octets de plus, 11 % de temps de dessin en moins
 * (make bench). -DHD_SMALL revient au réglage général. */
#if defined(__MSP430__) && !defined(HD_SMALL)
#pragma GCC optimize ("O2")
#endif
#include "hd.h"
#include <stdbool.h>
#include "bits.h"
#include "font_hd.h"

#ifndef LCD_LEFT
#define LCD_LEFT 10
#endif
#if LCD_LEFT < 0 || LCD_LEFT > 20
#error "LCD_LEFT : de 0 à 20"
#endif

#if HD_TRAME
/* Les points d'une ligne commencent à une adresse paire : le tampon est aligné, HD_BAND_LEAD et HD_LINE_PITCH pairs */
static uint8_t buffers[HD_BUFFERS][HD_BUFFER_BYTES] __attribute__((aligned(2)));
uint8_t *hd_band = buffers[0] + HD_BAND_LEAD;

void hd_flip(void)
{
	hd_band = hd_band == buffers[0] + HD_BAND_LEAD ? buffers[1] + HD_BAND_LEAD : buffers[0] + HD_BAND_LEAD;
}
#else
uint8_t hd_band[HD_BAND_BYTES] __attribute__((aligned(2)));
#endif
static int16_t band_top, band_end; /* lignes dessinées : de band_top à band_end - 1 ; aucune pendant un relevé */
static int16_t zone_top, zone_end; /* lignes relevées dans la signature */
static uint8_t band_number;
static uint16_t note_turn, note_sum; /* signature en cours */

#define NOWHERE ((int16_t)-32768) /* band_top = band_end = NOWHERE : rien n'est dessiné */

/*
 * Signature : chaque primitive qui touche la zone y note ses arguments avant de dessiner ; deux passes qui donnent la
 * même signature ont émis les mêmes primitives, donc dessinent les mêmes points. Les empreintes de points (hd_hash)
 * utilisent le même mélange.
 * Deux mots d'état, mêlés à chaque valeur par addition, ou exclusif, rotation d'un bit et échange d'octets : six
 * instructions sans boucle sur le MSP430. Une somme pondérée ne suffit pas : des changements réguliers s'y
 * compensent (le même trait sur plusieurs lignes, « 121 » devenu « 202 »). Ce mélange-ci a été retenu parmi dix sur
 * six millions de changements de ce genre : aucune confusion sur 32 bits, et chaque moitié seule en fait une sur
 * 65 536 comme un tirage au hasard.
 */
#define MIX(turn, sum, value) \
	do { \
		(sum) = (uint16_t)((sum) + (uint16_t)(value)); \
		(turn) = rotate_1((turn) ^ (sum)); \
		(sum) = (uint16_t)(swap_bytes(sum) + (turn)); \
	} while (0)

static void note(const uint16_t first, const uint16_t second, const uint16_t third, const uint16_t fourth)
{
	uint16_t turn = note_turn, sum = note_sum;
	MIX(turn, sum, first);
	MIX(turn, sum, second);
	MIX(turn, sum, third);
	MIX(turn, sum, fourth);
	note_turn = turn;
	note_sum = sum;
}

void hd_note(const uint16_t value)
{
	MIX(note_turn, note_sum, value);
}

void hd_note_text(const char *string, uint8_t limit)
{
	uint16_t turn = note_turn, sum = note_sum;
	for (; limit && *string; --limit, ++string)
		MIX(turn, sum, (uint8_t)*string);
	note_turn = turn;
	note_sum = sum;
}

void hd_signature(uint16_t signature[2])
{
	signature[0] = note_turn;
	signature[1] = note_sum;
}

bool hd_drawing(void)
{
	return band_end != NOWHERE;
}

bool hd_drawn(const int16_t y, const int16_t height)
{
	return y < band_end && y + height > band_top;
}

typedef uint16_t __attribute__((may_alias)) word_t; /* le tampon vu par mots, pour l'effacer deux fois plus vite */
#if HD_BAND_BYTES % 10U && HD_BAND_BYTES % 12U
#error "hd_begin efface le tampon par groupes de 5 ou de 6 mots"
#endif
#if (HD_BAND_LEAD | HD_LINE_PITCH) & 1U
#error "les lignes du tampon doivent commencer à une adresse paire"
#endif

void hd_survey(const int16_t top, const int16_t height)
{
	band_top = band_end = NOWHERE;
	zone_top = top;
	zone_end = (int16_t)(top + height);
	note_turn = note_sum = 0;
}

void hd_begin_in(const uint8_t band, const int16_t top, const int16_t height)
{
	hd_begin(band);
	zone_top = top;
	zone_end = (int16_t)(top + height);
}

void hd_begin(const uint8_t band)
{
	band_number = band;
	band_top = zone_top = (int16_t)(band * HD_BAND_LINES);
	band_end = zone_end = (int16_t)(band_top + (int16_t)HD_BAND_LINES);
	note_turn = note_sum = 0;
	word_t *words = (word_t *)hd_band;
#if HD_TRAME
	/* Le tampon entier, place de l'adresse et du remplissage comprise : le pilote de l'écran les écrit à l'envoi */
	for (uint16_t count = HD_BAND_BYTES / 12U; count; --count, words += 6) {
		words[0] = 0xffffU;
		words[1] = 0xffffU;
		words[2] = 0xffffU;
		words[3] = 0xffffU;
		words[4] = 0xffffU;
		words[5] = 0xffffU;
	}
#else
	for (uint8_t count = HD_BAND_BYTES / 10U; count; --count, words += 5) {
		words[0] = 0xffffU;
		words[1] = 0xffffU;
		words[2] = 0xffffU;
		words[3] = 0xffffU;
		words[4] = 0xffffU;
	}
#endif
}

/* Le tampon est resté blanc : rien n'a été dessiné dans la bande */
bool hd_blank(void)
{
#if HD_BAND_BYTES / 2U > 255U
	typedef uint16_t count_t;
#else
	typedef uint8_t count_t;
#endif
	const word_t *words = (const word_t *)hd_band;
	for (count_t count = HD_BAND_BYTES / 2U; count; --count)
		if (*words++ != 0xffffU)
			return false;
	return true;
}

/* Une ligne du tampon est blanche : ses 25 mots de points */
static bool line_blank(const word_t *words)
{
	for (uint8_t count = HD_LINE_BYTES / 2U; count; --count)
		if (*words++ != 0xffffU)
			return false;
	return true;
}

void hd_margins(uint8_t *const top, uint8_t *const bottom)
{
	const uint8_t *line = hd_band;
	uint8_t count = 0;
	for (; count < HD_BAND_LINES && line_blank((const word_t *)line); ++count)
		line += HD_LINE_PITCH;
	*top = count;
	if (count == HD_BAND_LINES) {
		*bottom = count;
		return;
	}
	/* Une ligne au moins n'est pas blanche : la boucle s'arrête sur elle au plus tard */
	line = hd_band + (HD_BAND_LINES - 1U) * HD_LINE_PITCH;
	for (count = 0; line_blank((const word_t *)line); ++count)
		line -= HD_LINE_PITCH;
	*bottom = count;
}

uint8_t hd_band_index(void)
{
	return band_number;
}

bool hd_visible(const int16_t y, const int16_t height)
{
	return y < zone_end && y + height > zone_top;
}

static const uint8_t left_mask[8] = {0xff, 0x7f, 0x3f, 0x1f, 0x0f, 0x07, 0x03, 0x01};  /* du point n au bord droit */
static const uint8_t right_mask[8] = {0x80, 0xc0, 0xe0, 0xf0, 0xf8, 0xfc, 0xfe, 0xff}; /* du bord gauche au point n */

/* Place de chaque ligne de la bande dans le tampon : une table plutôt qu'une multiplication par point dessiné */
#define OFFSET(n)    (uint16_t)((n) * HD_LINE_PITCH)
#define OFFSETS_6(n) OFFSET(n), OFFSET((n) + 1U), OFFSET((n) + 2U), OFFSET((n) + 3U), OFFSET((n) + 4U), OFFSET((n) + 5U)
static const uint16_t line_offset[HD_BAND_LINES] = {
	OFFSETS_6(0U),
#if HD_BAND_LINES == 30U
	OFFSETS_6(6U), OFFSETS_6(12U), OFFSETS_6(18U), OFFSETS_6(24U),
#elif HD_BAND_LINES != 6U
#error "HD_BAND_LINES : 6 ou 30"
#endif
};

/* Adresse dans le tampon de l'octet qui contient le point x (déjà décalé de la marge) de la ligne y de la bande */
static uint8_t *byte_at(const int16_t x, const int16_t y)
{
	return hd_band + eighth((uint16_t)x) + line_offset[y - band_top];
}

/* Les lignes d'une zone : premier octet, octets entiers, dernier octet */
#define AREA_ROWS(FIRST, WHOLE, LAST) \
	for (; lines; --lines, line += HD_LINE_PITCH) { \
		uint8_t *target = line; \
		FIRST; \
		if (between) { \
			for (uint8_t count = (uint8_t)(between - 1U); count; --count) { \
				++target; \
				WHOLE; \
			} \
			++target; \
			LAST; \
		} \
	}

#if HD_SHADES
static void shade(int16_t x, int16_t y, int16_t width, int16_t height, uint8_t operation);
#endif

/* La zone, sans note ni relevé : pour les primitives qui ont déjà noté leurs propres arguments */
void hd_area_quiet(int16_t x, int16_t y, const int16_t width, const int16_t height, const uint8_t operation)
{
#if HD_SHADES
	if (operation >= HD_GREY) {
		shade(x, y, width, height, operation);
		return;
	}
#endif
	int16_t bottom = (int16_t)(y + height), right = (int16_t)(x + width); /* exclus */
	if (y < band_top)
		y = band_top;
	if (bottom > band_end)
		bottom = band_end;
	if (y >= bottom)
		return;
	if (x < 0)
		x = 0;
	if (right > HD_WIDTH)
		right = HD_WIDTH;
	if (x >= right)
		return;
	x = (int16_t)(x + LCD_LEFT);
	right = (int16_t)(right + LCD_LEFT - 1); /* dernier point, compris */
	uint8_t first = left_mask[x & 7];
	uint8_t last = right_mask[right & 7];
	const uint8_t between = (uint8_t)(eighth((uint16_t)right) - eighth((uint16_t)x)); /* octets après le premier */
	if (!between)
		first &= last;
	uint8_t *line = byte_at(x, y);
	uint8_t lines = (uint8_t)(bottom - y);
	if (operation == HD_BLACK) {
		first = (uint8_t)~first;
		last = (uint8_t)~last;
		AREA_ROWS(*target &= first, *target = 0, *target &= last)
	} else if (operation == HD_WHITE) {
		AREA_ROWS(*target |= first, *target = 0xffU, *target |= last)
	} else {
		/* Inversion : c'est la surbrillance d'une ligne de menu, presque toute la largeur de l'écran. Les octets
		 * entiers sont inversés deux par deux. */
		for (; lines; --lines, line += HD_LINE_PITCH) {
			uint8_t *target = line;
			*target ^= first;
			if (between) {
				uint8_t count = (uint8_t)(between - 1U);
				++target;
				if (count && ((uintptr_t)target & 1U)) {
					*target++ ^= 0xffU;
					--count;
				}
				for (; count >= 2U; count = (uint8_t)(count - 2U), target += 2)
					*(word_t *)target ^= 0xffffU;
				if (count)
					*target++ ^= 0xffU;
				*target ^= last;
			}
		}
	}
}

#if HD_SHADES
/* Gris : les points du semis sont noircis, les autres restent. Une ligne sur deux porte l'un des deux motifs. */
static void shade(int16_t x, int16_t y, const int16_t width, const int16_t height, const uint8_t operation)
{
	int16_t bottom = (int16_t)(y + height), right = (int16_t)(x + width); /* exclus */
	if (y < band_top)
		y = band_top;
	if (bottom > band_end)
		bottom = band_end;
	if (y >= bottom)
		return;
	if (x < 0)
		x = 0;
	if (right > HD_WIDTH)
		right = HD_WIDTH;
	if (x >= right)
		return;
	x = (int16_t)(x + LCD_LEFT);
	right = (int16_t)(right + LCD_LEFT - 1);
	uint8_t first = left_mask[x & 7];
	const uint8_t last = right_mask[right & 7];
	const uint8_t between = (uint8_t)(eighth((uint16_t)right) - eighth((uint16_t)x));
	if (!between)
		first &= last;
	uint8_t *line = byte_at(x, y);
	const uint8_t even = operation == HD_GREY ? 0xaaU : 0x88U, odd = operation == HD_GREY ? 0x55U : 0x22U;
	for (; y < bottom; ++y, line += HD_LINE_PITCH) {
		const uint8_t keep = (uint8_t)~(y & 1 ? odd : even);
		uint8_t *target = line;
		*target &= (uint8_t)(keep | (uint8_t)~first);
		if (between) {
			for (uint8_t count = (uint8_t)(between - 1U); count; --count)
				*++target &= keep;
			++target;
			*target &= (uint8_t)(keep | (uint8_t)~last);
		}
	}
}
#endif

/* Marque ajoutée à la dernière valeur notée, pour que deux primitives différentes de mêmes arguments diffèrent */
enum { NOTE_WHITE = 0x1000, NOTE_INVERT = 0x2000, NOTE_FRAME = 0x3000, NOTE_DISC = 0x4000, NOTE_PICTURE = 0x5000,
       NOTE_DOUBLE = 0x6000, NOTE_GREY = 0x7000, NOTE_LIGHT = 0x8000 };

void hd_area(const int16_t x, const int16_t y, const int16_t width, const int16_t height, const uint8_t operation)
{
	if (y >= zone_end || y + height <= zone_top)
		return;
#if HD_SHADES
	static const uint16_t marks[] = {0, NOTE_WHITE, NOTE_INVERT, NOTE_GREY, NOTE_LIGHT};
	note((uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)(height + marks[operation]));
#else
	note((uint16_t)x, (uint16_t)y, (uint16_t)width,
	     (uint16_t)(height + (operation == HD_BLACK ? 0 : operation == HD_WHITE ? NOTE_WHITE : NOTE_INVERT)));
#endif
	hd_area_quiet(x, y, width, height, operation);
}

void hd_frame(const int16_t x, const int16_t y, const int16_t width, const int16_t height, const uint8_t thickness)
{
	if (y >= zone_end || y + height <= zone_top)
		return;
	note((uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)(height + thickness + NOTE_FRAME));
	if (band_end == NOWHERE)
		return;
	hd_area_quiet(x, y, width, thickness, HD_BLACK);
	hd_area_quiet(x, (int16_t)(y + height - thickness), width, thickness, HD_BLACK);
	hd_area_quiet(x, y, thickness, height, HD_BLACK);
	hd_area_quiet((int16_t)(x + width - thickness), y, thickness, height, HD_BLACK);
}

/* Pour chaque ligne du disque qui tombe dans la bande, la demi-largeur est la plus grande valeur dont le carré, ajouté
 * à celui de l'écart à la ligne du centre, ne dépasse pas le carré du rayon augmenté d'un demi-point. */
void hd_disc(const int16_t x, const int16_t y, const uint8_t radius, const uint8_t operation)
{
	if (y + radius < zone_top || y - radius >= zone_end)
		return;
	note((uint16_t)x, (uint16_t)y, radius, (uint16_t)(operation + NOTE_DISC));
	const int16_t bottom = band_end;
	if (y + radius < band_top || y - radius >= bottom)
		return;
	const int16_t limit = (int16_t)(radius * radius + radius);
	int16_t half = radius;
	for (int16_t down = 0; down <= radius; ++down) {
		while (half * half + down * down > limit)
			--half;
		if (y - down >= band_top && y - down < bottom)
			hd_area_quiet((int16_t)(x - half), (int16_t)(y - down), (int16_t)(2 * half + 1), 1, operation);
		if (down && y + down >= band_top && y + down < bottom)
			hd_area_quiet((int16_t)(x - half), (int16_t)(y + down), (int16_t)(2 * half + 1), 1, operation);
	}
}

/* Une courbe appelle cette fonction pour chacune de ses colonnes, à chaque bande : le trait hors de la bande, cas le
 * plus fréquent, est écarté ici par deux comparaisons */
void hd_stroke(const int16_t x, int16_t y0, int16_t y1)
{
	if (y0 > y1) {
		const int16_t swap = y0;
		y0 = y1;
		y1 = swap;
	}
	if (y0 >= band_end || y1 + 2 <= band_top)
		return;
	hd_area_quiet(x, y0, 2, (int16_t)(y1 - y0 + 2), HD_BLACK);
}

/* ------------------------------------------------------------------ glyphes */

/*
 * Décalage d'un motif de n points vers la droite (n = x modulo 8) : le multiplier par 256 >> n le range un octet plus
 * haut, décalé. Le produit de 32 bits se lit ensuite octet par octet : celui de gauche est l'octet de poids faible du
 * mot de poids fort, puis viennent les deux octets du mot de poids faible.
 */
static const uint16_t shift_factor[8] = {256U, 128U, 64U, 32U, 16U, 8U, 4U, 2U};

/* Ligne `row` d'un glyphe, comptée depuis sa première ligne encrée : 12 points en poids fort, 0 hors du dessin */
static uint16_t glyph_row(const uint16_t *runs, const uint16_t *const end, int16_t row)
{
	if (row < 0)
		return 0;
	for (; runs < end; ++runs) {
		const int16_t count = (int16_t)((*runs & 15U) + 1U);
		if (row < count)
			return *runs & 0xfff0U;
		row = (int16_t)(row - count);
	}
	return 0;
}

/* Chaque bit d'un quartet écarté de son voisin : le bit n va en position 2n. Sert à doubler une ligne de points.
 * Une table par octet (512 octets de flash) irait un peu plus vite ; la place manque. */
static const uint8_t spread[16] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15,
                                   0x40, 0x41, 0x44, 0x45, 0x50, 0x51, 0x54, 0x55};

static uint16_t spread_byte(const uint8_t byte)
{
	return swap_bytes(spread[high_nibble(byte)]) | spread[byte & 15U];
}

/* 8 points de `left` et de `right` entrelacés : gauche, droite, gauche, droite... en commençant par le poids fort */
static uint16_t interleaved(const uint8_t left, const uint8_t right)
{
	const uint16_t wide = spread_byte(left);
	return (uint16_t)(wide + wide) | spread_byte(right);
}

/* Glyphe doublé : chaque point en donne quatre, et un coin est repris du voisin quand deux voisins qui se touchent
 * par ce coin sont pareils et les deux autres différents (algorithme EPX ou Scale2x). Les diagonales en sortent
 * lissées au point près, sans police supplémentaire. Rend les 24 points d'une demi-ligne : `centre` est la ligne du
 * glyphe, `beside` sa voisine du côté de cette demi-ligne, `other` celle de l'autre côté. */
static void double_row(const uint16_t centre, const uint16_t beside, const uint16_t other, uint16_t *const head,
                       uint8_t *const tail)
{
	const uint16_t from_left = (centre >> 1) & 0xfff0U, from_right = (uint16_t)(centre << 1);
	const uint16_t differ = (beside ^ other) & (from_left ^ from_right);
	const uint16_t take_left = differ & (uint16_t)~(from_left ^ beside);
	const uint16_t take_right = differ & (uint16_t)~(from_right ^ beside);
	const uint16_t left = (uint16_t)((centre & (uint16_t)~take_left) | (from_left & take_left));    /* moitiés gauches */
	const uint16_t right = (uint16_t)((centre & (uint16_t)~take_right) | (from_right & take_right)); /* moitiés droites */
	*head = interleaved(high_byte(left), high_byte(right));
	*tail = high_byte(interleaved((uint8_t)left, (uint8_t)right));
}

void hd_glyph(const uint16_t *const index, const uint8_t glyph, const int16_t x, const int16_t y, const uint8_t scale)
{
	note((uint16_t)(uintptr_t)index, (uint16_t)(glyph + (scale > 1U ? NOTE_DOUBLE : 0)), (uint16_t)x, (uint16_t)y);
	hd_glyph_quiet(index, glyph, x, y, scale);
}

void hd_glyph_quiet(const uint16_t *const index, const uint8_t glyph, int16_t x, int16_t y, const uint8_t scale)
{
	const int16_t bottom = band_end;
	if (y >= bottom)
		return; /* sous la bande, ou simple relevé */
	const uint16_t *runs = font_hd_data + index[glyph];
	const uint16_t *const end = font_hd_data + index[glyph + 1U];
	const uint16_t header = *runs++;
	int16_t top = (uint8_t)header, left = high_byte(header);
	if (scale > 1U) {
		top = (int16_t)(top + top);
		left = (int16_t)(left + left);
	}
	y = (int16_t)(y + top);
	x = (int16_t)(x + left);
	/* Le glyphe entier doit tenir dans la zone visible : 12 points, 24 s'il est doublé */
	if (y >= bottom || x < 0 || x > HD_WIDTH - (scale > 1U ? 24 : 12))
		return;
	x = (int16_t)(x + LCD_LEFT);
	const uint16_t factor = shift_factor[x & 7];
	if (scale > 1U) {
		int16_t line_y = y < band_top ? band_top : y;
		uint8_t *line = byte_at(x, line_y);
		int16_t known = -2; /* ligne du glyphe dont les trois lignes ci-dessous sont lues */
		uint16_t above = 0, centre = 0, below = 0;
		for (; line_y < bottom; ++line_y, line += HD_LINE_PITCH) {
			const int16_t offset = (int16_t)(line_y - y);
			const int16_t source = offset >> 1;
			if (source != known) {
				known = source;
				centre = glyph_row(runs, end, source);
				above = glyph_row(runs, end, (int16_t)(source - 1));
				below = glyph_row(runs, end, (int16_t)(source + 1));
			}
			if (!centre)
				continue; /* ligne vide : le lissage ne reprend que des points de la même ligne */
			uint16_t head;
			uint8_t tail;
			if (offset & 1)
				double_row(centre, below, above, &head, &tail);
			else
				double_row(centre, above, below, &head, &tail);
			if (!(head | tail))
				continue;
			/* 24 points décalés : jusqu'à 4 octets */
			const uint32_t wide = (uint32_t)head * factor;
			const uint16_t low = (uint16_t)wide, narrow = (uint16_t)(tail * factor);
			line[0] &= (uint8_t)~(uint16_t)(wide >> 16);
			line[1] &= (uint8_t)~high_byte(low);
			line[2] &= (uint8_t)~(low | high_byte(narrow));
			if ((uint8_t)narrow)
				line[3] &= (uint8_t)~narrow;
		}
		return;
	}
	for (; runs < end && y < bottom; ++runs) {
		const int16_t next = (int16_t)(y + (int16_t)(*runs & 15U) + 1);
		const uint16_t bits = *runs & 0xfff0U;
		if (next > band_top && bits) {
			int16_t line_y = y < band_top ? band_top : y;
			const int16_t stop = next < bottom ? next : bottom;
			uint8_t *line = byte_at(x, line_y);
			/* Le motif est décalé une fois pour toutes les lignes de la plage : 12 points, jusqu'à 3 octets */
			const uint32_t wide = (uint32_t)bits * factor;
			const uint16_t low = (uint16_t)wide;
			const uint8_t first = (uint8_t)~(uint16_t)(wide >> 16), second = (uint8_t)~high_byte(low), third = (uint8_t)~low;
			for (; line_y < stop; ++line_y, line += HD_LINE_PITCH) {
				line[0] &= first;
				line[1] &= second;
				if (third != 0xffU)
					line[2] &= third;
			}
		}
		y = next;
	}
}

/* ------------------------------------------------------------------ images
 * Format : largeur, hauteur, puis pour chaque groupe de lignes identiques un octet d'en-tête (4 bits de poids faible :
 * nombre de plages noires ; 4 bits de poids fort : nombre de lignes - 1) suivi, par plage, de son début et de sa
 * longueur. Bit 7 de la largeur : image symétrique, seule la moitié gauche est décrite (largeur = celle de la
 * moitié) et chaque plage est reportée de l'autre côté de l'axe. */

void hd_picture(const uint8_t *picture, const int16_t x, int16_t y)
{
	const uint8_t half = *picture & 0x7fU;
	const bool mirrored = (bool)(*picture++ & 0x80U);
	const int16_t end_y = (int16_t)(y + *picture++);
	if (y >= zone_end || end_y <= zone_top)
		return;
	note((uint16_t)(uintptr_t)picture, (uint16_t)x, (uint16_t)y, NOTE_PICTURE);
	const int16_t bottom = band_end;
	while (y < end_y && y < bottom) {
		const uint8_t header = *picture++;
		uint8_t spans = header & 15U;
		uint8_t lines = 1U;
		for (uint8_t repeat = header & 0xf0U; repeat; repeat = (uint8_t)(repeat - 16U))
			++lines;
		if (y + lines > band_top) {
			for (; spans; --spans, picture += 2) {
				hd_area_quiet((int16_t)(x + picture[0]), y, picture[1], lines, HD_BLACK);
				if (mirrored)
					hd_area_quiet((int16_t)(x + 2 * half - picture[0] - picture[1]), y, picture[1], lines, HD_BLACK);
			}
		} else
			picture += 2U * spans;
		y = (int16_t)(y + lines);
	}
}
