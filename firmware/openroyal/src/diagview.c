/*
 * OpenRoyal - écran de diagnostic graphique : voir diagview.h.
 *
 * Disposition à l'écran (132 x 64), calquée sur une photo de la façade (Royal evo 9, même boîtier) :
 *
 *   digi-adj.  L                    texte                    G  digi-adj.
 *   O (latéral)   N              (à la place                I   J (latéral)
 *   M (touche)  ┌ manche ┐  E   de l'afficheur)   F  ┌ manche ┐  H (touche)
 *   P (latéral) └ gauche ┘                           └ droit  ┘  K (latéral)
 *   valeurs H/V     croix de trim   clavier (2 rangées)   croix de trim   valeurs H/V
 *
 * L, N, G, I, P et K basculent d'avant en arrière : dessinés verticaux. O et J sortent sur les côtés du boîtier
 * et basculent de gauche à droite : dessinés horizontaux. M et H sont des touches.
 *
 * D'où vient chaque mesure : désassemblage du firmware d'origine 1.40 de cette radio (routines 0xECE4, 0x8050,
 * 0x7EBC), recoupé avec le 3.56, puis relevé sur la radio le 22/11/2026 (analysis/HARDWARE_MAP.md § 3).
 * Ce qui reste une supposition est marqué [S].
 */
#include "diagview.h"
#include "gfx.h"

/* ------------------------------------------------------------------ décodage du multiplexeur */

/* Voies 0 à 3 : seuils entre deux niveaux de l'échelle de résistances (table 0x7374 du firmware 1.40) */
static const uint16_t ladder_thresholds[15] = {
	92, 325, 559, 819, 1079, 1318, 1558, 1836, 2113, 2353, 2594, 2863, 3133, 3378, 3626,
};

uint8_t diag_mux_code(const uint8_t channel, const uint16_t raw)
{
	if (channel <= 3U) {
		uint8_t code = 15U;
		while (code && ladder_thresholds[code - 1U] >= raw)
			--code;
		return code;
	}
	if (channel <= 5U)
		return (uint8_t)(((raw + 0x5aU) >> 8U) & 0x0fU); /* croix de trim */
	return (uint8_t)((raw >> 8U) & 0x0fU);               /* clavier */
}

/* ------------------------------------------------------------------ table des organes */

enum { KIND_3POS_V, KIND_2POS_V, KIND_3POS_H, KIND_PUSH };

typedef struct {
	char label;
	uint8_t kind;
	uint8_t channel; /* voie du multiplexeur */
	uint8_t shift;   /* premier bit du code */
	uint8_t x, y;    /* coin haut gauche du dessin */
	uint8_t label_x, label_y;
	uint8_t reversed; /* 1 : le dessin bouge à l'envers du sens par défaut */
} switch_s;

/*
 * Chaque coin de la radio est un module : 2 interrupteurs à 3 positions sur une voie (2 bits chacun), puis sur la
 * voie suivante un 2 positions (bit 0), une touche (bit 1), l'emplacement optionnel (bit 2) et, bit 3, l'appui
 * sur le digi-adjusteur [S]. Ordre des lettres du firmware : G J I H K, puis L O N M P.
 * Emplacements et côté des étiquettes : relevés sur la photo, vérifiés sur la radio. Les deux modules sont montés
 * en miroir : O et J donnent le même code quand ils basculent vers le centre de la radio, d'où le sens retourné
 * de O. P est retourné lui aussi : relevé sur la radio, son levier est en bas quand le bit vaut 0, à l'inverse de
 * K. Même sens que la table switch_map de ../app/inputs.c, que le simulateur compare à ce dessin.
 */
