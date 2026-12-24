/*
 * OpenRoyal - écrans d'état et écrans d'attention (l'écran de démarrage est dans boot.c).
 *
 * Disposition des trois premiers écrans, sur le principe de la notice ROYALpro (§ 10.6) : en haut la ligne des
 * digi-adjusteurs avec son cadenas, puis le modèle et l'accu ; sur les bords, quatre barres de trim placées là où
 * sont les manches (verticales à gauche et à droite, horizontales en bas). Dessins et textes propres au projet.
 *
 *   1 modèle : dessin du type de modèle, chronomètre, phase       2 phase de vol       3 chronomètres
 *   4 émetteur       5 liaison       6 vol (accu, altitude, variomètre, mode)       7 GPS       8 capteurs
 * Les écrans 6 à 8 gardent les dernières valeurs reçues après une perte de liaison, pour retrouver le modèle.
 * Le MSP430F149 n'a pas l'écran 8 (TELEMETRY_FULL).
 */
#include <string.h>
#include "ui.h"
#include "app.h"
#include "boot.h"
#include "draw.h"
#include "font_ui.h"
#include "icons.h"
#include "platform.h"
#include "../src/gfx.h"

#define LEFT   7U   /* zone utile entre les deux barres de trim verticales */
#define RIGHT  124U
#define BAR_TOP    9U
#define BAR_BOTTOM 54U

uint8_t picture_of_template(const uint8_t template_id)
{
	static const uint8_t pictures[TEMPLATE_COUNT] = {
		[TEMPLATE_BASIC] = PICTURE_BASIC,   [TEMPLATE_ACRO] = PICTURE_ACRO,     [TEMPLATE_HOTLINER] = PICTURE_HOTLINER,
		[TEMPLATE_DELTA] = PICTURE_DELTA,   [TEMPLATE_GLIDER] = PICTURE_GLIDER, [TEMPLATE_4FLAPS] = PICTURE_4FLAPS,
		[TEMPLATE_VTAIL] = PICTURE_VTAIL,   [TEMPLATE_DLG] = PICTURE_DLG,       [TEMPLATE_MULTI] = PICTURE_MULTI,
		[TEMPLATE_CAR] = PICTURE_CAR,       [TEMPLATE_BOAT] = PICTURE_BOAT,
#if MODEL_TYPES_MORE
		[TEMPLATE_TANK] = PICTURE_DIGGER,   [TEMPLATE_SAILBOAT] = PICTURE_SAILBOAT, [TEMPLATE_RACEBOAT] = PICTURE_RACEBOAT,
#else
		[TEMPLATE_TANK] = PICTURE_TANK,
#endif
	};
	return template_id < TEMPLATE_COUNT ? pictures[template_id] : PICTURE_BASIC;
}

#if MCU_F2618
/* Nombre de caractères du nom du propriétaire à montrer dans `room` cases : le nom entier s'il y tient, sinon ses
 * premiers mots entiers (« REYBAUD » plutôt que « REYBAUD Pat »), et un mot coupé seulement s'il est trop long seul */
uint8_t owner_shown(const uint8_t room)
{
	uint8_t length = MODEL_NAME_LENGTH;
	while (length && settings.owner[length - 1U] == ' ')
		--length;
	if (length <= room)
		return length;
	length = room;
	while (length && settings.owner[length] != ' ') /* le caractère qui suit ce qu'on garde doit être une coupure */
		--length;
	while (length && settings.owner[length - 1U] == ' ')
		--length;
	return length ? length : room;
}
#endif

static void two(char *const out, const uint8_t value)
{
	out[0] = (char)('0' + value / 10U % 10U);
	out[1] = (char)('0' + value % 10U);
	out[2] = '\0';
}

static void clock_text(char *const out, const uint16_t seconds)
{
	two(out, (uint8_t)(seconds / 60U));
	out[2] = ':';
	two(out + 3, (uint8_t)(seconds % 60U));
}

/* Chronomètre : temps restant si une alarme est réglée, temps écoulé sinon */
static uint16_t timer_shown(const uint8_t index)
{
	const uint16_t alarm = model.timer_alarm[index];
	return alarm > app.timer[index] ? (uint16_t)(alarm - app.timer[index]) : app.timer[index];
}

