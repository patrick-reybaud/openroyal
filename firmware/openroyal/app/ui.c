/*
 * OpenRoyal - moteur de l'interface : voir ui.h.
 *
 * Écran de menu : une barre de titre, puis sept lignes. La première ligne d'un menu est toujours « RETOUR ».
 * Flèches ou digi-adjusteur : déplacer le curseur, ou changer la valeur en cours de saisie. ENTER (ou appui sur un
 * digi-adjusteur) : entrer, saisir, valider. REV/CLR : inverser ou remettre à zéro la valeur ; hors saisie, remonter.
 * Une touche de menu ouvre son menu ; la même touche ramène à l'écran d'état.
 * Saisie d'un nom, d'une phrase ou d'un code sur le MSP430F2618 : les touches écrivent, comme sur un téléphone, au
 * lieu d'ouvrir leur menu (text_keys, plus bas).
 */
#include <stddef.h>
#include <string.h>
#include "ui.h"
#include "screen.h"
#include "boot.h"
#include "app.h"
#include "draw.h"
#include "font_ui.h"
#include "icons.h"
#include "platform.h"
#include "store.h"
#include "devices.h"
#include "ui_test.h"
#include "../src/gfx.h"

#define VISIBLE_ROWS 7U
#define MAX_DEPTH    5U
#define NO_CONTEXT   0xffU
#define VALUE_WIDTH  17U /* caractères */

typedef struct level {
	uint8_t menu, cursor, top, context;
} level_s;

static level_s stack[MAX_DEPTH + 1U]; /* le niveau 0 n'est pas utilisé : profondeur 0 = écran d'état */
static uint8_t depth;
static uint8_t status_screen;
static bool editing, confirming, assigning, in_page, format_prompt;
static bool digi_unlocked; /* écran d'état : les digi-adjusteurs règlent leur valeur au lieu de faire défiler */
static uint8_t edit_position, page_id, format_step;
static const item_s *edited_item; /* élément en cours de saisie */
static const char *message;
static uint8_t message_ticks;

/* Valeurs calculées pour tracer une courbe : une par colonne sur l'écran d'origine ; 24 reliées par des segments sur
 * l'écran Sharp (un point de courbe tous les 5 ou 6 points de l'écran) */
#define GRAPH_SIZE 47U /* unités de côté ; cadre de 49 */
#if LCD_LS027
#define GRAPH_POINTS 24U
#else
#define GRAPH_POINTS GRAPH_SIZE
#endif

/* Des tampons qui ne servent jamais en même temps partagent leur mémoire : on est soit dans la page d'étalonnage,
 * soit dans celle du test des organes, soit dans un menu (dont la courbe est recalculée à chaque image). */
static union {
	struct {
		calibration_s work;               /* étalonnage en cours : il n'entre dans les réglages qu'une fois complet */
		uint8_t seen[CALIBRATED_AXES];    /* par axe (ordre de inputs_axis) : SEEN(verdict, passes), voir plus bas */
#if UI_CALIBRATION_GUIDE
		uint16_t smooth[CALIBRATED_AXES]; /* relevé des neutres : quatre fois la mesure lissée (ordre de adc_input) */
#endif
	} calibration;
	int8_t graph[GRAPH_POINTS]; /* menu avec courbe : hauteurs de -64 à +64 */
#if UI_TEST_PAGE
	test_organs_s test; /* test des organes : ce qui a répondu depuis l'entrée dans la page (ui_test.h) */
#endif
} scratch;
#define calibration_work scratch.calibration.work
#define calibration_seen scratch.calibration.seen
#define calibration_smooth scratch.calibration.smooth
#define graph_heights    scratch.graph
#define organs           scratch.test

/* Page d'étalonnage : son étape (STEP_*, plus bas) ; passes pendant lesquelles un ENTER refusé reste expliqué */
static uint8_t page_step, page_note_ticks;

#if UI_DEVICES
ui_work_s ui_work = {0, 0, 1, 0, {'0', '0', '0', '0'}, "                    "};
#else
ui_work_s ui_work = {0, 0, 1, 0, {'0', '0', '0', '0'}};
#endif

/* ------------------------------------------------------------------ accès aux variables */

static void contexts(const uint8_t extra, uint8_t *const a, uint8_t *const b)
{
	uint8_t value[2] = {0, 0}, count = 0;
	for (uint8_t level = 1; level <= depth; ++level)
		if (stack[level].context != NO_CONTEXT && count < 2U)
			value[count++] = stack[level].context;
	if (extra != NO_CONTEXT && count < 2U)
		value[count] = extra;
	*a = value[0];
	*b = value[1];
}

static uint8_t *address_at(const item_s *const item, const uint8_t a, const uint8_t b)
{
	switch (item->base) {
	case B_MODEL:   return (uint8_t *)&model + item->offset;
	case B_MODEL_A: return (uint8_t *)&model + item->offset + a;
	case B_PHASE:   return (uint8_t *)&model.phase[app.mix.phase] + item->offset;
	case B_PHASE_A: return (uint8_t *)&model.phase[app.mix.phase] + item->offset + a;
	case B_SERVO:   return (uint8_t *)&model.servo[a] + item->offset;
	case B_MIXER:   return (uint8_t *)&model.mixer[a] + item->offset;
	case B_MIXVAL:  return (uint8_t *)&model.mixer[a].value[b][0] + item->offset;
	case B_DEF:     return (uint8_t *)&mixer_edit + item->offset;
	case B_DEFPART: return (uint8_t *)&mixer_edit.part[b] + item->offset;
	case B_SET:     return (uint8_t *)&settings + item->offset;
	case B_LIST_A:  return (uint8_t *)&settings.list[settings.edited_list] + item->offset + a;
	case B_TIMER_A: return (uint8_t *)&model.timer_alarm[item->offset];
	case B_UI:      return (uint8_t *)&ui_work + item->offset;
	default:        return (uint8_t *)&app.servo_test; /* B_NONE : seul le test de servos n'a pas de base */
	}
}

static uint8_t *address(const item_s *const item, const uint8_t extra)
{
	uint8_t a, b;
	contexts(extra, &a, &b);
	return address_at(item, a, b);
}

static void touched(const item_s *const item)
{
	if (item->base == B_UI && item->offset == offsetof(ui_work_s, new_template)) {
		/* Nouveau modèle : le type choisi propose sa liste d'attribution et son ordre de voies */
		ui_work.new_list = (uint8_t)template_category(ui_work.new_template);
		ui_work.new_order = (uint8_t)template_default_order(ui_work.new_template);
	}
	if (item->base == B_SET || item->base == B_LIST_A) {
		app.settings_dirty = true;
		lcd_contrast(settings.contrast);
	} else if (item->base >= B_MODEL && item->base <= B_MIXVAL)
		app.model_dirty = true;
	else if (item->base == B_TIMER_A)
		app.model_dirty = true;
}

static uint8_t mask_shift(uint8_t mask)
{
	uint8_t shift = 0;
	while (mask && !(mask & 1U)) {
		mask >>= 1;
		++shift;
	}
	return shift;
}

static int16_t value_get(const item_s *const item, const uint8_t *const where)
{
	if (item->type == IT_TIME) {
		uint16_t seconds;
		memcpy(&seconds, where, sizeof seconds);
		return (int16_t)seconds;
	}
	uint8_t raw = *where;
	if (item->mask)
		raw = (uint8_t)((raw & item->mask) >> mask_shift(item->mask));
	return item->type == IT_S8 ? (int8_t)raw : raw;
}

static void value_set(const item_s *const item, uint8_t *const where, const int16_t value)
{
	if (item->type == IT_TIME) {
		const uint16_t seconds = (uint16_t)value;
		memcpy(where, &seconds, sizeof seconds);
	} else if (item->mask)
		*where = (uint8_t)((*where & ~item->mask) | (((uint8_t)value << mask_shift(item->mask)) & item->mask));
	else
		*where = (uint8_t)value;
	touched(item);
}

/* ------------------------------------------------------------------ modification */

#if UI_DEVICES
static const char phrase_symbols[] =
	" abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.!@#$%&*+=?/,:;'()";