static const switch_s switches[] = {
	/* coin gauche : voies 2 et 3 */
	{'L', KIND_3POS_V, 2, 0, 16, 0, 22, 3, 0},
	{'N', KIND_2POS_V, 3, 0, 26, 12, 22, 14, 0},
	{'O', KIND_3POS_H, 2, 2, 0, 16, 12, 16, 1},
	{'M', KIND_PUSH, 3, 1, 3, 23, 12, 23, 0},
	{'P', KIND_2POS_V, 3, 2, 3, 30, 12, 32, 1},
	/* coin droit : voies 0 et 1 */
	{'G', KIND_3POS_V, 0, 0, 111, 0, 107, 3, 0},
	{'I', KIND_2POS_V, 1, 0, 101, 12, 107, 14, 0},
	{'J', KIND_3POS_H, 0, 2, 121, 16, 117, 16, 0},
	{'H', KIND_PUSH, 1, 1, 124, 23, 117, 23, 0},
	{'K', KIND_2POS_V, 1, 2, 124, 30, 117, 32, 0},
};
#define SWITCH_COUNT (sizeof switches / sizeof switches[0])

/* Digi-adjusteurs : centre du bouton, voie et bit de l'appui [S], encodeur associé (relevé : P2.4/P2.5 à gauche) */
typedef struct {
	uint8_t x, y, channel, encoder;
} knob_s;
static const knob_s knobs[2] = {
	{7, 7, 3, 1},   /* gauche */
	{124, 7, 1, 0}, /* droit */
};
#define KNOB_PUSH_BIT 3U

/*
 * Manches : coin de la case (25 x 25), mesure et sens de chaque axe. Relevé sur la radio :
 *   manche gauche : horizontal = A0, mesure croissante vers la gauche ; vertical = A1, croissante vers le haut
 *   manche droit  : horizontal = A2, mesure croissante vers la droite ; vertical = A3, croissante vers le bas
 */
typedef struct {
	uint8_t x, y;
	uint8_t horizontal, horizontal_reversed;
	uint8_t vertical, vertical_reversed;
	uint8_t text_x;
} stick_s;
static const stick_s sticks[2] = {
	{17, 23, 2, 1, 1, 0, 1},   /* gauche */
	{90, 23, 0, 0, 3, 1, 107}, /* droit */
};
#define STICK_SIZE 25U

/* Curseurs : E à gauche = A5, F à droite = A4, mesure croissante vers le haut (relevé sur la radio) */
typedef struct {
	char label;
	uint8_t x, label_x, value_y;
} slider_s;
static const slider_s sliders[2] = {
	{'E', 50, 45, 27},
	{'F', 77, 84, 39},
};
#define SLIDER_Y      23U
#define SLIDER_HEIGHT 25U

/*
 * Croix de trim : une par voie, codes 3 et 9 = un axe, 6 et 12 = l'autre, 5 et 10 = les deux touches d'un axe
 * à la fois. Relevé sur la radio : voie 4 = croix gauche, voie 5 = croix droite ; 3 = gauche, 9 = droite,
 * 6 = bas, 12 = haut.
 */
typedef struct {
	uint8_t x, y, channel;
} trim_s;
static const trim_s trims[2] = {
	{39, 57, 4},
	{92, 57, 5},
};

/*
 * Clavier : voie 6, une touche à la fois. Rangée du haut : Setup, Commande, Mixage, Servo, Timer, Mémoire ;
 * rangée du bas : digi-adjusteur, REV/CLR, ENTER (large), flèche haut, flèche bas.
 * Codes relevés sur la radio : rangée du haut 13, 12, 11, 10, 9, 7 ; rangée du bas 2, 3, 4, 5, 6.
 * La 4e touche du haut (Servo) donne un code qui change pendant l'appui (de 5 à 10), et la 6e donne 7 là où la
 * suite ferait attendre 8 : pendant un appui, l'écran affiche donc le minimum et le maximum de la mesure brute.
 */
#define KEY_X0     48U
#define KEY_ROW1_Y 51U
#define KEY_ROW2_Y 58U
/* Touche (1 à 6 : rangée du haut, 7 à 11 : rangée du bas) pour chaque code, 0 = aucune */
static const uint8_t key_of_code[16] = {0, 0, 7, 8, 9, 10, 11, 6, 6, 5, 4, 3, 2, 1, 0, 0};
static const struct {
	uint8_t column, width;
} key_row2[5] = {
	{0, 5}, {1, 5}, {2, 11}, {4, 5}, {5, 5},
};
#define KEY_CHANNEL 6U