static const char *alert(void)
{
	if (ui_current_message())
		return ui_current_message();
	if (boot_program(NULL) == PROGRAM_ALTERED)
		return "Programme altéré !";
	if (app.store_error)
		return "Erreur enregistrement";
	if (app.battery_low)
		return "Accu faible";
	if (app.mix.phase_refused)
		return "Phase verrouillée";
	if (app.servo_test)
		return "Test des servos";
	return NULL;
}

/* ------------------------------------------------------------------ éléments communs */

#if !UI_FINE
/* Barre de trim : cadre mince, repère central, curseur à la position du trim (-20..+20 crans) */
static void trim_bar(const uint8_t x, const uint8_t y, const uint8_t length, const bool vertical, const int8_t *const trim)
{
	const uint8_t middle = (uint8_t)(length / 2U);
	const int16_t reach = trim ? (int16_t)(((int16_t)*trim * (int16_t)(middle - 2U)) / TRIM_STEPS) : 0;
	if (vertical) {
		gfx_rect(x, y, 5U, length);
		gfx_fill(x, (uint8_t)(y + middle), 5U, 1U);
		if (trim) /* trim positif : curseur vers le haut */
			gfx_fill((uint8_t)(x + 1U), (uint8_t)(y + middle - reach - 1), 3U, 3U);
	} else {
		gfx_rect(x, y, length, 5U);
		gfx_fill((uint8_t)(x + middle), y, 1U, 5U);
		if (trim)
			gfx_fill((uint8_t)(x + middle + reach - 1), (uint8_t)(y + 1U), 3U, 3U);
	}
}
#endif

#if UI_FINE
/*
 * Barre de trim de l'écran Sharp, dessinée à ses points : une glissière fine et grisée, graduée tous les cinq crans,
 * un trait de neutre, et un curseur noir à index blanc qui avance d'exactement TRIM_PITCH points par cran. Sur la
 * grille de 132 x 64 unités, un cran valait tantôt une unité, tantôt deux : le curseur avançait par à-coups.
 */
#define TRIM_PITCH 3                                /* points par cran */
#define TRIM_REACH (TRIM_STEPS * TRIM_PITCH)        /* du neutre à la butée */
#define TRIM_KNOB  9                                /* épaisseur du curseur, le long de la barre */
#define TRIM_LONG  (2 * TRIM_REACH + TRIM_KNOB + 2) /* 131 points */
#define TRIM_WIDE  15
#define TRIM_SLOT  5                                /* largeur de la glissière, contour compris */
#define TRIM_EDGE  ((TRIM_WIDE - TRIM_SLOT) / 2)    /* de chaque côté de la glissière */
#define TRIM_SIDE_Y 52                              /* barres verticales : centrées entre la ligne du haut et celles du bas */
#define TRIM_FOOT_Y 221

/* Une zone de la barre : `along` le long de la barre depuis son début, `across` en travers. Sans note dans la
 * signature : la barre y entre en une fois (trim_bar_fine). */
static void bar_area(const int16_t x, const int16_t y, const bool vertical, const int16_t along, const int16_t across,
                     const int16_t length, const int16_t thick, const uint8_t operation)
{
	if (vertical)
		hd_area_quiet((int16_t)(x + across), (int16_t)(y + along), thick, length, operation);
	else
		hd_area_quiet((int16_t)(x + along), (int16_t)(y + across), length, thick, operation);
}

