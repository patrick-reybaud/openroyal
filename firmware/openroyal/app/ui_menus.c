/*
 * OpenRoyal - tables des menus. Organisation reprise de la ROYALpro (notice § 14 à 19) : Setup, Commande, Mixage,
 * Servo, Timer, Mémoire. Textes et structure des tables propres au projet.
 */
#include <stddef.h>
#include "ui.h"
#include "app.h"
#include "store.h"

#define M(field)  ((uint8_t)offsetof(model_s, field))
#define P(field)  ((uint8_t)offsetof(phase_settings_s, field))
#define SV(field) ((uint8_t)offsetof(servo_settings_s, field))
#define S(field)  ((uint8_t)offsetof(settings_s, field))
#define W(field)  ((uint8_t)offsetof(ui_work_s, field))
#define COUNT(table) ((uint8_t)(sizeof(table) / sizeof(table)[0]))

/* ------------------------------------------------------------------ listes de textes */

enum { L_ONOFF, L_SOUND, L_RATE, L_FUNCTION, L_PART_TYPE, L_PART_SWITCH, L_PHASE, L_TEMPLATE, L_ORDER, L_DIFFERENTIAL,
       L_TRIM_STEP, L_TRIM_MODE, L_LIST };

static const char *const list_onoff[] = {"OFF", "ON"};
static const char *const list_sound[] = {"Accu", "+Trim", "+Chronos", "Tout"};
static const char *const list_rate[] = {"50 Hz", "100 Hz", "150 Hz", "250 Hz"};
const char *const function_names[] = {"---", "Aileron", "Profond.", "Direct.", "Gaz", "Spoiler", "Flap", "Train",
                                      "Crochet", "Frein", "Gyro", "Mélange", "AUX1", "AUX2"};
static const char *const list_part_type[] = {"Sym", "Sym+ofs", "Sym+pm", "Asym", "1 côté", "1c+ofs", "1c+pm", "1c+crb"};
static const char *const list_part_switch[] = {"ON", "Mx1", "Mx2", "Mx3", "OFF", "Mx1N", "Mx2N", "Mx3N"};
const char *const phase_names[] = {"NORMAL", "START1", "START2", "THERM.1", "THERM.2", "SPEED1", "SPEED2", "TRANSL.",
                                   "ATTER.", "AUTOROT", "STATION", "3D", "ACRO"};
#if MODEL_TYPES_MORE
static const char *const list_template[] = {"AVION", "ACRO", "HOTLINER", "DELTA", "PLANEUR", "4-VOLETS",
                                            "EMPEN-V", "LANCE-MAIN", "MULTI", "VOITURE", "BATEAU", "PELLETEUSE",
                                            "VOILIER", "BAT.COURSE"};
#else
static const char *const list_template[] = {"BASIC", "ACRO", "HOTLINER", "DELTA", "PLANEUR", "4-VOLETS",
                                            "EMPEN-V", "LANCE-MAIN", "MULTI", "VOITURE", "BATEAU", "CHAR"};
#endif
static const char *const list_order[] = {"AERT", "AETR", "TAER"}; /* ordres MULTIPLEX, Futaba, JR de la notice */
static const char *const list_differential[] = {"OFF", "ON", "+Spoiler"};
static const char *const list_trim_step[] = {"0.5%", "1.5%", "2.5%", "3.5%"};
static const char *const list_trim_mode[] = {"Tout", "Demi"};
static const char *const list_list[] = {"MOTEUR", "PLANEUR", "MULTI", "SURFACE", "LIBRE"};
const char *const logic_names[] = {"D/R aileron", "D/R profond.", "D/R direct.", "Combi-Switch", "Coupure gaz", "Mix 1", "Mix 2",
                                   "Mix 3", "Phase 4", "Phases 1-3", "Chrono fenêtre", "Chrono somme", "Chrono interv.",
                                   "Écolage"};

const char *const *const text_lists[] = {
	list_onoff, list_sound, list_rate, function_names, list_part_type, list_part_switch, phase_names, list_template,
	list_order, list_differential, list_trim_step, list_trim_mode, list_list,
};

/* ------------------------------------------------------------------ menus */

