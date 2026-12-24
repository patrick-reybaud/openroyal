/*
 * OpenRoyal - mise en marche : voir boot.h.
 */
#include <string.h>
#include "boot.h"
#include "app.h"
#include "draw.h"
#include "font_ui.h"
#include "icons.h"
#include "platform.h"
#include "store.h"
#include "ui.h"
#include "../src/gfx.h"

#define CHECK_TICKS  30U  /* passes de 10 ms avant les contrôles : mesures établies, touche Setup tenue 0,3 s */
#define SPLASH_TICKS 100U /* durée de l'écran de démarrage */

#define CRC_SLICE        64U /* octets par tranche : de l'ordre de la milliseconde */
#define CRC_SLICES_START 3U  /* tranches par passe de 10 ms pendant l'écran de démarrage, où rien d'autre ne tourne */
#define CRC_SLICES_RUN   1U  /* ensuite : 50 Ko en 8 s, une milliseconde sur dix */

enum { BOOT_SPLASH, BOOT_FAULTS, BOOT_OFF };

/* Défauts à confirmer par ENTER, du premier annoncé au dernier */
enum { FAULT_MODEL, FAULT_STICK, FAULT_KEY, FAULT_CALIBRATION, FAULT_COUNT };
/* Ce qui est seulement dit sur l'écran de démarrage */
enum { NOTE_BATTERY = 0x01U, NOTE_SETTINGS = 0x02U };
#define BIT_OF(fault) ((uint8_t)(1U << (fault)))

#define STICK_MEASURES 4U    /* les quatre premières mesures sont celles des manches */
#define NO_MEASURE     0xffU /* étalonnage jamais fait : aucun axe à nommer */

static struct {
	uint8_t step;        /* BOOT_SPLASH, BOOT_FAULTS ou BOOT_OFF */
	uint8_t ticks;       /* passes depuis la mise en marche, jusqu'à SPLASH_TICKS */
	uint8_t faults;      /* défauts qui attendent ENTER : un bit par FAULT_* */
	uint8_t notes;       /* NOTE_* */
	uint8_t stick;       /* FAULT_STICK : mesure collée à une butée */
	uint8_t calibration; /* FAULT_CALIBRATION : mesure à refaire, ou NO_MEASURE */
	uint8_t held;        /* touche tenue sans interruption depuis la mise en marche, KEY_NONE sinon */
	uint8_t key;         /* FAULT_KEY : la touche en cause */
	bool checked;        /* les contrôles sont faits */
	bool silent;         /* touche Setup tenue : pas d'émission jusqu'à l'arrêt */
	/* Somme de contrôle du programme */
	uint8_t program;     /* PROGRAM_* */
	bool confirmed;      /* programme altéré : l'écran d'attention a été confirmé */
	uint8_t part, parts; /* morceau en cours, nombre de morceaux */
	uint16_t offset, crc; /* octets déjà lus dans ce morceau, somme en cours */
	uint32_t done, total; /* octets lus et à lire en tout */
	program_part_s parts_list[PROGRAM_PARTS_MAX];
} boot = {.step = BOOT_OFF};

/* ------------------------------------------------------------------ somme de contrôle du programme */

void boot_program_check(void)
{
	boot.program = PROGRAM_CHECKING;
	boot.confirmed = false;
	boot.part = 0;
	boot.offset = 0;
	boot.crc = 0xffffU;
	boot.done = boot.total = 0;
	boot.parts = program_parts(boot.parts_list);
	for (uint8_t part = 0; part < boot.parts; ++part)
		boot.total += boot.parts_list[part].length;
}