#define TEXT_X 49U /* zone de texte en haut au centre : 9 caractères */

/* ------------------------------------------------------------------ suivi de la dernière voie modifiée */

static uint8_t last_codes[DIAG_MUX_CODES];
static uint8_t last_channel; /* au démarrage : voie 0, donc tension batterie affichée */

/*
 * Les manches n'occupent qu'une partie de la plage 0..4095 : le point est mis à l'échelle sur la plage réellement
 * observée depuis la mise en marche. Au départ : la première mesure +/- STICK_START_SPAN.
 */
#define STICK_START_SPAN 300U
static uint16_t stick_min[4], stick_max[4];
static uint8_t stick_ranged;

/* Clavier : plus petite et plus grande mesure brute depuis le début de l'appui en cours (ou du dernier appui) */
static uint16_t key_min, key_max;
static uint8_t key_down;

void diag_track(const diag_inputs_s *const inputs)
{
	for (uint8_t axis = 0; axis < 4U; ++axis) {
		const uint16_t value = inputs->stick[axis];
		if (!stick_ranged) {
			stick_min[axis] = value > STICK_START_SPAN ? (uint16_t)(value - STICK_START_SPAN) : 0U;
			stick_max[axis] = (uint16_t)(value + STICK_START_SPAN);
		} else if (value < stick_min[axis])
			stick_min[axis] = value;
		else if (value > stick_max[axis])
			stick_max[axis] = value;
	}
	stick_ranged = 1U;

	const uint16_t key_raw = inputs->mux_raw[KEY_CHANNEL];
	if (!diag_mux_code(KEY_CHANNEL, key_raw))
		key_down = 0U;
	else if (!key_down) {
		key_down = 1U;
		key_min = key_max = key_raw;
	} else if (key_raw < key_min)
		key_min = key_raw;
	else if (key_raw > key_max)
		key_max = key_raw;

	for (uint8_t channel = 0; channel < DIAG_MUX_CODES; ++channel) {
		const uint8_t code = diag_mux_code(channel, inputs->mux_raw[channel]);
		if (code != last_codes[channel]) {
			last_codes[channel] = code;
			last_channel = channel;
		}
	}
}

/* ------------------------------------------------------------------ dessin */

static void draw_switch(const switch_s *const item, const uint8_t code)
{
	const char label[2] = {item->label, '\0'};
	const uint8_t x = item->x;
	const uint8_t y = item->y;
	const uint8_t bits = (uint8_t)(code >> item->shift);
	gfx_text(item->label_x, item->label_y, label);

	/*
	 * 3 positions, 2 bits : 2 = +100 %, 1 = -100 %, 3 ou 0 = milieu. 2 positions, 1 bit : 0 = +100 %, 1 = -100 %.
	 * +100 % est dessiné en haut (verticaux) ou à gauche (horizontaux), sauf interrupteur marqué `reversed`.
	 */
	uint8_t step; /* 0, 1 ou 2 : du haut vers le bas, ou de gauche à droite */
	switch (item->kind) {
	case KIND_3POS_V:
	case KIND_3POS_H:
		step = (bits & 3U) == 2U ? 0U : (bits & 3U) == 1U ? 2U : 1U;
		if (item->reversed)
			step = (uint8_t)(2U - step);
		if (item->kind == KIND_3POS_V) {
			gfx_rect(x, y, 5U, 11U);
			gfx_fill((uint8_t)(x + 1U), (uint8_t)(y + 1U + step * 3U), 3U, 3U);
		} else {
			gfx_rect(x, y, 11U, 5U);
			gfx_fill((uint8_t)(x + 1U + step * 3U), (uint8_t)(y + 1U), 3U, 3U);
		}
		break;
	case KIND_2POS_V:
		gfx_rect(x, y, 5U, 9U);
		gfx_fill((uint8_t)(x + 1U), (uint8_t)(y + (((bits ^ item->reversed) & 1U) ? 5U : 1U)), 3U, 3U);
		break;
	default:
		/* touche ronde : le bit vaut 1 au repos, 0 quand elle est enfoncée */
#if LCD_LS027
		hd_disc((int16_t)(gfx_hd_x(x) + 7), (int16_t)(gfx_hd_y(y) + 9), 8U, HD_BLACK);
		if (bits & 1U)
			hd_disc((int16_t)(gfx_hd_x(x) + 7), (int16_t)(gfx_hd_y(y) + 9), 6U, HD_WHITE);
		break;
#endif
		gfx_fill((uint8_t)(x + 1U), y, 3U, 1U);
		gfx_fill((uint8_t)(x + 1U), (uint8_t)(y + 4U), 3U, 1U);
		gfx_fill(x, (uint8_t)(y + 1U), 1U, 3U);
		gfx_fill((uint8_t)(x + 4U), (uint8_t)(y + 1U), 1U, 3U);
		if (!(bits & 1U))
			gfx_fill((uint8_t)(x + 1U), (uint8_t)(y + 1U), 3U, 3U);
		break;
	}
}

