/*
 * OpenRoyal - page « Test des organes » sur l'écran Sharp LS027B7DH01 : voir ui_test.h.
 *
 * La page reprend la façade de la radio, comme l'écran du firmware de diagnostic (../src/diagview.c), mais dessinée
 * aux points de l'écran (380 x 240 visibles) et non sur la grille de 132 x 64 :
 *
 *   digi-adj.   L                   reste                    G   digi-adj.
 *   O (latéral)     N                 21                   I     J (latéral)
 *   M (touche)  ┌─ manche ─┐  E                       F  ┌─ manche ─┐  H (touche)
 *   P (latéral) └─ gauche ─┘                             └─ droit  ─┘  K (latéral)
 *        croix de trim        clavier, deux rangées        croix de trim
 *
 * Chaque organe montre à la fois où il est et ce qu'il a déjà fait :
 *   levier        pavé plein à sa position, point dans les positions déjà vues, lettre en réserve quand il les a
 *                 toutes vues ;
 *   manche        disque à sa place, et sur chaque côté du cadre une butée qui s'épaissit quand elle a été
 *                 atteinte ;
 *   curseur       pavé à sa place, butée épaissie en haut et en bas, lettre en réserve ;
 *   touche        cadre vide, puis pleine tant qu'elle est enfoncée, puis en réserve avec un liseré une fois relâchée ;
 *   digi-adj.     repère qui tourne avec lui, anneau épaissi quand il a tourné, point au centre quand il a été
 *                 enfoncé.
 * Place des manches et des curseurs. Étalonnage fait et cohérent : leur place étalonnée, celle dont la radio se sert
 * (inputs_axis). Le disque couvre la croix du cadre quand le manche est à son neutre, où que ce neutre soit dans la
 * course, et touche le bord en butée ; le pavé d'un curseur est à mi-hauteur à son cran. Un disque à côté de la croix,
 * manche lâché, dit donc que l'étalonnage est à refaire. Sinon (étalonnage jamais fait, ou refusé à la mise en
 * marche) : leur mesure brute, pour que la page serve quand même à chercher une panne ; le neutre d'un manche n'est
 * alors pas tout à fait sur la croix. Les butées atteintes, elles, sont toujours jugées sur la mesure brute (ui.c).
 */
#include "ui_test.h"
#include "ui.h"
#include "draw.h"
#include "platform.h"
#include "../src/gfx.h"

#if UI_TEST_PAGE && LCD_LS027
#if !UI_FINE
#error "la page de test dessine les touches de menu avec les pictogrammes de pictures_hd.c (UI_FINE)"
#endif
#include "pictures_hd.h"
#include "../src/font_hd.h"

#define STROKE 2 /* épaisseur des contours, en points */

/* ------------------------------------------------------------------ textes */

#define MAIN_GLYPH(symbol) ((uint8_t)((symbol) - 0x20))                      /* police principale : ASCII */
#define ICON_GLYPH(code)   ((uint8_t)(95U + FONT_HD_ACCENTS + (code) - 1U)) /* ses pictogrammes, codes de font_ui.h */
#define SMALL_PITCH 10

/* Petite police (10 x 18) : chiffres, majuscules, espace et deux-points suffisent ici */
static uint8_t small_glyph(const char symbol)
{
	if (symbol >= '0' && symbol <= '9')
		return (uint8_t)(symbol - '0');
	if (symbol >= 'A' && symbol <= 'Z')
		return (uint8_t)(symbol - 'A' + 10);
	return symbol == ':' ? FONT_HD_SMALL_SPACE + 2U : FONT_HD_SMALL_SPACE;
}

static void small_text(int16_t x, const int16_t y, const char *string)
{
	if (!hd_visible(y, (int16_t)FONT_HD_SMALL_H))
		return;
	for (; *string; ++string, x = (int16_t)(x + SMALL_PITCH))
		hd_glyph(font_hd_small, small_glyph(*string), x, y, 1U);
}

/* Lettre d'un organe, en réserve (blanc sur noir) quand il a entièrement répondu */
static void tag(const int16_t x, const int16_t y, const char letter, const bool done)
{
	hd_glyph(font_hd_small, small_glyph(letter), x, y, 1U);
	if (done)
		hd_area((int16_t)(x - 3), (int16_t)(y + 1), 16, 16, HD_INVERT); /* les majuscules tiennent des lignes 4 à 14 */
}