enum {
	MN_TRANSMITTER = MENU_ROOTS, MN_DEFINITIONS, MN_DEFINITION, MN_DEFINITION_PART, MN_ASSIGNMENT, MN_ASSIGN_CONTROLS,
	MN_ASSIGN_SWITCHES, MN_USER, MN_LINK,
	MN_AXIS, MN_THROTTLE, MN_SPOILER, MN_FLAP, MN_GEAR,
	MN_MIXERS, MN_MIXER, MN_MIXER_PARTS, MN_MIXER_PART,
	MN_SERVOS, MN_SERVO, MN_SERVO_SOURCES,
	MN_SELECT, MN_COPY, MN_ERASE, MN_PHASES, MN_PHASE_NAMES, MN_PROPERTIES, MN_NEW,
	MN_PHRASE /* les nouveaux menus s'ajoutent à la fin : un digi-adjusteur attribué garde le numéro de son menu */
};

#define LINK(label, menu)         {label, IT_LINK, B_NONE, 0, menu, -1, 0, 0}
#define LINK_AT(label, menu, ctx) {label, IT_LINK, B_NONE, 0, menu, ctx, 0, 0}
#define LINK_FN(label, menu, fn)   {label, IT_LINK, B_NONE, 0, menu, -1, 0, fn} /* masqué si la fonction n'a pas d'organe */
#define LABEL(label)              {label, IT_LABEL, B_NONE, 0, 0, 0, 0, 0}
#define ONOFF(label, base, offset, mask) {label, IT_ENUM, base, offset, L_ONOFF, 0, 1, mask}
#define PERCENT(label, base, offset)     {label, IT_S8, base, offset, U_PERCENT, -100, 100, 0}

/* --- Setup --- */
static const item_s setup_items[] = {
	LINK("Émetteur", MN_TRANSMITTER),
	LINK("Déf. mixages", MN_DEFINITIONS),
	LINK("Attribution", MN_ASSIGNMENT),
	LINK("Liaison", MN_LINK),
	LINK("Utilisateur", MN_USER),
};
static const item_s transmitter_items[] = {
	{"Sons", IT_ENUM, B_SET, S(sound), L_SOUND, 0, 3, 0},
	ONOFF("Gaz-Check", B_SET, S(flags), SET_THROTTLE_CHECK),
	{"Alarme accu", IT_U8, B_SET, S(battery_alarm), U_DECIVOLT, 60, 80, 0},
#if BATTERY_FILTER
	/* Étalonnage de la mesure : ENTER, amener la tension affichée à celle d'un voltmètre, ENTER ; REV/CLR : usine */
	{"Tension accu", IT_BATTERY, B_SET, S(battery_gain), 0, 0, 0, 0},
#endif
	{"Contraste", IT_U8, B_SET, S(contrast), U_NONE, CONTRAST_MIN, CONTRAST_MAX, 0},
	{"Étalonnage", IT_PAGE, B_NONE, 0, PAGE_CALIBRATION, 0, 0, 0},
#if UI_TEST_PAGE
	{"Test organes", IT_PAGE, B_NONE, 0, PAGE_TEST, 0, 0, 0},
#endif
	{"Mesures", IT_PAGE, B_NONE, 0, PAGE_RAW, 0, 0, 0},
	{"Compteur", IT_INFO, B_NONE, 0, INFO_HOURS, 0, 0, 0},
	{"Version", IT_INFO, B_NONE, 0, INFO_VERSION, 0, 0, 0},
};
static const item_s definitions_items[] = {LINK("", MN_DEFINITION)};
static const item_s definition_items[] = {
	{"Nom", IT_NAME, B_DEF, 0, 0, 0, MIXER_NAME_LENGTH, 0},
	LINK_AT("Part 1", MN_DEFINITION_PART, 0),
	LINK_AT("Part 2", MN_DEFINITION_PART, 1),
	LINK_AT("Part 3", MN_DEFINITION_PART, 2),
	LINK_AT("Part 4", MN_DEFINITION_PART, 3),
	LINK_AT("Part 5", MN_DEFINITION_PART, 4),
};
static const item_s definition_part_items[] = {
	{"Source", IT_PARTSRC, B_DEFPART, 0, 0, 0, 0, 0},
	{"Interrupt.", IT_ENUM, B_DEFPART, 1, L_PART_SWITCH, 0, 7, 0xe0},
	{"Mode", IT_ENUM, B_DEFPART, 1, L_PART_TYPE, 0, 7, PART_TYPE_MASK},
	ONOFF("2 sens", B_DEFPART, 1, PART_ALTERNATE),
};
static const item_s assignment_items[] = {
	{"Liste", IT_ENUM, B_SET, S(edited_list), L_LIST, 0, ASSIGNMENT_LISTS - 1, 0},
	LINK("Commandes", MN_ASSIGN_CONTROLS),
	LINK("Interrupteurs", MN_ASSIGN_SWITCHES),
	{"Valeurs d'usine", IT_ACTION, B_NONE, 0, ACT_DEFAULT_LIST, 1, 0, 0},
};
static const item_s assign_control_items[] = {
	{"", IT_CONTROL, B_LIST_A, (uint8_t)(offsetof(assignment_s, control) + 1U), 0, 0, 0, 0}};
