/*
 * OpenRoyal - chaîne de commande, sur le modèle de la ROYALpro (notice § 14 à 17) :
 *
 *   entrées -> expo, course, dual-rate, trim (par phase de vol) -> fondu entre phases -> temporisations
 *           -> Combi-Switch, mixage de commande, coupure des gaz
 *           -> par servo : fonction directe ou somme des parts d'un mixage libre, différentiel d'ailerons
 *           -> courbe d'étalonnage du servo
 *
 * Calculs en entiers ; 1024 = 100 %.
 *
 * Points repris de la description de la notice et non du code d'origine, à confronter au comportement réel :
 * forme exacte de la courbe d'expo, mise à l'échelle après le point mort, sens du différentiel.
 */
#include "mixer.h"
#include "bits.h"

/* Valeurs calculées pour une phase de vol, fondues lors d'un changement de phase */
enum {
	PV_AILERON,
	PV_ELEVATOR,
	PV_RUDDER,
	PV_AILERON_UNTRIMMED,
	PV_ELEVATOR_UNTRIMMED,
	PV_RUDDER_UNTRIMMED,
	PV_SPOILER,
	PV_FLAP,
	PV_COMBI,
	PV_DIFFERENTIAL,
	PV_CONTROL_MIX,
	PV_COUNT
};

static int16_t clamp(int32_t value, int16_t limit)
{
	if (value > limit)
		return limit;
	if (value < -limit)
		return (int16_t)-limit;
	return (int16_t)value;
}

static int32_t magnitude(int32_t value)
{
	return value < 0 ? -value : value;
}

/*
 * value × percentage / 100, arrondi exact au plus proche (demi vers l'extérieur), sans division :
 * quotient approché par multiplication, puis corrigé par le reste. |value × percentage| doit rester sous 800 000.
 */
static int32_t percent(int32_t value, int16_t percentage)
{
	/* Appelée une douzaine de fois par trame : écrite pour le MSP430 (bits.h). Le signe est traité par un test, le
	 * décalage de 19 bits se fait sur le mot de poids fort, et le reste, compris entre -100 et 199, se calcule sur
	 * 16 bits. */
	const int32_t product = percentage == 1 ? value : value * percentage;
	uint32_t amount = (uint32_t)product;
	const bool negative = product < 0;
	if (negative)
		amount = 0UL - amount;
	if (amount >= 800000UL) {
		/* Hors du domaine annoncé : le calcul sur 32 bits d'origine, pour un résultat inchangé quoi qu'il arrive */
		uint32_t wide = (amount * 5243UL) >> 19;
		int32_t rest = (int32_t)(amount - wide * 100UL);
		if (rest >= 100) {
			rest -= 100;
			++wide;
		}
		if (rest >= 50)
			++wide;
		return negative ? -(int32_t)wide : (int32_t)wide;
	}
	uint16_t quotient = eighth((uint16_t)((amount * 5243UL) >> 16));
	int16_t remainder = (int16_t)((uint16_t)amount - (uint16_t)(quotient * 100U));
	if (remainder >= 100) {
		remainder = (int16_t)(remainder - 100);
		++quotient;
	}
	if (remainder >= 50)
		++quotient;
	return negative ? -(int32_t)quotient : (int32_t)quotient;
}

static int16_t from_percent(int8_t percentage)
{
	return (int16_t)percent(CMD_FULL, percentage);
}

/* x³ ramené à l'échelle 0..1024 */
static int32_t cube(int32_t value)
{
	return (((value * value) >> 10) * value) >> 10;
}

int16_t mix_expo(int16_t value, int8_t expo)
{
	if (expo == 0)
		return value;
	const bool negative = value < 0;
	int32_t x = magnitude(value);
	if (x > CMD_FULL)
		x = CMD_FULL;
	/* expo négatif : réponse adoucie autour du neutre ; positif : réponse plus vive ; butées inchangées */
	const int32_t shaped = expo < 0 ? cube(x) : CMD_FULL - cube(CMD_FULL - x);
	const int32_t result = x + percent(shaped - x, (int16_t)magnitude(expo));
	return (int16_t)(negative ? -result : result);
}