static void draw_knob(const knob_s *const knob, const diag_inputs_s *const inputs)
{
	/* repère tournant : 8 positions autour du centre, une par cran */
	static const int8_t mark[8][2] = {{0, -4}, {3, -3}, {4, 0}, {3, 3}, {0, 4}, {-3, 3}, {-4, 0}, {-3, -3}};
	const uint8_t x = knob->x;
	const uint8_t y = knob->y;
#if LCD_LS027
	/* Écran Sharp : un vrai cercle, le repère tournant et l'appui en disques */
	const int16_t centre_x = (int16_t)(gfx_hd_x(x) + 1), centre_y = (int16_t)(gfx_hd_y(y) + 2);
	const int8_t *const turned = mark[(uint8_t)inputs->encoder[knob->encoder] & 7U];
	hd_disc(centre_x, centre_y, 20U, HD_BLACK);
	hd_disc(centre_x, centre_y, 18U, HD_WHITE);
	hd_disc((int16_t)(centre_x + 3 * turned[0]), (int16_t)(centre_y + 3 * turned[1]), 3U, HD_BLACK);
	if (!(diag_mux_code(knob->channel, inputs->mux_raw[knob->channel]) & (1U << KNOB_PUSH_BIT)))
		hd_disc(centre_x, centre_y, 6U, HD_BLACK);
	return;
#endif
	/* contour octogonal de 13 points de large */
	gfx_fill((uint8_t)(x - 3U), (uint8_t)(y - 6U), 7U, 1U);
	gfx_fill((uint8_t)(x - 3U), (uint8_t)(y + 6U), 7U, 1U);
	gfx_fill((uint8_t)(x - 6U), (uint8_t)(y - 3U), 1U, 7U);
	gfx_fill((uint8_t)(x + 6U), (uint8_t)(y - 3U), 1U, 7U);
	for (uint8_t step = 0; step < 2U; ++step) {
		const uint8_t near = (uint8_t)(4U + step); /* 4 puis 5 */
		const uint8_t far = (uint8_t)(5U - step);  /* 5 puis 4 */
		gfx_fill((uint8_t)(x - near), (uint8_t)(y - far), 1U, 1U);
		gfx_fill((uint8_t)(x + near), (uint8_t)(y - far), 1U, 1U);
		gfx_fill((uint8_t)(x - near), (uint8_t)(y + far), 1U, 1U);
		gfx_fill((uint8_t)(x + near), (uint8_t)(y + far), 1U, 1U);
	}
	const int8_t *const offset = mark[(uint8_t)inputs->encoder[knob->encoder] & 7U];
	gfx_fill((uint8_t)(x + offset[0]), (uint8_t)(y + offset[1]), 1U, 1U);
	gfx_fill((uint8_t)(x + offset[0] / 2), (uint8_t)(y + offset[1] / 2), 1U, 1U);
	/* appui : centre plein (bit à 0 quand le bouton est enfoncé) */
	const uint8_t code = diag_mux_code(knob->channel, inputs->mux_raw[knob->channel]);
	if (!(code & (1U << KNOB_PUSH_BIT)))
		gfx_fill((uint8_t)(x - 1U), (uint8_t)(y - 1U), 3U, 3U);
}

