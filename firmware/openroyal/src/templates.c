/*
 * OpenRoyal - mixages prédéfinis et modèles de base, repris de la notice ROYALpro (§ 21 et 22.2).
 * Les valeurs par défaut des parts de mixage sont un choix du projet : les parts de pilotage (ailerons,
 * profondeur, direction) à 100 %, les parts de compensation à 0 (= OFF).
 */
#include <string.h>
#include "model.h"

#define PART(source, type, alternate, sw) { (source), PART_OPTIONS((type), (alternate), (sw)) }

const mixer_definition_s mixer_factory_definitions[MIXER_DEFINITIONS] = {
	[MIXER_ELEVATOR] = { "PROFOND+", {
		PART(FN_ELEVATOR, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_SPOILER, PART_ONE_SIDED_CURVE, false, PART_ON),
		PART(FN_FLAP, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_THROTTLE | SOURCE_NO_TRIM, PART_ONE_SIDED_DEAD, false, PART_ON) } },
	[MIXER_VTAIL] = { "EMPEN-V+", {
		PART(FN_ELEVATOR, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_RUDDER, PART_ASYMMETRIC, true, PART_ON),
		PART(FN_SPOILER, PART_ONE_SIDED_CURVE, false, PART_ON),
		PART(FN_FLAP, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_THROTTLE | SOURCE_NO_TRIM, PART_ONE_SIDED_DEAD, false, PART_ON) } },
	[MIXER_DELTA] = { "DELTA+", {
		PART(FN_AILERON, PART_SYMMETRIC, true, PART_ON),
		PART(FN_ELEVATOR, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_THROTTLE | SOURCE_NO_TRIM, PART_ONE_SIDED_DEAD, false, PART_ON) } },
	[MIXER_AILERON] = { "AILERON+", {
		PART(FN_AILERON, PART_SYMMETRIC, true, PART_ON),
		PART(FN_SPOILER, PART_ONE_SIDED_OFFSET, false, PART_ON),
		PART(FN_FLAP, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_ELEVATOR | SOURCE_NO_TRIM, PART_ASYMMETRIC, false, PART_MIX1) } },
	[MIXER_FLAP] = { "FLAP+", {
		PART(FN_FLAP, PART_ASYMMETRIC, false, PART_ON),
		PART(FN_SPOILER, PART_ONE_SIDED_OFFSET, false, PART_ON),
		PART(FN_AILERON, PART_ASYMMETRIC, true, PART_ON),
		PART(FN_ELEVATOR | SOURCE_NO_TRIM, PART_ASYMMETRIC, false, PART_MIX1) } },
	/* Deux moteurs, un par côté : gaz dans le même sens, direction en sens opposés */
	[MIXER_TANK] = { "CHENILL+", {
		PART(FN_THROTTLE, PART_SYMMETRIC, false, PART_ON),
		PART(FN_RUDDER, PART_SYMMETRIC, true, PART_ON) } },
};

/* Rang de chaque mixage prédéfini dans un modèle neuf : tous les cinq sont chargés */
enum { SLOT_ELEVATOR, SLOT_AILERON, SLOT_FLAP, SLOT_DELTA, SLOT_VTAIL };
static const uint8_t slot_definition[MODEL_MIXERS] = { MIXER_ELEVATOR, MIXER_AILERON, MIXER_FLAP, MIXER_DELTA, MIXER_VTAIL };
#define SLOT_TANK 0U /* engin à chenilles : le mixage CHENILL+ prend le premier rang */

#define TEMPLATE_SERVOS 9U
#define A  FN_AILERON
#define R  FN_RUDDER
#define T  FN_THROTTLE
#define S  FN_SPOILER
#define EM (SERVO_SOURCE_MIXER | SLOT_ELEVATOR)
#define AM (SERVO_SOURCE_MIXER | SLOT_AILERON)
#define FM (SERVO_SOURCE_MIXER | SLOT_FLAP)
#define DM (SERVO_SOURCE_MIXER | SLOT_DELTA)
#define VM (SERVO_SOURCE_MIXER | SLOT_VTAIL)
#define KM (SERVO_SOURCE_MIXER | SLOT_TANK)
#define E  FN_ELEVATOR
#define X1 FN_AUX1
#define X2 FN_AUX2
#define G  FN_GEAR
#define Y  FN_GYRO

