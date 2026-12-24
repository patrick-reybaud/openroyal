/*
 * OpenRoyal - état et logique du firmware complet : voir app.h.
 */
#include <stddef.h>
#include <string.h>
#include "app.h"
#include "../src/trace.h"

/* Diagnostic (voir ../src/trace.h) : avec HF_CHECK_OFF=1, l'émission part sans attendre ENTER, ce qui permet de
 * reproduire un défaut de mise en route sans personne devant la radio. À 0 dans un firmware normal. */
#ifndef HF_CHECK_OFF
#define HF_CHECK_OFF 0
#endif
#include "platform.h"
#include "store.h"
#include "devices.h"

/* Les enregistrements sont écrits tels quels en flash, et tools/demo_models.c les fabrique sur PC : la disposition
 * doit être la même avec les deux compilateurs. Une taille qui change ici, c'est aussi un format d'enregistrement
 * qui change : les réglages et modèles déjà dans une radio ne se reliront plus. */
_Static_assert(sizeof(model_s) == 294U && offsetof(model_s, servo) == 155U && offsetof(model_s, timer_alarm) == 284U,
               "disposition de model_s");
_Static_assert(sizeof(settings_s) == SETTINGS_SIZE_MIN + (BATTERY_FILTER ? 2U : 0U)
               && offsetof(settings_s, calibration) == 28U && offsetof(settings_s, list) == 64U
               && offsetof(settings_s, list) + sizeof(((settings_s *)0)->list) == SETTINGS_SIZE_MIN,
               "disposition de settings_s");
_Static_assert(sizeof(model_extra_s) == 16U && sizeof(mixer_definition_s) == 18U, "disposition des enregistrements");

settings_s settings;
model_s model;
model_extra_s model_extra;
app_state_s app;
mixer_definition_s mixer_edit;

const uint16_t crsf_rates[4] = {50U, 100U, 150U, 250U};

static const mixer_definition_s *definitions;
static crsf_parser_s parser;
static uint16_t link_time, module_time, second_timer, last_control;
static uint8_t seconds, battery_seconds, lq_seconds;
static bool timer_started[TIMER_COUNT], timer_switch[TIMER_COUNT];
static uint8_t beep_left, beep_ticks;
static bool save_pending;
static uint8_t command_frame[CRSF_COMMAND_MAX], command_length, model_id_sent = 0xffU;
static uint16_t hf_start;
static bool hf_ready;      /* le module a eu le temps de démarrer : les trames partent */
#define HF_BOOT_MS 300U    /* de la mise sous tension du module à la première trame */
static uint16_t beep_hertz;

/* ------------------------------------------------------------------ mixages libres (table globale) */

const mixer_definition_s *mixer_definitions(void)
{
	return definitions;
}

static void definitions_refresh(void)
{
	definitions = store_find(RECORD_MIXERS, 0, NULL);
	if (!definitions)
		definitions = mixer_factory_definitions;
}

void mixer_edit_load(const uint8_t index)
{
	store_flush(); /* un enregistrement en cours lit peut-être encore la copie de travail */
	definitions_refresh();
	mixer_edit = definitions[index];
}

void mixer_edit_save(const uint8_t index)
{
	/* La table est réécrite en trois morceaux : avant, la définition modifiée, après. app_idle() fera pointer
	 * `definitions` sur la nouvelle table une fois l'enregistrement terminé. */
	const uint16_t size = sizeof(mixer_definition_s);
	const store_part_s parts[3] = {
		{definitions, (uint16_t)(index * size)},
		{&mixer_edit, size},
		{definitions + index + 1U, (uint16_t)((MIXER_DEFINITIONS - 1U - index) * size)},
	};
	if (!store_save_parts(RECORD_MIXERS, 0, parts))
		app.store_error = true;
}

/* ------------------------------------------------------------------ sons */

void sound_beeps(const uint8_t count, const uint16_t hertz, const uint8_t category)
{
	if (category > settings.sound)
		return;
	beep_left = count;
	beep_hertz = hertz;
	beep_ticks = 0;
}

