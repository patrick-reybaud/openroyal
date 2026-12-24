/*
 * OpenRoyal - entrées : voir inputs.h.
 */
#include "inputs.h"
#include "platform.h"

/* ====================================================================== carte : organes de la radio
 * Source : désassemblage du firmware 1.40 et relevé sur la radio du 22/11/2026 (analysis/HARDWARE_MAP.md § 3,
 * ../src/diagview.c). [S] = supposition restante. */

/* Voies 0 à 3 du multiplexeur : seuils de l'échelle de résistances, 16 niveaux */
static const uint16_t ladder_thresholds[15] = {
	92, 325, 559, 819, 1079, 1318, 1558, 1836, 2113, 2353, 2594, 2863, 3133, 3378, 3626,
};

enum { KIND_3POS, KIND_2POS, KIND_PUSH };
static const struct {
	uint8_t kind, channel, shift, reversed;
} switch_map[10] = { /* dans l'ordre G H I J K L M N O P ; vérifiés sur la radio sauf J et O [S]. Le sens de chaque
                      * levier doit rester celui du dessin de ../src/diagview.c (écran Test organes) */
	{KIND_3POS, 0, 0, 0}, {KIND_PUSH, 1, 1, 0}, {KIND_2POS, 1, 0, 0}, {KIND_3POS, 0, 2, 0}, {KIND_2POS, 1, 2, 0},
	{KIND_3POS, 2, 0, 0}, {KIND_PUSH, 3, 1, 0}, {KIND_2POS, 3, 0, 0}, {KIND_3POS, 2, 2, 0},
	{KIND_2POS, 3, 2, 1}, /* P est monté à l'envers de K : levier en bas quand le bit vaut 0 (relevé sur la radio) */
};
/* Digi-adjusteurs, 0 = gauche, 1 = droit : encodeur de ../src/hal.c (relevé : P2.4/P2.5 à gauche) et voie de
 * l'appui, bit 3, actif à 0 [S] */
static const uint8_t knob_encoder[2] = {1, 0};
static const uint8_t knob_channel[2] = {3, 1};
#define KNOB_PUSH_BIT 0x08U

/* Axes : mesure (index de adc_input) et sens, relevés sur la radio. Axe 0 = manche gauche horizontal, 1 = gauche
 * vertical, 2 = droit horizontal, 3 = droit vertical, 4 = curseur E, 5 = curseur F ; positif à droite ou en haut. */
static const struct {
	uint8_t measure, reversed;
} axis_map[CALIBRATED_AXES] = {{2, 1}, {1, 0}, {0, 0}, {3, 1}, {4, 0}, {5, 0}};

#define PAD_CHANNEL 4U /* voies 4, 5 et 6 : croix de trim gauche, croix de trim droite, clavier */

/*
 * Clavier et croix de trim : une échelle de résistances par pavé, en circuit ouvert au repos, une tension par touche.
 * Code = (mesure + 64) / 256 au clavier, (mesure + 154) / 256 aux trims : c'est le découpage du firmware d'origine
 * 3.56 (0x705C à 0x706A). Le 1.40 de l'evo découpait 64 pas plus haut, à ras des tensions des touches ; Multiplex a
 * recentré. Les tables donnent ce que désigne chaque code, de 0 à 16 : 0 au repos (toute tension sous celle de la
 * première touche : le nœud déchargé ne lit pas toujours 0), une touche, ou PAD_OTHER.
 */
#define PAD_OTHER 0xffU /* tension qui n'est ni le repos ni celle d'une touche connue */
#define PAD_BOTH  0x40U /* deux touches à la fois, admises à la suite d'une touche seule (croix de trim) */
#define PAD_KEYS  2U    /* pavés : 0 = croix de trim gauche, 1 = croix droite, 2 = clavier */

/* Clavier, relevé sur la radio et recoupé avec la table des touches du 3.56 (0x4728) : rangée du bas 2 à 6, rangée
 * du haut 7 puis 9 à 13. Le code 8 n'est pas une touche de cette radio ; il reste rattaché à Mémoire tant que le
 * niveau de cette touche n'a pas été relevé : une mesure de 1984 à 2047 y tomberait [S]. */
