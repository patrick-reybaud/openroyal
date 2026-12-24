/* Tests sur PC de la chaîne de commande : make test */
#include <stdio.h>
#include <string.h>
#include "mixer.h"

static int failures;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			printf("ECHEC ligne %d : %s\n", __LINE__, #condition); \
			++failures; \
		} \
	} while (0)

/* Égalité à une unité près (arrondis) */
#define NEAR(value, expected) ((value) - (expected) <= 1 && (expected) - (value) <= 1)

static model_s model;
static mix_state_s state;
static mix_inputs_s inputs;
static int16_t out[MODEL_SERVOS];

static void neutral_inputs(void)
{
	memset(&inputs, 0, sizeof inputs);
	inputs.control[FN_THROTTLE] = -CMD_FULL; /* ralenti */
	inputs.control[FN_SPOILER] = -CMD_FULL;  /* rentrés */
	inputs.phase = 1;                        /* NORMAL */
}

static void load(template_id_e template_id, servo_order_e order)
{
	model_from_template(&model, template_id, order, "TEST");
	mix_reset(&state);
	neutral_inputs();
}

static void run(uint16_t elapsed_ms)
{
	mix_run(&state, &model, mixer_factory_definitions, &inputs, elapsed_ms, out);
}

static void test_primitives(void)
{
	CHECK(mix_expo(0, 50) == 0 && mix_expo(0, -50) == 0);
	CHECK(mix_expo(1024, 70) == 1024 && mix_expo(-1024, -70) == -1024);
	CHECK(mix_expo(512, 0) == 512);
	CHECK(mix_expo(512, -100) == 128);  /* cube : 0,5³ = 0,125 */
	CHECK(mix_expo(512, 100) == 896);   /* 1 - 0,5³ */
	CHECK(mix_expo(-512, -100) == -128);
	CHECK(mix_expo(512, -50) == 320);   /* à mi-chemin entre 512 et 128 */

	CHECK(mix_trim(20, 1) == 307);      /* 20 crans de 1,5 % = 30 % */
	CHECK(mix_trim(-20, 0) == -102);    /* 20 crans de 0,5 % = 10 % */
	CHECK(mix_trim(0, 3) == 0);

	CHECK(mix_part(PART_SYMMETRIC, 1024, 0, 80) == 819);
	CHECK(mix_part(PART_SYMMETRIC, -1024, 0, 80) == -819);
	CHECK(mix_part(PART_SYMMETRIC_OFFSET, 0, 25, 80) == 256);
	CHECK(mix_part(PART_SYMMETRIC_DEAD, 512, 50, 100) == 0);
	CHECK(mix_part(PART_SYMMETRIC_DEAD, 1024, 50, 100) == 1024);
	CHECK(mix_part(PART_SYMMETRIC_DEAD, -768, 50, 100) == -512);
	CHECK(mix_part(PART_ASYMMETRIC, 1024, 100, 50) == 1024);
	CHECK(mix_part(PART_ASYMMETRIC, -1024, 100, 50) == -512);
	CHECK(mix_part(PART_ONE_SIDED, -1024, 0, 60) == 0);    /* au repos : aucune part */
	CHECK(mix_part(PART_ONE_SIDED, 1024, 0, 60) == 614);
	CHECK(mix_part(PART_ONE_SIDED_OFFSET, -1024, -50, 100) == -512);
	CHECK(mix_part(PART_ONE_SIDED_OFFSET, 1024, -50, 100) == 1024);
	CHECK(mix_part(PART_ONE_SIDED_DEAD, 0, 50, 100) == 0); /* mi-course = point mort */
	CHECK(mix_part(PART_ONE_SIDED_DEAD, 1024, 50, -20) == -205);
	CHECK(mix_part(PART_ONE_SIDED_CURVE, -1024, 10, 40) == 0);
	CHECK(mix_part(PART_ONE_SIDED_CURVE, 0, 10, 40) == 102);
	CHECK(mix_part(PART_ONE_SIDED_CURVE, 1024, 10, 40) == 410);

	servo_settings_s servo = { FN_AILERON, 3, 0, { -100, -50, 0, 50, 100 } };
	CHECK(mix_servo_curve(&servo, 1024) == 1024 && mix_servo_curve(&servo, -1024) == -1024);
	CHECK(mix_servo_curve(&servo, 300) == 300);
	CHECK(mix_servo_curve(&servo, 2000) == 1024); /* la course réglée n'est jamais dépassée */
	servo.point[0] = 100;
	servo.point[4] = -80; /* inversé, course réduite d'un côté */
	CHECK(mix_servo_curve(&servo, -1024) == 1024 && mix_servo_curve(&servo, 1024) == -819);
	CHECK(mix_servo_curve(&servo, 512) == -410);
	servo.points = 2; /* le point milieu est ignoré */
	servo.point[2] = 50;
	CHECK(NEAR(mix_servo_curve(&servo, 0), 102));
	servo = (servo_settings_s){ FN_AILERON, 5, 0, { -100, -80, 0, 20, 100 } };
	CHECK(mix_servo_curve(&servo, -512) == -819 && mix_servo_curve(&servo, 512) == 205);
	CHECK(mix_servo_curve(&servo, 768) == 614); /* à mi-chemin entre P4 et P5 */
	servo.trim = 10;
	CHECK(mix_servo_curve(&servo, 0) == 102);
}