#else
#define phrase_symbols name_symbols
#endif
static const char name_symbols[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-+./";

static int16_t clamp(const int16_t value, const int16_t low, const int16_t high)
{
	return value < low ? low : value > high ? high : value;
}

static void value_change(const item_s *const item, uint8_t *const where, const int16_t delta)
{
	int16_t value = value_get(item, where);
	switch (item->type) {
	case IT_S8:
	case IT_U8:
		if (item->arg == U_POINTS) { /* 2, 3 ou 5 points */
			value = delta > 0 ? (value < 3 ? 3 : 5) : (value > 3 ? 3 : 2);
			break;
		}
		if (value == FIXED_VALUE_OFF && item->low == FIXED_VALUE_OFF)
			value = delta > 0 ? -100 : FIXED_VALUE_OFF; /* valeur fixe : OFF en dessous de -100 % */
		else if (item->low == FIXED_VALUE_OFF && value + delta < -100)
			value = FIXED_VALUE_OFF;
		else
			value = clamp((int16_t)(value + delta), item->low, item->high);
		break;
	case IT_ENUM:
		value = clamp((int16_t)(value + delta), 0, item->high);
		break;
	case IT_TIME:
		value = clamp((int16_t)(value + delta * 5), 0, 5995);
		break;
	case IT_SOURCE: {
		int16_t rank = value & SERVO_SOURCE_MIXER ? FN_COUNT + (value & 0x3f) : value;
		rank = clamp((int16_t)(rank + delta), 0, FN_COUNT + MODEL_MIXERS - 1);
		value = rank >= FN_COUNT ? (int16_t)(SERVO_SOURCE_MIXER | (rank - FN_COUNT)) : rank;
		break;
	}
	case IT_CONTROL:
		value = (value & CTRL_REVERSED) | clamp((int16_t)((value & CTRL_MASK) + delta), 0, CTRL_COUNT - 1);
		break;
	case IT_PARTSRC:
		value = (value & SOURCE_NO_TRIM) | clamp((int16_t)((value & SOURCE_FUNCTION) + delta), 0, FN_COUNT - 1);
		break;
#if BATTERY_FILTER
	case IT_BATTERY: {
		/* Un cran, un centième de volt : c'est le coefficient d'étalonnage qui change, la tension lue le suit */
		const uint16_t gain = battery_gain_for((int16_t)(battery_centivolts() + delta));
		memcpy(where, &gain, sizeof gain);
		battery_calibrate(gain);
		touched(item);
		return;
	}
#endif
	case IT_CODE:
	case IT_NAME: {
		/* Un texte d'argument non nul est une phrase de liaison : minuscules d'abord, et plus de signes */
		const char *const symbols = item->type == IT_CODE ? "0123456789" : item->arg ? phrase_symbols : name_symbols;
		char *const symbol = (char *)where + edit_position;
		const char *found = strchr(symbols, *symbol ? *symbol : symbols[0]);
		int16_t rank = (int16_t)((found ? found - symbols : 0) + delta);
		const int16_t count = (int16_t)strlen(symbols);
		rank = (int16_t)(((rank % count) + count) % count);
		*symbol = symbols[rank];
		touched(item);
		return;
	}
	default:
		return;
	}
	value_set(item, where, value);
}

/* REV/CLR pendant la saisie : inverser le signe ou une option, sinon revenir à la valeur basse */
static void value_clear(const item_s *const item, uint8_t *const where)
{
	const int16_t value = value_get(item, where);
	switch (item->type) {
	case IT_S8:
		value_set(item, where, value == FIXED_VALUE_OFF ? value : clamp((int16_t)-value, item->low, item->high));
		break;
	case IT_U8:
		if (item->arg != U_POINTS)
			value_set(item, where, item->low);
		break;
	case IT_ENUM:
	case IT_TIME:
		value_set(item, where, 0);
		break;
	case IT_CONTROL:
		value_set(item, where, value ^ CTRL_REVERSED);
		break;
	case IT_PARTSRC:
		value_set(item, where, value ^ SOURCE_NO_TRIM);
		break;
	case IT_SOURCE:
		value_set(item, where, FN_NONE);
		break;
	case IT_NAME:
		((char *)where)[edit_position] = ' ';
		touched(item);
		break;
#if BATTERY_FILTER
	case IT_BATTERY: /* retour au coefficient d'usine */
		memset(where, 0, sizeof settings.battery_gain);
		battery_calibrate(0);
		touched(item);
		break;
#endif
	default:
		break;
	}
}

/* ------------------------------------------------------------------ code PIN (notice § 14.6)
 * Avec un code défini, les menus restent consultables mais rien ne se modifie avant la saisie du code.
 * Les trims et le réglage en vol par digi-adjusteur restent libres. */

static bool pin_locked(void)
{
	return settings.pin != 0U && !app.unlocked;
}

static void code_entered(const uint8_t define)
{
	uint16_t code = 0;
	for (uint8_t digit = 0; digit < 4U; ++digit)
		code = (uint16_t)(code * 10U + (uint8_t)(ui_work.code[digit] - '0'));
	memcpy(ui_work.code, "0000", 4U);
	if (!define) {
		app.unlocked = settings.pin == (uint16_t)(code + 1U);
		ui_message(app.unlocked ? "Déverrouillé" : "Code faux");
	} else {
		settings.pin = code ? (uint16_t)(code + 1U) : 0U; /* 0000 : plus de code */
		app.unlocked = true;
		app.settings_dirty = true;
		ui_message(code ? "Code PIN défini" : "Code PIN supprimé");
	}
}

/* ------------------------------------------------------------------ mise en forme */

static void copy_fixed(char *out, const char *text, uint8_t length)
{
	while (length-- && *text)
		*out++ = *text++;
	*out = '\0';
}

static void two_digits(char *const out, const uint8_t value)
{
	out[0] = (char)('0' + value / 10U % 10U);
	out[1] = (char)('0' + value % 10U);
	out[2] = '\0';
}

static void format_time(char *const out, const uint16_t seconds)
{
	two_digits(out, (uint8_t)(seconds / 60U));
	out[2] = ':';
	two_digits(out + 3, (uint8_t)(seconds % 60U));
}

static void format_info(const uint8_t info, char *const out)
{
	uint8_t length;
	switch (info) {
	case INFO_MODEL_TIME:
		length = format_number(out, (int16_t)(model.operating_minutes / 60U), 0);
		out[length] = 'h';
		two_digits(out + length + 1U, (uint8_t)(model.operating_minutes % 60U));
		break;
	case INFO_HOURS:
		length = format_number(out, (int16_t)(settings.minutes / 60U), 0);
		out[length] = 'h';
		two_digits(out + length + 1U, (uint8_t)(settings.minutes % 60U));
		break;
	case INFO_MEMORY:
		two_digits(out, (uint8_t)(settings.model + 1U));
		break;
	case INFO_FREE: {
		uint8_t free = 0;
		for (uint8_t memory = 0; memory < STORE_MODELS; ++memory)
			if (!model_exists(memory))
				++free;
		two_digits(out, free);
		break;
	}
	default:
		strcpy(out, APP_VERSION);
		break;
	}
}

static void value_format(const item_s *const item, const uint8_t *const where, char *const out)
{
	static const char *const units[] = {"", "%", "s", "V", "%", "p", "s", ""};
	const int16_t value = item->type == IT_NAME || item->type == IT_INFO || item->type == IT_CODE ? 0
	                                                                                             : value_get(item, where);
	out[0] = '\0';
	switch (item->type) {
	case IT_S8:
	case IT_U8: {
		if (item->arg == U_NONE && item->base == B_MIXER) { /* rang d'une définition : son nom */
			copy_fixed(out, mixer_definitions()[value].name, MIXER_NAME_LENGTH);
			break;
		}
		if (value == FIXED_VALUE_OFF && item->low == FIXED_VALUE_OFF) {
			strcpy(out, "OFF");
			break;
		}
		const uint8_t decimals = item->arg == U_TENTHS_S || item->arg == U_DECIVOLT ? 1U : 0U;
		const int16_t shown = item->arg == U_DOUBLE ? (int16_t)(value * 2) : item->arg == U_ONE_BASED ? (int16_t)(value + 1) : value;
		strcpy(out + format_number(out, shown, decimals), units[item->arg]);
		break;
	}
	case IT_ENUM:
		strcpy(out, text_lists[item->arg][value]);
		break;
	case IT_NAME:
		copy_fixed(out, (const char *)where, (uint8_t)item->high);
		break;
	case IT_CODE:
		if (editing && item == edited_item)
			copy_fixed(out, ui_work.code, 4U);
		else
			strcpy(out, item->arg ? (settings.pin ? "défini" : "aucun") : (pin_locked() ? "verrouillé" : "libre"));
		break;
	case IT_TIME:
		format_time(out, (uint16_t)value);
		break;
	case IT_SOURCE:
		if (value & SERVO_SOURCE_MIXER)
			copy_fixed(out, mixer_definitions()[model.mixer[value & 0x3f].definition].name, MIXER_NAME_LENGTH);
		else
			strcpy(out, function_names[value]);
		break;
	case IT_CONTROL:
		copy_fixed(out, control_names[value & CTRL_MASK], 3U);
		if (value & CTRL_REVERSED)
			strcat(out, " inv");
		break;
	case IT_PARTSRC:
		strcpy(out, function_names[value & SOURCE_FUNCTION]);
		if (value & SOURCE_NO_TRIM)
			strcat(out, " -Tr");
		break;
	case IT_INFO:
		format_info(item->arg, out);
		break;
#if BATTERY_FILTER
	case IT_BATTERY:
		strcpy(out + format_number(out, (int16_t)battery_centivolts(), 2U), "V");
		break;
#endif
	case IT_LINK:
	case IT_PAGE:
		strcpy(out, ICON_LINK);
		break;
	default:
		break;
	}
}

static void row_label(const menu_s *const menu, const uint8_t index, char *const out)
{
	uint8_t a, b;
	contexts(NO_CONTEXT, &a, &b);
	out[0] = '\0';
	switch (menu->labels) {
	case LBL_SERVO:
		out[0] = 'S';
		two_digits(out + 1, (uint8_t)(index + 1U));
		break;
	case LBL_MODEL: {
		const char *const name = model_name(index);
		two_digits(out, (uint8_t)(index + 1U));
		out[2] = index == settings.model ? '*' : ' ';
		copy_fixed(out + 3, name ? name : "---", MODEL_NAME_LENGTH);
		break;
	}
	case LBL_DEFINITION:
		two_digits(out, (uint8_t)(index + 1U));
		out[2] = ' ';
		copy_fixed(out + 3, mixer_definitions()[index].name, MIXER_NAME_LENGTH);
		break;
	case LBL_MIXER:
		out[0] = (char)('1' + index);
		out[1] = ' ';
		copy_fixed(out + 2, mixer_definitions()[model.mixer[index].definition].name, MIXER_NAME_LENGTH);
		break;
	case LBL_FUNCTION:
		strcpy(out, function_names[index + 1U]);
		break;
	case LBL_LOGIC:
		strcpy(out, logic_names[index]);
		break;
	case LBL_PART: /* part d'un mixage du modèle : sa source dans la définition */
		out[0] = (char)('1' + index);
		out[1] = ' ';
		strcpy(out + 2, function_names[mixer_definitions()[model.mixer[a].definition].part[index].source & SOURCE_FUNCTION]);
		break;
	case LBL_PHASE:
		strcpy(out, "Phase ");
		out[6] = (char)('1' + index);
		out[7] = '\0';
		break;
	default:
		break;
	}
}

/* ------------------------------------------------------------------ navigation */

static const menu_s *current_menu(void)
{
	return &menus[stack[depth].menu];
}

static uint8_t row_count(const menu_s *const menu)
{
	return (uint8_t)(1U + (menu->repeat ? menu->repeat : menu->count));
}

/* Élément de la ligne `row` (>= 1) ; `index` reçoit le rang dans un menu répété, NO_CONTEXT sinon */
static const item_s *row_item(const menu_s *const menu, const uint8_t row, uint8_t *const index)
{
	if (menu->repeat) {
		*index = (uint8_t)(row - 1U);
		return &menu->items[0];
	}
	*index = NO_CONTEXT;
	return &menu->items[row - 1U];
}

static void push(const uint8_t menu, const uint8_t context)
{
	if (depth >= MAX_DEPTH)
		return;
	++depth;
	stack[depth].menu = menu;
	stack[depth].cursor = 1U;
	stack[depth].top = 0;
	stack[depth].context = context;
	if (menus[menu].flags & M_DEFINITION)
		mixer_edit_load(context);
	editing = confirming = assigning = false;
}

static void pop(void)
{
	if (!depth)
		return;
	if (current_menu()->flags & M_DEFINITION)
		mixer_edit_save(stack[depth].context);
	--depth;
	editing = confirming = assigning = false;
	if (!depth)
		app_save();
}

static void leave_all(void)
{
#if UI_DEVICES
	if (in_page && page_id == PAGE_DEVICES)
		devices_page_leave();
#endif
	in_page = false;
	app.organ_test = false;
	while (depth)
		pop();
}

const char *ui_current_message(void)
{
	return message;
}

void ui_message(const char *const text)
{
	message = text;
	message_ticks = 150U;
}

static void run_action(const uint8_t action, const uint8_t index)
{
	switch (action) {
	case ACT_SELECT:
		if (!model_exists(index)) {
			ui_message("Mémoire vide");
			return;
		}
		leave_all();
		model_select(index);
		break;
	case ACT_COPY:
		ui_message(model_exists(index) ? "Mémoire occupée" : model_copy(settings.model, index) ? "Copie faite" : "Échec");
		break;
	case ACT_ERASE:
		if (index == settings.model)
			ui_message("Modèle en service");
		else if (model_exists(index)) {
			model_erase(index);
			ui_message("Effacé");
		}
		break;
	case ACT_CREATE: {
		uint8_t memory = 0;
		while (memory < STORE_MODELS && model_exists(memory))
			++memory;
		if (memory >= STORE_MODELS) {
			ui_message("Mémoires pleines");
			return;
		}
		leave_all();
		ui_message(model_create(memory, ui_work.new_template, ui_work.new_order, ui_work.new_mode, ui_work.new_list)
		           ? "Modèle créé" : "Échec");
		break;
	}
	case ACT_TIMERS_RESET:
		timers_reset();
		ui_message("Chronos à zéro");
		break;
	case ACT_BIND:
		if (app.hf_on) {
			link_bind();
			ui_message("Appairage demandé");
		} else
			ui_message("HF coupée");
		break;
	case ACT_RESET_SENSORS:
		telemetry_reset(&app.telemetry);
		ui_message("Extrêmes oubliés");
		break;
#if UI_DEVICES
	case ACT_PHRASE_MODULE:
	case ACT_PHRASE_RECEIVER: {
		/* L'appareil tire son identifiant de la phrase, l'enregistre et redémarre ; même calcul que l'outil de
		 * programmation d'ExpressLRS, donc même identifiant qu'un récepteur programmé avec cette phrase */
		uint8_t length = sizeof ui_work.phrase;
		while (length && ui_work.phrase[length - 1U] == ' ')
			--length;
		if (!app.hf_on)
			ui_message("HF coupée");
		else if (length < 6U)
			ui_message("6 caractères au moins");
		else if (action == ACT_PHRASE_RECEIVER && !app.link_up)
			ui_message("Pas de liaison");
		else
			ui_message(devices_bind_phrase(action == ACT_PHRASE_MODULE ? DEV_ADDRESS_MODULE : DEV_ADDRESS_RECEIVER,
			                               ui_work.phrase, length) ? "Phrase envoyée" : "Occupé, réessayer");
		break;
	}
#endif
	case ACT_DEFAULT_LIST:
		assignment_default(&settings.list[settings.edited_list], settings.edited_list);
		app.settings_dirty = true;
		ui_message("Liste d'usine");
		break;
	default:
		break;
	}
}

static void page_enter(const uint8_t page)
{
	in_page = true;
	page_id = page;
	page_step = 0;
	page_note_ticks = 0;
	if (page == PAGE_RAW)
		boot_program_check(); /* la somme de contrôle du programme est refaite à chaque visite */
#if UI_DEVICES
	if (page == PAGE_DEVICES)
		devices_page_enter();
#endif
#if UI_TEST_PAGE
	if (page == PAGE_TEST) {
		memset(&organs, 0, sizeof organs);
		for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
			bool reversed;
			organs.start[axis] = organs.low[axis] = organs.high[axis] = adc_input(inputs_axis_measure(axis, &reversed));
		}
		/* Le dessin place manches et curseurs d'après l'étalonnage quand il y en a un de bon (ui_test.c) */
		organs.calibrated = (settings.flags & SET_CALIBRATED) && !calibration_faulty(&settings.calibration);
		app.organ_test = true;
	}
#endif
}