/*
 * Clic d'un cran de molette : à peine un « tic », sans couper un bip en cours. Trois impulsions de 40 µs espacées
 * d'une milliseconde, soit environ cinquante fois moins d'énergie que l'ancien clic (700 Hz carré pendant 12 ms).
 * Le volume se règle par CLICK_PULSE_US : plus étroit = plus faible.
 */
#define CLICK_HERTZ    1000U
#define CLICK_MS       3U
#define CLICK_PULSE_US 40U

void sound_click(void)
{
	if (settings.sound >= SOUND_ALL && !beep_left)
		buzzer_pulse(CLICK_HERTZ, CLICK_MS, CLICK_PULSE_US);
}

static void sound_run(void)
{
	if (!beep_left)
		return;
	if (beep_ticks == 0)
		buzzer_tone(beep_hertz, 60U);
	if (++beep_ticks >= 13U) { /* 60 ms de son, 70 ms de silence */
		beep_ticks = 0;
		--beep_left;
	}
}

/* ------------------------------------------------------------------ modèles */

bool model_exists(const uint8_t memory)
{
	return store_find(RECORD_MODEL, memory, NULL) != NULL;
}

const char *model_name(const uint8_t memory)
{
	if (memory == settings.model)
		return model.name;
	const model_s *const stored = store_find(RECORD_MODEL, memory, NULL);
	return stored ? stored->name : NULL;
}

static void model_started(void)
{
	mix_reset(&app.mix);
	/* Sans émission, pas de contrôle des gaz : aucun moteur ne peut répondre */
	app.inputs.throttle_hold = (settings.flags & SET_THROTTLE_CHECK) != 0 && !app.hf_blocked;
	app.timer[TIMER_WINDOW] = app.timer[TIMER_INTERVAL] = 0;
	app.timer[TIMER_SUM] = model.timer_sum;
	memset(timer_started, 0, sizeof timer_started);
	memset(timer_switch, 0, sizeof timer_switch);
	app.model_dirty = false;
	if (model.assignment >= ASSIGNMENT_LISTS)
		model.assignment = 0;
	if (model.stick_mode < 1U || model.stick_mode > 4U)
		model.stick_mode = 1U;
}

static void extra_default(void)
{
	memset(&model_extra, 0, sizeof model_extra);
	model_extra.digi[0].menu = model_extra.digi[1].menu = DIGI_NONE;
}

static bool model_load(const uint8_t memory)
{
	uint16_t length;
	const uint8_t *const stored = store_find(RECORD_MODEL, memory, &length);
	if (!stored || length < sizeof model)
		return false;
	memcpy(&model, stored, sizeof model);
	if (length == sizeof model + sizeof model_extra)
		memcpy(&model_extra, stored + sizeof model, sizeof model_extra);
	else
		extra_default();
	return true;
}

static bool save_model(void)
{
	const store_part_s parts[3] = {{&model, sizeof model}, {&model_extra, sizeof model_extra}, {&model, 0}};
	model.timer_sum = app.timer[TIMER_SUM];
	return store_save_parts(RECORD_MODEL, settings.model, parts);
}

void app_save(void)
{
	save_pending = true;
}

void app_idle(void)
{
	/* Durée du tour de boucle, à partir du deuxième passage : le premier compterait tout le démarrage */
	static uint16_t last_pass;
	static bool measuring;
	const uint16_t pass = (uint16_t)(tick_ms() - last_pass);
	last_pass = (uint16_t)(last_pass + pass);
	if (measuring && pass > app.loop_ms && pass < 1000U)
		app.loop_ms = pass > 255U ? 255U : (uint8_t)pass;
	measuring = true;
	watchdog_kick();
	store_task();
	if (store_busy())
		return;
	if (store_failed())
		app.store_error = true;
	definitions_refresh();
	if (save_pending) {
		/* Un enregistrement à la fois ; l'indicateur de modification retombe dès le lancement, et une retouche
		 * faite pendant l'écriture le relève : elle sera enregistrée à son tour. */
		if (app.model_dirty) {
			app.model_dirty = false;
			if (!save_model())
				app.store_error = true;
		} else if (app.settings_dirty) {
			app.settings_dirty = false;
			if (!store_save(RECORD_SETTINGS, 0, &settings, sizeof settings))
				app.store_error = true;
		} else
			save_pending = false;
		return;
	}
	if (!app.hf_on)
		(void)store_collect(); /* HF coupée : un segment au rebut effacé par tour, sans gêner personne */
}