static void test_basic(void)
{
	load(TEMPLATE_BASIC, ORDER_MPX); /* ailerons, PROFOND+, direction, gaz, ailerons, aérofreins × 2 */
	run(10);
	CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0 && out[4] == 0);
	CHECK(out[3] == -1024 && out[5] == -1024 && out[6] == -1024);
	CHECK(out[7] == 0 && out[15] == 0); /* sorties non attribuées : neutre */

	inputs.control[FN_AILERON] = 1024;
	inputs.control[FN_ELEVATOR] = -512;
	inputs.control[FN_RUDDER] = 256;
	inputs.control[FN_THROTTLE] = 0;
	run(10);
	CHECK(out[0] == 1024 && out[4] == 1024);
	CHECK(out[1] == -512 && out[2] == 256 && out[3] == 0);

	/* Ordre Futaba : gaz en 3, direction en 4 */
	load(TEMPLATE_BASIC, ORDER_FUTABA);
	inputs.control[FN_RUDDER] = 256;
	run(10);
	CHECK(out[2] == -1024 && out[3] == 256);
}

static void test_controls(void)
{
	load(TEMPLATE_BASIC, ORDER_MPX);
	phase_settings_s *normal = &model.phase[1];

	/* Course et dual-rate */
	normal->travel[0] = 80;
	model.dual_rate[0] = 50;
	inputs.control[FN_AILERON] = 1024;
	run(10);
	CHECK(out[0] == 819);
	inputs.switches = MIX_SWITCH_DR_AILERON;
	run(10);
	CHECK(NEAR(out[0], 410));
	inputs.switches = MIX_SWITCH_DR_ELEVATOR; /* l'interrupteur d'un autre axe est sans effet */
	run(10);
	CHECK(out[0] == 819);

	/* Trim centré : plein effet au neutre, aucun en butée */
	load(TEMPLATE_BASIC, ORDER_MPX);
	model.phase[1].trim[1] = 20;
	run(10);
	CHECK(out[1] == 307);
	inputs.control[FN_ELEVATOR] = 1024;
	run(10);
	CHECK(out[1] == 1024);
	inputs.control[FN_ELEVATOR] = -1024;
	run(10);
	CHECK(out[1] == -1024);

	/* Trim de ralenti, modes tout et demi */
	load(TEMPLATE_BASIC, ORDER_MPX);
	model.throttle_trim = 10; /* 15 % */
	run(10);
	CHECK(NEAR(out[3], -1024 + 154));
	inputs.control[FN_THROTTLE] = 0;
	run(10);
	CHECK(NEAR(out[3], 77)); /* mode « tout » : encore la moitié du trim à mi-gaz */
	model.throttle_flags = THROTTLE_TRIM_HALF;
	run(10);
	CHECK(out[3] == 0);
	inputs.control[FN_THROTTLE] = 1024;
	run(10);
	CHECK(out[3] == 1024);

	/* Coupure des gaz et contrôle des gaz */
	inputs.switches = MIX_SWITCH_THROTTLE_CUT;
	run(10);
	CHECK(out[3] == -1024);
	inputs.switches = 0;
	inputs.throttle_hold = true;
	run(10);
	CHECK(out[3] == -1024);
}