/* ------------------------------------------------------------------ interrupteurs */

enum { SHAPE_V3, SHAPE_V2, SHAPE_H3, SHAPE_PUSH };

typedef struct lever {
	char letter;
	uint8_t shape;
	uint8_t outward;      /* levier latéral : +100 % vers la droite. Les deux basculent vers le centre de la radio. */
	int16_t x, y;         /* coin haut gauche du corps ; centre du bouton pour une touche */
	int16_t tag_x, tag_y; /* sa lettre */
} lever_s;

#define CELL 14 /* côté d'une position de levier, en points */
#define SLOT (CELL + 2)
#define BODY 18 /* largeur du corps : une position et le contour */

/* Dans l'ordre de CTRL_SWITCH_G : G H I J K, coin droit de la radio, puis L M N O P, coin gauche */
static const lever_s levers[10] = {
	{'G', SHAPE_V3, 0, 304, 0, 290, 14},
	{'H', SHAPE_PUSH, 0, 367, 86, 342, 77},
	{'I', SHAPE_V2, 0, 258, 30, 280, 38},
	{'J', SHAPE_H3, 0, 328, 50, 314, 51},
	{'K', SHAPE_V2, 0, 358, 108, 342, 116},
	{'L', SHAPE_V3, 0, 58, 0, 80, 14},
	{'M', SHAPE_PUSH, 0, 13, 86, 28, 77},
	{'N', SHAPE_V2, 0, 104, 30, 90, 38},
	{'O', SHAPE_H3, 1, 2, 50, 56, 51},
	{'P', SHAPE_V2, 0, 4, 108, 28, 116},
};

static void draw_lever(const lever_s *const lever, const int16_t position, const uint8_t seen)
{
	const int16_t x = lever->x, y = lever->y;
	const uint8_t now = position > 0 ? TEST_LEVER_UP : position < 0 ? TEST_LEVER_DOWN : TEST_LEVER_MIDDLE;
	if (lever->shape == SHAPE_PUSH) {
		/* Touche ronde : enfoncée = +100 % */
		hd_disc(x, y, 10U, HD_BLACK);
		hd_disc(x, y, 8U, HD_WHITE);
		if (now == TEST_LEVER_UP)
			hd_disc(x, y, 5U, HD_BLACK);
		else if (seen & TEST_LEVER_UP)
			hd_disc(x, y, 2U, HD_BLACK);
		tag(lever->tag_x, lever->tag_y, lever->letter, seen == (TEST_LEVER_UP | TEST_LEVER_DOWN));
		return;
	}
	const uint8_t cells = lever->shape == SHAPE_V2 ? 2U : 3U;
	const int16_t length = (int16_t)(2 * STROKE + cells * SLOT - 2);
	const bool lying = lever->shape == SHAPE_H3;
	hd_frame(x, y, lying ? length : BODY, lying ? BODY : length, STROKE);
	for (uint8_t cell = 0; cell < cells; ++cell) {
		/* Position que montre la case : la première est en haut, ou du côté du centre de la radio */
		const uint8_t state = cell == 0U ? TEST_LEVER_UP : cell + 1U == cells ? TEST_LEVER_DOWN : TEST_LEVER_MIDDLE;
		const int16_t along = (int16_t)(STROKE + (lever->outward ? cells - 1U - cell : cell) * SLOT);
		const int16_t left = (int16_t)(x + (lying ? along : STROKE)), top = (int16_t)(y + (lying ? STROKE : along));
		if (now == state)
			hd_area(left, top, CELL, CELL, HD_BLACK);
		else if (seen & state)
			hd_area((int16_t)(left + 4), (int16_t)(top + 4), 6, 6, HD_BLACK);
	}
	tag(lever->tag_x, lever->tag_y, lever->letter,
	    seen == (cells == 3U ? TEST_LEVER_UP | TEST_LEVER_MIDDLE | TEST_LEVER_DOWN : TEST_LEVER_UP | TEST_LEVER_DOWN));
}

/* ------------------------------------------------------------------ digi-adjusteurs */