static void trim_bar_fine(const int16_t x, const int16_t y, const bool vertical, const int8_t *const trim)
{
	const int16_t span = vertical ? TRIM_LONG : TRIM_WIDE;
	if (!hd_visible(y, span))
		return;
	/* Une trentaine de zones par barre, quatre barres, repassées à chaque relevé de l'écran : la barre entre dans la
	 * signature par ce qui la définit (place, sens, trim), et ses zones ne sont parcourues que pour la bande qu'elles
	 * touchent */
	hd_note((uint16_t)(x + 0x9000U));
	hd_note((uint16_t)(y + (vertical ? 0x400U : 0U)));
	hd_note(trim ? (uint16_t)(0x100U | (uint8_t)*trim) : 0U);
	if (!hd_drawn(y, span))
		return;
	const int16_t middle = TRIM_LONG / 2;
	/* glissière : contour d'un point, fond gris */
	bar_area(x, y, vertical, 0, TRIM_EDGE, TRIM_LONG, 1, HD_BLACK);
	bar_area(x, y, vertical, 0, TRIM_EDGE + TRIM_SLOT - 1, TRIM_LONG, 1, HD_BLACK);
	bar_area(x, y, vertical, 0, TRIM_EDGE + 1, 1, TRIM_SLOT - 2, HD_BLACK);
	bar_area(x, y, vertical, TRIM_LONG - 1, TRIM_EDGE + 1, 1, TRIM_SLOT - 2, HD_BLACK);
	bar_area(x, y, vertical, 1, TRIM_EDGE + 1, TRIM_LONG - 2, TRIM_SLOT - 2, HD_GREY);
	/* graduations tous les cinq crans, plus longues en butée ; trait de neutre sur toute la largeur */
	for (int16_t mark = 5 * TRIM_PITCH; mark <= TRIM_REACH; mark = (int16_t)(mark + 5 * TRIM_PITCH)) {
		const int16_t reach = mark == TRIM_REACH ? TRIM_EDGE : 3;
		for (int16_t side = -1; side <= 1; side = (int16_t)(side + 2)) {
			const int16_t along = (int16_t)(middle + side * mark);
			bar_area(x, y, vertical, along, (int16_t)(TRIM_EDGE - reach), 1, reach, HD_BLACK);
			bar_area(x, y, vertical, along, TRIM_EDGE + TRIM_SLOT, 1, reach, HD_BLACK);
		}
	}
	bar_area(x, y, vertical, middle, 0, 1, TRIM_WIDE, HD_BLACK);
	if (!trim)
		return;
	/* curseur : trim positif vers le haut, ou vers la droite. Un liseré blanc le détache de la glissière. */
	const int16_t shift = (int16_t)((int16_t)*trim * TRIM_PITCH);
	const int16_t at = (int16_t)(vertical ? middle - shift : middle + shift);
	bar_area(x, y, vertical, (int16_t)(at - TRIM_KNOB / 2 - 1), 1, TRIM_KNOB + 2, TRIM_WIDE - 2, HD_WHITE);
	bar_area(x, y, vertical, (int16_t)(at - TRIM_KNOB / 2), 0, TRIM_KNOB, TRIM_WIDE, HD_BLACK);
	bar_area(x, y, vertical, at, 3, 1, TRIM_WIDE - 6, HD_WHITE);
}
#endif

/* Les quatre barres : chacune montre le trim de la fonction que son manche pilote, selon le mode et l'attribution */
static void trim_bars(void)
{
#if UI_FINE
	trim_bar_fine(0, TRIM_SIDE_Y, true, trim_of_organ(stick_organ(model.stick_mode, 1U)));
	trim_bar_fine(HD_WIDTH - TRIM_WIDE, TRIM_SIDE_Y, true, trim_of_organ(stick_organ(model.stick_mode, 3U)));
	trim_bar_fine(35, TRIM_FOOT_Y, false, trim_of_organ(stick_organ(model.stick_mode, 0U)));
	trim_bar_fine(HD_WIDTH - 35 - TRIM_LONG, TRIM_FOOT_Y, false, trim_of_organ(stick_organ(model.stick_mode, 2U)));
#else
	trim_bar(0, BAR_TOP, BAR_BOTTOM - BAR_TOP, true, trim_of_organ(stick_organ(model.stick_mode, 1U)));
	trim_bar(GFX_WIDTH - 5U, BAR_TOP, BAR_BOTTOM - BAR_TOP, true, trim_of_organ(stick_organ(model.stick_mode, 3U)));
	trim_bar(LEFT, 58U, 55U, false, trim_of_organ(stick_organ(model.stick_mode, 0U)));
	trim_bar(70U, 58U, 55U, false, trim_of_organ(stick_organ(model.stick_mode, 2U)));
#endif
}