static const item_s assign_switch_items[] = {{"", IT_CONTROL, B_LIST_A, (uint8_t)offsetof(assignment_s, logic), 0, 0, 0, 0}};
static const item_s user_items[] = {
	{"Nom", IT_NAME, B_SET, S(owner), 0, 0, MODEL_NAME_LENGTH, 0},
	{"Saisir le code", IT_CODE, B_UI, W(code), 0, 0, 4, 0},
	{"Code PIN", IT_CODE, B_UI, W(code), 1, 0, 4, 0},
};
static const item_s link_items[] = {
	ONOFF("HF-Check", B_SET, S(flags), SET_HF_CHECK),
	{"Cadence", IT_ENUM, B_SET, S(crsf_rate), L_RATE, 0, 3, 0},
	{"Alarme LQ", IT_U8, B_SET, S(lq_alarm), U_PERCENT, 0, 100, 0},
#if UI_DEVICES
	/* Réglages que le module et le récepteur décrivent eux-mêmes (ui_devices.c), puissance d'émission comprise */
	{"Appareils", IT_PAGE, B_NONE, 0, PAGE_DEVICES, 0, 0, 0},
	LINK("Phrase liaison", MN_PHRASE),
#endif
	{"Appairage", IT_ACTION, B_NONE, 0, ACT_BIND, 1, 0, 0},
	{"RAZ capteurs", IT_ACTION, B_NONE, 0, ACT_RESET_SENSORS, 0, 0, 0},
};
#if UI_DEVICES
/* Phrase de liaison ExpressLRS saisie sur la radio : le module en tire son identifiant, comme à sa programmation */
static const item_s phrase_items[] = {
	{"", IT_NAME, B_UI, W(phrase), 1, 0, UI_PHRASE_LENGTH, 0},
	{"Vers le module", IT_ACTION, B_NONE, 0, ACT_PHRASE_MODULE, 1, 0, 0},
	{"Vers le récepteur", IT_ACTION, B_NONE, 0, ACT_PHRASE_RECEIVER, 1, 0, 0},
};
#endif