#define KNOB_Y      23
#define KNOB_RADIUS 22U

static void draw_knob(const int16_t x, const uint8_t turns, const bool turned, const bool pressed)
{
	/* Repère : huit places autour du centre, une par cran */
	static const int8_t mark[8][2] = {{0, -12}, {8, -8}, {12, 0}, {8, 8}, {0, 12}, {-8, 8}, {-12, 0}, {-8, -8}};
	if (!hd_visible(KNOB_Y - (int16_t)KNOB_RADIUS, (int16_t)(2U * KNOB_RADIUS + 1U)))
		return;
	hd_disc(x, KNOB_Y, KNOB_RADIUS, HD_BLACK);
	hd_disc(x, KNOB_Y, turned ? KNOB_RADIUS - 5U : KNOB_RADIUS - STROKE, HD_WHITE);
	hd_disc((int16_t)(x + mark[turns & 7U][0]), (int16_t)(KNOB_Y + mark[turns & 7U][1]), 3U, HD_BLACK);
	if (pressed)
		hd_disc(x, KNOB_Y, 4U, HD_BLACK);
}

/* ------------------------------------------------------------------ manches et curseurs */

#define STICK_Y    70
#define STICK_SIZE 92
#define STICK_HALF (STICK_SIZE / 2)
#define STICK_REACH 34 /* course du disque de part et d'autre du centre : il reste dans le cadre, butées comprises */
#define END_LONG   30  /* butée atteinte : pavé de cette longueur, de cette épaisseur */
#define END_THICK  6

/* Mesure brute d'un axe (ordre de inputs_axis), remise dans le sens de l'organe : elle croît à droite ou en haut */
static uint16_t measure_of(const uint8_t axis)
{
	bool reversed;
	const uint16_t raw = adc_input(inputs_axis_measure(axis, &reversed));
	return reversed ? (uint16_t)(4095U - (raw > 4095U ? 4095U : raw)) : raw;
}

/* Place d'un axe étalonné (-1024..+1024) sur `span` points, arrondie : 0 à -100 %, span / 2 au neutre, span à
 * +100 %. Autour du neutre, la place ne change qu'à 1,5 % d'écart : le bruit de la mesure ne la fait pas battre. */
static int16_t place_of(const uint8_t axis, const uint8_t span)
{
	return (int16_t)(((uint32_t)(uint16_t)(inputs_axis(axis) + 1024) * span + 1024U) >> 11U);
}

/* Écart du disque au centre du cadre. Étalonné : nul au neutre, STICK_REACH en butée. Sinon, 16 pas de mesure par
 * point autour du milieu du convertisseur, soit 544 pas jusqu'au bout de sa course ; un manche de la radio en
 * parcourt 480 à 510 de chaque côté d'un neutre qui n'est pas ce milieu. */
static int16_t stick_offset(const uint8_t axis, const bool calibrated)
{
	if (calibrated)
		return (int16_t)(place_of(axis, 2 * STICK_REACH) - STICK_REACH);
	const int16_t offset = (int16_t)(((int16_t)measure_of(axis) - 2048) / 16);
	return offset > STICK_REACH ? STICK_REACH : offset < -STICK_REACH ? -STICK_REACH : offset;
}

/* Butée d'un côté du cadre, au milieu de ce côté : un repère, ou un pavé quand elle a été atteinte */
static void draw_end(const int16_t x, const int16_t y, const bool upright, const bool reached)
{
	const int16_t length = reached ? END_LONG : STROKE, thick = reached ? END_THICK : END_THICK + 1;
	if (upright)
		hd_area(x, (int16_t)(y - length / 2), thick, length, HD_BLACK);
	else
		hd_area((int16_t)(x - length / 2), y, length, thick, HD_BLACK);
}