static const uint8_t key_map[17] = {
	[2] = KEY_ASSIGN, [3] = KEY_CLEAR, [4] = KEY_ENTER, [5] = KEY_UP, [6] = KEY_DOWN,
	[7] = KEY_MEMORY, [8] = KEY_MEMORY, [9] = KEY_TIMER, [10] = KEY_SERVO, [11] = KEY_MIXER, [12] = KEY_CONTROL,
	[13] = KEY_SETUP, [14] = PAD_OTHER, [15] = PAD_OTHER, [16] = PAD_OTHER,
};
/* Croix de trim, en touches TRIM_* : 3 = gauche, 9 = droite, 5 = les deux ; 6 = bas, 12 = haut, 10 = les deux (relevé
 * sur la radio pour les touches seules, firmware d'origine 0xD332 pour les six ; 5 : horizontal [S]) */
static const uint8_t trim_map[17] = {
	[3] = TRIM_LEFT, [4] = PAD_OTHER, [5] = PAD_BOTH | TRIM_LEFT | TRIM_RIGHT, [6] = TRIM_DOWN, [7] = PAD_OTHER,
	[8] = PAD_OTHER, [9] = TRIM_RIGHT, [10] = PAD_BOTH | TRIM_DOWN | TRIM_UP, [11] = PAD_OTHER, [12] = TRIM_UP,
	[13] = PAD_OTHER, [14] = PAD_OTHER, [15] = PAD_OTHER, [16] = PAD_OTHER,
};

/* Axes des manches par mode de pilotage : axe (0 = H gauche, 1 = V gauche, 2 = H droit, 3 = V droit)
 * lu pour ailerons, profondeur, direction, gaz */
static const uint8_t stick_modes[4][4] = {
	{2, 1, 0, 3}, /* mode 1 : direction et profondeur à gauche, ailerons et gaz à droite */
	{2, 3, 0, 1}, /* mode 2 : direction et gaz à gauche */
	{0, 1, 2, 3}, /* mode 3 : ailerons et profondeur à gauche */
	{0, 3, 2, 1}, /* mode 4 : ailerons et gaz à gauche */
};

/* Les six mesures étalonnées, dans l'ordre de adc_input */
const char *const measure_names[CALIBRATED_AXES] = {
	"Manche droit horiz.", "Manche gauche vert.", "Manche gauche horiz.", "Manche droit vert.", "Curseur E", "Curseur F",
};
const char measure_labels[CALIBRATED_AXES][6] = {"D hor", "G ver", "G hor", "D ver", "Cur E", "Cur F"};

const char control_names[CTRL_COUNT][4] = {
	"---", "AIL", "PRO", "DIR", "GAZ", "E", "F",
	"G", "H", "I", "J", "K", "L", "M", "N", "O", "P",
};

/* ====================================================================== lecture */

#define REPEAT_DELAY 50U /* x 10 ms avant répétition */
#define REPEAT_RATE  8U

/*
 * Tant que le contact d'une touche s'établit ou se défait, la mesure est plus basse que celle de la touche : c'est la
 * tension d'une touche de code inférieur. Une touche n'est donc retenue que sur des conversions distinctes qui
 * concordent, et une fois retenue elle le reste jusqu'au relâchement, comme dans le firmware d'origine (un seul
 * événement par appui, 3.56 : 0xD174).
 * Relevé sur la radio le 24/12/2026 (page Test des organes, touche Servo, dont le contact est résistif) : contact
 * établi, la mesure est 2688 ou 2689 d'un appui à l'autre, le milieu exact de son code (10,5 x 256) ; pendant
 * l'appui elle est passée par 2614, 2538 et 2394, cette dernière dans la plage de Chrono (2240 à 2495). Une mesure
 * établie ne bouge donc que d'un pas ou deux, une mesure de passage de dizaines de pas par conversion : l'écart
 * admis entre deux conversions est de 16 pas (64 jusqu'à la 0.16, ce qui laissait retenir Chrono sur une tension qui
 * montait de moins de 4 pas par milliseconde). Limite : un appui léger tenu, dont la mesure reste posée dans la
 * plage d'une autre touche, ne se distingue pas de cette touche.
 */