#define NOTE_TICKS   250U /* durée d'affichage de la raison d'un refus, en passes de 10 ms */
#define SETTLE_TICKS 30U  /* passes pendant lesquelles un axe garde le même verdict avant qu'il soit affiché : un
                           * manche en mouvement ne dit rien, et n'est coché qu'une fois posé */

/*
 * Étapes de la page. Page commentée (MSP430F2618) : une consigne, le relevé des butées, une consigne, le relevé des
 * neutres. Sans elle (MSP430F149, où la flash manque) : un seul relevé, STEP_ENDS, où le neutre est la position des
 * organes à l'instant de la validation.
 */
enum { STEP_ADVICE, STEP_ENDS, STEP_REST_ADVICE, STEP_REST };

/* Un axe pendant un relevé : bon, ou pas encore */
enum { CAL_DONE, CAL_MOVE };

/* Suivi d'un axe, sur un octet : son verdict à la dernière passe, et le nombre de passes depuis lesquelles il tient,
 * borné à SETTLE_TICKS. Un axe est coché quand il vaut SEEN(CAL_DONE, SETTLE_TICKS). */
#define SEEN(verdict, ticks) ((uint8_t)((verdict) << 5U | (ticks)))
#define SEEN_VERDICT(seen)   ((uint8_t)((seen) >> 5U))
#define SEEN_TICKS(seen)     ((uint8_t)((seen) & 31U))
_Static_assert(SETTLE_TICKS <= 31U, "le nombre de passes tient sur 5 bits");

/* Course totale à partir de laquelle un organe a manifestement vu ses deux butées. Manches : 960 à 1020 pas relevés
 * sur la radio, 480 à 510 de chaque côté du neutre, donc 510 au plus pour un manche poussé d'un seul côté ;
 * curseurs : toute l'étendue du convertisseur, la moitié depuis leur cran. C'est ce qui fait cocher un axe au
 * relevé des butées, où aucun neutre n'est encore connu, et ce qui dit au test des organes qu'une course est
 * entière. */
#define FULL_TRAVEL_STICK  750U
#define FULL_TRAVEL_SLIDER 3000U

static uint8_t calibration_verdict(const uint8_t axis)
{
	bool reversed;
	const uint8_t measure = inputs_axis_measure(axis, &reversed);
#if UI_CALIBRATION_GUIDE
	/* Relevé des butées : seule compte la course vue, où que l'organe repose */
	if (page_step == STEP_ENDS)
		return (uint16_t)(calibration_work.high[measure] - calibration_work.low[measure])
		           >= (axis < 4U ? FULL_TRAVEL_STICK : FULL_TRAVEL_SLIDER) ? CAL_DONE : CAL_MOVE;
#endif
	/* Neutre à la position du moment : assez de course de chaque côté */
	return calibration_axis(&calibration_work, measure) == AXIS_GOOD ? CAL_DONE : CAL_MOVE;
}

#if UI_CALIBRATION_GUIDE
/* Étendue de mesure que montre la jauge d'un axe pendant le relevé, d'un bord à l'autre. L'échelle est fixe, pour
 * que les bornes restent là où l'organe les a poussées : tout le convertisseur pour un curseur, et pour un manche
 * 704 pas de part et d'autre du milieu du convertisseur (course relevée sur la radio : 480 à 510 pas de chaque
 * côté d'un neutre entre 1950 et 2070). Une mesure qui en sort est montrée au bord. */
#define STICK_VIEW_FROM 1344U
#define STICK_VIEW_SPAN 1408U

/* Place d'une mesure dans la jauge de son axe, de 0 à 1024, dans le sens de la mesure */
static uint16_t calibration_place(const uint8_t axis, const uint16_t raw)
{
	const uint16_t from = axis < 4U ? STICK_VIEW_FROM : 0U;
	if (raw <= from)
		return 0;
	const uint32_t place = ((uint32_t)(raw - from) << 10U) / (axis < 4U ? STICK_VIEW_SPAN : 4096U);
	return place > 1024U ? 1024U : (uint16_t)place;
}
#endif

/* Nombre d'axes pas encore cochés, et le premier d'entre eux */
static uint8_t calibration_left(uint8_t *const first)
{
	uint8_t left = 0;
	for (uint8_t axis = CALIBRATED_AXES; axis--;)
		if (calibration_seen[axis] != SEEN(CAL_DONE, SETTLE_TICKS)) {
			++left;
			*first = axis;
		}
	return left;
}

/*
 * Étalonnage guidé. Il se fait sur une copie : les réglages en service ne changent qu'à la fin, et seulement si les
 * six axes sont bons. Quitter la page autrement ne laisse donc aucune trace.
 *
 * Page commentée, en deux temps annoncés chacun par une consigne :
 *   les butées   chaque organe va à ses deux bouts, dans l'ordre qu'on veut ; sa jauge garde une borne à chaque
 *                butée atteinte, et il est coché quand sa course entière est vue. Où il repose n'a pas d'importance.
 *   les neutres  les bornes sont en place ; chaque organe est posé là où doit être son zéro, manches lâchés, manche
 *                des gaz et curseurs à la main. La ligne donne sa place en pour cent de la course, 50 % au milieu
 *                exact, et le neutre retenu est la mesure lissée à l'instant d'ENTER : il n'a pas à être au milieu,
 *                seulement à CALIBRATION_SIDE_MIN de chaque butée.
 * REV/CLR revient d'un écran ; avant la première consigne, il quitte.
 *
 * Deux versions ont précédé. La 0.10 relevait les neutres puis les butées : rien n'y disait quelle butée manquait,
 * et un neutre pris manche des gaz au ralenti n'était refusé qu'à la fin ; sur la radio, l'étalonnage n'aboutissait
 * pas. Les 0.12 à 0.15 faisaient un seul relevé, le neutre étant la position à l'instant d'ENTER : l'utilisateur
 * n'avait aucun temps pour poser ses neutres et rien ne les lui montrait (« le centre n'est pas forcément au milieu
 * de la course, il faut pouvoir étalonner parfaitement bien les courses »).
 */