/* Ligne des digi-adjusteurs : ce que règle chacun, cadenas au centre (ouvert : réglage libéré) */
static void digi_line(void)
{
	char value[24];
	const char *label;
	for (uint8_t knob = 0; knob < 2U; ++knob) {
		const uint8_t x = knob ? 72U : 0U;
		if (ui_digi(knob, &label, value)) {
			draw_text_n(x, 0, label, 5U);
			draw_text((uint8_t)(x + 60U - text_cells(value) * CELL_W), 0, value);
		} else {
#if UI_FINE
			/* rien d'attribué : un filet gris, qui ne dispute pas l'œil au reste de l'écran */
			const int16_t from = gfx_hd_x((uint8_t)(x + 6U));
			hd_area(from, 13, (int16_t)(gfx_hd_x((uint8_t)(x + 54U)) - from), 3, HD_GREY);
#else
			for (uint8_t dot = 6U; dot < 54U; dot = (uint8_t)(dot + 6U))
				gfx_fill((uint8_t)(x + dot), 3U, 3U, 1U);
#endif
			draw_text(knob ? 126U : 0U, 0, knob ? ">" : "<");
		}
	}
	draw_text(63U, 0, ui_digi_unlocked() ? ICON_UNLOCKED : ICON_LOCKED);
	gfx_fill(0, 7U, GFX_WIDTH, 1U);
}

static void model_line(void)
{
	char text[4];
	two(text, (uint8_t)(settings.model + 1U));
	draw_text(LEFT, 10U, ICON_MEMORY);
	draw_text(LEFT + 7U, 10U, text);
	draw_text(LEFT + 19U, 10U, ":");
	draw_text_n(LEFT + 24U, 10U, model.name, 15U);
}

/* Tension de l'accu en chiffres et en jauge (6,5 V vide, 8,5 V plein : 6 éléments NiMH), puis la liaison */
static void battery_line(void)
{
	const uint16_t volts = battery_centivolts();
	const uint16_t level = volts <= 650U ? 0U : volts >= 850U ? 200U : (uint16_t)(volts - 650U);
	draw_number(LEFT, 19U, (int16_t)volts, 4U, 2U);
	draw_text(LEFT + 24U, 19U, "V");
#if UI_FINE
	/* Accu dessiné à ses points : ce qui reste en noir, ce qui est parti en gris clair */
	if (hd_visible(74, 22)) {
		const int16_t full = 108, left = (int16_t)(((uint32_t)level * (uint16_t)full) / 200U);
		hd_frame(116, 74, full + 8, 22, 2);
		hd_area(116 + full + 8, 80, 4, 10, HD_BLACK);
		hd_area(120, 78, left, 14, HD_BLACK);
		hd_area((int16_t)(120 + left), 78, (int16_t)(full - left), 14, HD_LIGHT);
	}
#else
	gfx_rect(40U, 19U, 42U, 7U);
	gfx_fill(82U, 21U, 2U, 3U);
	gfx_fill(42U, 21U, (uint8_t)((level * 38U) / 200U), 3U);
#endif
	if (!app.hf_on)
		draw_text(app.hf_blocked ? 88U : 92U, 19U, app.hf_blocked ? "HF OFF" : "HF --");
	else if (app.link_up) {
		draw_text(88U, 19U, ICON_LINK_RF);
		draw_number(94U, 19U, app.link.uplink_quality, 3U, 0);
		draw_text(113U, 19U, "%");
	} else
		draw_text(88U, 19U, ICON_LINK_RF " ...");
}

/* Ligne d'alerte : remplace la dernière ligne de texte de l'écran */
static bool alert_line(void)
{
	const char *const warning = alert();
	if (!warning)
		return false;
	draw_text(LEFT + 2U, 46U, warning);
	draw_invert(LEFT, 45U, RIGHT - LEFT + 1U, 9U);
	return true;
}

/* ------------------------------------------------------------------ écrans */