/* Trim numérique : crans × amplitude du cran (0,5 / 1,5 / 2,5 / 3,5 %) */
int16_t mix_trim(int8_t steps, uint8_t step_index)
{
	if (steps > TRIM_STEPS)
		steps = TRIM_STEPS;
	if (steps < -TRIM_STEPS)
		steps = -TRIM_STEPS;
	const int16_t half_percents = (int16_t)(1 + 2 * (step_index & 3U));
	return (int16_t)percent((int32_t)steps * half_percents * 512L, 1);
}

/* Retire le point mort `dead` (0..1024) d'une amplitude 0..1024 et ramène le reste sur 0..1024 */
static int32_t beyond_dead_band(int32_t amplitude, int32_t dead)
{
	if (amplitude <= dead || dead >= CMD_FULL)
		return 0;
	return ((amplitude - dead) * CMD_FULL) / (CMD_FULL - dead);
}

int16_t mix_part(uint8_t type, int16_t value, int8_t a, int8_t b)
{
	const int32_t x = clamp(value, CMD_FULL);
	const int32_t from_rest = (x + CMD_FULL) / 2; /* 0 = position de repos, 1024 = butée opposée */
	int32_t result = 0;

	switch (type) {
	case PART_SYMMETRIC:
		result = percent(x, b);
		break;
	case PART_SYMMETRIC_OFFSET:
		result = percent(x * b + (int32_t)CMD_FULL * a, 1);
		break;
	case PART_SYMMETRIC_DEAD:
		result = percent(beyond_dead_band(magnitude(x), from_percent((int8_t)magnitude(a))), b);
		if (x < 0)
			result = -result;
		break;
	case PART_ASYMMETRIC:
		result = percent(x, x >= 0 ? a : b);
		break;
	case PART_ONE_SIDED:
		result = percent(from_rest, b);
		break;
	case PART_ONE_SIDED_OFFSET:
		result = percent((int32_t)CMD_FULL * a + from_rest * (b - a), 1);
		break;
	case PART_ONE_SIDED_DEAD:
		result = percent(beyond_dead_band(from_rest, from_percent((int8_t)magnitude(a))), b);
		break;
	case PART_ONE_SIDED_CURVE:
		if (from_rest < CMD_FULL / 2)
			result = percent(from_rest * 2, a);
		else
			result = percent((int32_t)CMD_FULL * a + (from_rest - CMD_FULL / 2) * 2 * (b - a), 1);
		break;
	default:
		break;
	}
	return clamp(result, 2 * CMD_LIMIT);
}

int16_t mix_servo_curve(const servo_settings_s *servo, int16_t value)
{
	const int32_t position = (int32_t)clamp(value, CMD_FULL) + CMD_FULL; /* 0..2048 */
	const int8_t *point = servo->point;
	int32_t weighted; /* valeur en % × 1024 */

	if (servo->points == 2U) {
		weighted = (point[0] * (2048L - position) + point[4] * position) >> 1;
	} else if (servo->points == 5U) {
		uint8_t segment = (uint8_t)(position >> 9);
		if (segment > 3U)
			segment = 3U;
		const int32_t along = position - ((int32_t)segment << 9);
		weighted = (point[segment] * (512L - along) + point[segment + 1U] * along) * 2L;
	} else {
		const uint8_t upper = position >= CMD_FULL;
		const int32_t along = position - (upper ? CMD_FULL : 0);
		weighted = point[upper ? 2 : 0] * (1024L - along) + point[upper ? 4 : 2] * along;
	}
	return clamp(percent(weighted, 1) + from_percent(servo->trim), CMD_LIMIT);
}

static bool part_enabled(uint8_t part_switch, uint8_t switches)
{
	if (part_switch == PART_ON)
		return true;
	if (part_switch == PART_OFF)
		return false;
	const bool on = (switches & (uint8_t)(MIX_SWITCH_MIX1 << ((part_switch & 3U) - 1U))) != 0U;
	return part_switch > PART_OFF ? !on : on;
}