/* Affectation des sorties du récepteur (notice § 21.3), dans l'ordre MULTIPLEX, Futaba puis JR */
static const uint8_t template_servos[TEMPLATE_COUNT][ORDER_COUNT][TEMPLATE_SERVOS] = {
	[TEMPLATE_BASIC]    = { { A, EM, R, T, A, S, S },          { A, EM, T, R, A, S, S },          { T, A, EM, R, A, S, S } },
	[TEMPLATE_ACRO]     = { { AM, EM, R, T, AM },              { AM, EM, T, R, AM },              { T, AM, EM, R, AM } },
	[TEMPLATE_HOTLINER] = { { AM, EM, 0, T, AM },              { AM, EM, T, 0, AM },              { T, AM, EM, 0, AM } },
	[TEMPLATE_DELTA]    = { { DM, 0, 0, T, DM },               { DM, DM, T, 0, 0 },               { T, DM, 0, 0, DM } },
	[TEMPLATE_GLIDER]   = { { AM, EM, R, T, AM, S, S },        { AM, EM, T, R, AM, S, S },        { S, AM, EM, R, AM, S, T } },
	[TEMPLATE_4FLAPS]   = { { AM, EM, R, T, AM, FM, FM, S, S }, { AM, EM, T, R, AM, FM, FM, S, S }, { S, AM, EM, R, AM, FM, FM, S, T } },
	[TEMPLATE_VTAIL]    = { { AM, VM, VM, T, AM },             { AM, VM, T, VM, AM },             { T, AM, VM, VM, AM } },
	[TEMPLATE_DLG]      = { { AM, EM, R, 0, AM },              { AM, EM, 0, R, AM },              { 0, AM, EM, R, AM } },
	/* Voies directes pour un contrôleur de vol. Les trois ordres : A E R T, A E T R (« AETR »), T A E R (« TAER ») */
	[TEMPLATE_MULTI]    = { { A, E, R, T, X1, X2, G, Y },      { A, E, T, R, X1, X2, G, Y },      { T, A, E, R, X1, X2, G, Y } },
	/* Engins de surface : l'ordre des voies ne dépend pas de la marque */
	[TEMPLATE_CAR]      = { { R, T, X1, X2 },                  { R, T, X1, X2 },                  { R, T, X1, X2 } },
	[TEMPLATE_BOAT]     = { { R, T, X1, X2 },                  { R, T, X1, X2 },                  { R, T, X1, X2 } },
#if MODEL_TYPES_MORE
	/* Pelleteuse : les deux chenilles, puis rotation de la tourelle, flèche, balancier, godet */
	[TEMPLATE_TANK]     = { { KM, KM, A, E, X1, X2 },          { KM, KM, A, E, X1, X2 },          { KM, KM, A, E, X1, X2 } },
	[TEMPLATE_SAILBOAT] = { { R, T, X1, X2 },                  { R, T, X1, X2 },                  { R, T, X1, X2 } },
	[TEMPLATE_RACEBOAT] = { { R, T, X1, X2 },                  { R, T, X1, X2 },                  { R, T, X1, X2 } },
#else
	[TEMPLATE_TANK]     = { { KM, KM, X1, X2 },                { KM, KM, X1, X2 },                { KM, KM, X1, X2 } },
#endif
};

model_category_e template_category(const uint8_t template_id)
{
	switch (template_id) {
	case TEMPLATE_GLIDER:
	case TEMPLATE_4FLAPS:
	case TEMPLATE_DLG:
		return CATEGORY_GLIDER;
	case TEMPLATE_MULTI:
		return CATEGORY_MULTI;
	case TEMPLATE_CAR:
	case TEMPLATE_BOAT:
	case TEMPLATE_TANK:
#if MODEL_TYPES_MORE
	case TEMPLATE_SAILBOAT:
	case TEMPLATE_RACEBOAT:
#endif
		return CATEGORY_SURFACE;
	default:
		return CATEGORY_PLANE;
	}
}

servo_order_e template_default_order(const uint8_t template_id)
{
	/* Les contrôleurs de vol attendent le plus souvent ailerons, profondeur, gaz, direction */
	return template_id == TEMPLATE_MULTI ? ORDER_FUTABA : ORDER_MPX;
}

/* Noms de phases : rang dans la liste des 13 noms proposés (notice § 19.4.1) */
enum { PHASE_NAME_NORMAL = 0, PHASE_NAME_START1 = 1, PHASE_NAME_THERMAL1 = 3, PHASE_NAME_SPEED1 = 5 };