static void screen_main(void)
{
	char text[12];
	digi_line();
	model_line();
	battery_line();
	draw_picture(LEFT + 2U, 28U, picture_of_template(model.template_id));
	clock_text(text, timer_shown(TIMER_SUM));
	draw_big(LEFT + PICTURE_WIDTH + 7U, 29U, text); /* cinq grands caractères : 58 points */
	if (app.timer_running[TIMER_SUM])
		draw_text(LEFT + PICTURE_WIDTH + 69U, 32U, ICON_TIMER);
	if (!alert_line()) {
		const char *const phase = phase_names[model.phase_name[app.mix.phase] % 13U];
		draw_text(LEFT, 46U, phase);
#if MCU_F2618
		/* nom du propriétaire, cadré à droite, dans la place que laisse le nom de la phase */
		const uint8_t length = owner_shown((uint8_t)((RIGHT + 1U - LEFT) / CELL_W - text_cells(phase) - 1U));
#else
		uint8_t length = MODEL_NAME_LENGTH; /* nom du propriétaire, cadré à droite sans ses espaces de fin */
		while (length && settings.owner[length - 1U] == ' ')
			--length;
		if (length > 11U)
			length = 11U;
#endif
		draw_text_n((uint8_t)(RIGHT + 1U - length * CELL_W), 46U, settings.owner, length);
	}
	trim_bars();
}

static void screen_phase(void)
{
	char text[16];
	const assignment_s *const list = &settings.list[model.assignment];
	digi_line();
	model_line();
	battery_line();
	text[0] = (char)('1' + app.mix.phase);
	text[1] = ':';
	strcpy(text + 2, phase_names[model.phase_name[app.mix.phase] % 13U]);
	draw_big(LEFT + 2U, 29U, text);
	if (!alert_line()) {
		/* Interrupteurs qui choisissent la phase : celui des phases 1 à 3, celui de la phase 4 */
		draw_text(LEFT, 46U, "Inter.");
		draw_text_n(LEFT + 42U, 46U, control_names[list->logic[LSW_PHASES_123] & CTRL_MASK], 3U);
		draw_text(LEFT + 66U, 46U, "4:");
		draw_text_n(LEFT + 78U, 46U, control_names[list->logic[LSW_PHASE_MAIN] & CTRL_MASK], 3U);
	}
	trim_bars();
}

static void screen_timers(void)
{
	static const char *const names[TIMER_COUNT] = {"Fen.", "Somme", "Int."};
	char text[8];
	const assignment_s *const list = &settings.list[model.assignment];
	digi_line();
	for (uint8_t index = 0; index < TIMER_COUNT; ++index) {
		const uint8_t y = (uint8_t)(9U + index * 15U);
		draw_text(LEFT, (uint8_t)(y + 4U), names[index]);
		clock_text(text, timer_shown(index));
		draw_big(39U, y, text);
		/* Le pictogramme signale que le chronomètre tourne ; puis son interrupteur */
		if (app.timer_running[index])
			draw_text(100U, (uint8_t)(y + 4U), ICON_TIMER);
		draw_text_n(107U, (uint8_t)(y + 4U), control_names[list->logic[LSW_TIMER_WINDOW + index] & CTRL_MASK], 3U);
	}
	trim_bars();
}

static void screen_transmitter(void)
{
	char text[8];
	draw_heading(0, "OpenRoyal " APP_VERSION);
	draw_text(0, 10U, "Accu");
	draw_number(60U, 10U, (int16_t)battery_centivolts(), 5U, 2U);
	draw_text(92U, 10U, "V");
	draw_text(0, 19U, "Compteur");
	draw_number(60U, 19U, (int16_t)(settings.minutes / 60U), 4U, 0);
	draw_text(84U, 19U, "h");
	two(text, (uint8_t)(settings.minutes % 60U));
	draw_text(90U, 19U, text);
	draw_text(0, 28U, "Modèle");
	draw_number(60U, 28U, (int16_t)(model.operating_minutes / 60U), 4U, 0);
	draw_text(84U, 28U, "h");
	two(text, (uint8_t)(model.operating_minutes % 60U));
	draw_text(90U, 28U, text);
	draw_text(0, 37U, "Liaison");
	draw_text(60U, 37U, !app.hf_on ? "HF coupée" : app.link_up ? "établie" : app.module_up ? "recherche" : "sans module");
	draw_text(0, 46U, "CRSF");
	draw_number(30U, 46U, (int16_t)crsf_rates[settings.crsf_rate & 3U], 4U, 0);
	draw_text(56U, 46U, "Hz");
	if (app.link_up) {
		draw_number(78U, 46U, (int16_t)link_power_mw(app.link.uplink_power), 5U, 0);
		draw_text(114U, 46U, "mW");
	}
	draw_text(0, 55U, "Erreurs CRC");
	draw_number(72U, 55U, (int16_t)app.crc_errors, 5U, 0);
}