/* `axis` : axe horizontal du manche, le vertical le suit */
static void draw_stick(const int16_t x, const uint8_t axis, const test_organs_s *const organs)
{
	if (!hd_visible(STICK_Y, STICK_SIZE))
		return;
	const int16_t middle_x = (int16_t)(x + STICK_HALF), middle_y = STICK_Y + STICK_HALF;
	const uint8_t sideways = organs->axis[axis], upward = organs->axis[axis + 1U];
	hd_frame(x, STICK_Y, STICK_SIZE, STICK_SIZE, STROKE);
	draw_end(x, middle_y, true, sideways & TEST_AXIS_LOW);
	draw_end((int16_t)(x + STICK_SIZE - (sideways & TEST_AXIS_HIGH ? END_THICK : END_THICK + 1)), middle_y, true,
	         sideways & TEST_AXIS_HIGH);
	draw_end(middle_x, (int16_t)(STICK_Y + STICK_SIZE - (upward & TEST_AXIS_LOW ? END_THICK : END_THICK + 1)), false,
	         upward & TEST_AXIS_LOW);
	draw_end(middle_x, STICK_Y, false, upward & TEST_AXIS_HIGH);
	/* croix du milieu du cadre : le disque la couvre tant que le manche est au neutre */
	hd_area((int16_t)(middle_x - 4), (int16_t)(middle_y - 1), 9, 1, HD_BLACK);
	hd_area((int16_t)(middle_x - 1), (int16_t)(middle_y - 4), 1, 9, HD_BLACK);
	hd_disc((int16_t)(middle_x + stick_offset(axis, organs->calibrated)),
	        (int16_t)(middle_y - stick_offset((uint8_t)(axis + 1U), organs->calibrated)), 5U, HD_BLACK);
}

#define SLIDER_Y      74
#define SLIDER_HEIGHT 84
#define SLIDER_WIDTH  16
#define SLIDER_KNOB   10 /* hauteur du pavé */

static void draw_slider(const int16_t x, const uint8_t axis, const char letter, const int16_t tag_x,
                        const test_organs_s *const organs)
{
	if (!hd_visible(SLIDER_Y, SLIDER_HEIGHT))
		return;
	/* Course du pavé : celle de l'étalonnage, cran à mi-hauteur ; sinon toute l'étendue du convertisseur (mesure
	 * / 16, de 0 à 255, puis à l'échelle) */
	const uint8_t travel = SLIDER_HEIGHT - 2 * STROKE - SLIDER_KNOB;
	const int16_t up = organs->calibrated ? place_of(axis, travel)
	                                      : (int16_t)(((uint16_t)(measure_of(axis) >> 4U) * travel) >> 8U);
	const uint8_t seen = organs->axis[axis];
	hd_frame(x, SLIDER_Y, SLIDER_WIDTH, SLIDER_HEIGHT, STROKE);
	hd_area((int16_t)(x + STROKE), (int16_t)(SLIDER_Y + STROKE + travel - up), SLIDER_WIDTH - 2 * STROKE, SLIDER_KNOB,
	        HD_BLACK);
	if (seen & TEST_AXIS_HIGH)
		hd_area((int16_t)(x - 3), SLIDER_Y, SLIDER_WIDTH + 6, END_THICK, HD_BLACK);
	if (seen & TEST_AXIS_LOW)
		hd_area((int16_t)(x - 3), SLIDER_Y + SLIDER_HEIGHT - END_THICK, SLIDER_WIDTH + 6, END_THICK, HD_BLACK);
	tag(tag_x, SLIDER_Y + SLIDER_HEIGHT / 2 - 9, letter, seen == (TEST_AXIS_LOW | TEST_AXIS_HIGH));
}

/* ------------------------------------------------------------------ touches */

/* Une touche : cadre vide ; pleine tant qu'elle est enfoncée ; une fois vue, en réserve avec un liseré blanc */
static void draw_cap(const int16_t x, const int16_t y, const int16_t width, const int16_t height, const bool held,
                     const bool seen)
{
	hd_frame(x, y, width, height, STROKE);
	if (held)
		hd_area((int16_t)(x + STROKE), (int16_t)(y + STROKE), (int16_t)(width - 2 * STROKE),
		        (int16_t)(height - 2 * STROKE), HD_INVERT);
	else if (seen)
		hd_area((int16_t)(x + STROKE + 1), (int16_t)(y + STROKE + 1), (int16_t)(width - 2 * STROKE - 2),
		        (int16_t)(height - 2 * STROKE - 2), HD_INVERT);
}