static void test_slow(void)
{
	load(TEMPLATE_BASIC, ORDER_MPX);
	model.slow[SLOW_THROTTLE] = 20; /* 2 s pour toute la course, à la mise des gaz seulement */
	model.slow[SLOW_SPOILER] = 10;
	run(10);
	inputs.control[FN_THROTTLE] = 1024;
	inputs.control[FN_SPOILER] = 1024;
	for (int i = 0; i < 100; ++i) /* 1 s */
		run(10);
	CHECK(NEAR(out[3], 0));
	CHECK(out[5] == 1024); /* aérofreins : 1 s, arrivés */
	for (int i = 0; i < 100; ++i)
		run(10);
	CHECK(out[3] == 1024);
	inputs.control[FN_THROTTLE] = -1024; /* réduction immédiate */
	inputs.control[FN_SPOILER] = -1024;
	run(10);
	CHECK(out[3] == -1024);
	CHECK(out[5] < 1024 && out[5] > 900); /* les aérofreins rentrent progressivement */

	/* Après une coupure, les gaz repartent du ralenti même si le manche est resté en haut */
	inputs.control[FN_THROTTLE] = 1024;
	for (int i = 0; i < 300; ++i)
		run(10);
	CHECK(out[3] == 1024);
	inputs.switches = MIX_SWITCH_THROTTLE_CUT;
	run(10);
	inputs.switches = 0;
	run(10);
	CHECK(out[3] < -1000);
}