/* Enregistrement immédiat de tout ce qui a changé : changement de modèle, arrêt */
static void save_now(void)
{
	save_pending = true;
	do {
		app_idle();
	} while (save_pending || store_busy());
}

void model_select(const uint8_t memory)
{
	if (memory == settings.model || !model_exists(memory))
		return;
	app.model_dirty = true; /* trims et chronomètre somme du modèle quitté (EX-104) */
	save_now();
	if (!model_load(memory))
		return;
	settings.model = memory;
	app.settings_dirty = true;
	model_started();
}

bool model_create(const uint8_t memory, const uint8_t template_id, const uint8_t order, const uint8_t stick_mode,
                  const uint8_t list)
{
	static const char prefix[] = "Modele ";
	char name[MODEL_NAME_LENGTH + 1U];
	if (memory >= STORE_MODELS || model_exists(memory))
		return false;
	if (settings.model < STORE_MODELS) {
		app.model_dirty = true;
		save_now();
	}
	memcpy(name, prefix, sizeof prefix);
	name[7] = (char)('0' + (memory + 1U) / 10U);
	name[8] = (char)('0' + (memory + 1U) % 10U);
	name[9] = '\0';
	model_from_template(&model, (template_id_e)template_id, (servo_order_e)order, name);
	model.stick_mode = stick_mode;
	model.assignment = list;
	settings.model = memory;
	app.settings_dirty = true;
	extra_default();
	model_started();
	app.model_dirty = true;
	save_now();
	return model_exists(memory);
}

bool model_copy(const uint8_t from, const uint8_t to)
{
	if (from == to || to >= STORE_MODELS || to == settings.model)
		return false;
	if (from == settings.model) {
		app.model_dirty = true;
		save_now();
	}
	uint16_t length;
	const void *const source = store_find(RECORD_MODEL, from, &length);
	if (!source || !store_save(RECORD_MODEL, to, source, length))
		return false;
	store_flush();
	return model_exists(to);
}

void model_erase(const uint8_t memory)
{
	if (memory != settings.model) /* le modèle en service ne s'efface pas */
		store_remove(RECORD_MODEL, memory);
}

/* ------------------------------------------------------------------ démarrage */

void app_first_start(void)
{
	memset(&settings, 0, sizeof settings);
	memset(settings.owner, ' ', sizeof settings.owner);
	settings.contrast = 0x0fU;
	settings.sound = SOUND_ALL;
	/* Pas de confirmation avant d'émettre : comme l'original avec un module 2,4 GHz, la radio émet dès la fin de
	 * l'écran de démarrage. Le HF-Check reste une option (menu Liaison), et la touche Setup tenue à la mise en
	 * marche démarre sans émettre (boot.c). */
	settings.flags = SET_THROTTLE_CHECK;
	settings.battery_alarm = 70U;
	settings.crsf_rate = 1U;
	settings.lq_alarm = 50U;
	calibration_default(&settings.calibration);
	for (uint8_t index = 0; index < ASSIGNMENT_LISTS; ++index)
		assignment_default(&settings.list[index], index);
	app.settings_dirty = true;
	settings.model = 0xffU; /* aucun : model_create enregistre le premier */
	definitions_refresh();
	model_create(0, TEMPLATE_BASIC, ORDER_MPX, 1U, 0);
}