#define TRIM_Y   193 /* centre des croix */
#define TRIM_KEY 16  /* côté d'une touche */
#define TRIM_OUT 10  /* du centre de la croix au bord d'une touche */

static void draw_trims(const int16_t x, const uint8_t held, const uint8_t seen)
{
	static const struct {
		uint8_t bit;
		int8_t x, y;
	} keys[4] = {
		{TRIM_LEFT, -TRIM_OUT - TRIM_KEY, -TRIM_KEY / 2}, {TRIM_RIGHT, TRIM_OUT, -TRIM_KEY / 2},
		{TRIM_DOWN, -TRIM_KEY / 2, TRIM_OUT}, {TRIM_UP, -TRIM_KEY / 2, -TRIM_OUT - TRIM_KEY},
	};
	if (!hd_visible(TRIM_Y - TRIM_OUT - TRIM_KEY, 2 * (TRIM_OUT + TRIM_KEY)))
		return;
	for (uint8_t key = 0; key < 4U; ++key)
		draw_cap((int16_t)(x + keys[key].x), (int16_t)(TRIM_Y + keys[key].y), TRIM_KEY, TRIM_KEY,
		         held & keys[key].bit, seen & keys[key].bit);
	hd_disc(x, TRIM_Y, 2U, HD_BLACK);
}

#define KEYS_X     101 /* clavier : six colonnes */
#define KEYS_Y     164
#define KEY_PITCH  30
#define KEY_WIDTH  28 /* un pictogramme de 22 points, un point de marge, le contour */
#define KEY_HEIGHT 28
#define KEY_ROW    (KEY_HEIGHT + 1)

/* Flèche d'une touche : triangle de 14 points de base, pointe en haut ou en bas, centré en (x, y) */
static void draw_arrow(const int16_t x, const int16_t y, const bool up)
{
	for (int16_t step = 0; step < 4; ++step) {
		const int16_t half = (int16_t)(1 + 2 * step);
		hd_area((int16_t)(x - half), (int16_t)(up ? y - 4 + 2 * step : y + 2 - 2 * step), (int16_t)(2 * half), 2,
		        HD_BLACK);
	}
}