/* ------------------------------------------------------------------ télémétrie */

/* Dernière ligne des écrans qui gardent leurs valeurs : dit qu'elles ne sont plus rafraîchies */
static bool lost_line(void)
{
	if (app.link_up)
		return false;
	draw_text(0, 55U, app.hf_on ? "liaison perdue" : "HF coupée");
	return true;
}

/* Les deux sens de la liaison, tels que le module les mesure, puis les pires valeurs depuis « RAZ capteurs » */
static void screen_link(void)
{
	draw_heading(0, "Liaison");
	if (!app.link_up)
		draw_text_centered(28U, app.hf_on ? "Pas de liaison" : "HF coupée");
	else {
		draw_text(0, 10U, "Montée");
		draw_number(42U, 10U, app.link.uplink_quality, 3U, 0);
		draw_text(60U, 10U, "%");
		draw_text(78U, 10U, "SNR");
		draw_number(96U, 10U, app.link.uplink_snr, 4U, 0);
		draw_text(120U, 10U, "dB");
		draw_text(0, 19U, "RSSI");
		draw_number(30U, 19U, link_rssi_dbm(app.link.uplink_rssi_1), 4U, 0);
		if (app.link.uplink_rssi_2) { /* récepteur à deux antennes : la seconde, puis celle qui sert */
			draw_text(54U, 19U, "/");
			draw_number(60U, 19U, link_rssi_dbm(app.link.uplink_rssi_2), 4U, 0);
			draw_text(114U, 19U, app.link.active_antenna ? "A2" : "A1");
		}
		draw_text(90U, 19U, "dBm");
		draw_text(0, 28U, "Retour");
		draw_number(42U, 28U, app.link.downlink_quality, 3U, 0);
		draw_text(60U, 28U, "%");
		draw_text(78U, 28U, "SNR");
		draw_number(96U, 28U, app.link.downlink_snr, 4U, 0);
		draw_text(120U, 28U, "dB");
		draw_text(0, 37U, "RSSI");
		draw_number(30U, 37U, link_rssi_dbm(app.link.downlink_rssi), 4U, 0);
		draw_text(60U, 37U, "dBm");
		draw_text(0, 46U, "Mode");
		draw_text(30U, 46U, link_mode_name(app.link.rf_mode));
		draw_number(84U, 46U, (int16_t)link_power_mw(app.link.uplink_power), 5U, 0);
		draw_text(120U, 46U, "mW");
	}
	if (app.telemetry.lq_min <= 100U) {
		draw_text(0, 55U, "LQ min");
		draw_number(42U, 55U, app.telemetry.lq_min, 3U, 0);
		draw_text(60U, 55U, "%");
		draw_text(78U, 55U, "RSSI");
		draw_number(102U, 55U, (int16_t)-(int16_t)app.telemetry.rssi_worst, 4U, 0);
	}
}

static void screen_flight(void)
{
	const uint16_t seen = app.telemetry.valid;
	draw_heading(0, "Vol");
	if (!app.battery_valid && !(seen & (TELEMETRY_ALTITUDE | TELEMETRY_VARIO | TELEMETRY_MODE | TELEMETRY_CELLS))) {
		draw_text_centered(28U, !app.hf_on ? "HF coupée" : app.link_up ? "Aucune mesure reçue" : "Pas de liaison");
		return;
	}
	if (app.battery_valid) {
		draw_number(0, 10U, (int16_t)app.battery.decivolts, 5U, 1U);
		draw_text(32U, 10U, "V");
		draw_number(60U, 10U, (int16_t)app.battery.deciamps, 5U, 1U);
		draw_text(92U, 10U, "A");
		draw_number(0, 19U, (int16_t)app.battery.consumed_mah, 5U, 0);
		draw_text(32U, 19U, "mAh");
		draw_number(60U, 19U, app.battery.remaining_percent, 5U, 0);
		draw_text(92U, 19U, "%");
	} else
		draw_text(0, 10U, "Pas de capteur accu");
#if TELEMETRY_FULL
	if (seen & TELEMETRY_CELLS) { /* nombre d'éléments, le plus bas et le plus haut */
		draw_text(0, 28U, "Élém.");
		draw_number(30U, 28U, app.telemetry.cell_count, 2U, 0);
		draw_number(48U, 28U, (int16_t)(app.telemetry.cell_min / 10U), 5U, 2U);
		draw_text(78U, 28U, "/");
		draw_number(84U, 28U, (int16_t)(app.telemetry.cell_max / 10U), 4U, 2U);
		draw_text(114U, 28U, "V");
	}
#endif
	if (seen & TELEMETRY_ALTITUDE) {
		draw_text(0, 37U, "Alt");
		draw_number(18U, 37U, app.telemetry.altitude, 6U, 1U);
		draw_text(56U, 37U, "m  max");
		draw_number(92U, 37U, app.telemetry.altitude_max, 6U, 1U);
	}
	if (seen & TELEMETRY_VARIO) {
		draw_text(0, 46U, "Vario");
		draw_number(30U, 46U, app.telemetry.vario, 6U, 2U);
		draw_text(68U, 46U, "m/s");
	}
	if (!lost_line() && (seen & TELEMETRY_MODE)) {
		draw_text(0, 55U, "Mode");
		draw_text(30U, 55U, app.telemetry.flight_mode);
	}
}