void app_init(void)
{
	uint16_t length;
	const void *const stored = store_find(RECORD_SETTINGS, 0, &length);
	memset(&app, 0, sizeof app);
	app.telemetry.lq_min = 0xffU; /* aucune liaison encore */
	definitions_refresh();
	if (!stored || length < SETTINGS_SIZE_MIN || length > sizeof settings) {
		app_first_start();
		app.factory_settings = true;
	} else {
		/* Réglages d'une version antérieure : ce qu'ils n'ont pas prend zéro, sa valeur d'usine */
		memset((uint8_t *)&settings + SETTINGS_SIZE_MIN, 0, sizeof settings - SETTINGS_SIZE_MIN);
		memcpy(&settings, stored, length);
		if (!model_load(settings.model)) {
			app.model_replaced = true;
			/* Mémoire courante illisible (EX-07) : on prend la première valide, sinon un modèle neuf */
			uint8_t memory = 0;
			while (memory < STORE_MODELS && !model_load(memory))
				++memory;
			if (memory < STORE_MODELS)
				settings.model = memory;
			else {
				settings.model = 0xffU;
				model_create(0, TEMPLATE_BASIC, ORDER_MPX, 1U, 0);
			}
			app.settings_dirty = true;
		}
	}
	inputs_use_calibration(&settings.calibration);
#if BATTERY_FILTER
	battery_calibrate(settings.battery_gain);
#endif
	inputs_init();
	model_started();
	app.hf_wait = (settings.flags & SET_HF_CHECK) != 0;
#if HF_CHECK_OFF
	app.hf_wait = false; /* diagnostic : l'émission part sans attendre ENTER */
#endif
	app.starting = true;
	last_control = second_timer = tick_ms();
}

void app_started(const bool silent)
{
	app.starting = false;
	if (silent) {
		app.hf_blocked = true;
		app.hf_wait = false; /* plus rien à confirmer : il n'y aura pas d'émission */
		app.inputs.throttle_hold = false;
	}
}

void app_resume(void)
{
	/* Le modèle est peut-être en vol : pas de HF-Check ni de contrôle des gaz, émission immédiate (EX-03) */
	app.restarted = true;
	app.starting = false;
	app.hf_wait = false;
	app.inputs.throttle_hold = false;
}

void hf_confirm(void)
{
	app.hf_wait = false;
}

void link_bind(void)
{
	if (app.hf_on)
		command_length = crsf_build_bind(command_frame);
}

void throttle_release(void)
{
	app.inputs.throttle_hold = false;
}

/* ------------------------------------------------------------------ trims (notice § 12) */

bool throttle_centered(void)
{
	return (model.throttle_flags & THROTTLE_CENTERED) != 0;
}

/* Le trim suit l'attribution : la croix placée sous un manche règle la fonction que ce manche pilote */
int8_t *trim_of_organ(const uint8_t organ)
{
	const assignment_s *const list = &settings.list[model.assignment];
	for (uint8_t function = FN_AILERON; function <= FN_THROTTLE; ++function)
		if ((list->control[function] & CTRL_MASK) == organ)
			return function == FN_THROTTLE ? &model.throttle_trim
			                               : &model.phase[app.mix.phase].trim[function - FN_AILERON];
	return NULL;
}

static void trims_run(void)
{
	uint8_t axis;
	bool reset;
	const int8_t direction = inputs_trim(model.stick_mode, &axis, &reset);
	if (!direction || app.organ_test)
		return;
	int8_t *const trim = trim_of_organ((uint8_t)(CTRL_STICK_AILERON + axis));
	if (!trim || (model.throttle_flags & MODEL_TRIMS_LOCKED)) {
		sound_beeps(1U, 500U, SOUND_TRIM); /* pas de fonction trimmable sous ce manche, ou trims neutralisés */
		return;
	}
	if (reset)
		*trim = 0;
	else if (*trim + direction > TRIM_STEPS || *trim + direction < -TRIM_STEPS) {
		sound_beeps(1U, 800U, SOUND_TRIM); /* butée */
		return;
	} else
		*trim = (int8_t)(*trim + direction);
	app.model_dirty = true;
	if (*trim == 0)
		sound_beeps(2U, 3000U, SOUND_TRIM); /* neutre */
	else
		sound_beeps(1U, 2000U, SOUND_TRIM);
}

/* ------------------------------------------------------------------ chronomètres (notice § 18) */

static void timer_alarm(const uint8_t index)
{
	const uint16_t alarm = model.timer_alarm[index];
	if (!alarm || app.timer[index] > alarm)
		return;
	const uint16_t left = (uint16_t)(alarm - app.timer[index]);
	if (left == 0)
		sound_beeps(5U, 2500U, SOUND_TIMERS);
	else if (left == 60U || left == 30U || left <= 5U)
		sound_beeps((uint8_t)(index + 1U), 1500U, SOUND_TIMERS); /* préalarme propre à chaque chronomètre */
}