static void draw_keys(const uint16_t seen)
{
	/* Dans l'ordre de key_e, à partir de KEY_SETUP : la rangée du haut, les six touches de menu avec leur pictogramme
	 * (pictures_hd.h), puis celle du bas, où ENTER tient deux colonnes. Pictogramme de la police principale, 0 pour
	 * une touche dessinée à part. */
	static const struct {
		uint8_t column, glyph;
	} keys[11] = {
		{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {5, 0},
		{0, ICON_GLYPH(3U)}, {1, ICON_GLYPH(2U)}, {2, 0}, {4, 0}, {5, 0},
	};
	if (!hd_visible(KEYS_Y, 2 * KEY_ROW))
		return;
	const key_e down = inputs_key_down();
	for (uint8_t key = 0; key < 11U; ++key) {
		const int16_t x = (int16_t)(KEYS_X + keys[key].column * KEY_PITCH);
		const int16_t y = key < 6U ? KEYS_Y : KEYS_Y + KEY_ROW;
		const int16_t width = key + 1U == KEY_ENTER ? KEY_PITCH + KEY_WIDTH : KEY_WIDTH;
		if (key < MENU_ICONS)
			hd_picture(menu_icons_hd[key], (int16_t)(x + (KEY_WIDTH - MENU_ICON_HD) / 2),
			           (int16_t)(y + (KEY_HEIGHT - MENU_ICON_HD) / 2));
		else if (keys[key].glyph)
			hd_glyph(font_hd_main, keys[key].glyph, (int16_t)(x + (KEY_WIDTH - (int16_t)FONT_HD_W) / 2), y, 1U);
		else if (key + 1U == KEY_ENTER)
			small_text((int16_t)(x + 4), (int16_t)(y + 5), "ENTER");
		else
			draw_arrow((int16_t)(x + KEY_WIDTH / 2), (int16_t)(y + KEY_HEIGHT / 2), key + 1U == KEY_UP);
		draw_cap(x, y, width, KEY_HEIGHT, down == (key_e)(key + 1U), seen >> (key + 1U) & 1U);
	}
}

/* Mesure brute du clavier au dernier appui : sous le nombre du centre, celle qui a fait retenir la touche (RET, 0 si
 * rien n'a été retenu) ; entre les deux curseurs, la plus basse (MIN, au-dessus des lettres E et F) et la plus haute
 * (MAX, en dessous) de tout l'appui. Rien avant le premier appui. Sert à relever les tensions des touches d'une
 * radio, et à voir un contact qui s'établit mal. La colonne entre les curseurs a 38 points : chiffres serrés. */
#define PAD_X     172 /* quatre chiffres au pas de 9, entre les curseurs (170 et 210) */
#define PAD_PITCH 9

static void pad_number(int16_t x, const int16_t y, uint16_t value, const int16_t pitch)
{
	if (!hd_visible(y, (int16_t)FONT_HD_SMALL_H))
		return;
	uint16_t weight = 1000U;
	for (uint8_t digit = 0; digit < 4U; ++digit, weight /= 10U, x = (int16_t)(x + pitch))
		hd_glyph(font_hd_small, (uint8_t)(value / weight % 10U), x, y, 1U);
}

static void draw_pad(const test_organs_s *const organs)
{
	if (!organs->pad_high)
		return;
	small_text(150, 56, "RET");
	pad_number(190, 56, organs->pad_kept, SMALL_PITCH);
	small_text(PAD_X + 3, 76, "MIN");
	pad_number(PAD_X, 90, organs->pad_low, PAD_PITCH);
	small_text(PAD_X + 3, 126, "MAX");
	pad_number(PAD_X, 140, organs->pad_high, PAD_PITCH);
}

/* ------------------------------------------------------------------ la page */

#define CENTRE_X 190

void ui_test_draw(const test_organs_s *const organs, const uint8_t left)
{
	/* Au centre, à la place de l'afficheur de la radio : ce qu'il reste à manœuvrer, en grand */
	if (left) {
		small_text(CENTRE_X - 5 * SMALL_PITCH / 2, 0, "RESTE");
		if (left >= 10U)
			hd_glyph(font_hd_main, MAIN_GLYPH('0' + left / 10U), CENTRE_X - 31, 12, 2U);
		hd_glyph(font_hd_main, MAIN_GLYPH('0' + left % 10U), left >= 10U ? CENTRE_X + 3 : CENTRE_X - 14, 12, 2U);
	} else {
		small_text(CENTRE_X - 4 * SMALL_PITCH / 2, 0, "TOUT");
		hd_glyph(font_hd_main, MAIN_GLYPH('O'), CENTRE_X - 31, 12, 2U);
		hd_glyph(font_hd_main, MAIN_GLYPH('K'), CENTRE_X + 3, 12, 2U);
	}
	small_text(CENTRE_X - 18 * SMALL_PITCH / 2, 222, "2 X ENTER : SORTIR");

	for (uint8_t index = 0; index < 10U; ++index) {
		const lever_s *const lever = &levers[index];
		const bool lying = lever->shape == SHAPE_H3;
		if (lever->shape == SHAPE_PUSH ? hd_visible((int16_t)(lever->y - 10), 21)
		                               : hd_visible(lever->y, lying ? BODY : 2 * STROKE + 3 * SLOT))
			draw_lever(lever, inputs_control((uint8_t)(CTRL_SWITCH_G + index), 1U), organs->lever[index]);
	}
	draw_knob(25, organs->turns[0], organs->knobs & 1U, organs->knobs & 4U);
	draw_knob(HD_WIDTH - 1 - 25, organs->turns[1], organs->knobs & 2U, organs->knobs & 8U);
	draw_stick(44, 0, organs);
	draw_stick(HD_WIDTH - 44 - STICK_SIZE, 2U, organs);
	draw_slider(152, 4U, 'E', 173, organs);
	draw_slider(HD_WIDTH - 152 - SLIDER_WIDTH, 5U, 'F', HD_WIDTH - 173 - 10, organs);
	draw_trims(62, inputs_trim_keys(0), organs->trims & 0x0fU);
	draw_trims(HD_WIDTH - 62, inputs_trim_keys(1U), (uint8_t)(organs->trims >> 4U));
	draw_keys(organs->keys);
	draw_pad(organs);
}

#endif