static void calibration_input(const key_e key)
{
#if UI_CALIBRATION_GUIDE
	if (page_step == STEP_ADVICE || page_step == STEP_REST_ADVICE) {
		/* Consigne : ENTER passe au relevé qu'elle annonce */
		if (key == KEY_CLEAR) {
			if (page_step)
				--page_step; /* retour aux butées, qui continuent de s'élargir */
			else
				in_page = false;
		} else if (key == KEY_ENTER) {
			if (page_step == STEP_ADVICE)
				calibration_start(&calibration_work); /* les butées partent de la position du moment */
			else
				for (uint8_t measure = 0; measure < CALIBRATED_AXES; ++measure)
					calibration_smooth[measure] = (uint16_t)(adc_input(measure) << 2U);
			memset(calibration_seen, SEEN(CAL_MOVE, 0), sizeof calibration_seen);
			++page_step;
			page_note_ticks = 0;
		}
		return;
	}
#else
	if (page_step == STEP_ADVICE) {
		/* Pas de consigne : le relevé part aussitôt, de la position du moment */
		calibration_start(&calibration_work);
		memset(calibration_seen, SEEN(CAL_MOVE, 0), sizeof calibration_seen);
		page_step = STEP_ENDS;
		page_note_ticks = 0;
		return;
	}
#endif
	calibration_track(&calibration_work);
#if UI_CALIBRATION_GUIDE
	if (page_step == STEP_REST)
		/* Le neutre est la mesure lissée (un quart de l'écart rattrapé à chaque passe), pas un relevé isolé */
		for (uint8_t measure = 0; measure < CALIBRATED_AXES; ++measure) {
			uint16_t smooth = calibration_smooth[measure];
			smooth = (uint16_t)(smooth - (smooth >> 2U) + calibration_work.center[measure]);
			calibration_smooth[measure] = smooth;
			calibration_work.center[measure] = (uint16_t)(smooth >> 2U);
		}
#endif
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		const uint8_t verdict = calibration_verdict(axis);
		if (verdict != SEEN_VERDICT(calibration_seen[axis]))
			calibration_seen[axis] = SEEN(verdict, 0);
		else if (SEEN_TICKS(calibration_seen[axis]) < SETTLE_TICKS)
			++calibration_seen[axis];
	}
	if (page_note_ticks)
		--page_note_ticks;
	if (key == KEY_CLEAR) {
#if UI_CALIBRATION_GUIDE
		--page_step; /* retour à la consigne de ce relevé ; celui des butées repartira de zéro */
#else
		in_page = false;
#endif
		return;
	}
	if (key != KEY_ENTER)
		return;
	uint8_t first = 0;
	if (calibration_left(&first)) {
		page_note_ticks = NOTE_TICKS; /* refusé : la dernière ligne nomme le premier organe qui reste à faire */
		return;
	}
#if UI_CALIBRATION_GUIDE
	if (page_step == STEP_ENDS) {
		page_step = STEP_REST_ADVICE; /* butées vues : aux neutres */
		return;
	}
#endif
	settings.calibration = calibration_work;
	settings.flags |= SET_CALIBRATED;
	app.settings_dirty = true;
	app_save(); /* tout de suite, sans attendre la sortie du menu */
	in_page = false;
	ui_message("Étalonnage fait");
}

#if UI_TEST_PAGE
/* Organes du test : six axes, dix interrupteurs, onze touches, deux croix de trim, deux digi-adjusteurs (tourner
 * et appuyer) */
#define TEST_ORGANS (CALIBRATED_AXES + 10U + 11U + 8U + 4U)

/* Demi-course d'un organe, un peu en dessous de ce que la radio donne : 480 à 510 pas de chaque côté du neutre
 * pour un manche, la moitié du convertisseur pour un curseur */
#define HALF_TRAVEL_STICK  400U
#define HALF_TRAVEL_SLIDER 1500U

static uint8_t bits_set(uint16_t value)
{
	uint8_t count = 0;
	for (; value; value &= (uint16_t)(value - 1U))
		++count;
	return count;
}

static bool lever_seen(const uint8_t lever)
{
	return organs.lever[lever] == (inputs_switch_positions(lever) == 3U
	                                   ? (TEST_LEVER_DOWN | TEST_LEVER_MIDDLE | TEST_LEVER_UP)
	                                   : (TEST_LEVER_DOWN | TEST_LEVER_UP));
}

static uint8_t test_seen(void)
{
	uint8_t seen = (uint8_t)(bits_set(organs.keys) + bits_set(organs.trims) + bits_set(organs.knobs));
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis)
		seen = (uint8_t)(seen + (organs.axis[axis] == (TEST_AXIS_LOW | TEST_AXIS_HIGH)));
	for (uint8_t lever = 0; lever < 10U; ++lever)
		seen = (uint8_t)(seen + lever_seen(lever));
	return seen;
}

/* Toutes les touches sont pour le test, y compris celles des menus et REV/CLR : on sort par un second appui sur
 * ENTER, et par lui seul, comme l'écran le dit. Si ENTER est la touche en panne, on sort en éteignant la radio. */
#define TEST_KEYPAD_MUX  6U   /* voie du clavier sur le multiplexeur (inputs.c : PAD_CHANNEL + PAD_KEYS) */
#define TEST_KEYPAD_REST 448U /* en dessous, aucune touche : première mesure du code 2, le plus bas du clavier */
static void test_input(const key_e key, const int8_t left, const int8_t right, const bool left_pressed,
                       const bool right_pressed)
{
	/*
	 * Manches et curseurs, butées atteintes : sur la mesure brute, sans l'étalonnage, qui peut manquer ou être faux
	 * quand on vient ici chercher une panne (leur place à l'écran, elle, suit l'étalonnage quand il est bon :
	 * ui_test.c). Une butée est atteinte quand l'organe s'est écarté d'une demi-course de la place qu'il
	 * avait à l'entrée ; ou, pour le côté où il se trouvait déjà (manche des gaz au ralenti, curseur en bout de
	 * course), quand il revient dans le quart extrême d'une course vue entière.
	 */
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		bool reversed;
		const uint16_t raw = adc_input(inputs_axis_measure(axis, &reversed));
		const uint16_t half = axis < 4U ? HALF_TRAVEL_STICK : HALF_TRAVEL_SLIDER;
		if (raw < organs.low[axis])
			organs.low[axis] = raw;
		if (raw > organs.high[axis])
			organs.high[axis] = raw;
		const uint16_t span = (uint16_t)(organs.high[axis] - organs.low[axis]);
		const bool whole = span >= (axis < 4U ? FULL_TRAVEL_STICK : FULL_TRAVEL_SLIDER);
		if (raw + half <= organs.start[axis] || (whole && (uint16_t)(raw - organs.low[axis]) <= span / 4U))
			organs.axis[axis] |= reversed ? TEST_AXIS_HIGH : TEST_AXIS_LOW;
		if (raw >= organs.start[axis] + half || (whole && (uint16_t)(organs.high[axis] - raw) <= span / 4U))
			organs.axis[axis] |= reversed ? TEST_AXIS_LOW : TEST_AXIS_HIGH;
	}
	for (uint8_t lever = 0; lever < 10U; ++lever) {
		const int16_t position = inputs_control((uint8_t)(CTRL_SWITCH_G + lever), 1U);
		organs.lever[lever] |= position > 0 ? TEST_LEVER_UP : position < 0 ? TEST_LEVER_DOWN : TEST_LEVER_MIDDLE;
	}
	organs.trims |= (uint8_t)(inputs_trim_keys(0) | inputs_trim_keys(1U) << 4U);
	organs.turns[0] = (uint8_t)(organs.turns[0] + (uint8_t)left); /* repère du dessin : un huitième de tour par cran */
	organs.turns[1] = (uint8_t)(organs.turns[1] + (uint8_t)right);
	if (left)
		organs.knobs |= 1U;
	if (right)
		organs.knobs |= 2U;
	if (left_pressed)
		organs.knobs |= 4U;
	if (right_pressed)
		organs.knobs |= 8U;
	/*
	 * Mesure brute du clavier pendant le dernier appui, de la première conversion au-dessus du repos à la dernière :
	 * la plus petite, la plus grande, et celle qui a fait retenir la touche (la conversion du moment où inputs_key la
	 * rend). Une touche dont la tension est au ras d'un seuil, ou dont le contact s'établit mal, se lit là
	 * (code = (mesure + 64) / 256, inputs.c).
	 */
	const uint16_t pad = adc_mux(TEST_KEYPAD_MUX);
	if (pad >= TEST_KEYPAD_REST) {
		if (!organs.pad_down) {
			organs.pad_low = organs.pad_high = pad;
			organs.pad_kept = 0;
		}
		if (pad < organs.pad_low)
			organs.pad_low = pad;
		if (pad > organs.pad_high)
			organs.pad_high = pad;
	}
	organs.pad_down = pad >= TEST_KEYPAD_REST;
	if (key == KEY_NONE)
		return;
	if (!organs.pad_kept)
		organs.pad_kept = pad; /* une flèche qui se répète n'y change rien */
	const uint16_t bit = (uint16_t)(1U << key);
	if (key == KEY_ENTER && (organs.keys & bit)) { /* second appui sur ENTER : sortie */
		in_page = false;
		app.organ_test = false;
		return;
	}
	organs.keys |= bit;
}
#endif

static void page_input(const key_e key, const int8_t turn)
{
	if (page_id == PAGE_CALIBRATION) {
		calibration_input(key);
		return;
	}
#if UI_DEVICES
	if (page_id == PAGE_DEVICES) {
		if (!devices_page_input((uint8_t)key, turn, pin_locked()))
			in_page = false;
		return;
	}
#endif
	(void)turn;
	if (key == KEY_ENTER || key == KEY_CLEAR)
		in_page = false;
}

/* Menu Commande dynamique (notice § 15) : une fonction sans organe dans la liste d'attribution du modèle n'est pas
 * proposée. Le champ `mask` d'un lien porte alors la fonction concernée. */
static bool row_hidden(const menu_s *const menu, const uint8_t row)
{
	if (!row || menu->repeat)
		return false;
	const item_s *const item = &menu->items[row - 1U];
	return item->type == IT_LINK && item->mask
		&& (settings.list[model.assignment].control[item->mask] & CTRL_MASK) == CTRL_NONE;
}