static void timers_second(void)
{
	const assignment_s *const list = &settings.list[model.assignment];
	bool on[TIMER_COUNT];
	for (uint8_t index = 0; index < TIMER_COUNT; ++index)
		on[index] = inputs_logic(list, (logic_switch_e)(LSW_TIMER_WINDOW + index), model.stick_mode);

	/* Fenêtre : part au premier basculement et ne s'arrête pas avant l'alarme */
	if (on[TIMER_WINDOW])
		timer_started[TIMER_WINDOW] = true;
	app.timer_running[TIMER_WINDOW] = timer_started[TIMER_WINDOW]
		&& (on[TIMER_WINDOW] || app.timer[TIMER_WINDOW] < model.timer_alarm[TIMER_WINDOW]);
	/* Somme : compte tant que l'interrupteur est actif */
	app.timer_running[TIMER_SUM] = on[TIMER_SUM];
	/* Intervalle : repart de zéro à chaque déclenchement */
	if (on[TIMER_INTERVAL] && !timer_switch[TIMER_INTERVAL]) {
		app.timer[TIMER_INTERVAL] = 0;
		timer_started[TIMER_INTERVAL] = true;
	}
	app.timer_running[TIMER_INTERVAL] = timer_started[TIMER_INTERVAL]
		&& (!model.timer_alarm[TIMER_INTERVAL] || app.timer[TIMER_INTERVAL] < model.timer_alarm[TIMER_INTERVAL]);

	for (uint8_t index = 0; index < TIMER_COUNT; ++index) {
		timer_switch[index] = on[index];
		if (app.timer_running[index] && app.timer[index] < 59999U) {
			++app.timer[index];
			timer_alarm(index);
		}
	}
}

void timers_reset(void)
{
	memset(app.timer, 0, sizeof app.timer);
	memset(timer_started, 0, sizeof timer_started);
	app.model_dirty = true;
}

/* ------------------------------------------------------------------ liaison CRSF */

static void link_receive(void)
{
	uint8_t byte;
	while (hf_uart_read(&byte)) {
		if (!crsf_parse_byte(&parser, byte))
			continue;
		/* Le module parle : s'il s'était tu (redémarrage après un changement de phrase de liaison, sortie du
		 * WiFi), tout ce qu'on savait de lui est à refaire, et il attend de nouveau son numéro de modèle pour
		 * émettre */
		module_time = tick_ms();
		if (!app.module_up) {
			app.module_up = true;
			model_id_sent = 0xffU;
#if DEVICES_ENABLED
			devices_reset();
#endif
		}
		if (crsf_decode_link_stats(parser.frame, &app.link)) {
			/* Un module ExpressLRS envoie ses statistiques même sans récepteur, avec une qualité nulle : la
			 * liaison n'est établie que si le récepteur répond */
			if (app.link.uplink_quality) {
				link_time = tick_ms();
				app.link_up = true;
				telemetry_link(&app.telemetry, app.link.uplink_quality, app.link.uplink_rssi_1);
			} else
				app.link_up = false;
		} else if (crsf_decode_battery(parser.frame, &app.battery))
			app.battery_valid = true;
		else if (!telemetry_decode(parser.frame, &app.telemetry)) {
#if DEVICES_ENABLED
			devices_frame(parser.frame); /* description d'un appareil, paramètre, état du module */
#endif
		}
	}
	app.crc_errors = parser.crc_errors;
	if (app.link_up && (uint16_t)(tick_ms() - link_time) > 1000U)
		app.link_up = false; /* EX-86 */
	if (app.module_up && (uint16_t)(tick_ms() - module_time) > 1500U)
		app.module_up = app.link_up = false;
}

/* Après la trame des voies, dans le même envoi : une commande, ou une trame du dialogue avec les appareils. Les voies
 * ne cèdent ainsi jamais leur tour, et le module lit les deux trames l'une derrière l'autre. */
#if DEVICES_ENABLED
#define LINK_EXTRA_MAX DEV_FRAME
#else
#define LINK_EXTRA_MAX CRSF_COMMAND_MAX
#endif