/* Position : la dernière reçue reste affichée après une perte de liaison, pour retrouver le modèle */
static void screen_gps(void)
{
	char text[16];
	draw_heading(0, "GPS");
	if (!(app.telemetry.valid & TELEMETRY_GPS)) {
		draw_text_centered(28U, "Pas de position reçue");
		return;
	}
	draw_text(0, 10U, "Lat");
	format_coordinate(text, app.telemetry.latitude);
	draw_text(30U, 10U, text);
	draw_text(0, 19U, "Lon");
	format_coordinate(text, app.telemetry.longitude);
	draw_text(30U, 19U, text);
	draw_text(0, 28U, "Sat");
	draw_number(24U, 28U, app.telemetry.satellites, 2U, 0);
	draw_text(54U, 28U, "Cap");
	draw_number(78U, 28U, (int16_t)(app.telemetry.heading / 10U), 6U, 1U);
	draw_text(0, 37U, "Vitesse");
	draw_number(60U, 37U, (int16_t)app.telemetry.speed, 7U, 1U);
	draw_text(106U, 37U, "km/h");
	draw_text(0, 46U, "Altitude");
	draw_number(60U, 46U, app.telemetry.gps_altitude, 7U, 0);
	draw_text(106U, 46U, "m");
	if (lost_line())
		return;
	draw_text(0, 55U, "Max");
	draw_number(24U, 55U, (int16_t)app.telemetry.speed_max, 6U, 1U);
#if TELEMETRY_FULL
	if (app.telemetry.valid & TELEMETRY_TIME) { /* heure du GPS, en temps universel */
		two(text, app.telemetry.hour);
		text[2] = ':';
		two(text + 3, app.telemetry.minute);
		text[5] = ':';
		two(text + 6, app.telemetry.second);
		draw_text(84U, 55U, text);
	}
#endif
}

#if TELEMETRY_FULL
/* Nombre de 32 bits cadré à droite sur `width` caractères : les régimes dépassent 32 767 tr/min */
static void draw_long(const uint8_t x, const uint8_t y, int32_t value, const uint8_t width)
{
	char text[12];
	uint8_t at = sizeof text - 1U;
	const bool negative = value < 0;
	if (!draw_row_visible(y))
		return;
	if (negative)
		value = -value;
	text[at] = '\0';
	do {
		text[--at] = (char)('0' + value % 10);
		value /= 10;
	} while (value && at > 1U);
	if (negative)
		text[--at] = '-';
	const uint8_t length = (uint8_t)(sizeof text - 1U - at);
	draw_text((uint8_t)(x + (length < width ? (uint8_t)((width - length) * CELL_W) : 0U)), y, text + at);
}