/* Position 0..span d'une mesure 0..4095 */
static uint8_t scale(const uint16_t raw, const uint8_t span)
{
	return (uint8_t)(((uint32_t)(raw > 4095U ? 4095U : raw) * (span + 1U)) >> 12U);
}

/* Position 0..span d'un axe de manche dans sa plage observée, éventuellement retournée */
static uint8_t stick_position(const diag_inputs_s *const inputs, const uint8_t axis, const uint8_t reversed,
                              const uint8_t span)
{
	const uint16_t low = stick_min[axis];
	const uint16_t high = stick_max[axis];
	uint16_t value = inputs->stick[axis];
	if (value < low)
		value = low;
	if (value > high)
		value = high;
	const uint8_t position = high > low ? (uint8_t)(((uint32_t)(value - low) * span) / (uint16_t)(high - low)) : 0U;
	return reversed ? (uint8_t)(span - position) : position;
}

static void draw_stick(const stick_s *const stick, const diag_inputs_s *const inputs)
{
	const uint8_t middle = STICK_SIZE / 2U;
	gfx_rect(stick->x, stick->y, STICK_SIZE, STICK_SIZE);
	/* repères du milieu de la case sur les quatre bords */
	gfx_fill((uint8_t)(stick->x + middle), (uint8_t)(stick->y + 1U), 1U, 2U);
	gfx_fill((uint8_t)(stick->x + middle), (uint8_t)(stick->y + STICK_SIZE - 3U), 1U, 2U);
	gfx_fill((uint8_t)(stick->x + 1U), (uint8_t)(stick->y + middle), 2U, 1U);
	gfx_fill((uint8_t)(stick->x + STICK_SIZE - 3U), (uint8_t)(stick->y + middle), 2U, 1U);
	/* point 3 x 3 */
	const uint8_t span = STICK_SIZE - 5U;
	const uint8_t right = stick_position(inputs, stick->horizontal, stick->horizontal_reversed, span);
	const uint8_t up = stick_position(inputs, stick->vertical, stick->vertical_reversed, span);
	gfx_fill((uint8_t)(stick->x + 1U + right), (uint8_t)(stick->y + 1U + span - up), 3U, 3U);
	/* mesures brutes sous le manche (non retournées) */
	gfx_text(stick->text_x, 51U, "H");
	gfx_number((uint8_t)(stick->text_x + 8U), 51U, inputs->stick[stick->horizontal], 4U);
	gfx_text(stick->text_x, 58U, "V");
	gfx_number((uint8_t)(stick->text_x + 8U), 58U, inputs->stick[stick->vertical], 4U);
}

static void draw_slider(const slider_s *const slider, const uint16_t raw)
{
	const char label[2] = {slider->label, '\0'};
	gfx_rect(slider->x, SLIDER_Y, 5U, SLIDER_HEIGHT);
	const uint8_t span = SLIDER_HEIGHT - 5U;
	gfx_fill(slider->x, (uint8_t)(SLIDER_Y + 1U + span - scale(raw, span)), 5U, 3U);
	gfx_text(slider->label_x, 33U, label);
	gfx_number(58U, slider->value_y, raw, 4U);
}

static void draw_key(const uint8_t x, const uint8_t y, const uint8_t width, const uint8_t pressed)
{
	if (pressed)
		gfx_fill(x, y, width, 5U);
	else
		gfx_rect(x, y, width, 5U);
}