static void move_cursor(int8_t steps)
{
	const menu_s *const menu = current_menu();
	level_s *const level = &stack[depth];
	const uint8_t rows = row_count(menu);
	while (steps) {
		const int8_t direction = steps > 0 ? 1 : -1;
		uint8_t next = level->cursor;
		uint8_t index;
		do { /* les intertitres ne reçoivent pas le curseur */
			if ((direction > 0 && next + 1U >= rows) || (direction < 0 && next == 0U))
				return;
			next = (uint8_t)(next + direction);
		} while (next && (row_item(menu, next, &index)->type == IT_LABEL || row_hidden(menu, next)));
		level->cursor = next;
		steps = (int8_t)(steps - direction);
	}
}

/* ------------------------------------------------------------------ réglage en vol (notice § 20.1)
 * Dans un menu, la touche des digi-adjusteurs sur une valeur numérique du modèle, puis un cran du digi-adjusteur
 * voulu : cette valeur lui est attachée. À l'écran d'état, la même touche libère ou verrouille le réglage. */

static const item_s *digi_item(const uint8_t knob)
{
	const digi_assignment_s *const digi = &model_extra.digi[knob];
	if (digi->menu >= menu_count)
		return NULL;
	const menu_s *const menu = &menus[digi->menu];
	if (!digi->row || digi->row > (menu->repeat ? 1U : menu->count))
		return NULL;
	const item_s *const item = &menu->items[digi->row - 1U];
	return item->type == IT_S8 || item->type == IT_U8 ? item : NULL;
}

bool ui_digi(const uint8_t knob, const char **const label, char *const value)
{
	const item_s *const item = digi_item(knob);
	if (!item)
		return false;
	const digi_assignment_s *const digi = &model_extra.digi[knob];
	*label = item->label;
	value_format(item, address_at(item, digi->a, digi->b), value);
	return true;
}

bool ui_digi_unlocked(void)
{
	return digi_unlocked;
}

static bool assignable(const item_s *const item)
{
	return item && (item->type == IT_S8 || item->type == IT_U8) && item->base >= B_MODEL && item->base <= B_MIXVAL;
}

static void assign_input(const key_e key, const int8_t left, const int8_t right, const uint8_t row, const uint8_t extra)
{
	if (key != KEY_NONE) { /* toute touche abandonne ; REV/CLR libère en plus les digi-adjusteurs de cette valeur */
		assigning = false;
		if (key == KEY_CLEAR)
			for (uint8_t knob = 0; knob < 2U; ++knob)
				if (model_extra.digi[knob].menu == stack[depth].menu && model_extra.digi[knob].row == row) {
					model_extra.digi[knob].menu = DIGI_NONE;
					app.model_dirty = true;
				}
		return;
	}
	if (!left && !right)
		return;
	digi_assignment_s *const digi = &model_extra.digi[left ? 0 : 1];
	digi->menu = stack[depth].menu;
	digi->row = row;
	contexts(extra, &digi->a, &digi->b);
	app.model_dirty = true;
	assigning = false;
	ui_message(left ? "Digi gauche attribué" : "Digi droit attribué");
}

#if UI_TEXT_KEYS
/*
 * Saisie au clavier, comme sur un téléphone (F-701). Les dix touches à légende de la radio écrivent : rangée du haut
 * ABC1 DEF2 GHI3 JKL4 MNO5 PQR6 (Setup à Memory) ; rangée du bas STU7 (attribution des digi-adjusteurs), VWX8
 * (REV/CLR), YZ_9 (flèche haut) et /-#0 (flèche bas). ENTER n'a pas de légende : il termine la saisie.
 *
 * Un anneau par touche : trois caractères, le chiffre, les trois mêmes dans l'autre casse, puis des signes. Des appuis
 * répétés sur la même touche parcourent l'anneau ; le curseur avance de lui-même au bout d'une seconde, ou dès qu'une
 * autre touche est enfoncée. Dans un nom, majuscules d'abord en début de texte et après un espace, minuscules d'abord
 * ailleurs ; dans une phrase de liaison, sensible à la casse, minuscules d'abord partout. Seuls les caractères du jeu
 * du champ (name_symbols, phrase_symbols) sont proposés.
 *
 * Digi-adjusteur gauche : déplace le curseur ; un cran en avant après une lettre laisse donc une case. Digi-adjusteur
 * droit : fait défiler le caractère sous le curseur dans tout le jeu, comme sans clavier. ENTER, ou l'appui sur un
 * digi-adjusteur, termine ; s'il reste du texte à partir du curseur, REV/CLR l'efface et ENTER le garde.
 * Code à quatre chiffres : chaque touche écrit son chiffre et le curseur avance ; le reste est inchangé.
 */
#define TAP_TICKS    100U      /* passes de 10 ms avant que le curseur avance de lui-même : une seconde */
#define TAP_NONE     KEY_NONE
#define TAP_SCROLLED KEY_ENTER /* le caractère sous le curseur vient du digi-adjusteur droit : rien n'attend */
#define NO_RING      0xffU

static const char *const tap_rings[10] = {
	"ABC1abc", "DEF2def", "GHI3ghi", "JKL4jkl", "MNO5mno", "PQR6pqr",
	"STU7stu", "VWX8vwx", "YZ 9yz _()$@", "/-#0+.:,;!?%&*='"
};
static key_e tap_key;     /* touche dont le caractère est en cours de choix, ou TAP_NONE, ou TAP_SCROLLED */
static uint8_t tap_rank;  /* appuis déjà faits sur cette touche, moins un */
static uint8_t tap_ticks; /* passes restantes avant que le curseur avance de lui-même */
static bool rest_prompt;  /* fin de saisie : la question « effacer la fin ? » est posée */

/* Une saisie de texte ou de code est en cours : les touches de menu écrivent, elles n'ouvrent pas leur menu */
static bool typing_text(void)
{
	return depth && !in_page && editing && !rest_prompt
		&& (edited_item->type == IT_NAME || edited_item->type == IT_CODE);
}

/* Début d'une saisie. Un nom est rangé terminé par un zéro : le champ est complété par des espaces le temps de la
 * saisie, pour que le curseur puisse aller partout. */
static void text_begin(const item_s *const item, char *const text)
{
	tap_key = TAP_NONE;
	rest_prompt = false;
	if (item->type != IT_NAME)
		return;
	bool ended = false;
	for (uint8_t at = 0; at < item->high; ++at) {
		ended = ended || !text[at];
		if (ended)
			text[at] = ' ';
	}
}

/* Fin de la saisie d'un texte. Un nom retrouve sa forme rangée, sans espaces à la fin ; la phrase garde les siens. */
static void text_end(const item_s *const item, char *const text)
{
	if (!item->arg)
		for (uint8_t at = (uint8_t)item->high; at > 1U && text[at - 1U] == ' '; --at)
			text[at - 1U] = '\0';
	editing = false;
}

/* Le caractère choisi est pris : le curseur passe à la case suivante, au plus derrière la dernière */
static void tap_commit(const item_s *const item)
{
	if (tap_key != TAP_NONE && edit_position < item->high)
		++edit_position;
	tap_key = TAP_NONE;
}

/* Caractère de rang `rank` sur l'anneau, minuscules d'abord si `lower` : seule une touche à lettres change d'ordre */
static char ring_symbol(const char *const ring, uint8_t rank, const bool lower)
{
	if (lower && ring[4] >= 'a' && ring[4] <= 'z' && rank < 7U)
		rank = rank < 3U ? (uint8_t)(rank + 4U) : rank == 3U ? rank : (uint8_t)(rank - 4U);
	return ring[rank];
}

/* Une passe de la saisie d'un texte ou d'un code. Rend false quand ni la touche ni la rotation ne sont pour elle :
 * la saisie ordinaire s'en charge alors. */
static bool text_keys(const item_s *const item, char *const text, const key_e key, const int8_t left, const int8_t right)
{
	const uint8_t length = (uint8_t)item->high;
	const uint8_t ring_index = key >= KEY_SETUP && key <= KEY_CLEAR ? (uint8_t)(key - KEY_SETUP)
		: key == KEY_UP ? 8U : key == KEY_DOWN ? 9U : NO_RING;
	if (item->type == IT_CODE) {
		if (ring_index == NO_RING)
			return false; /* ENTER et digi-adjusteurs : comme sans clavier */
		text[edit_position] = tap_rings[ring_index][3];
		touched(item);
		if (edit_position + 1U < length)
			++edit_position;
		return true;
	}
	if (rest_prompt) {
		if (key == KEY_CLEAR) {
			memset(text + edit_position, ' ', (size_t)(length - edit_position));
			touched(item);
		}
		if (key == KEY_CLEAR || key == KEY_ENTER)
			text_end(item, text);
		return true;
	}
	if (tap_key != TAP_NONE && tap_key != TAP_SCROLLED && !--tap_ticks)
		tap_commit(item);
	if (left) {
		if (tap_key == TAP_SCROLLED)
			tap_key = TAP_NONE; /* le curseur était resté sur le caractère défilé : il n'a pas à le passer deux fois */
		tap_commit(item);
		edit_position = (uint8_t)clamp((int16_t)(edit_position + left), 0, length);
	}
	if (right && edit_position < length) {
		value_change(item, (uint8_t *)text, right);
		tap_key = TAP_SCROLLED;
	}
	if (ring_index != NO_RING) {
		if (key != tap_key) {
			tap_commit(item);
			tap_rank = 0;
		} else
			++tap_rank;
		if (edit_position < length) {
			const char *const ring = tap_rings[ring_index];
			const char *const symbols = item->arg ? phrase_symbols : name_symbols;
			const bool lower = item->arg || (edit_position && text[edit_position - 1U] != ' ');
			const uint8_t count = (uint8_t)strlen(ring);
			char symbol;
			for (;;) { /* chaque anneau commence par des caractères de tous les jeux : la boucle finit */
				tap_rank = (uint8_t)(tap_rank % count);
				symbol = ring_symbol(ring, tap_rank, lower);
				if (strchr(symbols, symbol))
					break;
				++tap_rank;
			}
			text[edit_position] = symbol;
			touched(item);
			tap_key = key;
			tap_ticks = TAP_TICKS;
		}
	}
	if (key == KEY_ENTER) {
		tap_commit(item);
		bool rest = false;
		for (uint8_t at = edit_position; at < length; ++at)
			rest = rest || text[at] != ' ';
		if (rest)
			rest_prompt = true;
		else
			text_end(item, text);
	}
	return true;
}
#else
#define typing_text() false
#endif