void model_from_template(model_s *model, template_id_e template_id, servo_order_e order, const char *name)
{
	memset(model, 0, sizeof *model);
	if (template_id >= TEMPLATE_COUNT)
		template_id = TEMPLATE_BASIC;
	if (order >= ORDER_COUNT)
		order = ORDER_MPX;

	strncpy(model->name, name, MODEL_NAME_LENGTH);
	model->template_id = (uint8_t)template_id;
	model->servo_order = (uint8_t)order;
	model->stick_mode = 1U;

	/* Quatre phases nommées ; seule NORMAL (la deuxième) est déverrouillée */
	model->phase_name[0] = PHASE_NAME_SPEED1;
	model->phase_name[1] = PHASE_NAME_NORMAL;
	model->phase_name[2] = PHASE_NAME_THERMAL1;
	model->phase_name[3] = PHASE_NAME_START1;
	model->phase_locked = 0x0dU;
	model->phase_fade = 1U;
	for (uint8_t phase = 0; phase < FLIGHT_PHASES; ++phase) {
		for (uint8_t axis = 0; axis < 3U; ++axis)
			model->phase[phase].travel[axis] = 100U;
		model->phase[phase].fixed_spoiler = FIXED_VALUE_OFF;
		model->phase[phase].fixed_flap = FIXED_VALUE_OFF;
	}

	for (uint8_t axis = 0; axis < 3U; ++axis)
		model->dual_rate[axis] = 100U;
	for (uint8_t axis = 0; axis < TRIM_AXES; ++axis)
		model->trim_step[axis] = 1U; /* 1,5 % par cran */
	model->differential_mode = DIFFERENTIAL_ON;
	model->control_mix_switch = PART_ON;

	const model_category_e category = template_category((uint8_t)template_id);
	if (category == CATEGORY_MULTI || category == CATEGORY_SURFACE)
		model->differential_mode = DIFFERENTIAL_OFF;
	if (category == CATEGORY_MULTI)
		model->throttle_flags = MODEL_TRIMS_LOCKED;
#if MODEL_TYPES_MORE
	/* Marche arrière, donc gaz à neutre central, sauf sur l'eau à voile ou en course : toute la course du manche va
	 * au treuil des voiles ou au moteur, ralenti en bas */
	if (category == CATEGORY_SURFACE && template_id != TEMPLATE_SAILBOAT && template_id != TEMPLATE_RACEBOAT)
		model->throttle_flags = THROTTLE_CENTERED;
#else
	if (category == CATEGORY_SURFACE)
		model->throttle_flags = THROTTLE_CENTERED;
#endif

	for (uint8_t slot = 0; slot < MODEL_MIXERS; ++slot) {
		const uint8_t rank = template_id == TEMPLATE_TANK && slot == SLOT_TANK ? (uint8_t)MIXER_TANK : slot_definition[slot];
		const mixer_definition_s *definition = &mixer_factory_definitions[rank];
		model->mixer[slot].definition = rank;
		if (rank == MIXER_TANK) {
			for (uint8_t part = 0; part < 2U; ++part)
				model->mixer[slot].value[part][0] = model->mixer[slot].value[part][1] = 100;
			continue;
		}
		for (uint8_t part = 0; part < MIXER_PARTS; ++part) {
			const uint8_t source = definition->part[part].source;
			if (source != FN_AILERON && source != FN_ELEVATOR && source != FN_RUDDER && !(part == 0U && source == FN_FLAP))
				continue;
			if (slot == SLOT_FLAP && source == FN_AILERON)
				continue; /* les volets ne suivent pas les ailerons tant que ce n'est pas demandé */
			model->mixer[slot].value[part][0] = 100;
			model->mixer[slot].value[part][1] = 100;
		}
	}

	for (uint8_t index = 0; index < MODEL_SERVOS; ++index) {
		servo_settings_s *servo = &model->servo[index];
		servo->source = index < TEMPLATE_SERVOS ? template_servos[template_id][order][index] : (uint8_t)FN_NONE;
#if MODEL_TYPES_MORE
		servo->points = (servo->source == T && !(model->throttle_flags & THROTTLE_CENTERED)) || servo->source == S ? 2U : 3U;
#else
		servo->points = (servo->source == T && category != CATEGORY_SURFACE) || servo->source == S ? 2U : 3U;
#endif
		servo->point[0] = -100;
		servo->point[1] = -50;
		servo->point[3] = 50;
		servo->point[4] = 100;
	}
}