#define PAD_STABLE 16U   /* écart admis entre deux conversions d'un même appui, en pas du convertisseur */
#define PAD_PRESS  2U    /* conversions concordantes pour retenir une touche (16 à 32 ms d'appui) ou son relâchement */
#define PAD_CHORD  8U    /* conversions concordantes pour les deux touches d'un axe de trim : le retour au neutre
                          * demande 0,13 s d'appui, une tension de passage ne le déclenche pas */
#define PAD_REPEAT 0x80U /* pad_scan : la touche rendue est une répétition */

typedef struct pad {
	uint16_t raw;  /* dernière conversion */
	uint8_t seen;  /* ce qu'elle désignait : 0 au repos, une touche, ou PAD_OTHER */
	uint8_t run;   /* conversions concordantes de suite, la dernière comprise */
	uint8_t held;  /* touche retenue, 0 au repos */
	uint8_t ticks; /* relevés depuis l'appui, pour la répétition ; 0xff : pas de répétition */
} pad_s;

static uint8_t mux_code[4], mux_pending[4];
static pad_s pads[3];
static uint8_t key_event;
static uint8_t knob_down, knob_event;
static uint8_t trim_event_side, trim_event_keys;
static int16_t axis_value[CALIBRATED_AXES];
static int16_t axis_reference[CALIBRATED_AXES];
static uint8_t switch_reference[4];
static const calibration_s *active_calibration;

/* Voies 0 à 3 : code des interrupteurs. Ces deux fonctions servent à la mise en marche et au relevé : `noinline`
 * pour ne pas les avoir deux fois en flash, celle du MSP430F149 étant pleine. */
static __attribute__((noinline)) uint8_t ladder_code(const uint16_t raw)
{
	uint8_t code = 15U;
	while (code && ladder_thresholds[code - 1U] >= raw)
		--code;
	return code;
}

static __attribute__((noinline)) uint8_t pad_seen(const uint8_t index, const uint16_t raw)
{
	const uint8_t *map = trim_map;
	uint16_t sum = (uint16_t)(raw + 0x9aU);
	if (index == PAD_KEYS) {
		map = key_map;
		sum = (uint16_t)(raw + 0x40U);
	}
	return map[sum >> 8U];
}

/*
 * Relevé d'un pavé, toutes les 10 ms. Rend la touche à prendre en compte : celle qui vient d'être retenue, ou la
 * touche tenue avec PAD_REPEAT quand elle se répète ; 0 sinon.
 * Deux conversions concordent si elles désignent la même chose et, hors du repos, si la mesure n'a presque pas
 * bougé : une tension qui monte ou descend encore ne compte pas. Une touche n'est retenue que depuis le repos ; les
 * deux touches d'un axe de trim le sont aussi à la suite d'une touche seule, mais il y faut un appui plus long. Tout
 * autre changement pendant un appui est ignoré : relâcher l'une des deux touches ne donne pas un pas de trim.
 */
static uint8_t pad_scan(const uint8_t index)
{
	pad_s *const pad = &pads[index];
	uint16_t raw;
	if (adc_mux_new((uint8_t)(PAD_CHANNEL + index), &raw)) {
		const uint8_t seen = pad_seen(index, raw);
		if (seen != pad->seen || (seen && (uint16_t)(raw - pad->raw + PAD_STABLE) > 2U * PAD_STABLE))
			pad->run = 0;
		++pad->run;
		pad->seen = seen;
		pad->raw = raw;
		if (seen != pad->held && seen != PAD_OTHER) {
			uint8_t needed = PAD_PRESS;
			if (seen & PAD_BOTH)
				needed = PAD_CHORD;
			else if (seen && pad->held)
				needed = 0; /* une autre touche pendant l'appui : jamais */
			if (needed && pad->run >= needed) {
				pad->held = seen;
				pad->ticks = 0xffU;
				if (seen) {
					pad->ticks = 0;
					return seen;
				}
			}
		}
	}
	if (pad->ticks != 0xffU && ++pad->ticks >= REPEAT_DELAY) {
		pad->ticks = REPEAT_DELAY - REPEAT_RATE;
		return pad->held | PAD_REPEAT;
	}
	return 0;
}