/* Rapproche *state (en 1/64) de target ; tenths = durée de la course complète en dixièmes de seconde */
static int16_t slow_step(int32_t *state, int16_t target, uint8_t tenths, uint16_t elapsed_ms, bool rising_only)
{
	const int32_t goal = (int32_t)target * 64L;
	if (tenths == 0U || goal == *state || (rising_only && goal < *state)) {
		*state = goal;
		return target;
	}
	const int32_t duration = tenths * 100L; /* ms */
	const int32_t step = (2L * CMD_FULL * 64L * elapsed_ms + duration - 1L) / duration; /* arrondi vers le haut */
	if (goal > *state)
		*state = *state + step > goal ? goal : *state + step;
	else
		*state = *state - step < goal ? goal : *state - step;
	return (int16_t)(*state / 64L);
}

static void phase_evaluate(const model_s *model, uint8_t phase, const mix_inputs_s *inputs, int16_t *values)
{
	const phase_settings_s *settings = &model->phase[phase];

	for (uint8_t axis = 0; axis < 3U; ++axis) {
		const int16_t shaped = mix_expo(clamp(inputs->control[FN_AILERON + axis], CMD_FULL), settings->expo[axis]);
		int16_t rate = settings->travel[axis];
		if (inputs->switches & (uint8_t)(MIX_SWITCH_DR_AILERON << axis))
			rate = (int16_t)percent(rate, model->dual_rate[axis]);
		const int16_t value = (int16_t)percent(shaped, rate);
		/* Trim centré : plein effet au neutre, aucun en butée */
		const int32_t trim = mix_trim(settings->trim[axis], model->trim_step[axis]);
		values[PV_AILERON_UNTRIMMED + axis] = value;
		values[PV_AILERON + axis] = (int16_t)(value + (trim * (CMD_FULL - magnitude(shaped))) / CMD_FULL);
	}
	values[PV_SPOILER] = settings->fixed_spoiler == FIXED_VALUE_OFF ? clamp(inputs->control[FN_SPOILER], CMD_FULL)
	                                                                : from_percent(settings->fixed_spoiler);
	values[PV_FLAP] = settings->fixed_flap == FIXED_VALUE_OFF ? clamp(inputs->control[FN_FLAP], CMD_FULL)
	                                                          : from_percent(settings->fixed_flap);
	values[PV_COMBI] = (int16_t)(settings->combi * 2);
	values[PV_DIFFERENTIAL] = settings->differential;
	values[PV_CONTROL_MIX] = settings->control_mix;
}

static void phase_update(mix_state_s *state, const model_s *model, uint8_t wanted, uint16_t elapsed_ms)
{
	if (wanted >= FLIGHT_PHASES)
		wanted = state->phase;
	if (!state->started) {
		state->phase = wanted;
		state->previous = wanted;
		state->fade = CMD_FULL;
		state->phase_refused = false;
	} else if (wanted != state->phase) {
		if (model->phase_locked & (uint8_t)(1U << wanted)) {
			state->phase_refused = true;
		} else {
			state->previous = state->phase;
			state->phase = wanted;
			state->fade = model->phase_fade ? 0U : CMD_FULL;
			state->phase_refused = false;
		}
	} else {
		state->phase_refused = false;
	}

	if (state->fade < CMD_FULL) {
		uint32_t step = ((uint32_t)elapsed_ms * CMD_FULL) / ((uint32_t)(model->phase_fade ? model->phase_fade : 1U) * 1000U);
		if (step == 0U)
			step = 1U;
		state->fade = state->fade + step >= CMD_FULL ? CMD_FULL : (uint16_t)(state->fade + step);
	}
}

/* Différentiel : réduit le débattement d'ailerons dans un sens, alternativement d'un servo au suivant */
static int16_t aileron_for_servo(int16_t value, bool odd, int16_t differential)
{
	const int16_t direction = odd ? (int16_t)-value : value;
	if ((differential > 0 && direction < 0) || (differential < 0 && direction > 0))
		return (int16_t)percent(value, (int16_t)(100 - magnitude(differential)));
	return value;
}

void mix_reset(mix_state_s *state)
{
	state->started = false;
	state->phase_refused = false;
}