static void draw_trim(const trim_s *const trim, const uint8_t code)
{
	const uint8_t x = trim->x;
	const uint8_t y = trim->y;
	draw_key((uint8_t)(x - 6U), (uint8_t)(y - 2U), 4U, code == 3U || code == 5U);  /* gauche */
	draw_key((uint8_t)(x + 3U), (uint8_t)(y - 2U), 4U, code == 9U || code == 5U);  /* droite */
	/* touches verticales : 5 de large, 4 de haut, dessinées à la main pour tenir dans la hauteur */
	const uint8_t up = code == 12U || code == 10U;
	const uint8_t down = code == 6U || code == 10U;
	if (up)
		gfx_fill((uint8_t)(x - 2U), (uint8_t)(y - 6U), 5U, 4U);
	else
		gfx_rect((uint8_t)(x - 2U), (uint8_t)(y - 6U), 5U, 4U);
	if (down)
		gfx_fill((uint8_t)(x - 2U), (uint8_t)(y + 3U), 5U, 4U);
	else
		gfx_rect((uint8_t)(x - 2U), (uint8_t)(y + 3U), 5U, 4U);
}

static void draw_keypad(const uint8_t code)
{
	const uint8_t key = key_of_code[code & 0x0fU];
	for (uint8_t column = 0; column < 6U; ++column)
		draw_key((uint8_t)(KEY_X0 + column * 6U), KEY_ROW1_Y, 5U, key == column + 1U);
	for (uint8_t index = 0; index < 5U; ++index)
		draw_key((uint8_t)(KEY_X0 + key_row2[index].column * 6U), KEY_ROW2_Y, key_row2[index].width,
		         key == index + 7U);
}

static void draw_text(const diag_inputs_s *const inputs)
{
	/* ligne 2 : dernière voie du multiplexeur qui a changé, et son code */
	gfx_text(TEXT_X, 8U, "M =");
	gfx_number((uint8_t)(TEXT_X + 4U), 8U, last_channel, 1U);
	gfx_number((uint8_t)(TEXT_X + 12U), 8U, last_codes[last_channel], 2U);

	if (last_channel == KEY_CHANNEL) {
		/* clavier : étendue de la mesure brute pendant l'appui (égales si la touche est stable) */
		gfx_text(TEXT_X, 1U, "MIN");
		gfx_number((uint8_t)(TEXT_X + 16U), 1U, key_min, 4U);
		gfx_text(TEXT_X, 15U, "MAX");
		gfx_number((uint8_t)(TEXT_X + 16U), 15U, key_max, 4U);
		return;
	}
	/* sinon : tension batterie, et mesure brute de cette voie */
	gfx_text(TEXT_X, 1U, "BAT");
	gfx_number((uint8_t)(TEXT_X + 14U), 1U, inputs->centivolts / 100U, 2U);
	gfx_text((uint8_t)(TEXT_X + 21U), 1U, ".");
	gfx_number((uint8_t)(TEXT_X + 24U), 1U, inputs->centivolts % 100U, 2U);
	gfx_text(TEXT_X, 15U, "RAW");
	gfx_number((uint8_t)(TEXT_X + 16U), 15U, inputs->mux_raw[last_channel], 4U);
}

void diag_draw(const diag_inputs_s *const inputs)
{
	uint8_t codes[DIAG_MUX_CODES];
	for (uint8_t channel = 0; channel < DIAG_MUX_CODES; ++channel)
		codes[channel] = diag_mux_code(channel, inputs->mux_raw[channel]);

	for (uint8_t index = 0; index < SWITCH_COUNT; ++index)
		draw_switch(&switches[index], codes[switches[index].channel]);
	for (uint8_t index = 0; index < 2U; ++index) {
		draw_knob(&knobs[index], inputs);
		draw_stick(&sticks[index], inputs);
		draw_slider(&sliders[index], inputs->slider[index]);
		draw_trim(&trims[index], codes[trims[index].channel]);
	}
	draw_keypad(codes[KEY_CHANNEL]);
	draw_text(inputs);
}