static int16_t calibrate(const uint8_t axis, const uint16_t raw)
{
	const calibration_s *const c = active_calibration;
	if (!c)
		return (int16_t)(((int32_t)raw - 2048) / 2);
	const int16_t delta = (int16_t)(raw - c->center[axis]);
	const int16_t span = delta >= 0 ? (int16_t)(c->high[axis] - c->center[axis]) : (int16_t)(c->center[axis] - c->low[axis]);
	if (span < 64)
		return 0; /* étalonnage incohérent : neutre plutôt qu'une valeur folle */
	int32_t value = ((int32_t)delta * 1024) / span;
	if (value > 1024)
		value = 1024;
	if (value < -1024)
		value = -1024;
	return (int16_t)value;
}

void inputs_use_calibration(const calibration_s *const calibration)
{
	active_calibration = calibration;
}

uint8_t inputs_axis_measure(const uint8_t axis, bool *const reversed)
{
	*reversed = axis_map[axis].reversed != 0U;
	return axis_map[axis].measure;
}

void inputs_init(void)
{
	for (uint8_t channel = 0; channel < 4U; ++channel)
		switch_reference[channel] = mux_code[channel] = mux_pending[channel] = ladder_code(adc_mux(channel));
	inputs_sample();
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis)
		axis_reference[axis] = axis_value[axis];
	/* Une touche tenue à la mise en marche est connue (inputs_key_down) mais ne compte pas : ni événement, ni
	 * répétition, et aucune autre n'est retenue avant son relâchement. De même pour un trim. */
	for (uint8_t index = 0; index < 3U; ++index) {
		pad_s *const pad = &pads[index];
		pad->raw = adc_mux((uint8_t)(PAD_CHANNEL + index));
		pad->seen = pad->held = pad_seen(index, pad->raw);
		pad->ticks = 0xffU;
	}
	key_event = KEY_NONE;
	trim_event_keys = 0;
	knob_down = 3U;
}

void inputs_sample(void)
{
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		const uint8_t measure = axis_map[axis].measure;
		const int16_t value = calibrate(measure, adc_input(measure));
		axis_value[axis] = axis_map[axis].reversed ? (int16_t)-value : value;
	}
}

void inputs_scan(void)
{
	/*
	 * Anti-rebond : un code n'est retenu qu'après deux conversions identiques (EX-30). Une voie du multiplexeur
	 * n'est convertie que toutes les 16 ms, moins souvent que ce relevé ne passe : seule une conversion nouvelle
	 * compte (adc_mux_new). Comparer deux relevés revenait, six fois sur dix, à comparer une conversion à elle-même,
	 * et une seule mesure prise pendant un changement était retenue.
	 */
	for (uint8_t channel = 0; channel < 4U; ++channel) {
		uint16_t raw;
		if (!adc_mux_new(channel, &raw))
			continue;
		const uint8_t code = ladder_code(raw);
		if (code == mux_pending[channel])
			mux_code[channel] = code;
		mux_pending[channel] = code;
	}
	inputs_sample();

	for (uint8_t index = 0; index < 3U; ++index) {
		const uint8_t found = pad_scan(index);
		const uint8_t code = found & (uint8_t)~PAD_REPEAT;
		if (!code)
			continue;
		if (index != PAD_KEYS) {
			trim_event_side = index;
			trim_event_keys = code;
		} else if (found == code || code == KEY_UP || code == KEY_DOWN)
			key_event = code; /* au clavier, seules les flèches se répètent */
	}

	for (uint8_t knob = 0; knob < 2U; ++knob) {
		const bool down = !(mux_code[knob_channel[knob]] & KNOB_PUSH_BIT);
		const uint8_t bit = (uint8_t)(1U << knob);
		if (down && !(knob_down & bit))
			knob_event |= bit;
		knob_down = down ? (uint8_t)(knob_down | bit) : (uint8_t)(knob_down & ~bit);
	}
}

key_e inputs_key(void)
{
	const key_e key = (key_e)key_event;
	key_event = KEY_NONE;
	return key;
}

bool inputs_key_held(const key_e key)
{
	return inputs_key_down() == key;
}