static void menu_input(const key_e key, const int8_t left, const int8_t right)
{
	const int8_t turn = (int8_t)(left + right);
	const menu_s *const menu = current_menu();
	level_s *const level = &stack[depth];
	uint8_t index = NO_CONTEXT;
	const item_s *item = level->cursor ? row_item(menu, level->cursor, &index) : NULL;

	if (assigning) {
		assign_input(key, left, right, menu->repeat ? 1U : level->cursor, index);
		return;
	}
	if (key == KEY_ASSIGN && !editing && !confirming) {
		if (pin_locked())
			ui_message("Verrouillé : code PIN");
		else if (assignable(item))
			assigning = true;
		else
			ui_message("Valeur non réglable");
		return;
	}

	if (confirming) {
		if (key == KEY_ENTER) {
			confirming = false;
			run_action(item->arg, index);
		} else if (key != KEY_NONE || turn)
			confirming = false;
		return;
	}
	if (editing) {
#if UI_TEXT_KEYS
		if ((item->type == IT_NAME || item->type == IT_CODE)
		    && text_keys(item, (char *)address(item, index), key, left, right))
			return;
#endif
		const int8_t delta = (int8_t)(turn + (key == KEY_UP) - (key == KEY_DOWN));
		if (delta)
			value_change(item, address(item, index), delta);
		if (item->type == IT_CONTROL) { /* sélection rapide : manœuvrer l'organe voulu (F-114) */
			const uint8_t moved = inputs_moved();
			if (moved != CTRL_NONE)
				value_set(item, address(item, index), moved);
		}
		if (key == KEY_CLEAR)
			value_clear(item, address(item, index));
		if (key == KEY_ENTER) {
#if UI_DEVICES && !UI_TEXT_KEYS
			/* Phrase de liaison : ENTER sur un second espace de suite termine la saisie, sans parcourir le reste */
			const char *const typed = (const char *)address(item, index);
			const bool phrase_end = item->type == IT_NAME && item->arg && typed[edit_position] == ' '
				&& (!edit_position || typed[edit_position - 1U] == ' ');
#else
			const bool phrase_end = false;
#endif
			if ((item->type == IT_NAME || item->type == IT_CODE) && edit_position + 1 < item->high && !phrase_end)
				++edit_position;
			else {
				editing = false;
				if (item->type == IT_CODE)
					code_entered(item->arg);
			}
		}
		return;
	}

	move_cursor((int8_t)(turn + (key == KEY_DOWN) - (key == KEY_UP)));
	if (level->cursor < level->top)
		level->top = level->cursor;
	if (level->cursor >= level->top + VISIBLE_ROWS)
		level->top = (uint8_t)(level->cursor - VISIBLE_ROWS + 1U);
	/* Le curseur a pu bouger dans la même passe que l'appui (digi-adjusteur tourné et enfoncé) : la touche
	 * s'applique à la ligne où il se trouve maintenant. */
	index = NO_CONTEXT;
	item = level->cursor ? row_item(menu, level->cursor, &index) : NULL;

	if (key == KEY_CLEAR || (key == KEY_ENTER && !item)) {
		pop();
		return;
	}
	if (key != KEY_ENTER)
		return;
	/* Verrou : on circule et on consulte, mais on ne saisit ni ne lance rien, sauf le code lui-même */
	const bool reading = item->type == IT_LINK || item->type == IT_LABEL || item->type == IT_INFO
		|| (item->type == IT_PAGE && item->arg != PAGE_CALIBRATION) || (item->type == IT_CODE && !item->arg);
	if (pin_locked() && !reading) {
		ui_message("Verrouillé : code PIN");
		return;
	}
	switch (item->type) {
	case IT_LINK:
		push(item->arg, index != NO_CONTEXT ? index : item->low >= 0 ? (uint8_t)item->low : NO_CONTEXT);
		break;
	case IT_PAGE:
		page_enter(item->arg);
		break;
	case IT_ACTION:
		if (item->low)
			confirming = true;
		else
			run_action(item->arg, index);
		break;
	case IT_LABEL:
	case IT_INFO:
		break;
	default:
		editing = true;
		edited_item = item;
		edit_position = 0;
#if UI_TEXT_KEYS
		text_begin(item, (char *)address(item, index));
#endif
		(void)inputs_moved(); /* référence de la sélection rapide */
		break;
	}
}

static void status_input(const key_e key, const int8_t left, const int8_t right)
{
	int8_t turn = (int8_t)(left + right);
	if (boot_program_alarm()) {
		if (key == KEY_ENTER)
			boot_program_confirm();
		return;
	}
	if (app.inputs.throttle_hold || app.hf_wait) {
		if (key == KEY_CLEAR && app.inputs.throttle_hold)
			throttle_release(); /* le moteur peut démarrer : c'est dit à l'écran */
		else if (key == KEY_ENTER && app.hf_wait)
			hf_confirm();
		return;
	}
	if (key == KEY_ASSIGN) {
		if (digi_item(0) || digi_item(1))
			digi_unlocked = !digi_unlocked;
		else
			ui_message("Aucun digi attribué");
	}
	if (digi_unlocked) {
		/* Réglage en vol : chaque digi-adjusteur agit sur sa valeur, dans la phase de vol active */
		for (uint8_t knob = 0; knob < 2U; ++knob) {
			const item_s *const item = digi_item(knob);
			const int8_t steps = knob ? right : left;
			if (item && steps) {
				const digi_assignment_s *const digi = &model_extra.digi[knob];
				value_change(item, address_at(item, digi->a, digi->b), steps);
			}
		}
		turn = 0;
	}
	int16_t next = (int16_t)(status_screen + turn + (key == KEY_DOWN) - (key == KEY_UP)) % (int16_t)STATUS_SCREENS;
	if (next < 0)
		next = (int16_t)(next + (int16_t)STATUS_SCREENS);
	status_screen = (uint8_t)next;
	if (key == KEY_ENTER && app.hf_wait)
		hf_confirm();
	else if (key == KEY_CLEAR) {
		if (app.inputs.throttle_hold)
			throttle_release();
		else if (status_screen == 2U)
			run_action(ACT_TIMERS_RESET, 0);
	}
}

void ui_init(void)
{
	depth = 0;
	status_screen = 0;
	editing = confirming = in_page = false;
	boot_start();
}

void ui_skip_splash(void)
{
	boot_skip();
}

void ui_ask_format(void)
{
	format_prompt = true;
	format_step = 0;
}

bool ui_format_pending(void)
{
	return format_prompt;
}

void ui_input(void)
{
	key_e key = inputs_key();
	const int8_t left = inputs_turn(0), right = inputs_turn(1);
	const bool left_pressed = inputs_knob_pressed(0), right_pressed = inputs_knob_pressed(1);
#if UI_TEST_PAGE
	const key_e pressed_key = key;
#endif
	if (left_pressed || right_pressed)
		key = KEY_ENTER; /* l'appui sur un digi-adjusteur vaut ENTER */
	boot_run(); /* somme de contrôle du programme, en tâche de fond */
	if (message_ticks && !--message_ticks)
		message = NULL;
	if (key != KEY_NONE)
		screen_changed();
	if (key != KEY_NONE)
		sound_beeps(1U, 2500U, SOUND_ALL);
	else if (left || right)
		sound_click();

	if (format_prompt) {
		/* Deux validations successives ; toute autre touche revient à la première */
		if (key == KEY_ENTER) {
			if (++format_step >= 2U) {
				store_format();
				format_prompt = false;
			}
		} else if (key != KEY_NONE)
			format_step = 0;
		return;
	}
	if (boot_active()) { /* écran de démarrage, qu'une touche abrège, puis défauts à confirmer */
		boot_input(key);
		return;
	}
#if UI_TEST_PAGE
	if (in_page && page_id == PAGE_TEST) { /* avant les touches de menu : ici elles font partie du test */
		test_input(pressed_key, left, right, left_pressed, right_pressed);
		return;
	}
#endif
	if (key >= KEY_SETUP && key <= KEY_MEMORY && !typing_text()) { /* en saisie de texte, ces touches écrivent */
		const uint8_t root = (uint8_t)(key - KEY_SETUP);
		const bool same = depth && stack[1].menu == root;
		leave_all();
		if (!same)
			push(root, NO_CONTEXT);
		return;
	}
	if (in_page)
		page_input(key, (int8_t)(left + right));
	else if (depth)
		menu_input(key, left, right);
	else
		status_input(key, left, right);
}

/* ------------------------------------------------------------------ dessin */

/* Dessin du type de modèle : dans un cadre collé au bord droit, sous la ligne « Type » qui en donne le nom. Seules
 * les lignes de menu à côté du cadre sont raccourcies. */
#define PICTURE_X  (GFX_WIDTH - PICTURE_WIDTH - 2U)
#define PICTURE_Y  28U
#define BESIDE_PICTURE(y) ((y) + 8U > PICTURE_Y - 2U && (y) < PICTURE_Y + PICTURE_HEIGHT + 2U)
#define GRAPH_X    84U
#define GRAPH_Y    11U

/* La courbe est calculée quand draw_first_step() le demande, pas à chaque tranche */
static void graph_sample(const uint8_t flags)
{
	uint8_t a, b;
	contexts(NO_CONTEXT, &a, &b);
	for (uint8_t point = 0; point < GRAPH_POINTS; ++point) {
		const int16_t input = (int16_t)(-1024 + ((int32_t)point * 2048) / (GRAPH_POINTS - 1U));
		int16_t output;
		if (flags & M_GRAPH_SERVO)
			output = mix_servo_curve(&model.servo[a], input);
		else {
			const phase_settings_s *const phase = &model.phase[app.mix.phase];
			output = (int16_t)(((int32_t)mix_expo(input, phase->expo[a]) * phase->travel[a]) / 100);
		}
		graph_heights[point] = (int8_t)clamp((int16_t)(output / 16), -64, 64);
	}
}

static void draw_graph(void)
{
	gfx_rect(GRAPH_X, GRAPH_Y, GRAPH_SIZE + 2U, GRAPH_SIZE + 2U);
	for (uint8_t dot = 3U; dot < GRAPH_SIZE; dot = (uint8_t)(dot + 4U)) { /* axes en pointillé */
		draw_point((uint8_t)(GRAPH_X + 1U + dot), GRAPH_Y + 1U + GRAPH_SIZE / 2U);
		draw_point(GRAPH_X + 1U + GRAPH_SIZE / 2U, (uint8_t)(GRAPH_Y + 1U + dot));
	}
	draw_curve(GRAPH_X + 1U, GRAPH_Y + 1U, GRAPH_SIZE, graph_heights, GRAPH_POINTS);
}