static void test_free_mixers(void)
{
	/* ACRO : deux servos AILERON+ (sorties 1 et 5), sens alterné */
	load(TEMPLATE_ACRO, ORDER_MPX);
	inputs.control[FN_AILERON] = 512;
	run(10);
	CHECK(out[0] == 512 && out[4] == -512);

	/* Différentiel : le débattement est réduit d'un seul côté, sur un servo puis sur l'autre */
	model.phase[1].differential = 50;
	run(10);
	CHECK(out[0] == 512 && out[4] == -256);
	inputs.control[FN_AILERON] = -512;
	run(10);
	CHECK(out[0] == -256 && out[4] == 512);
	model.phase[1].differential = -50;
	run(10);
	CHECK(out[0] == -512 && out[4] == 256);
	model.differential_mode = DIFFERENTIAL_OFF;
	run(10);
	CHECK(out[0] == -512 && out[4] == 512);

	/* Ailerons relevés par les aérofreins (part « d'un seul côté avec offset »), dans le même sens */
	load(TEMPLATE_GLIDER, ORDER_MPX);
	model.mixer[1].value[1][0] = 0;  /* position au repos */
	model.mixer[1].value[1][1] = 60; /* position aérofreins sortis */
	run(10);
	CHECK(out[0] == 0 && out[4] == 0);
	inputs.control[FN_SPOILER] = 1024;
	run(10);
	CHECK(out[0] == 614 && out[4] == 614);

	/* Mode +SPOILER : le différentiel s'efface aérofreins sortis */
	model.mixer[1].value[1][1] = 0;
	model.phase[1].differential = 50;
	model.differential_mode = DIFFERENTIAL_SPOILER;
	inputs.control[FN_AILERON] = 512;
	run(10);
	CHECK(out[4] == -512);
	inputs.control[FN_SPOILER] = -1024;
	run(10);
	CHECK(out[4] == -256);

	/* Compensation à la profondeur : aérofreins (courbe à deux points) et gaz sans trim (avec point mort) */
	load(TEMPLATE_GLIDER, ORDER_MPX);
	model.mixer[0].value[1][0] = -5;  /* aérofreins à mi-course */
	model.mixer[0].value[1][1] = -20; /* aérofreins sortis */
	model.mixer[0].value[3][0] = 50;  /* la compensation des gaz commence à mi-gaz */
	model.mixer[0].value[3][1] = -10;
	inputs.control[FN_SPOILER] = 0;
	run(10);
	CHECK(out[1] == -51);
	inputs.control[FN_SPOILER] = 1024;
	run(10);
	CHECK(out[1] == -205);
	inputs.control[FN_SPOILER] = -1024;
	inputs.control[FN_THROTTLE] = 0;
	model.throttle_trim = 20; /* le trim de ralenti ne doit pas agir sur la compensation */
	run(10);
	CHECK(out[1] == 0);
	inputs.control[FN_THROTTLE] = 1024;
	run(10);
	CHECK(out[1] == -102);

	/* Snap-flap : part « Prof.-Tr » des ailerons, sur l'interrupteur de mixage 1 */
	load(TEMPLATE_ACRO, ORDER_MPX);
	model.mixer[1].value[3][0] = 20;
	model.mixer[1].value[3][1] = 20;
	model.phase[1].trim[1] = 20;
	inputs.control[FN_ELEVATOR] = 1024;
	run(10);
	CHECK(out[0] == 0 && out[4] == 0);
	inputs.switches = MIX_SWITCH_MIX1;
	run(10);
	CHECK(out[0] == 205 && out[4] == 205);
	inputs.control[FN_ELEVATOR] = 0; /* profondeur au neutre mais trimée : pas de part, elle est prise sans trim */
	run(10);
	CHECK(out[0] == 0 && out[1] == 307);

	/* DELTA : élevons, ailerons en sens alterné et profondeur dans le même sens */
	load(TEMPLATE_DELTA, ORDER_MPX);
	inputs.control[FN_AILERON] = 256;
	inputs.control[FN_ELEVATOR] = 512;
	run(10);
	CHECK(out[0] == 768 && out[4] == 256);

	/* 4 volets : les volets suivent les ailerons une fois la part réglée, en sens alterné */
	load(TEMPLATE_4FLAPS, ORDER_MPX);
	inputs.control[FN_AILERON] = 1024;
	run(10);
	CHECK(out[0] == 1024 && out[4] == -1024 && out[5] == 0 && out[6] == 0);
	model.mixer[2].value[2][0] = 50;
	model.mixer[2].value[2][1] = 30;
	run(10);
	CHECK(out[5] == 512 && out[6] == -307);
	inputs.control[FN_AILERON] = 0;
	inputs.control[FN_FLAP] = -512;
	run(10);
	CHECK(out[5] == -512 && out[6] == -512);
}

static void test_control_mixers(void)
{
	/* Combi-Switch : les ailerons entraînent la direction */
	load(TEMPLATE_BASIC, ORDER_MPX);
	model.phase[1].combi = 25; /* 50 % */
	inputs.control[FN_AILERON] = 1024;
	run(10);
	CHECK(out[2] == 0); /* interrupteur sur arrêt */
	inputs.switches = MIX_SWITCH_COMBI;
	run(10);
	CHECK(out[2] == 512 && out[0] == 1024);
	model.phase[1].combi = -25; /* la direction entraîne les ailerons */
	inputs.control[FN_AILERON] = 0;
	inputs.control[FN_RUDDER] = -1024;
	run(10);
	CHECK(out[0] == -512 && out[2] == -1024);

	/* Mixage de commande : aérofreins vers profondeur, puis vers les gaz sans passer outre la coupure */
	load(TEMPLATE_BASIC, ORDER_MPX);
	model.control_mix_source = FN_FLAP;
	model.control_mix_target = FN_ELEVATOR;
	model.phase[1].control_mix = -30;
	inputs.control[FN_FLAP] = 1024;
	run(10);
	CHECK(out[1] == -307);
	model.control_mix_switch = PART_MIX2;
	run(10);
	CHECK(out[1] == 0);
	model.control_mix_switch = PART_MIX2_INVERTED;
	run(10);
	CHECK(out[1] == -307);
	model.control_mix_target = FN_THROTTLE;
	model.phase[1].control_mix = 100;
	inputs.switches = MIX_SWITCH_THROTTLE_CUT;
	run(10);
	CHECK(out[3] == -1024);
}