/* --- Commande --- */
static const item_s control_items[] = {
	LINK_AT("Aileron", MN_AXIS, 0),
	LINK_AT("Profondeur", MN_AXIS, 1),
	LINK_AT("Direction", MN_AXIS, 2),
	LINK_FN("Gaz", MN_THROTTLE, FN_THROTTLE),
	LINK_FN("Spoiler", MN_SPOILER, FN_SPOILER),
	LINK_FN("Flap", MN_FLAP, FN_FLAP),
	LINK_FN("Train", MN_GEAR, FN_GEAR),
};
static const item_s axis_items[] = { /* a = 0 ailerons, 1 profondeur, 2 direction */
	{"Trim", IT_S8, B_PHASE_A, P(trim), U_NONE, -TRIM_STEPS, TRIM_STEPS, 0},
	{"Pas", IT_ENUM, B_MODEL_A, M(trim_step), L_TRIM_STEP, 0, 3, 0},
	{"D/R", IT_U8, B_MODEL_A, M(dual_rate), U_PERCENT, 10, 100, 0},
	{"Course", IT_U8, B_PHASE_A, P(travel), U_PERCENT, 0, 100, 0},
	PERCENT("Expo", B_PHASE_A, P(expo)),
};
static const item_s throttle_items[] = {
	{"Trim", IT_S8, B_MODEL, M(throttle_trim), U_NONE, -TRIM_STEPS, TRIM_STEPS, 0},
	{"Pas", IT_ENUM, B_MODEL, (uint8_t)(M(trim_step) + TRIM_AXIS_THROTTLE), L_TRIM_STEP, 0, 3, 0},
	{"Mode trim", IT_ENUM, B_MODEL, M(throttle_flags), L_TRIM_MODE, 0, 1, THROTTLE_TRIM_HALF},
	PERCENT("Expo", B_MODEL, M(throttle_expo)),
	{"Tempo", IT_U8, B_MODEL, (uint8_t)(M(slow) + SLOW_THROTTLE), U_TENTHS_S, 0, 60, 0},
	ONOFF("Neutre central", B_MODEL, M(throttle_flags), THROTTLE_CENTERED),
};
static const item_s spoiler_items[] = {
	{"Tempo", IT_U8, B_MODEL, (uint8_t)(M(slow) + SLOW_SPOILER), U_TENTHS_S, 0, 60, 0},
	{"Valeur fixe", IT_S8, B_PHASE, P(fixed_spoiler), U_PERCENT, FIXED_VALUE_OFF, 100, 0},
};
static const item_s flap_items[] = {
	{"Tempo", IT_U8, B_MODEL, (uint8_t)(M(slow) + SLOW_FLAP), U_TENTHS_S, 0, 60, 0},
	{"Valeur fixe", IT_S8, B_PHASE, P(fixed_flap), U_PERCENT, FIXED_VALUE_OFF, 100, 0},
};
static const item_s gear_items[] = {{"Tempo", IT_U8, B_MODEL, (uint8_t)(M(slow) + SLOW_GEAR), U_TENTHS_S, 0, 60, 0}};

/* --- Mixage --- */
static const item_s mixer_items[] = {
	{"Combi-Switch", IT_S8, B_PHASE, P(combi), U_DOUBLE, -100, 100, 0},
	{"Diff. mode", IT_ENUM, B_MODEL, M(differential_mode), L_DIFFERENTIAL, 0, 2, 0},
	PERCENT("Différentiel", B_PHASE, P(differential)),
	LABEL("Mix. de commande"),
	{"Source", IT_ENUM, B_MODEL, M(control_mix_source), L_FUNCTION, 0, FN_COUNT - 1, 0},
	{"Cible", IT_ENUM, B_MODEL, M(control_mix_target), L_FUNCTION, 0, FN_COUNT - 1, 0},
	PERCENT("Course", B_PHASE, P(control_mix)),
	{"Interrupt.", IT_ENUM, B_MODEL, M(control_mix_switch), L_PART_SWITCH, 0, 7, 0},
	LINK("Mixages libres", MN_MIXERS),
};
static const item_s mixers_items[] = {LINK("", MN_MIXER)};
static const item_s model_mixer_items[] = {
	{"Définition", IT_U8, B_MIXER, 0, U_NONE, 0, MIXER_DEFINITIONS - 1, 0},
	LINK("Parts", MN_MIXER_PARTS),
};
static const item_s mixer_parts_items[] = {LINK("", MN_MIXER_PART)};
/* Les deux valeurs d'une part ; leur sens dépend du mode de la part (model.h, part_type_e) */
static const item_s mixer_part_items[] = {
	PERCENT("Valeur A", B_MIXVAL, 0),
	PERCENT("Valeur B", B_MIXVAL, 1),
};