key_e inputs_key_down(void)
{
	const uint8_t held = pads[PAD_KEYS].held;
	return held == PAD_OTHER ? KEY_NONE : (key_e)held;
}

int8_t inputs_turn(const uint8_t knob)
{
	return (int8_t)encoder_take(knob_encoder[knob]);
}

bool inputs_knob_pressed(const uint8_t knob)
{
	const uint8_t bit = (uint8_t)(1U << knob);
	const bool pressed = knob_event & bit;
	knob_event &= (uint8_t)~bit;
	return pressed;
}

int16_t inputs_axis(const uint8_t axis)
{
	return axis_value[axis];
}

/* Position d'un interrupteur : +1024 en haut ou enfoncé, 0 au milieu, -1024 en bas ou relâché */
static int16_t switch_position(const uint8_t index)
{
	const uint8_t bits = (uint8_t)(mux_code[switch_map[index].channel] >> switch_map[index].shift);
	int16_t position;
	if (switch_map[index].kind == KIND_3POS)
		position = (bits & 3U) == 2U ? 1024 : (bits & 3U) == 1U ? -1024 : 0;
	else
		position = bits & 1U ? -1024 : 1024; /* 2 positions ; touche : bit à 0 = enfoncée */
	return switch_map[index].reversed ? (int16_t)-position : position;
}

int16_t inputs_control(const uint8_t control, const uint8_t stick_mode)
{
	const uint8_t organ = control & CTRL_MASK;
	int16_t value;
	if (organ == CTRL_NONE || organ >= CTRL_COUNT)
		return 0;
	if (organ <= CTRL_STICK_THROTTLE)
		value = axis_value[stick_modes[(stick_mode - 1U) & 3U][organ - CTRL_STICK_AILERON]];
	else if (organ <= CTRL_SLIDER_F)
		value = axis_value[4U + organ - CTRL_SLIDER_E];
	else
		value = switch_position((uint8_t)(organ - CTRL_SWITCH_G));
	return control & CTRL_REVERSED ? (int16_t)-value : value;
}

bool inputs_logic(const assignment_s *const list, const logic_switch_e logic, const uint8_t stick_mode)
{
	const uint8_t control = list->logic[logic];
	if ((control & CTRL_MASK) == CTRL_NONE)
		return false;
	/* Interrupteur : actif en position haute. Manche ou curseur utilisé comme interrupteur (§ 15.3) : actif dès le
	 * quart de la course, seuil fixe pour l'instant. */
	const bool proportional = (control & CTRL_MASK) <= CTRL_SLIDER_F;
	return inputs_control(control, stick_mode) > (proportional ? -512 : 512);
}

uint8_t inputs_switch_positions(const uint8_t index)
{
	return switch_map[index].kind == KIND_3POS ? 3U : 2U;
}

uint8_t inputs_trim_keys(const uint8_t side)
{
	const uint8_t held = pads[side].held;
	return held == PAD_OTHER ? 0U : held & (uint8_t)~PAD_BOTH;
}

uint8_t inputs_moved(void)
{
	uint8_t found = CTRL_NONE;
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		const int16_t delta = (int16_t)(axis_value[axis] - axis_reference[axis]);
		if (delta > 400 || delta < -400) {
			axis_reference[axis] = axis_value[axis];
			found = axis < 4U ? CTRL_NONE : (uint8_t)(CTRL_SLIDER_E + axis - 4U);
		}
	}
	for (uint8_t index = 0; index < 10U; ++index) {
		const uint8_t channel = switch_map[index].channel;
		const uint8_t width = switch_map[index].kind == KIND_3POS ? 3U : 1U;
		if (((mux_code[channel] ^ switch_reference[channel]) >> switch_map[index].shift) & width)
			found = (uint8_t)(CTRL_SWITCH_G + index);
	}
	for (uint8_t channel = 0; channel < 4U; ++channel)
		switch_reference[channel] = mux_code[channel];
	return found;
}

uint8_t stick_organ(const uint8_t stick_mode, const uint8_t axis)
{
	for (uint8_t function = 0; function < 4U; ++function)
		if (stick_modes[(stick_mode - 1U) & 3U][function] == axis)
			return (uint8_t)(CTRL_STICK_AILERON + function);
	return CTRL_NONE;
}