static void test_phases(void)
{
	load(TEMPLATE_BASIC, ORDER_MPX);
	model.phase[0].travel[0] = 50; /* phase 1 (SPEED1) : débattement réduit, volets à une valeur fixe */
	model.phase[0].fixed_flap = -20;
	model.servo[7].source = FN_FLAP;
	model.servo[7].points = 3;
	inputs.control[FN_AILERON] = 1024;
	inputs.control[FN_FLAP] = 512;
	run(10);
	CHECK(state.phase == 1 && out[0] == 1024 && out[7] == 512);

	/* Phase verrouillée : refusée, la phase active est conservée */
	inputs.phase = 0;
	run(10);
	CHECK(state.phase == 1 && state.phase_refused && out[0] == 1024);

	/* Déverrouillée : passage progressif en 1 s */
	model.phase_locked &= (uint8_t)~1U;
	run(10);
	CHECK(state.phase == 0 && !state.phase_refused);
	CHECK(out[0] < 1024 && out[0] > 1000);
	for (int i = 0; i < 49; ++i)
		run(10);
	CHECK(out[0] > 740 && out[0] < 800); /* à mi-parcours */
	CHECK(out[7] > 130 && out[7] < 180);
	for (int i = 0; i < 60; ++i)
		run(10);
	CHECK(out[0] == 512 && out[7] == -205);

	/* Sans durée de passage : immédiat */
	model.phase_fade = 0;
	inputs.phase = 1;
	run(10);
	CHECK(out[0] == 1024 && out[7] == 512);
}