/* --- Servo --- */
static const item_s servo_items[] = {
	LINK("Réglage", MN_SERVOS),
	LINK("Attribution", MN_SERVO_SOURCES),
	{"Moniteur", IT_PAGE, B_NONE, 0, PAGE_MONITOR, 0, 0, 0},
	{"Test", IT_U8, B_NONE, 0, U_SECONDS, 0, 10, 0},
};
static const item_s servos_items[] = {LINK("", MN_SERVO)};
static const item_s servo_curve_items[] = {
	{"Points", IT_U8, B_SERVO, SV(points), U_POINTS, 2, 5, 0},
	PERCENT("Trim", B_SERVO, SV(trim)),
	{"P1", IT_S8, B_SERVO, SV(point), U_PERCENT, -110, 110, 0},
	{"P2", IT_S8, B_SERVO, (uint8_t)(SV(point) + 1U), U_PERCENT, -110, 110, 0},
	{"P3", IT_S8, B_SERVO, (uint8_t)(SV(point) + 2U), U_PERCENT, -110, 110, 0},
	{"P4", IT_S8, B_SERVO, (uint8_t)(SV(point) + 3U), U_PERCENT, -110, 110, 0},
	{"P5", IT_S8, B_SERVO, (uint8_t)(SV(point) + 4U), U_PERCENT, -110, 110, 0},
};
static const item_s servo_source_items[] = {{"", IT_SOURCE, B_SERVO, SV(source), 0, 0, 0, 0}};

/* --- Timer --- */
static const item_s timer_items[] = {
	{"Temps modèle", IT_INFO, B_NONE, 0, INFO_MODEL_TIME, 0, 0, 0},
	LABEL("Alarmes"),
	{"Fenêtre", IT_TIME, B_TIMER_A, TIMER_WINDOW, 0, 0, 0, 0},
	{"Somme", IT_TIME, B_TIMER_A, TIMER_SUM, 0, 0, 0, 0},
	{"Intervalle", IT_TIME, B_TIMER_A, TIMER_INTERVAL, 0, 0, 0, 0},
	{"Remise à zéro", IT_ACTION, B_NONE, 0, ACT_TIMERS_RESET, 0, 0, 0},
};

/* --- Mémoire --- */
static const item_s memory_items[] = {
	LINK("Sélection", MN_SELECT),
	LINK("Copier vers", MN_COPY),
	LINK("Effacer", MN_ERASE),
	LINK("Phases de vol", MN_PHASES),
	LINK("Propriétés", MN_PROPERTIES),
	LINK("Nouveau modèle", MN_NEW),
};
static const item_s select_items[] = {{"", IT_ACTION, B_NONE, 0, ACT_SELECT, 0, 0, 0}};
static const item_s copy_items[] = {{"", IT_ACTION, B_NONE, 0, ACT_COPY, 0, 0, 0}};
static const item_s erase_items[] = {{"", IT_ACTION, B_NONE, 0, ACT_ERASE, 1, 0, 0}};
static const item_s phases_items[] = {
	LINK("Noms", MN_PHASE_NAMES),
	ONOFF("Verrou 1", B_MODEL, M(phase_locked), 0x01),
	ONOFF("Verrou 2", B_MODEL, M(phase_locked), 0x02),
	ONOFF("Verrou 3", B_MODEL, M(phase_locked), 0x04),
	ONOFF("Verrou 4", B_MODEL, M(phase_locked), 0x08),
	{"Passage", IT_U8, B_MODEL, M(phase_fade), U_SECONDS, 0, 4, 0},
};
static const item_s phase_name_items[] = {{"", IT_ENUM, B_MODEL_A, M(phase_name), L_PHASE, 0, 12, 0}};
static const item_s properties_items[] = {
	{"Nom", IT_NAME, B_MODEL, M(name), 0, 0, MODEL_NAME_LENGTH, 0},
	{"Mode", IT_U8, B_MODEL, M(stick_mode), U_NONE, 1, 4, 0},
	{"Attrib.", IT_ENUM, B_MODEL, M(assignment), L_LIST, 0, ASSIGNMENT_LISTS - 1, 0},
	ONOFF("Trims bloqués", B_MODEL, M(throttle_flags), MODEL_TRIMS_LOCKED),
	{"Mémoire", IT_INFO, B_NONE, 0, INFO_MEMORY, 0, 0, 0},
	{"Libres", IT_INFO, B_NONE, 0, INFO_FREE, 0, 0, 0},
};
static const item_s new_items[] = {
	{"Type", IT_ENUM, B_UI, W(new_template), L_TEMPLATE, 0, TEMPLATE_COUNT - 1, 0},
	{"Voies", IT_ENUM, B_UI, W(new_order), L_ORDER, 0, ORDER_COUNT - 1, 0},
	{"Mode", IT_U8, B_UI, W(new_mode), U_NONE, 1, 4, 0},
	{"Attrib", IT_ENUM, B_UI, W(new_list), L_LIST, 0, ASSIGNMENT_LISTS - 1, 0}, /* sans point : place du dessin */
	{"Créer", IT_ACTION, B_NONE, 0, ACT_CREATE, 1, 0, 0},
};