static void link_send(void)
{
	uint16_t channels[CRSF_CHANNELS];
	/* La trame part par interruption, après le retour de cette fonction (hf_uart_send) : elle doit lui survivre.
	 * Dans une variable locale, ses octets partaient d'une pile déjà réutilisée, et le module ne recevait que des
	 * trames fausses (trouvé le 23/12/2026 en faisant tourner l'image complète dans le simulateur). */
	static uint8_t frame[CRSF_CHANNELS_FRAME + LINK_EXTRA_MAX];
	uint8_t length = CRSF_CHANNELS_FRAME;
	if (hf_uart_busy())
		return;
	/* Rien n'est émis pendant que le module démarre : il n'écoute pas encore, et la ligne reste au repos pendant
	 * la montée de son alimentation */
	if (!hf_ready) {
		if ((uint16_t)(tick_ms() - hf_start) < HF_BOOT_MS)
			return;
		hf_ready = true;
	}
	for (uint8_t channel = 0; channel < CRSF_CHANNELS; ++channel)
		channels[channel] = crsf_from_command(app.output[channel]);
	crsf_build_channels(frame, channels);
	/* Numéro de modèle : annoncé au module une demi-seconde après la mise en route de la HF, puis à chaque
	 * changement de mémoire et à chaque retour du module (link_receive). Un module ExpressLRS l'attend pour
	 * commencer à émettre, garde ses réglages (cadence, puissance, télémétrie) par numéro de modèle, et le
	 * récepteur ne répond que si son propre numéro concorde (« model match »). */
	if (!command_length && model_id_sent != settings.model && (uint16_t)(tick_ms() - hf_start) >= 500U) {
		command_length = crsf_build_model_id(command_frame, settings.model);
		model_id_sent = settings.model;
	}
	if (command_length) {
		memcpy(frame + length, command_frame, command_length);
		length = (uint8_t)(length + command_length);
		command_length = 0;
	}
#if DEVICES_ENABLED
	else
		length = (uint8_t)(length + devices_poll(frame + length, tick_ms()));
#endif
	hf_uart_send(frame, length);
}

/* ------------------------------------------------------------------ passes */

static void second_run(void)
{
	timers_second();
	if (++seconds >= 60U) {
		seconds = 0;
		++settings.minutes;
		if (app.hf_on) {
			++model.operating_minutes; /* temps du modèle : compté en émission seulement */
			app.model_dirty = true;
		}
	}
	/* Alarme accu : sous le seuil pendant 5 s, puis rappel toutes les 10 s */
	if (battery_centivolts() < (uint16_t)(settings.battery_alarm * 10U)) {
		if (++battery_seconds >= 5U) {
			app.battery_low = true;
			if (battery_seconds % 10U == 5U)
				sound_beeps(3U, 1000U, SOUND_BATTERY);
		}
	} else {
		battery_seconds = 0;
		app.battery_low = false;
	}
	/* Alarme de liaison : qualité sous le seuil ou télémétrie perdue, une fois la liaison établie */
	if (app.hf_on && settings.lq_alarm && lq_seconds != 0xffU
	    && (!app.link_up || app.link.uplink_quality < settings.lq_alarm)) {
		if (++lq_seconds >= 2U) {
			sound_beeps(2U, 3500U, SOUND_BATTERY);
			lq_seconds = 0;
		}
	} else if (app.link_up)
		lq_seconds = 0;
}