#define TITLE_LEFT 10U /* filet de gauche du titre : après le pictogramme du menu (x = 2, 5 points) */

static void draw_title(const menu_s *const menu)
{
	char text[32];
	if (assigning)
		draw_heading(0, "Tourner un digi-adj.");
	else if (confirming)
		draw_heading(0, "Confirmer ? ENTER");
#if UI_TEXT_KEYS
	else if (editing && rest_prompt)
		draw_heading(0, "Effacer fin? REV/CLR"); /* ENTER garde ce qui suit le curseur */
#endif
	else if (message)
		draw_heading(0, message);
	else {
		uint8_t a, b;
		contexts(NO_CONTEXT, &a, &b);
		/* Pictogramme de la touche de menu d'où l'on vient, puis le titre centré entre deux filets */
#if UI_FINE
		draw_menu_icon((uint8_t)(stack[1].menu % MENU_ROOTS));
#else
		static const char *const root_icons[MENU_ROOTS] = {ICON_SETUP, ICON_CONTROL, ICON_MIXER, ICON_SERVO, ICON_TIMER,
		                                                   ICON_MEMORY};
		draw_text(2U, TITLE_Y, root_icons[stack[1].menu % MENU_ROOTS]);
#endif
		if (menu->flags & M_GRAPH_EXPO) /* réglages d'un axe : le titre est le nom de la fonction */
			draw_heading(TITLE_LEFT, function_names[a + 1U]);
		else if (menu->flags & M_INDEX_TITLE) {
			size_t length = strlen(menu->title); /* titre suivi du numéro : « Servo 01 » */
			if (length > sizeof text - 4U)
				length = sizeof text - 4U;
			memcpy(text, menu->title, length);
			text[length] = ' ';
			two_digits(&text[length + 1U], (uint8_t)(a + 1U));
			draw_heading(TITLE_LEFT, text);
		} else
			draw_heading(TITLE_LEFT, menu->title);
	}
}

/*
 * Curseur et haut de la fenêtre tels que le dessin les montre. Sur l'écran Sharp, une ligne de texte est dessinée en
 * plusieurs passes : ils sont relevés à la passe de relevé et gardés pour les bandes qui suivent, afin qu'une ligne
 * ne soit jamais dessinée moitié sélectionnée, moitié non, quand un digi-adjusteur déplace le curseur entre deux
 * bandes.
 */
static uint8_t shown_cursor, shown_top;

static uint8_t page_row(const menu_s *menu, uint8_t row, uint8_t page);

uint8_t ui_focus_page(void)
{
	if (format_prompt || boot_active() || in_page || !depth)
		return 0;
	const menu_s *const menu = current_menu();
	for (uint8_t page = 1U; page <= VISIBLE_ROWS; ++page)
		if (page_row(menu, stack[depth].top, page) == stack[depth].cursor)
			return page;
	return 0;
}

static void draw_menu_row(const menu_s *const menu, const uint8_t row, const uint8_t y)
{
	if (!draw_row_visible(y))
		return; /* avant de préparer le texte de la ligne */
	const level_s *const level = &stack[depth];
	const uint8_t right = menu->flags & (M_GRAPH_SERVO | M_GRAPH_EXPO) ? GRAPH_X - 3U
	                      : menu->flags & M_PICTURE && BESIDE_PICTURE(y) ? PICTURE_X - 6U : GFX_WIDTH - 1U;
	char text[24];
	uint8_t value_x = right;
	const uint8_t text_y = y; /* texte en haut de la ligne, voir SELECT_TOP dans draw.h */
	if (!row)
		draw_text(2U, text_y, ICON_BACK " Retour");
	else {
		uint8_t index;
		const item_s *const item = row_item(menu, row, &index);
		if (menu->repeat) {
			row_label(menu, index, text);
			draw_text(2U, text_y, text);
		} else
			draw_text(item->type == IT_LABEL ? 2U : 8U, text_y, item->label);
		for (uint8_t knob = 0; knob < 2U; ++knob) {
			uint8_t a, b;
			const digi_assignment_s *const digi = &model_extra.digi[knob];
			contexts(index, &a, &b);
			if (digi->menu == level->menu && digi->row == (menu->repeat ? 1U : row) && digi->a == a && digi->b == b)
				gfx_text(1U, (uint8_t)(y + 1U), knob ? "D" : "G");
		}
		value_format(item, address(item, index), text);
		const uint8_t length = text_cells(text);
		value_x = (uint8_t)(right - length * CELL_W);
		draw_text(value_x, text_y, text);
		if ((item->type == IT_LINK || item->type == IT_PAGE) && !menu->repeat)
			draw_leader((uint8_t)(14U + text_cells(item->label) * CELL_W), value_x, (uint8_t)(y + 5U)); /* vers le sous-menu */
		if (editing && row == shown_cursor && (item->type == IT_NAME || item->type == IT_CODE)) {
			/* saisie d'un nom : seul le caractère en cours est marqué */
#if UI_TEXT_KEYS
			if (edit_position >= item->high) /* champ plein, curseur derrière le dernier caractère : un trait */
				draw_invert((uint8_t)(right - 1U), SELECT_TOP(y), 2U, SELECT_H);
			else
#endif
			draw_invert((uint8_t)(value_x + edit_position * CELL_W - 1U), SELECT_TOP(y), CELL_W, SELECT_H);
			return;
		}
	}
	if (row != shown_cursor)
		return;
	if (editing)
		draw_invert((uint8_t)(value_x - 2U), SELECT_TOP(y), (uint8_t)(right - value_x + 2U), SELECT_H);
	else
		draw_invert(0, SELECT_TOP(y), (uint8_t)(right + 1U), SELECT_H);
}

/* Ligne de menu montrée sur la page `page` (1 à 7) quand la fenêtre commence à la ligne `row`, ou row_count(menu)
 * si la page est vide */
static uint8_t page_row(const menu_s *const menu, uint8_t row, const uint8_t page)
{
	for (uint8_t shown = 0; row < row_count(menu); ++row)
		if (!row_hidden(menu, row) && ++shown == page)
			break;
	return row;
}

#if UI_TEST_PAGE
#if LCD_LS027
/* Test des organes sur l'écran Sharp : la façade de la radio, aux points de l'écran (ui_test.c) */
static void draw_test(void)
{
	ui_test_draw(&organs, (uint8_t)(TEST_ORGANS - test_seen()));
}
#else
/* Surbrillance de `cells` caractères placés en (x, y), x >= 1 : deux voisins ne se recouvrent pas */
static void highlight(const uint8_t x, const uint8_t y, const uint8_t cells)
{
	draw_invert((uint8_t)(x - 1U), SELECT_TOP(y), (uint8_t)(cells * CELL_W), SELECT_H);
}

/* Test des organes : tout ce que l'utilisateur a manœuvré passe en surbrillance, le titre compte ce qui reste */
static void draw_test(void)
{
	static const char axis_tags[CALIBRATED_AXES][3] = {"GH", "GV", "DH", "DV", " E", " F"}; /* ordre de inputs_axis */
	static const char *const key_marks[11] = {ICON_SETUP, ICON_CONTROL, ICON_MIXER, ICON_SERVO, ICON_TIMER,
	                                          ICON_MEMORY, "A", "C", "E", "^", "v"}; /* ordre de key_e */
	static const char trim_marks[4][2] = {"<", ">", "v", "^"}; /* ordre des bits TRIM_* */
	char text[24];
	const uint8_t left = (uint8_t)(TEST_ORGANS - test_seen());
	if (left) {
		memcpy(text, "Test : reste 00", sizeof "Test : reste 00");
		two_digits(text + 13, left);
		draw_heading(0, text);
	} else
		draw_heading(0, "Test : tout répond");

	/* Axes : une colonne par manche (horizontal puis vertical), une pour les curseurs */
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		const uint8_t x = (uint8_t)(1U + (axis / 2U) * 44U);
		const uint8_t y = (uint8_t)(8U + (axis & 1U) * 8U);
		draw_text(x, y, axis_tags[axis]);
		if (organs.axis[axis] == (TEST_AXIS_LOW | TEST_AXIS_HIGH))
			highlight(x, y, 2U);
		draw_gauge((uint8_t)(x + 14U), (uint8_t)(y + 1U), 28U, inputs_axis(axis));
	}
	/* Interrupteurs G à P : la lettre, et dessous la position du levier */
	for (uint8_t lever = 0; lever < 10U; ++lever) {
		const uint8_t x = (uint8_t)(3U + lever * 13U);
		const int16_t position = inputs_control((uint8_t)(CTRL_SWITCH_G + lever), 1U);
		draw_text(x, 24U, control_names[CTRL_SWITCH_G + lever]);
		if (lever_seen(lever))
			highlight(x, 24U, 1U);
		draw_text(x, 32U, position > 0 ? "^" : position < 0 ? "v" : "-");
	}
	/* Touches : les six menus, puis attribution, REV/CLR, ENTER et les flèches */
	for (uint8_t key = 0; key < 11U; ++key) {
		const uint8_t x = (uint8_t)(2U + key * 12U);
		draw_text(x, 40U, key_marks[key]);
		if (organs.keys >> (key + 1U) & 1U)
			highlight(x, 40U, 1U);
	}
	/* Croix de trim gauche et droite, puis digi-adjusteurs gauche et droit : t = tourné, a = appuyé */
	draw_text(1U, 48U, "Tr");
	for (uint8_t mark = 0; mark < 8U; ++mark) {
		const uint8_t x = (uint8_t)(19U + (mark / 4U) * 30U + (mark & 3U) * 6U);
		draw_text(x, 48U, trim_marks[mark & 3U]);
		if (organs.trims >> mark & 1U)
			highlight(x, 48U, 1U);
	}
	draw_text(79U, 48U, "Dg");
	for (uint8_t mark = 0; mark < 4U; ++mark) {
		/* bits de organs.knobs : 0 et 1 tourné, 2 et 3 appuyé ; à l'écran : gauche (t, a) puis droit (t, a) */
		const uint8_t x = (uint8_t)(97U + (mark & 1U) * 18U + (mark / 2U) * 6U);
		draw_text(x, 48U, mark < 2U ? "t" : "a");
		if (organs.knobs >> mark & 1U)
			highlight(x, 48U, 1U);
	}
	draw_text_centered(56U, "2 x ENTER : sortir");
}
#endif
#endif