int8_t inputs_trim(const uint8_t stick_mode, uint8_t *const axis, bool *const reset)
{
	const uint8_t keys = trim_event_keys;
	if (!keys)
		return 0;
	trim_event_keys = 0;
	/* Voie 4 = croix gauche, voie 5 = croix droite (relevé sur la radio) : la mesure de manche que trimme l'axe de la
	 * croix, puis la fonction que le mode de pilotage donne à ce manche */
	const uint8_t measure = (uint8_t)(trim_event_side * 2U + (keys & (TRIM_DOWN | TRIM_UP) ? 1U : 0U));
	*axis = (uint8_t)(stick_organ(stick_mode, measure) - CTRL_STICK_AILERON);
	*reset = (keys & PAD_BOTH) != 0U;
	return keys & (PAD_BOTH | TRIM_RIGHT | TRIM_UP) ? 1 : -1;
}

/* ====================================================================== étalonnage et attribution */

void calibration_default(calibration_s *const calibration)
{
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		calibration->low[axis] = 300U;
		calibration->center[axis] = 2048U;
		calibration->high[axis] = 3800U;
	}
}

void calibration_start(calibration_s *const calibration)
{
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis)
		calibration->low[axis] = calibration->high[axis] = calibration->center[axis] = adc_input(axis);
}

void calibration_track(calibration_s *const calibration)
{
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		const uint16_t raw = adc_input(axis);
		if (raw < calibration->low[axis])
			calibration->low[axis] = raw;
		if (raw > calibration->high[axis])
			calibration->high[axis] = raw;
		calibration->center[axis] = raw; /* le neutre sera la position du moment où l'étalonnage est validé */
	}
}

uint8_t calibration_axis(const calibration_s *const calibration, const uint8_t measure)
{
	const uint16_t low = calibration->low[measure], center = calibration->center[measure];
	const uint16_t high = calibration->high[measure];
	if (center < low || high < center)
		return AXIS_SHORT;
	const uint16_t below = (uint16_t)(center - low), above = (uint16_t)(high - center);
	if (below + above < 2U * CALIBRATION_SIDE_MIN)
		return AXIS_SHORT;
	return below < CALIBRATION_SIDE_MIN || above < CALIBRATION_SIDE_MIN ? AXIS_OFF_CENTER : AXIS_GOOD;
}

uint8_t calibration_faulty(const calibration_s *const calibration)
{
	for (uint8_t measure = 0; measure < CALIBRATED_AXES; ++measure)
		if (calibration_axis(calibration, measure) != AXIS_GOOD)
			return (uint8_t)(measure + 1U);
	return 0;
}