void mix_run(mix_state_s *state, const model_s *model, const mixer_definition_s *definitions,
             const mix_inputs_s *inputs, uint16_t elapsed_ms, int16_t *outputs)
{
	int16_t values[PV_COUNT];
	int16_t control[FN_COUNT];
	int16_t untrimmed[4]; /* ailerons, profondeur, direction, gaz */

	/* 1. Réglages de la phase de vol, avec fondu depuis la phase quittée */
	phase_update(state, model, inputs->phase, elapsed_ms);
	phase_evaluate(model, state->phase, inputs, values);
	if (state->fade < CMD_FULL) {
		int16_t leaving[PV_COUNT];
		phase_evaluate(model, state->previous, inputs, leaving);
		for (uint8_t i = 0; i < PV_COUNT; ++i)
			values[i] = (int16_t)(leaving[i] + (((int32_t)(values[i] - leaving[i])) * state->fade) / CMD_FULL);
	}

	for (uint8_t fn = 0; fn < FN_COUNT; ++fn)
		control[fn] = clamp(inputs->control[fn], CMD_FULL);
	control[FN_NONE] = 0;
	for (uint8_t axis = 0; axis < 3U; ++axis) {
		control[FN_AILERON + axis] = values[PV_AILERON + axis];
		untrimmed[axis] = values[PV_AILERON_UNTRIMMED + axis];
	}

	/* 2. Gaz : expo sur la course depuis le ralenti ; temporisations */
	/* Gaz à neutre central (voiture, bateau) : même traitement qu'un axe, repos à 0 */
	const bool centered = (model->throttle_flags & THROTTLE_CENTERED) != 0;
	const int16_t throttle_rest = centered ? 0 : -CMD_FULL;
	int16_t throttle = centered ? mix_expo(control[FN_THROTTLE], model->throttle_expo)
	                            : (int16_t)(2 * mix_expo((int16_t)((control[FN_THROTTLE] + CMD_FULL) / 2), model->throttle_expo) - CMD_FULL);
	if (!state->started) {
		state->slow[SLOW_THROTTLE] = (int32_t)throttle * 64L;
		state->slow[SLOW_SPOILER] = (int32_t)values[PV_SPOILER] * 64L;
		state->slow[SLOW_FLAP] = (int32_t)values[PV_FLAP] * 64L;
		state->slow[SLOW_GEAR] = (int32_t)control[FN_GEAR] * 64L;
		state->started = true;
	}
	throttle = slow_step(&state->slow[SLOW_THROTTLE], throttle, model->slow[SLOW_THROTTLE], elapsed_ms, !centered);
	control[FN_SPOILER] = slow_step(&state->slow[SLOW_SPOILER], values[PV_SPOILER], model->slow[SLOW_SPOILER], elapsed_ms, false);
	control[FN_FLAP] = slow_step(&state->slow[SLOW_FLAP], values[PV_FLAP], model->slow[SLOW_FLAP], elapsed_ms, false);
	control[FN_GEAR] = slow_step(&state->slow[SLOW_GEAR], control[FN_GEAR], model->slow[SLOW_GEAR], elapsed_ms, false);

	/* Trim de ralenti : plein effet au ralenti, nul à mi-gaz ou à plein gaz selon le mode */
	const int32_t opening = (throttle + CMD_FULL) / 2;
	int32_t taper = CMD_FULL - opening;
	if (centered)
		taper = CMD_FULL - magnitude(throttle); /* trim de neutre : plein effet au centre, nul en butée */
	else if (model->throttle_flags & THROTTLE_TRIM_HALF)
		taper = opening < CMD_FULL / 2 ? CMD_FULL - 2 * opening : 0;
	untrimmed[TRIM_AXIS_THROTTLE] = throttle;
	control[FN_THROTTLE] = clamp(throttle + (mix_trim(model->throttle_trim, model->trim_step[TRIM_AXIS_THROTTLE]) * taper) / CMD_FULL,
	                             CMD_FULL);

	/* 3. Combi-Switch */
	if ((inputs->switches & MIX_SWITCH_COMBI) && values[PV_COMBI] != 0) {
		const uint8_t driven = values[PV_COMBI] > 0 ? 2U : 0U; /* direction, sinon ailerons */
		const int16_t coupled = (int16_t)percent(untrimmed[2U - driven], (int16_t)magnitude(values[PV_COMBI]));
		control[FN_AILERON + driven] = clamp((int32_t)control[FN_AILERON + driven] + coupled, CMD_FULL);
		untrimmed[driven] = clamp((int32_t)untrimmed[driven] + coupled, CMD_FULL);
	}

	/* 4. Mixage de commande, propre au modèle */
	const uint8_t source = model->control_mix_source;
	const uint8_t target = model->control_mix_target;
	if (source != FN_NONE && source < FN_COUNT && target != FN_NONE && target < FN_COUNT && values[PV_CONTROL_MIX] != 0 &&
	    part_enabled(model->control_mix_switch, inputs->switches)) {
		const int16_t added = (int16_t)percent(control[source], values[PV_CONTROL_MIX]);
		control[target] = clamp((int32_t)control[target] + added, CMD_FULL);
		if (target <= FN_THROTTLE)
			untrimmed[target - 1U] = clamp((int32_t)untrimmed[target - 1U] + added, CMD_FULL);
	}

	/* 5. Coupure des gaz et contrôle des gaz : priorité sur tout ce qui précède */
	if ((inputs->switches & MIX_SWITCH_THROTTLE_CUT) || inputs->throttle_hold) {
		control[FN_THROTTLE] = throttle_rest;
		untrimmed[TRIM_AXIS_THROTTLE] = throttle_rest;
		state->slow[SLOW_THROTTLE] = (int32_t)throttle_rest * 64L; /* à la levée, la temporisation repart du repos */
	}

	/* 6. Servos */
	int16_t differential = 0;
	if (model->differential_mode != DIFFERENTIAL_OFF) {
		differential = values[PV_DIFFERENTIAL];
		if (model->differential_mode == DIFFERENTIAL_SPOILER) /* masqué à mesure que les aérofreins sortent */
			differential = (int16_t)((differential * (int32_t)(CMD_FULL - (control[FN_SPOILER] + CMD_FULL) / 2)) / CMD_FULL);
	}

	for (uint8_t index = 0; index < MODEL_SERVOS; ++index) {
		const servo_settings_s *servo = &model->servo[index];
		if (servo->source == FN_NONE) {
			outputs[index] = 0;
			continue;
		}
		/* Rang du servo parmi ceux qui ont la même source : les rangs impairs sont le « second côté » */
		bool odd = false;
		for (uint8_t earlier = 0; earlier < index; ++earlier)
			if (model->servo[earlier].source == servo->source)
				odd = !odd;

		int32_t sum = 0;
		if (servo->source & SERVO_SOURCE_MIXER) {
			const uint8_t slot = servo->source & 0x07U;
			if (slot < MODEL_MIXERS && model->mixer[slot].definition < MIXER_DEFINITIONS) {
				const model_mixer_s *mixer = &model->mixer[slot];
				const mixer_definition_s *definition = &definitions[mixer->definition];
				for (uint8_t part = 0; part < MIXER_PARTS; ++part) {
					const uint8_t part_source = definition->part[part].source;
					const uint8_t options = definition->part[part].options;
					const uint8_t fn = part_source & SOURCE_FUNCTION;
					if (fn == FN_NONE || fn >= FN_COUNT || !part_enabled(options >> PART_SWITCH_SHIFT, inputs->switches))
						continue;
					int16_t value = (part_source & SOURCE_NO_TRIM) && fn <= FN_THROTTLE ? untrimmed[fn - 1U] : control[fn];
					if (fn == FN_AILERON)
						value = aileron_for_servo(value, odd, differential);
					if ((options & PART_ALTERNATE) && odd)
						value = (int16_t)-value;
					sum += mix_part(options & PART_TYPE_MASK, value, mixer->value[part][0], mixer->value[part][1]);
				}
			}
		} else {
			const uint8_t fn = servo->source & SOURCE_FUNCTION;
			if (fn < FN_COUNT)
				sum = fn == FN_AILERON ? aileron_for_servo(control[fn], odd, differential) : control[fn];
		}
		outputs[index] = mix_servo_curve(servo, clamp(sum, CMD_FULL));
	}
}