void app_control(void)
{
	const uint16_t now = tick_ms();
	const uint16_t elapsed = (uint16_t)(now - last_control);
	last_control = now;

	watchdog_kick();
	inputs_sample();
	inputs_to_mixer(&model, &settings.list[model.assignment], &app.inputs);
	if (app.inputs.throttle_hold) {
		/* Contrôle des gaz (F-002) : levé quand la commande est au ralenti, ou au neutre pour des gaz centrés */
		const int16_t throttle = app.inputs.control[FN_THROTTLE];
		if (throttle_centered() ? (throttle > -100 && throttle < 100) : throttle <= -1000)
			app.inputs.throttle_hold = false;
	}
	mix_run(&app.mix, &model, definitions, &app.inputs, elapsed, app.output);

	if (app.servo_test) {
		/* Test de servos : aller-retour sur toute la course ; les servos de gaz gardent leur valeur */
		const uint32_t period = (uint32_t)app.servo_test * 2000U;
		const uint32_t phase = ((uint32_t)now % period) * 4096U / period;
		const int16_t wave = (int16_t)(phase < 2048U ? (int16_t)phase - 1024 : 3072 - (int16_t)phase);
		for (uint8_t servo = 0; servo < MODEL_SERVOS; ++servo)
			if (model.servo[servo].source != FN_NONE && model.servo[servo].source != FN_THROTTLE)
				app.output[servo] = mix_servo_curve(&model.servo[servo], wave);
	}

	const bool hf = !app.hf_wait && !app.starting && !app.hf_blocked;
	if (hf && !app.hf_on) {
		trace(TRACE_HF_INIT);
		hf_uart_init();
		hf_enable(true);
		trace(TRACE_HF_POWER);
		hf_start = now;
		hf_ready = false;
		model_id_sent = 0xffU;
		lq_seconds = 0xffU; /* pas d'alarme avant la première liaison */
		app.module_up = false;
#if DEVICES_ENABLED
		devices_reset(); /* le module démarre : rien n'est encore connu de lui */
#endif
	}
	app.hf_on = hf;
	if (app.hf_on) {
		link_receive();
		if (app.link_up && lq_seconds == 0xffU)
			lq_seconds = 0;
		link_send();
		trace(TRACE_HF_SENT);
	}
	const uint16_t spent = (uint16_t)(tick_ms() - now);
	if (spent > app.control_ms)
		app.control_ms = spent > 255U ? 255U : (uint8_t)spent;
	watchdog_kick();
}

/*
 * LED d'état (EX-51) : un rythme par état, pour savoir sans lire l'écran si la radio émet et si le modèle répond.
 *   HF coupée                         fixe
 *   émission, aucun récepteur         clignotement régulier, une demi-seconde allumée, une demi-seconde éteinte
 *   liaison établie, tout va bien     un éclat bref (64 ms) toutes les deux secondes
 *   liaison établie, une alarme       clignotement rapide, quatre par seconde : qualité de liaison sous le seuil
 *                                     d'alarme, ou accu de la radio faible
 * En émission, la LED est éteinte tant qu'un des bits de l'horloge retenus par le masque est à 1. Toutes les durées
 * sont des puissances de deux : le retour à zéro de l'horloge (65,5 s) tombe sur une fin de période, sans à-coup.
 * MSP430F149 : pas de rythme d'alarme, la flash est pleine ; les trois autres sont les mêmes.
 */
#define LED_ALARM_RHYTHM MCU_F2618

enum { LED_SEARCHING, LED_LINKED, LED_ALARM };
static const uint16_t led_masks[] = {
	[LED_SEARCHING] = 0x0200U, /* 512 ms allumée, 512 ms éteinte */
	[LED_LINKED] = 0x07c0U,    /* 64 ms allumée toutes les 2048 ms */
#if LED_ALARM_RHYTHM
	[LED_ALARM] = 0x0080U,     /* 128 ms allumée, 128 ms éteinte */
#endif
};

static void led_run(void)
{
	uint8_t rhythm = app.link_up ? LED_LINKED : LED_SEARCHING;
#if LED_ALARM_RHYTHM
	/* Seuil à 0 : pas d'alarme de liaison */
	if (rhythm == LED_LINKED && (app.battery_low || app.link.uplink_quality < settings.lq_alarm))
		rhythm = LED_ALARM;
#endif
	/* Deux appels plutôt qu'une expression : dix octets de moins sur le MSP430F149, qui n'en a pas d'autres */
	if (app.hf_on && (tick_ms() & led_masks[rhythm]))
		led_set(false);
	else
		led_set(true);
}

void app_run(void)
{
	inputs_scan();
	trims_run();
	sound_run();
	if ((uint16_t)(tick_ms() - second_timer) >= 1000U) {
		second_timer = (uint16_t)(second_timer + 1000U);
		second_run();
	}
	led_run();
}

void app_shutdown(void)
{
	hf_enable(false);
	app.model_dirty = true;
	app.settings_dirty = true;
	save_now();
	while (store_collect())
		continue; /* tous les segments au rebut redeviennent vierges pour la prochaine séance */
	lcd_off();
	power_shutdown();
}