#define PLAIN(title, table)                 {title, table, COUNT(table), 0, LBL_NONE, 0}
#define FLAGS(title, table, flags)          {title, table, COUNT(table), 0, LBL_NONE, flags}
#define REPEAT(title, table, count, labels) {title, table, 1, count, labels, 0}

const menu_s menus[] = {
	[MENU_SETUP] = PLAIN("Setup", setup_items),
	[MENU_CONTROL] = PLAIN("Commande", control_items),
	[MENU_MIXER] = PLAIN("Mixage", mixer_items),
	[MENU_SERVO] = PLAIN("Servo", servo_items),
	[MENU_TIMER] = PLAIN("Timer", timer_items),
	[MENU_MEMORY] = PLAIN("Mémoire", memory_items),
	[MN_TRANSMITTER] = PLAIN("Émetteur", transmitter_items),
	[MN_DEFINITIONS] = REPEAT("Déf. mixages", definitions_items, MIXER_DEFINITIONS, LBL_DEFINITION),
	[MN_DEFINITION] = FLAGS("Définition", definition_items, M_DEFINITION | M_INDEX_TITLE),
	[MN_DEFINITION_PART] = PLAIN("Part", definition_part_items),
	[MN_ASSIGNMENT] = PLAIN("Attribution", assignment_items),
	[MN_ASSIGN_CONTROLS] = REPEAT("Commandes", assign_control_items, FN_COUNT - 1, LBL_FUNCTION),
	[MN_ASSIGN_SWITCHES] = REPEAT("Interrupteurs", assign_switch_items, LSW_COUNT, LBL_LOGIC),
	[MN_USER] = PLAIN("Utilisateur", user_items),
	[MN_LINK] = PLAIN("Liaison", link_items),
	[MN_AXIS] = FLAGS("Axe", axis_items, M_GRAPH_EXPO | M_INDEX_TITLE),
	[MN_THROTTLE] = PLAIN("Gaz", throttle_items),
	[MN_SPOILER] = PLAIN("Spoiler", spoiler_items),
	[MN_FLAP] = PLAIN("Flap", flap_items),
	[MN_GEAR] = PLAIN("Train", gear_items),
	[MN_MIXERS] = REPEAT("Mixages libres", mixers_items, MODEL_MIXERS, LBL_MIXER),
	[MN_MIXER] = FLAGS("Mixage", model_mixer_items, M_INDEX_TITLE),
	[MN_MIXER_PARTS] = REPEAT("Parts", mixer_parts_items, MIXER_PARTS, LBL_PART),
	[MN_MIXER_PART] = PLAIN("Part", mixer_part_items),
	[MN_SERVOS] = REPEAT("Réglage", servos_items, MODEL_SERVOS, LBL_SERVO),
	[MN_SERVO] = FLAGS("Servo", servo_curve_items, M_GRAPH_SERVO | M_INDEX_TITLE),
	[MN_SERVO_SOURCES] = REPEAT("Attribution", servo_source_items, MODEL_SERVOS, LBL_SERVO),
	[MN_SELECT] = REPEAT("Sélection", select_items, STORE_MODELS, LBL_MODEL),
	[MN_COPY] = REPEAT("Copier vers", copy_items, STORE_MODELS, LBL_MODEL),
	[MN_ERASE] = REPEAT("Effacer", erase_items, STORE_MODELS, LBL_MODEL),
	[MN_PHASES] = PLAIN("Phases de vol", phases_items),
	[MN_PHASE_NAMES] = REPEAT("Noms", phase_name_items, FLIGHT_PHASES, LBL_PHASE),
	[MN_PROPERTIES] = PLAIN("Propriétés", properties_items),
	[MN_NEW] = FLAGS("Nouveau modèle", new_items, M_PICTURE),
#if UI_DEVICES
	[MN_PHRASE] = PLAIN("Phrase de liaison", phrase_items),
#endif
};

const uint8_t menu_count = COUNT(menus);