/* Modèles de base ajoutés par OpenRoyal : multirotor, voiture, engin à chenilles, empennage en V */
static void test_other_models(void)
{
	/* Multirotor, ordre A E T R : voies directes, gaz au ralenti, trims neutralisés à la création */
	load(TEMPLATE_MULTI, ORDER_FUTABA);
	CHECK(template_category(TEMPLATE_MULTI) == CATEGORY_MULTI && template_default_order(TEMPLATE_MULTI) == ORDER_FUTABA);
	CHECK(model.throttle_flags & MODEL_TRIMS_LOCKED);
	inputs.control[FN_AILERON] = 1024;
	inputs.control[FN_ELEVATOR] = -512;
	inputs.control[FN_RUDDER] = 256;
	inputs.control[FN_AUX1] = 1024;
	inputs.control[FN_AUX2] = -1024;
	run(10);
	CHECK(out[0] == 1024 && out[1] == -512 && out[2] == -1024 && out[3] == 256);
	CHECK(out[4] == 1024 && out[5] == -1024);
	inputs.control[FN_THROTTLE] = 0;
	run(10);
	CHECK(out[2] == 0);

	/* Voiture : gaz à neutre central, la coupure et le contrôle des gaz ramènent au neutre et non en arrière */
	load(TEMPLATE_CAR, ORDER_MPX);
	CHECK(model.throttle_flags & THROTTLE_CENTERED);
	inputs.control[FN_THROTTLE] = 0;
	inputs.control[FN_RUDDER] = 700;
	run(10);
	CHECK(out[0] == 700 && out[1] == 0);
	inputs.control[FN_THROTTLE] = -600; /* marche arrière */
	run(10);
	CHECK(out[1] == -600);
	inputs.control[FN_THROTTLE] = 900;
	inputs.throttle_hold = true;
	run(10);
	CHECK(out[1] == 0);
	inputs.throttle_hold = false;
	inputs.switches = MIX_SWITCH_THROTTLE_CUT;
	run(10);
	CHECK(out[1] == 0);
	inputs.switches = 0;
	run(10);
	CHECK(out[1] == 900);
	model.throttle_trim = 10; /* trim de neutre : plein effet au centre, nul en butée */
	inputs.control[FN_THROTTLE] = 0;
	run(10);
	CHECK(out[1] == mix_trim(10, model.trim_step[TRIM_AXIS_THROTTLE]));
	inputs.control[FN_THROTTLE] = 1024;
	run(10);
	CHECK(out[1] == 1024);

	/* Engin à chenilles : les deux moteurs suivent les gaz, la direction les écarte */
	load(TEMPLATE_TANK, ORDER_MPX);
	inputs.control[FN_THROTTLE] = 500;
	inputs.control[FN_RUDDER] = 0;
	run(10);
	CHECK(out[0] == 500 && out[1] == 500);
	inputs.control[FN_RUDDER] = 300;
	run(10);
	CHECK(out[0] + out[1] == 1000);
	CHECK(out[0] - out[1] == 600 || out[1] - out[0] == 600);
	inputs.control[FN_THROTTLE] = 0; /* sur place : les deux moteurs en sens opposés */
	run(10);
	CHECK(out[0] == -out[1] && (out[0] == 300 || out[0] == -300));

	/* Avion à empennage en V : profondeur dans le même sens, direction en sens opposés */
	load(TEMPLATE_VTAIL, ORDER_MPX);
	inputs.control[FN_ELEVATOR] = 400;
	run(10);
	CHECK(out[1] == out[2] && out[1] != 0);
	inputs.control[FN_ELEVATOR] = 0;
	inputs.control[FN_RUDDER] = 400;
	run(10);
	CHECK(out[1] == -out[2] && out[1] != 0);

#if MODEL_TYPES_MORE
	/* Pelleteuse : les chenilles restent sur les deux premières voies, puis tourelle et flèche sur les manches */
	load(TEMPLATE_TANK, ORDER_MPX);
	CHECK(model.servo[2].source == FN_AILERON && model.servo[3].source == FN_ELEVATOR);
	CHECK(model.servo[4].source == FN_AUX1 && model.servo[5].source == FN_AUX2);

	/* Voilier et bateau de course : pas de neutre central, toute la course du manche, ralenti ou voiles choquées en bas */
	for (unsigned type = TEMPLATE_SAILBOAT; type <= TEMPLATE_RACEBOAT; ++type) {
		load((template_id_e)type, ORDER_MPX);
		CHECK(template_category((uint8_t)type) == CATEGORY_SURFACE && !(model.throttle_flags & THROTTLE_CENTERED));
		CHECK(model.servo[0].source == FN_RUDDER && model.servo[1].source == FN_THROTTLE && model.servo[1].points == 2U);
		inputs.control[FN_THROTTLE] = -1024;
		inputs.control[FN_RUDDER] = 0;
		run(10);
		CHECK(out[1] == -1024 && out[0] == 0);
		inputs.control[FN_THROTTLE] = 1024;
		run(10);
		CHECK(out[1] == 1024);
	}
	load(TEMPLATE_BOAT, ORDER_MPX);
	CHECK(model.throttle_flags & THROTTLE_CENTERED && model.servo[1].points == 3U);
#endif

	/* Les modèles de base gardent leur rang : des mémoires enregistrées les portent */
	CHECK(TEMPLATE_BASIC == 0 && TEMPLATE_4FLAPS == 5 && TEMPLATE_TANK == 11);
	CHECK(TEMPLATE_COUNT == (MODEL_TYPES_MORE ? 14 : 12));
}

int main(void)
{
	test_primitives();
	test_basic();
	test_controls();
	test_slow();
	test_free_mixers();
	test_control_mixers();
	test_phases();
	test_other_models();
	printf(failures ? "%d test(s) en echec\n" : "tests chaine de commande : tous passent\n", failures);
	return failures != 0;
}