void assignment_default(assignment_s *const list, const uint8_t index)
{
	for (uint8_t i = 0; i < FN_COUNT; ++i)
		list->control[i] = CTRL_NONE;
	for (uint8_t i = 0; i < LSW_COUNT; ++i)
		list->logic[i] = CTRL_NONE;
	list->control[FN_AILERON] = CTRL_STICK_AILERON;
	list->control[FN_ELEVATOR] = CTRL_STICK_ELEVATOR;
	list->control[FN_RUDDER] = CTRL_STICK_RUDDER;
	list->control[FN_THROTTLE] = CTRL_STICK_THROTTLE;
	list->logic[LSW_DR_AILERON] = list->logic[LSW_DR_ELEVATOR] = list->logic[LSW_DR_RUDDER] = CTRL_SWITCH_L;
	/* Interrupteurs à 2 positions : actifs en position basse, pour que rien ne soit actif au repos (position haute) */
	list->logic[LSW_COMBI] = CTRL_SWITCH_N | CTRL_REVERSED;
	list->logic[LSW_THROTTLE_CUT] = CTRL_SWITCH_H;
	list->logic[LSW_MIX1] = CTRL_SWITCH_G;
	list->logic[LSW_MIX2] = CTRL_SWITCH_I | CTRL_REVERSED;
	list->logic[LSW_PHASES_123] = CTRL_SWITCH_J;
	list->logic[LSW_PHASE_MAIN] = CTRL_SWITCH_K | CTRL_REVERSED;
	list->logic[LSW_TIMER_SUM] = CTRL_STICK_THROTTLE;
	if (index == 2U) {
		/* MULTI : quatre axes sur les manches, voies auxiliaires sur les interrupteurs. AUX1 (armement) sur un
		 * 2 positions, à -100 % au repos ; AUX2 (mode de vol) et Train sur des 3 positions ; Gyro sur le curseur F.
		 * Pas d'interrupteur de phase : le modèle reste dans sa phase NORMAL. */
		list->control[FN_AUX1] = CTRL_SWITCH_N | CTRL_REVERSED;
		list->control[FN_AUX2] = CTRL_SWITCH_J;
		list->control[FN_GEAR] = CTRL_SWITCH_O;
		list->control[FN_GYRO] = CTRL_SLIDER_F;
		list->logic[LSW_COMBI] = list->logic[LSW_MIX1] = list->logic[LSW_MIX2] = CTRL_NONE;
		list->logic[LSW_PHASES_123] = list->logic[LSW_PHASE_MAIN] = CTRL_NONE;
		list->logic[LSW_DR_AILERON] = list->logic[LSW_DR_ELEVATOR] = list->logic[LSW_DR_RUDDER] = CTRL_SWITCH_L;
		return;
	}
	if (index == 3U) {
		/* SURFACE : direction sur le manche des ailerons, gaz sur celui de la profondeur, qui revient seul au
		 * neutre (marche avant et arrière) */
		list->control[FN_AILERON] = list->control[FN_ELEVATOR] = CTRL_NONE;
		list->control[FN_RUDDER] = CTRL_STICK_AILERON;
		list->control[FN_THROTTLE] = CTRL_STICK_ELEVATOR;
		list->control[FN_AUX1] = CTRL_SWITCH_N | CTRL_REVERSED;
		list->control[FN_AUX2] = CTRL_SWITCH_J;
		list->logic[LSW_COMBI] = list->logic[LSW_MIX1] = list->logic[LSW_MIX2] = CTRL_NONE;
		list->logic[LSW_PHASES_123] = list->logic[LSW_PHASE_MAIN] = CTRL_NONE;
		list->logic[LSW_DR_AILERON] = list->logic[LSW_DR_ELEVATOR] = CTRL_NONE;
		list->logic[LSW_TIMER_SUM] = CTRL_STICK_ELEVATOR;
		return;
	}
	if (index == 1U) { /* PLANEUR : gaz sur le curseur, aérofreins sur le manche */
		list->control[FN_THROTTLE] = CTRL_SLIDER_E;
		list->control[FN_SPOILER] = CTRL_STICK_THROTTLE;
		list->control[FN_FLAP] = CTRL_SLIDER_F;
		list->logic[LSW_TIMER_SUM] = CTRL_SLIDER_E;
	} else {
		list->control[FN_SPOILER] = CTRL_SLIDER_E;
		list->control[FN_FLAP] = CTRL_SLIDER_F;
		list->control[FN_GEAR] = CTRL_SWITCH_O;
	}
}

void inputs_to_mixer(const model_s *const model, const assignment_s *const list, mix_inputs_s *const inputs)
{
	for (uint8_t function = FN_AILERON; function < FN_COUNT; ++function)
		inputs->control[function] = inputs_control(list->control[function], model->stick_mode);
	inputs->control[FN_NONE] = 0;
	uint8_t switches = 0;
	for (uint8_t logic = LSW_DR_AILERON; logic <= LSW_MIX3; ++logic)
		if (inputs_logic(list, (logic_switch_e)logic, model->stick_mode))
			switches |= (uint8_t)(1U << logic); /* même ordre que MIX_SWITCH_* */
	inputs->switches = switches;
	if (inputs_logic(list, LSW_PHASE_MAIN, model->stick_mode))
		inputs->phase = 3U;
	else {
		const int16_t position = inputs_control(list->logic[LSW_PHASES_123], model->stick_mode);
		inputs->phase = position > 512 ? 0U : position < -512 ? 2U : 1U;
		if ((list->logic[LSW_PHASES_123] & CTRL_MASK) == CTRL_NONE)
			inputs->phase = 1U; /* pas d'interrupteur de phase : la phase NORMAL des modèles de base */
	}
}