static void screen_sensors(void)
{
	const uint16_t seen = app.telemetry.valid;
	draw_heading(0, "Capteurs");
	if (!(seen & (TELEMETRY_ATTITUDE | TELEMETRY_AIRSPEED | TELEMETRY_RPM | TELEMETRY_TEMP))) {
		draw_text_centered(28U, !app.hf_on ? "HF coupée" : app.link_up ? "Aucune mesure reçue" : "Pas de liaison");
		return;
	}
	if (seen & TELEMETRY_ATTITUDE) { /* assiette donnée par le contrôleur de vol, en degrés */
		draw_text(0, 10U, "Tang");
		draw_number(24U, 10U, app.telemetry.pitch, 6U, 1U);
		draw_text(72U, 10U, "Roul");
		draw_number(96U, 10U, app.telemetry.roll, 6U, 1U);
		draw_text(0, 19U, "Lacet");
		draw_number(30U, 19U, app.telemetry.yaw, 6U, 1U);
		draw_text(72U, 19U, "degrés");
	}
	if (seen & TELEMETRY_AIRSPEED) {
		draw_text(0, 28U, "Vit. air");
		draw_number(60U, 28U, (int16_t)app.telemetry.airspeed, 7U, 1U);
		draw_text(106U, 28U, "km/h");
	}
	if (seen & TELEMETRY_RPM) { /* tours par minute : deux valeurs par ligne */
		draw_text(0, 37U, "Régime");
		for (uint8_t index = 0; index < app.telemetry.rpm_count; ++index)
			draw_long((uint8_t)(48U + (index & 1U) * 42U), (uint8_t)(37U + (index >> 1) * 9U), app.telemetry.rpm[index], 7U);
	}
	if (lost_line())
		return;
	if (seen & TELEMETRY_TEMP) { /* degrés Celsius : trois sondes au plus tiennent sur la ligne */
		draw_text(0, 55U, "Temp");
		for (uint8_t index = 0; index < app.telemetry.temperature_count && index < 3U; ++index)
			draw_number((uint8_t)(24U + index * 36U), 55U, app.telemetry.temperature[index], 6U, 1U);
	}
}
#endif

void status_draw(const uint8_t screen)
{
	switch (screen) {
	case 0: screen_main(); break;
	case 1: screen_phase(); break;
	case 2: screen_timers(); break;
	case 3: screen_transmitter(); break;
	case 4: screen_link(); break;
	case 5: screen_flight(); break;
#if TELEMETRY_FULL
	case 6: screen_gps(); break;
	default: screen_sensors(); break;
#else
	default: screen_gps(); break;
#endif
	}
}

/* ------------------------------------------------------------------ attention */

/* Écran d'attention, sur le principe de la notice (§ 10.4) : rien d'autre à l'écran tant que la question est posée */
void ui_attention(const char *const first, const char *const second, const char *const action)
{
	gfx_rect(0, 0, GFX_WIDTH, GFX_HEIGHT);
	gfx_rect(2U, 2U, GFX_WIDTH - 4U, GFX_HEIGHT - 4U);
	draw_big_centered(6U, "ATTENTION");
	draw_text_centered(25U, first);
	draw_text_centered(35U, second);
	draw_text_centered(50U, action);
	draw_invert(4U, 48U, GFX_WIDTH - 8U, 11U);
}

bool attention_draw(void)
{
	if (boot_program_alarm()) {
		/* La somme de contrôle du programme, refaite en tâche de fond depuis la mise en marche, est fausse */
		ui_attention("Programme altéré !", "Mise à jour à refaire", "ENTER : continuer");
		return true;
	}
	if (app.inputs.throttle_hold) {
		/* L'organe à ramener est celui que la liste d'attribution donne à la fonction Gaz */
		char organ[16] = "Organe : ";
		const uint8_t control = settings.list[model.assignment].control[FN_THROTTLE] & CTRL_MASK;
		memcpy(organ + 9, control_names[control], 3U);
		organ[12] = '\0';
		ui_attention(throttle_centered() ? "Gaz au neutre !" : "Gaz au ralenti !", organ, "REV/CLR : passer");
		return true;
	}
	if (app.hf_wait) {
		/* Avant d'émettre : le nom du modèle en service, pour ne pas décoller avec les réglages d'un autre */
		char name[MODEL_NAME_LENGTH + 1U];
		memcpy(name, model.name, MODEL_NAME_LENGTH);
		name[MODEL_NAME_LENGTH] = '\0';
		for (uint8_t length = MODEL_NAME_LENGTH; length && name[length - 1U] == ' '; --length)
			name[length - 1U] = '\0';
		ui_attention("Emission coupée", name, "ENTER : émettre");
		return true;
	}
	return false;
}