void boot_run(void)
{
	if (boot.program != PROGRAM_CHECKING)
		return;
	const uint8_t slices = boot.step == BOOT_SPLASH ? CRC_SLICES_START : CRC_SLICES_RUN;
	for (uint8_t slice = 0; slice < slices && boot.part < boot.parts; ++slice) {
		const program_part_s *const part = &boot.parts_list[boot.part];
		const uint16_t left = (uint16_t)(part->length - boot.offset);
		const uint16_t length = left < CRC_SLICE ? left : CRC_SLICE;
		boot.crc = crc16(part->bytes + boot.offset, length, boot.crc);
		boot.offset = (uint16_t)(boot.offset + length);
		boot.done += length;
		if (boot.offset >= part->length) {
			++boot.part;
			boot.offset = 0;
		}
		watchdog_kick();
	}
	if (boot.part < boot.parts)
		return;
	if (boot.parts && boot.crc == program_checksum())
		boot.program = PROGRAM_GOOD;
	else {
		boot.program = PROGRAM_ALTERED;
		sound_beeps(5U, 1000U, SOUND_BATTERY);
	}
}

uint8_t boot_program(uint8_t *const percent)
{
	if (percent)
		*percent = boot.total ? (uint8_t)((boot.done * 100U) / boot.total) : 0U;
	return boot.program;
}

bool boot_program_alarm(void)
{
	return boot.program == PROGRAM_ALTERED && !boot.confirmed;
}

void boot_program_confirm(void)
{
	boot.confirmed = true;
}

/* ------------------------------------------------------------------ écran de démarrage et contrôles */

void boot_start(void)
{
	memset(&boot, 0, sizeof boot);
	boot_program_check();
}

static void finish(void)
{
	boot.step = BOOT_OFF;
	app_started(boot.silent);
}

void boot_skip(void)
{
	/* Le modèle est peut-être en vol : la boucle n'est pas chargée d'une somme de contrôle */
	boot.program = PROGRAM_UNCHECKED;
	boot.silent = false;
	finish();
}

bool boot_active(void)
{
	return boot.step != BOOT_OFF;
}

/* Contrôles instantanés. Les curseurs E et F ne sont pas contrôlés en butée : leur course va jusqu'aux butées du
 * convertisseur (relevé sur la radio le 24/12/2026 : curseur E en bas, mesure 1), un curseur au bout de sa course
 * ne se distingue donc pas d'un fil coupé. */
static void check(void)
{
	if (app.model_replaced)
		boot.faults |= BIT_OF(FAULT_MODEL);
	for (uint8_t measure = STICK_MEASURES; measure--;) {
		const uint16_t raw = adc_input(measure);
		if (raw < 40U || raw > 4055U) {
			boot.stick = measure;
			boot.faults |= BIT_OF(FAULT_STICK);
		}
	}
	if (boot.held != KEY_NONE && boot.held != KEY_SETUP) {
		boot.key = boot.held;
		boot.faults |= BIT_OF(FAULT_KEY);
	}
	boot.calibration = NO_MEASURE;
	if (settings.flags & SET_CALIBRATED) {
		const uint8_t faulty = calibration_faulty(&settings.calibration);
		if (faulty) {
			boot.calibration = (uint8_t)(faulty - 1U);
			boot.faults |= BIT_OF(FAULT_CALIBRATION);
		}
	} else
		boot.faults |= BIT_OF(FAULT_CALIBRATION);
	if (app.factory_settings)
		boot.notes |= NOTE_SETTINGS; /* pas de réglages enregistrés, ou d'une autre version */
	if (battery_centivolts() < settings.battery_alarm * 10U)
		boot.notes |= NOTE_BATTERY;
#if defined(HF_CHECK_OFF) && HF_CHECK_OFF
	boot.faults = 0; /* diagnostic : l'émission doit partir sans personne devant la radio, rien n'attend ENTER */
#endif
	boot.checked = true;
}