/* Étalonnage guidé : une consigne, ou une ligne par axe, de haut en bas manche gauche, manche droit, curseurs */
static void draw_calibration(void)
{
#if UI_CALIBRATION_GUIDE
	static const char *const advice[2][7] = {
		{"Étape 1 : les butées.", "Bouger chaque manche", "dans ses 4 coins et", "chaque curseur d'un",
		 "bout à l'autre.", "", "ENTER : commencer"},
		{"Étape 2 : les neutres.", "Lâcher les manches.", "Gaz et curseurs E, F :", "au cran du milieu, ou",
		 "là où sera leur zéro.", "", "ENTER : continuer"},
	};
	char text[24];
	const bool ends = page_step == STEP_ENDS;
	if (page_step == STEP_ADVICE || page_step == STEP_REST_ADVICE) {
		draw_heading(0, "Étalonnage");
		for (uint8_t row = 0; row < 7U; ++row)
			draw_text(0, (uint8_t)(8U + row * 8U), advice[page_step == STEP_REST_ADVICE][row]);
		return;
	}
	draw_heading(0, ends ? "Butées 1/2" : "Neutres 2/2");
#else
	draw_heading(0, "Étalonnage");
#endif
	for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
		bool reversed;
		const uint8_t measure = inputs_axis_measure(axis, &reversed);
		const uint8_t y = (uint8_t)(8U + axis * 8U);
		const bool done = calibration_seen[axis] == SEEN(CAL_DONE, SETTLE_TICKS);
		draw_text(0, y, measure_labels[measure]);
#if UI_CALIBRATION_GUIDE
		/* Mémoire du relevé : un pavé à la place de l'organe, entre deux bornes posées aux butées qu'il a atteintes
		 * jusqu'ici. Il les pousse devant lui et elles restent où il les a laissées. Sens de l'organe : à droite
		 * ou en haut, pavé à droite. Au relevé des neutres, le pavé est le neutre qui sera retenu, à sa vraie place. */
		const uint16_t bottom = calibration_work.low[measure], top = calibration_work.high[measure];
		uint16_t low = calibration_place(axis, bottom);
		uint16_t at = calibration_place(axis, calibration_work.center[measure]);
		uint16_t high = calibration_place(axis, top);
		if (reversed) {
			const uint16_t mirrored = (uint16_t)(1024U - low);
			low = (uint16_t)(1024U - high);
			high = mirrored;
			at = (uint16_t)(1024U - at);
		}
		draw_travel(34U, (uint8_t)(y + 1U), 56U, low, at, high);
		if (!ends) {
			/* Place du neutre dans la course, en pour cent, dans le sens de l'organe : 50 au milieu exact */
			uint8_t percent = 50U;
			if (top > bottom)
				percent = (uint8_t)(((uint32_t)(calibration_work.center[measure] - bottom) * 100U) / (uint16_t)(top - bottom));
			draw_number(92U, y, reversed ? 100 - percent : percent, 3U, 0);
			draw_text(110U, y, "%");
		} else if (!done && SEEN_TICKS(calibration_seen[axis]) == SETTLE_TICKS)
			draw_text(96U, y, "bouger");
#else
		/* Place de l'organe dans la course relevée jusqu'ici, dans son sens à lui : organe à droite ou en haut,
		 * jauge pleine à droite ; organe posé au milieu de sa course, jauge vide */
		const uint16_t low = calibration_work.low[measure], high = calibration_work.high[measure];
		uint16_t reach = (uint16_t)((high - low) / 2U);
		if (reach < CALIBRATION_SIDE_MIN)
			reach = CALIBRATION_SIDE_MIN;
		int32_t value = (((int32_t)calibration_work.center[measure] - (int32_t)((low + high) / 2U)) * 1024) / reach;
		if (reversed)
			value = -value;
		draw_gauge(34U, (uint8_t)(y + 1U), 56U, (int16_t)value);
#endif
		if (done)
			draw_text(124U, y, ICON_DONE);
	}
	uint8_t first = 0;
	const uint8_t left = calibration_left(&first);
#if UI_CALIBRATION_GUIDE
	if (!left)
		draw_text(0, 56U, ends ? "Butées vues : ENTER" : "Neutres posés : ENTER");
	else if (page_note_ticks) {
		/* ENTER refusé : le premier organe qui n'est pas coché */
		bool reversed;
		strcpy(text, ends ? "Reste à faire : " : "Reste à poser : ");
		strcat(text, measure_labels[inputs_axis_measure(first, &reversed)]);
		draw_text(0, 56U, text);
	} else {
		strcpy(text, ends ? "Encore 0 à faire" : "Encore 0 à poser");
		text[7] = (char)('0' + left);
		draw_text(0, 56U, text);
	}
#else
	draw_text(0, 56U, left ? "Butées, puis milieu" : "Tout est bon : ENTER");
#endif
}

static void draw_page(const uint8_t page)
{
	char text[8];
#if UI_TEST_PAGE
	if (page_id == PAGE_TEST) {
		draw_test();
		return;
	}
#endif
	if (page_id == PAGE_CALIBRATION) {
		draw_calibration();
		return;
	}
#if UI_DEVICES
	if (page_id == PAGE_DEVICES) {
		devices_page_draw();
		return;
	}
#endif
	if (page_id == PAGE_MONITOR) {
		/* Moniteur de servos : une jauge par sortie, deux colonnes de huit */
		for (uint8_t servo = 0; servo < MODEL_SERVOS; ++servo) {
			const uint8_t x = servo < 8U ? 0U : 66U;
			const uint8_t y = (uint8_t)((servo & 7U) * 8U);
			two_digits(text, (uint8_t)(servo + 1U));
			draw_text(x, y, text);
			draw_gauge((uint8_t)(x + 14U), (uint8_t)(y + 1U), 50U, app.output[servo]);
		}
	} else {
		/* Mesures brutes : voies du multiplexeur et tension */
		draw_heading(0, "Mesures");
		for (uint8_t channel = 0; channel < 7U; ++channel) {
			const uint8_t x = channel < 4U ? 0U : 66U;
			const uint8_t y = (uint8_t)(8U + (channel & 3U) * 8U);
			text[0] = 'M';
			text[1] = (char)('0' + channel);
			text[2] = '\0';
			draw_text(x, y, text);
			draw_number((uint8_t)(x + 18U), y, (int16_t)adc_mux(channel), 4U, 0);
		}
		draw_text(0, 40U, "Calcul");
		draw_number(36U, 40U, app.control_ms, 3U, 0);
		draw_text(60U, 40U, "Boucle");
		draw_number(96U, 40U, app.loop_ms, 3U, 0);
		draw_text(120U, 40U, "ms");
		draw_text(0, 48U, "Accu");
		draw_number(30U, 48U, (int16_t)battery_centivolts(), 5U, 2U);
		/* Oscillateur en service, et somme de contrôle du programme, refaite à l'entrée dans cette page */
		const uint8_t clock = clock_state();
		draw_text(66U, 32U, !(clock & CLOCK_CRYSTAL) ? "Osc.interne" : clock & CLOCK_FAULT ? "Quartz déf." :
		          clock & CLOCK_FAST ? "Quartz+osc." : "Quartz OK");
		uint8_t percent;
		const uint8_t program = boot_program(&percent);
		draw_text(72U, 48U, "Prog.");
		if (program == PROGRAM_CHECKING) {
			draw_number(102U, 48U, percent, 3U, 0);
			draw_text(120U, 48U, "%");
		} else
			draw_text(108U, 48U, program == PROGRAM_GOOD ? "OK" : program == PROGRAM_ALTERED ? "FAUX" : "--");
		draw_text(0, 56U, "Erreurs CRC");
		draw_number(72U, 56U, (int16_t)app.crc_errors, 5U, 0);
	}
	(void)page;
}

void ui_draw(const uint8_t page)
{
	if (format_prompt) {
		draw_heading(0, "Données étrangères");
		draw_text(0, 12U, "La zone des modèles");
		draw_text(0, 20U, "contient des données");
		draw_text(0, 28U, "d'un autre firmware.");
		draw_text(0, 36U, "Elles seront effacées,");
		draw_text(0, 44U, "pas vos modèles.");
		draw_text(0, 56U, format_step ? "ENTER : confirmer" : "ENTER : initialiser");
		return;
	}
	if (boot_active()) {
		boot_draw();
		return;
	}
	if (in_page) {
		draw_page(page);
		return;
	}
	if (!depth) {
		if (!attention_draw())
			status_draw(status_screen);
		return;
	}
	const menu_s *const menu = current_menu();
	if (menu->flags & (M_GRAPH_SERVO | M_GRAPH_EXPO) && draw_first_step())
		graph_sample(menu->flags);
	if (draw_surveying()) {
		shown_cursor = stack[depth].cursor;
		shown_top = stack[depth].top;
	}
#if !LCD_LS027
	/* Écran d'origine : la surbrillance de la ligne de la page suivante déborde d'un point sur l'interligne du bas
	 * de cette page ; elle est redessinée ici, tout ce qui sort de la page étant ignoré par le rendu */
	if (page + 1U < GFX_PAGES) {
		const uint8_t below = page_row(menu, shown_top, (uint8_t)(page + 1U));
		if (below < row_count(menu) && below == shown_cursor)
			draw_menu_row(menu, below, (uint8_t)((page + 1U) * 8U));
	}
#endif
	if (page == 0U) {
		draw_title(menu);
	} else {
		/* La page p montre la p-ième ligne visible à partir du haut de la fenêtre */
		const uint8_t row = page_row(menu, shown_top, page);
		if (row < row_count(menu))
			draw_menu_row(menu, row, (uint8_t)(page * 8U));
		if (menu->flags & (M_GRAPH_SERVO | M_GRAPH_EXPO))
			draw_graph();
		if (menu->flags & M_PICTURE) {
			gfx_rect(PICTURE_X - 2U, PICTURE_Y - 2U, PICTURE_WIDTH + 4U, PICTURE_HEIGHT + 4U);
			draw_picture(PICTURE_X, PICTURE_Y, picture_of_template(ui_work.new_template));
		}
	}
}