void boot_input(const key_e key)
{
	if (boot.step == BOOT_FAULTS) {
		if (key != KEY_ENTER)
			return;
		/* Le défaut affiché est confirmé : au suivant */
		boot.faults &= (uint8_t)(boot.faults - 1U);
		if (!boot.faults)
			finish();
		return;
	}
	if (boot.step != BOOT_SPLASH)
		return;
	/* Touche tenue depuis la mise en marche : celle de la première passe, tant qu'elle n'a pas été relâchée */
	if (boot.ticks == 0U)
		boot.held = (uint8_t)inputs_key_down();
	else if (!inputs_key_held((key_e)boot.held))
		boot.held = KEY_NONE;
	if (boot.ticks < SPLASH_TICKS)
		++boot.ticks;
	/* Une touche abrège l'écran de démarrage, pas les contrôles */
	if (!boot.checked && (boot.ticks >= CHECK_TICKS || key != KEY_NONE)) {
		boot.silent = boot.ticks >= CHECK_TICKS && boot.held == KEY_SETUP;
		check();
	}
	if (boot.ticks < SPLASH_TICKS && key == KEY_NONE)
		return;
	if (boot.faults)
		boot.step = BOOT_FAULTS; /* la touche qui a abrégé l'écran ne confirme rien */
	else
		finish();
}

static void draw_fault(void)
{
	static const char *const lower_keys[] = {"Attribution", "REV/CLR", "ENTER", "Flèche haut", "Flèche bas"};
	static const char proceed[] = "ENTER : continuer";
	char text[24];
	if (boot.faults & BIT_OF(FAULT_MODEL)) {
		/* app_init a mis en service la première mémoire lisible, ou un modèle neuf */
		memcpy(text, "Mémoire 00 en service", sizeof "Mémoire 00 en service");
		char *const number = strchr(text, '0');
		number[0] = (char)('0' + (settings.model + 1U) / 10U % 10U);
		number[1] = (char)('0' + (settings.model + 1U) % 10U);
		ui_attention("Modèle illisible !", text, proceed);
	} else if (boot.faults & BIT_OF(FAULT_STICK))
		ui_attention("Organe en défaut", measure_names[boot.stick], proceed);
	else if (boot.faults & BIT_OF(FAULT_KEY))
		ui_attention("Touche tenue", boot.key <= KEY_MEMORY ? menus[boot.key - KEY_SETUP].title
		                                                    : lower_keys[boot.key - KEY_ASSIGN], proceed);
	else if (boot.calibration == NO_MEASURE)
		ui_attention("Étalonnage à faire", "Setup, Émetteur", proceed);
	else
		ui_attention("Étalonnage à refaire", measure_names[boot.calibration], proceed);
}

void boot_draw(void)
{
	char number[3];

	if (boot.step == BOOT_FAULTS) {
		draw_fault();
		return;
	}
	draw_big_centered(1U, "OpenRoyal");
	if (boot.silent) {
		draw_text_centered(18U, "Sans émission HF");
		draw_invert(16U, 17U, GFX_WIDTH - 32U, 9U);
	} else
		draw_text_centered(18U, "Royal evo  v" APP_VERSION);
	gfx_fill(0, 27U, GFX_WIDTH, 1U);

	/* Le modèle en service : pictogramme, numéro de mémoire, propriétaire cadré à droite, nom */
	draw_picture(2U, 30U, picture_of_template(model.template_id));
	number[0] = (char)('0' + (settings.model + 1U) / 10U % 10U);
	number[1] = (char)('0' + (settings.model + 1U) % 10U);
	number[2] = '\0';
	draw_text(40U, 30U, ICON_MEMORY);
	draw_text(48U, 30U, number);
#if MCU_F2618
	const uint8_t length = owner_shown(11U); /* de la colonne 66 au bord droit */
#else
	uint8_t length = MODEL_NAME_LENGTH;
	while (length && settings.owner[length - 1U] == ' ')
		--length;
	if (length > 11U)
		length = 11U;
#endif
	draw_text_n((uint8_t)(GFX_WIDTH - length * CELL_W), 30U, settings.owner, length);
	draw_text_n(40U, 39U, model.name, 15U);

	if (boot.notes)
		draw_text_centered(52U, boot.notes & NOTE_BATTERY ? "Accu faible !" : "Réglages d'usine");
}
