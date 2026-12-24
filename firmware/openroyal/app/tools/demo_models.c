/*
 * OpenRoyal - mémoires de démonstration : fabrique sur PC le contenu de la zone des réglages et modèles
 * (0x1A000-0x1FFFF sur le MSP430F2618, 0x1200-0x3DFF sur le MSP430F149), à écrire dans la radio par la sonde ou par
 * le chargeur.
 *
 *   1. reprend les modèles d'une sauvegarde de la Royal evo en firmware d'origine 1.40 (image de 0x1000 à 0xFFFF,
 *      telle que l'écrit tools/msp430_bmp.py) et les convertit en modèles OpenRoyal ;
 *   2. ajoute deux multirotors neufs, Pavo20 et Quad250 ;
 *   3. écrit le tout avec le code de stockage du firmware (store.c), relit l'image comme le fera la radio et
 *      dessine l'écran d'état de chaque modèle.
 *
 * Avec --base, part du contenu actuel d'une radio déjà en OpenRoyal : réglages, étalonnage et modèles existants
 * sont gardés, les modèles de démonstration prennent des mémoires libres. La sauvegarde peut être celle d'une radio
 * à MSP430F149 (61 440 octets depuis 0x1000) même quand l'image est fabriquée pour le MSP430F2618 : c'est ainsi que
 * les mémoires passent de l'ancien microcontrôleur au nouveau.
 *
 * Ce fichier ne contient aucune donnée Multiplex ni aucun réglage personnel : seulement la position des réglages
 * dans une page de modèle 1.40, lue dans les tables de menus de ce firmware. Les valeurs viennent de la sauvegarde
 * donnée à l'exécution. Ce qui n'a pas d'équivalent ou n'a pas été décodé est dit dans le compte rendu.
 *
 * usage: demo_models [--origine sauvegarde_1.40.bin] [--base dump_openroyal.bin] dossier_de_sortie
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app.h"
#include "../draw.h"
#include "../platform.h"
#include "../store.h"
#include "../ui.h"
#include "../../src/gfx.h"
#include "../sim/capture.h"

/* ====================================================================== matériel simulé */

static uint8_t flash[FLASH_SEGMENT_COUNT][FLASH_SEGMENT_SIZE];
static uint16_t now_ms;
/* Manches au neutre, gaz au ralenti dans les modes 1 et 4 (mesure 3 = V droit, inversé ; mesure 1 = V gauche),
 * curseur E en bas */
static uint16_t axes[7] = {2048, 300, 2048, 3800, 300, 2048, 0};
/* Interrupteurs au repos : 3 positions au milieu, 2 positions en haut, touches relâchées */
static const uint16_t mux[8] = {3800, 2470, 3800, 2470, 38, 38, 100, 0};

uint16_t tick_ms(void) { return now_ms; }
uint16_t adc_input(uint8_t index) { return axes[index]; }
uint16_t adc_mux(uint8_t channel) { return mux[channel]; }
bool adc_mux_new(uint8_t channel, uint16_t *raw) { *raw = mux[channel]; return true; }
uint16_t battery_centivolts(void) { return 742; }
void battery_calibrate(uint16_t gain) { (void)gain; }
uint16_t battery_gain_for(int16_t centivolts) { (void)centivolts; return 0; }
int16_t encoder_take(uint8_t index) { (void)index; return 0; }
void buzzer_tone(uint16_t hertz, uint16_t duration_ms) { (void)hertz; (void)duration_ms; }
void buzzer_pulse(uint16_t hertz, uint16_t duration_ms, uint16_t width_us) { (void)hertz; (void)duration_ms; (void)width_us; }
void buzzer_melody(const uint16_t *notes, uint8_t count) { (void)notes; (void)count; }
void led_set(bool on) { (void)on; }
bool power_switch_on(void) { return true; }
uint8_t clock_state(void) { return CLOCK_CRYSTAL; }
void power_shutdown(void) {}
void hf_uart_init(void) {}
void hf_uart_line(bool on) { (void)on; }
bool hf_uart_busy(void) { return false; }
void hf_uart_send(const uint8_t *data, uint8_t length) { (void)data; (void)length; }
bool hf_uart_read(uint8_t *byte) { (void)byte; return false; }
void hf_enable(bool on) { (void)on; }
void watchdog_kick(void) {}
void lcd_start(uint8_t contrast) { (void)contrast; }
void lcd_contrast(uint8_t contrast) { (void)contrast; }
void lcd_send_page(uint8_t page, const uint8_t *columns) { (void)page; (void)columns; }
void lcd_send_lines(uint8_t step, const uint8_t *buffer, uint8_t first, uint8_t count)
{
	(void)step; (void)buffer; (void)first; (void)count;
}
bool lcd_busy(void) { return false; }
void lcd_step(void) {}
void lcd_off(void) {}
const uint8_t *flash_segment(uint8_t segment) { return flash[segment]; }
uint8_t program_parts(program_part_s parts[PROGRAM_PARTS_MAX]) { (void)parts; return 0; } /* pas d'autotest ici */
uint16_t program_checksum(void) { return 0; }
void flash_erase(uint8_t segment) { memset(flash[segment], 0xff, FLASH_SEGMENT_SIZE); }
void flash_write(uint8_t segment, uint16_t offset, const uint8_t *data, uint16_t length)
{
	for (uint16_t i = 0; i < length; ++i)
		flash[segment][offset + i] &= data[i]; /* comme une vraie flash : on ne peut que passer des bits à 0 */
}

/* ====================================================================== sauvegarde du firmware d'origine */

/* Sauvegarde d'une radio à MSP430F149 : image de 0x1000 à 0xFFFF, réglages et modèles de 0x1200 à 0x3DFF */
#define DUMP_BASE  0x1000U
#define DUMP_SIZE  0xF000U
#define DATA_START 0x1200U
#define DATA_END   0x3E00U
/* Sauvegarde d'une radio à MSP430F2618 : image de 0x1000 à 0x1FFFF, réglages et modèles à partir de 0x1A000 */
#define DUMP_SIZE_F2618  0x1F000UL
#define DATA_START_F2618 0x1A000UL
#define DATA_END_F2618   0x20000UL
/* Notre zone, dans l'image fabriquée */
#define DATA_SIZE  (FLASH_SEGMENT_COUNT * FLASH_SEGMENT_SIZE)
#if MCU_F2618
#define OUT_START MAP_STORE_START
_Static_assert(MAP_STORE_START == DATA_START_F2618 && MAP_FLASH_END == DATA_END_F2618, "zone de stockage");
#else
#define OUT_START DATA_START
_Static_assert(DATA_START + DATA_SIZE == PROGRAM_START, "zone de stockage");
#endif

/* Page de 256 octets : premier octet = identifiant (1 à 20 : modèle ; 0x7D réglages ; 0x7E mixages), 0xFF = libre */
enum { EVO_PAGE = 256, EVO_ID_SETTINGS = 0x7d, EVO_ID_MIXERS = 0x7e, EVO_MODELS = 20 };

/* Position des réglages dans une page de modèle (firmware 1.40, tables de menus) */
enum {
	EVO_NAME = 0x02,       /* 16 caractères */
	EVO_TEMPLATE = 0x12,   /* 0 BASIC1, 1 BASIC2, 2 ACRO, 3 DELTA, 4 PLANEUR, 5 4-VOLETS, 6 HELImech, 7 HELIccpm */
	EVO_MODE = 0x13,       /* mode de pilotage - 1 */
	EVO_LIST = 0x14,       /* liste d'attribution */
	EVO_AXIS = 0x34,       /* ailerons, profondeur, direction : 11 octets chacun */
	EVO_AXIS_SIZE = 11,    /*   expo, pas de trim, trim x 4 phases, D/R, course x 4 phases */
	EVO_THROTTLE_STEP = 0x56, EVO_THROTTLE_TRIM = 0x57, EVO_THROTTLE_SLOW = 0x58,
	EVO_SPOILER_SLOW = 0x59, EVO_SPOILER_FIXED = 0x5a, /* valeur fixe x 4 phases, 0 = OFF */
	EVO_FLAP_SLOW = 0x5e, EVO_FLAP_FIXED = 0x5f,
	EVO_PHASE = 0x6c,      /* 4 phases : nom dans les 4 bits bas, 0x80 = verrouillée */
	EVO_MIXER = 0x70,      /* voilure fixe : 5 mixages de 11 octets (position de la définition, 5 parts a b) */
	EVO_MIXER_SIZE = 11,
	EVO_PITCH_CURVE = 0x70,/* hélicoptère : 6 points x 4 phases */
	EVO_COMBI = 0xa7, EVO_DIFF_MODE = 0xa8, EVO_DIFF = 0xa9, /* différentiel x 4 phases */
	EVO_GEAR_SLOW = 0xb3,
	EVO_SERVO = 0xb8,      /* 12 servos : source dans les 5 bits bas (1-13 fonction, 14 pas, 16+ mixage) */
	EVO_POINT = 0xc4,      /* P1 à P5, 12 servos chacun ; 0x80 = point inutilisé */
	EVO_SERVOS = 7,        /* voies de la Royal evo 7 */
	EVO_OWNER = 0x08,      /* page de réglages : nom du propriétaire */
	EVO_DEFINITION = 0x02, /* page de mixages : 14 définitions de 18 octets (nom, 5 parts : options, source) */
	EVO_DEFINITION_SIZE = 18,
};

static uint8_t origin[DUMP_SIZE];
static bool origin_loaded;

static const uint8_t *origin_page(const uint8_t id)
{
	for (uint32_t address = DATA_START; origin_loaded && address < DATA_END; address += EVO_PAGE)
		if (origin[address - DUMP_BASE] == id)
			return &origin[address - DUMP_BASE];
	return NULL;
}

static bool load(const char *path, uint8_t *buffer, size_t size)
{
	FILE *const file = fopen(path, "rb");
	if (!file) {
		perror(path);
		return false;
	}
	const size_t got = fread(buffer, 1, size + 1, file); /* + 1 : un fichier plus long est refusé aussi */
	fclose(file);
	if (got != size) {
		fprintf(stderr, "%s : %zu octets attendus (image de 0x1000 a 0xFFFF)\n", path, size);
		return false;
	}
	return true;
}

/* Zone des réglages et modèles d'une sauvegarde de radio en OpenRoyal, de l'un ou l'autre microcontrôleur, copiée
 * au début de notre zone (les enregistrements ne dépendent pas de leur place). Rend faux si le fichier n'est ni l'un
 * ni l'autre, ou si sa zone ne tient pas dans la nôtre. */
static bool load_base(const char *path)
{
	static uint8_t base[DUMP_SIZE_F2618 + 1U];
	FILE *const file = fopen(path, "rb");
	if (!file) {
		perror(path);
		return false;
	}
	const size_t got = fread(base, 1, sizeof base, file);
	fclose(file);
	size_t from, length;
	if (got == DUMP_SIZE) {
		from = DATA_START - DUMP_BASE;
		length = DATA_END - DATA_START;
	} else if (got == DUMP_SIZE_F2618) {
		from = DATA_START_F2618 - DUMP_BASE;
		length = DATA_END_F2618 - DATA_START_F2618;
	} else {
		fprintf(stderr, "%s : %zu octets ; une sauvegarde fait %u octets (MSP430F149, 0x1000 a 0xFFFF) ou %lu "
		                "(MSP430F2618, 0x1000 a 0x1FFFF)\n", path, got, (unsigned)DUMP_SIZE, (unsigned long)DUMP_SIZE_F2618);
		return false;
	}
	/* Seuls les segments occupés sont repris, tassés au début de notre zone */
	size_t used = 0;
	for (size_t offset = 0; offset < length; offset += FLASH_SEGMENT_SIZE) {
		bool blank = true;
		for (size_t i = 0; i < FLASH_SEGMENT_SIZE && blank; ++i)
			blank = base[from + offset + i] == 0xffU;
		if (blank)
			continue;
		if (used >= FLASH_SEGMENT_COUNT) {
			fprintf(stderr, "%s : plus de segments occupes que la zone de cette radio n'en a (%u)\n", path,
			        (unsigned)FLASH_SEGMENT_COUNT);
			return false;
		}
		memcpy(flash[used++], &base[from + offset], FLASH_SEGMENT_SIZE);
	}
	return true;
}

/* ====================================================================== conversion */

static int8_t limit(const int value, const int low, const int high)
{
	return (int8_t)(value < low ? low : value > high ? high : value);
}

static void note(const char *text)
{
	printf("      - %s\n", text);
}

/* Définition de mixage d'origine -> définition OpenRoyal. Les parts d'ailerons, et de direction dans un mixage
 * d'empennage en V, changent de sens d'un servo au suivant, comme dans les mixages d'usine d'OpenRoyal. */
static bool convert_definition(const uint8_t *evo, mixer_definition_s *definition)
{
	static const uint8_t types[6] = {PART_SYMMETRIC, PART_ASYMMETRIC, PART_ONE_SIDED_CURVE, PART_ONE_SIDED_DEAD,
	                                 PART_SYMMETRIC_DEAD, PART_ONE_SIDED_OFFSET};
	bool known = true, elevator = false;
	memset(definition, 0, sizeof *definition);
	memcpy(definition->name, evo, MIXER_NAME_LENGTH);
	for (uint8_t part = 0; part < MIXER_PARTS; ++part)
		if ((evo[9 + 2 * part] & 0x1fU) == FN_ELEVATOR)
			elevator = true;
	for (uint8_t part = 0; part < MIXER_PARTS; ++part) {
		const uint8_t options = evo[8 + 2 * part], code = evo[9 + 2 * part] & 0x1fU;
		uint8_t source;
		if (code == 0)
			continue;
		if (code <= FN_AUX2)
			source = code;
		else if (code == 0x0f)
			source = FN_ELEVATOR | SOURCE_NO_TRIM; /* « Prof.-Tr » */
		else if (code == 0x11)
			source = FN_THROTTLE | SOURCE_NO_TRIM; /* « Gaz -Tr » */
		else {
			known = false;
			continue;
		}
		if ((options >> 4) > 5U || (options & 0x0fU) > 3U) {
			known = false;
			continue;
		}
		const bool alternate = source == FN_AILERON || (source == FN_RUDDER && elevator);
		definition->part[part].source = source;
		definition->part[part].options = PART_OPTIONS(types[options >> 4], alternate, options & 0x0fU);
	}
	return known;
}

/* Valeurs a et b d'une part : mêmes conventions des deux côtés, sauf le décalage, qui donne ici une position */
static void convert_values(const uint8_t type, const int8_t a, const int8_t b, int8_t *out)
{
	out[0] = limit(a, -100, 100);
	out[1] = limit(type == PART_ONE_SIDED_OFFSET ? a + b : b, -100, 100);
}

static mixer_definition_s table[MIXER_DEFINITIONS];
static bool table_changed;

/* Longueur d'un nom de mixage sans son remplissage, espaces ou zéros */
static uint8_t name_length(const char *name)
{
	uint8_t length = MIXER_NAME_LENGTH;
	while (length && (name[length - 1U] == ' ' || name[length - 1U] == '\0'))
		--length;
	return length;
}

static bool same_name(const char *a, const char *b)
{
	return name_length(a) == name_length(b) && !memcmp(a, b, name_length(a));
}

static bool part_used(const mixer_part_s *part)
{
	return (part->source & SOURCE_FUNCTION) != FN_NONE;
}

/*
 * Range dans `mixer` les valeurs d'un mixage d'origine. La définition retenue est une définition de la table dont
 * chaque part réglée (a ou b non nul) a une part identique, de préférence celle du même nom ; une part à zéro ne
 * produit rien quel que soit son type, elle n'a donc pas à correspondre. À défaut, la définition d'origine est
 * ajoutée dans un rang vide.
 */
static bool place_mixer(const mixer_definition_s *wanted, const int8_t values[MIXER_PARTS][2], model_mixer_s *mixer)
{
	/* Passe 0 : définition du même nom ; passe 1 : n'importe laquelle ; passe 2 : rang vide, hors mixages d'usine */
	for (uint8_t pass = 0; pass < 3U; ++pass) {
		for (uint8_t rank = 0; rank < MIXER_DEFINITIONS; ++rank) {
			const mixer_definition_s *const candidate = &table[rank];
			uint8_t target[MIXER_PARTS];
			bool fits = true, any = false;
			for (uint8_t part = 0; part < MIXER_PARTS; ++part)
				any = any || part_used(&candidate->part[part]);
			if (pass < 2U && (!any || (pass == 0U && !same_name(candidate->name, wanted->name))))
				continue;
			if (pass == 2U) {
				if (any || rank <= MIXER_TANK)
					continue;
				table[rank] = *wanted;
				/* Deux mixages du même nom se confondraient dans les menus : « FLAP+ » devient « FLAP+2 » */
				for (uint8_t other = 0; other < MIXER_DEFINITIONS; ++other)
					if (other != rank && same_name(table[other].name, wanted->name)) {
						const uint8_t end = name_length(wanted->name);
						table[rank].name[end < MIXER_NAME_LENGTH ? end : MIXER_NAME_LENGTH - 1U] = '2';
						break;
					}
				table_changed = true;
			}
			for (uint8_t part = 0; part < MIXER_PARTS && fits; ++part) {
				target[part] = MIXER_PARTS;
				if (!part_used(&wanted->part[part]) || (!values[part][0] && !values[part][1]))
					continue;
				for (uint8_t other = 0; other < MIXER_PARTS; ++other)
					if (table[rank].part[other].source == wanted->part[part].source
					    && table[rank].part[other].options == wanted->part[part].options)
						target[part] = other;
				fits = target[part] < MIXER_PARTS;
			}
			if (!fits)
				continue;
			memset(mixer, 0, sizeof *mixer);
			mixer->definition = rank;
			for (uint8_t part = 0; part < MIXER_PARTS; ++part)
				if (target[part] < MIXER_PARTS)
					convert_values(wanted->part[part].options & PART_TYPE_MASK, values[part][0], values[part][1],
					               mixer->value[target[part]]);
			return true;
		}
	}
	return false;
}

/* Courbe d'un servo : P1 à P5 d'origine. Un point inutilisé vaut 0x80 : P2 et P4 pour une courbe à 3 points, P3
 * aussi pour 2 points. Les points laissés de côté sont alignés sur les autres. */
static void convert_servo(const uint8_t *page, const uint8_t index, servo_settings_s *servo)
{
	int8_t point[5];
	bool unused[5];
	for (uint8_t k = 0; k < 5U; ++k) {
		const uint8_t raw = page[EVO_POINT + 12 * k + index];
		unused[k] = raw == 0x80U;
		point[k] = limit((int8_t)raw, -110, 110);
	}
	servo->points = unused[2] ? 2U : unused[1] || unused[3] ? 3U : 5U;
	if (servo->points == 2U)
		point[2] = (int8_t)((point[0] + point[4]) / 2);
	if (servo->points != 5U) {
		point[1] = (int8_t)((point[0] + point[2]) / 2);
		point[3] = (int8_t)((point[2] + point[4]) / 2);
	}
	memcpy(servo->point, point, sizeof point);
	servo->trim = 0;
}

static const char *const evo_templates[8] = {"BASIC 1", "BASIC 2", "ACRO", "DELTA", "PLANEUR", "4-VOLETS", "HELImech",
                                             "HELIccpm"};

/* Trims, expo, D/R et courses des trois axes. `single` : hélicoptère repris en multirotor, qui n'a qu'une phase
 * en service : les réglages de la première phase d'origine servent pour les quatre. */
static void convert_axes(const uint8_t *page, model_s *out, const bool single)
{
	for (uint8_t axis = 0; axis < 3U; ++axis) {
		const uint8_t *const block = page + EVO_AXIS + EVO_AXIS_SIZE * axis;
		out->trim_step[axis] = block[1] & 3U;
		out->dual_rate[axis] = (uint8_t)limit(block[6], 10, 100);
		for (uint8_t phase = 0; phase < FLIGHT_PHASES; ++phase) {
			const uint8_t from = single ? 0U : phase;
			out->phase[phase].expo[axis] = limit((int8_t)block[0], -100, 100);
			out->phase[phase].trim[axis] = limit((int8_t)block[2 + from], -TRIM_STEPS, TRIM_STEPS);
			out->phase[phase].travel[axis] = (uint8_t)limit(block[7 + from], 0, 100);
		}
	}
}

static void convert_plane(const uint8_t *page, const uint8_t *definitions, model_s *out)
{
	char text[160];

	/* Trois phases sur la Royal evo ; la quatrième reste celle du modèle de base, verrouillée */
	uint8_t locked = out->phase_locked & 0x08U;
	for (uint8_t phase = 0; phase < 3U; ++phase) {
		const uint8_t raw = page[EVO_PHASE + phase];
		if ((raw & 0x0fU) < 13U)
			out->phase_name[phase] = raw & 0x0fU;
		if (raw & 0x80U)
			locked |= (uint8_t)(1U << phase);
	}
	out->phase_locked = locked;
	convert_axes(page, out, false);

	out->trim_step[TRIM_AXIS_THROTTLE] = page[EVO_THROTTLE_STEP] & 3U;
	out->throttle_trim = limit((int8_t)page[EVO_THROTTLE_TRIM], -TRIM_STEPS, TRIM_STEPS);
	out->slow[SLOW_THROTTLE] = (uint8_t)limit(page[EVO_THROTTLE_SLOW], 0, 60);
	out->slow[SLOW_SPOILER] = (uint8_t)limit(page[EVO_SPOILER_SLOW], 0, 60);
	out->slow[SLOW_FLAP] = (uint8_t)limit(page[EVO_FLAP_SLOW], 0, 60);
	out->slow[SLOW_GEAR] = (uint8_t)limit(page[EVO_GEAR_SLOW], 0, 60);
	if (page[EVO_DIFF_MODE] <= DIFFERENTIAL_SPOILER)
		out->differential_mode = page[EVO_DIFF_MODE];
	for (uint8_t phase = 0; phase < FLIGHT_PHASES; ++phase) {
		const int8_t spoiler = (int8_t)page[EVO_SPOILER_FIXED + phase], flap = (int8_t)page[EVO_FLAP_FIXED + phase];
		out->phase[phase].fixed_spoiler = spoiler ? limit(spoiler, -100, 100) : FIXED_VALUE_OFF;
		out->phase[phase].fixed_flap = flap ? limit(flap, -100, 100) : FIXED_VALUE_OFF;
		out->phase[phase].combi = limit((int8_t)page[EVO_COMBI], -100, 100);
		out->phase[phase].differential = limit((int8_t)page[EVO_DIFF + phase], -100, 100);
	}

	/* Mixages : seuls ceux qu'un servo utilise sont repris, au même rang dans le modèle */
	int8_t slot_of_mixer[14];
	memset(slot_of_mixer, -1, sizeof slot_of_mixer);
	for (uint8_t slot = 0; slot < MODEL_MIXERS; ++slot) {
		const uint8_t *const block = page + EVO_MIXER + EVO_MIXER_SIZE * slot;
		if (block[0] < 0x0aU || (block[0] - 0x0aU) % EVO_DEFINITION_SIZE || (block[0] - 0x0aU) / EVO_DEFINITION_SIZE >= 14U)
			continue;
		const uint8_t index = (uint8_t)((block[0] - 0x0aU) / EVO_DEFINITION_SIZE);
		bool used = false;
		for (uint8_t servo = 0; servo < EVO_SERVOS; ++servo)
			used = used || (page[EVO_SERVO + servo] & 0x1fU) == 0x10U + index;
		if (!used || !definitions)
			continue;
		mixer_definition_s wanted;
		int8_t values[MIXER_PARTS][2];
		const bool known = convert_definition(definitions + EVO_DEFINITION + EVO_DEFINITION_SIZE * index, &wanted);
		memcpy(values, block + 1, sizeof values);
		if (!place_mixer(&wanted, values, &out->mixer[slot])) {
			snprintf(text, sizeof text, "mixage %.8s : plus de rang libre dans la table des mixages, non repris", wanted.name);
			note(text);
			continue;
		}
		slot_of_mixer[index] = (int8_t)slot;
		snprintf(text, sizeof text, "mixage %u : %.8s", slot + 1U, table[out->mixer[slot].definition].name);
		for (uint8_t part = 0; part < MIXER_PARTS; ++part) {
			const mixer_part_s *const definition = &table[out->mixer[slot].definition].part[part];
			const int8_t *const value = out->mixer[slot].value[part];
			if (part_used(definition) && (value[0] || value[1])) {
				static const char *const names[] = {"-", "Ail", "Prof", "Dir", "Gaz", "Spoiler", "Flap"};
				const uint8_t fn = definition->source & SOURCE_FUNCTION;
				const size_t length = strlen(text);
				snprintf(text + length, sizeof text - length, ", %s%s %d/%d", fn < 7U ? names[fn] : "?",
				         definition->source & SOURCE_NO_TRIM ? "-Tr" : "", value[0], value[1]);
			}
		}
		note(text);
		if (!known)
			note("  une part de ce mixage a une source ou une option inconnue : elle est laissee de cote");
	}

	for (uint8_t index = 0; index < MODEL_SERVOS; ++index) {
		servo_settings_s *const servo = &out->servo[index];
		servo->source = FN_NONE;
		if (index >= EVO_SERVOS)
			continue;
		const uint8_t code = page[EVO_SERVO + index] & 0x1fU;
		if (code >= 0x10U && code < 0x10U + 14U && slot_of_mixer[code - 0x10U] >= 0)
			servo->source = (uint8_t)(SERVO_SOURCE_MIXER | slot_of_mixer[code - 0x10U]);
		else if (code >= FN_AILERON && code <= FN_AUX2)
			servo->source = code;
		else if (code) {
			snprintf(text, sizeof text, "servo %u : source d'origine %u sans equivalent, servo laisse libre", index + 1U, code);
			note(text);
		}
		convert_servo(page, index, servo);
	}
}

/*
 * Hélicoptère d'origine repris en multirotor : la voie « Pas » (le manche, avec sa courbe à 6 points) devient la
 * voie des gaz, dont la courbe de servo à 5 points reprend la courbe de pas de la première phase ; la voie des gaz
 * de l'hélicoptère (courbe de gaz, limiteur) n'a pas d'équivalent et devient AUX1.
 */
static void convert_heli(const uint8_t *page, model_s *out)
{
	char text[160];
	convert_axes(page, out, true);
	for (uint8_t index = 0; index < MODEL_SERVOS; ++index) {
		servo_settings_s *const servo = &out->servo[index];
		servo->source = FN_NONE;
		if (index >= EVO_SERVOS)
			continue;
		const uint8_t code = page[EVO_SERVO + index] & 0x1fU;
		convert_servo(page, index, servo);
		if (code == 0x0eU) { /* pas */
			/* Points de la courbe de pas à -100, -60, -20, +20, +60, +100 % ; ceux du servo à -100, -50, 0, +50, +100 */
			int8_t pitch[6];
			for (uint8_t k = 0; k < 6U; ++k)
				pitch[k] = limit((int8_t)page[EVO_PITCH_CURVE + 4 * k], -100, 100);
			servo->source = FN_THROTTLE;
			servo->points = 5U;
			servo->point[0] = pitch[0];
			servo->point[1] = (int8_t)((3 * pitch[1] + pitch[2]) / 4);
			servo->point[2] = (int8_t)((pitch[2] + pitch[3]) / 2);
			servo->point[3] = (int8_t)((pitch[3] + 3 * pitch[4]) / 4);
			servo->point[4] = pitch[5];
			snprintf(text, sizeof text, "voie %u : gaz (voie du pas d'origine), courbe %d %d %d %d %d %%", index + 1U,
			         servo->point[0], servo->point[1], servo->point[2], servo->point[3], servo->point[4]);
			note(text);
		} else if (code == 0x10U) { /* mixage de rotor de queue : la direction */
			servo->source = FN_RUDDER;
		} else if (code == FN_THROTTLE) {
			servo->source = FN_AUX1;
			snprintf(text, sizeof text, "voie %u : gaz de l'helicoptere (courbe de gaz, limiteur) sans equivalent, devient AUX1",
			         index + 1U);
			note(text);
		} else if (code >= FN_AILERON && code <= FN_AUX2) {
			servo->source = code;
		} else if (code) {
			snprintf(text, sizeof text, "voie %u : source d'origine %u sans equivalent, voie laissee libre", index + 1U, code);
			note(text);
		}
	}
}

/* Modèle d'origine -> modèle OpenRoyal ; false si la page n'est pas exploitable */
static bool convert_model(const uint8_t *page, const uint8_t *definitions, model_s *out)
{
	static const uint8_t templates[8] = {TEMPLATE_BASIC, TEMPLATE_BASIC, TEMPLATE_ACRO, TEMPLATE_DELTA, TEMPLATE_GLIDER,
	                                     TEMPLATE_4FLAPS, TEMPLATE_MULTI, TEMPLATE_MULTI};
	char name[MODEL_NAME_LENGTH + 1U], text[160];
	const uint8_t type = page[EVO_TEMPLATE];
	if (type >= 8U)
		return false;
	for (uint8_t i = 0; i < MODEL_NAME_LENGTH; ++i) {
		const uint8_t code = page[EVO_NAME + i];
		name[i] = code >= 0x20U && code < 0x7fU ? (char)code : ' '; /* noms d'OpenRoyal : ASCII seulement */
	}
	name[MODEL_NAME_LENGTH] = '\0';
	const bool heli = type >= 6U;
	model_from_template(out, (template_id_e)templates[type], ORDER_MPX, name);
	memcpy(out->name, name, MODEL_NAME_LENGTH);
	out->stick_mode = page[EVO_MODE] < 4U ? (uint8_t)(page[EVO_MODE] + 1U) : 1U;
	out->assignment = heli ? 2U : template_category(out->template_id) == CATEGORY_GLIDER ? 1U : 0U;
	snprintf(text, sizeof text, "modele de base %s, mode %u, liste d'attribution %s", evo_templates[type], out->stick_mode,
	         heli ? "MULTI" : out->assignment ? "PLANEUR" : "MOTEUR");
	note(text);
	if (!heli && page[EVO_LIST] != out->assignment) {
		snprintf(text, sizeof text, "la liste d'attribution d'origine (n%u) n'est pas reprise : organes a verifier",
		         page[EVO_LIST] + 1U);
		note(text);
	}
	if (heli)
		convert_heli(page, out);
	else
		convert_plane(page, definitions, out);
	/* Une fonction sans organe dans la liste d'attribution vaut 0 : sa voie reste au point milieu de sa courbe.
	 * À signaler, la liste d'origine (qui n'est pas reprise) pouvait lui donner un interrupteur. */
	for (uint8_t index = 0; index < EVO_SERVOS; ++index) {
		static const char *const names[FN_COUNT] = {"", "Aileron", "Profondeur", "Direction", "Gaz", "Spoiler", "Flap", "Train",
		                                            "Crochet", "Frein", "Gyro", "Melange", "AUX1", "AUX2"};
		const servo_settings_s *const servo = &out->servo[index];
		const uint8_t fn = servo->source;
		if (fn == FN_NONE || fn >= FN_COUNT || (settings.list[out->assignment].control[fn] & CTRL_MASK) != CTRL_NONE)
			continue;
		snprintf(text, sizeof text, "voie %u : %s n'a pas d'organe dans cette liste, la voie reste a %+d %% (courbe %d / %d / %d)",
		         index + 1U, names[fn], servo->point[2], servo->point[0], servo->point[2], servo->point[4]);
		note(text);
	}
	return true;
}

/* ====================================================================== écriture */

static bool save_record(const uint8_t type, const uint8_t id, const void *a, const uint16_t a_length, const void *b,
                        const uint16_t b_length)
{
	const store_part_s parts[3] = {{a, a_length}, {b, b_length}, {a, 0}};
	if (!store_save_parts(type, id, parts))
		return false;
	store_flush();
	return !store_failed() && store_find(type, id, NULL) != NULL;
}

static uint8_t placed[STORE_MODELS], placed_count;

/* Range un modèle dans la mémoire voulue si elle est libre, sinon dans la première mémoire libre qui suit */
static bool save_model(const model_s *wanted, const uint8_t preferred, const bool replace)
{
	static const model_extra_s extra = {.digi = {{.menu = DIGI_NONE}, {.menu = DIGI_NONE}}};
	uint8_t memory = preferred % STORE_MODELS;
	/* Déjà dans la radio sous ce nom (outil relancé, modèle retouché depuis) : on n'y touche pas */
	for (uint8_t other = 0; other < STORE_MODELS && !replace; ++other) {
		const model_s *const stored = store_find(RECORD_MODEL, other, NULL);
		bool same = stored != NULL;
		for (uint8_t i = 0; same && i < MODEL_NAME_LENGTH; ++i) {
			const char a = stored->name[i] ? stored->name[i] : ' ', b = wanted->name[i] ? wanted->name[i] : ' ';
			same = a == b;
		}
		if (same) {
			printf("      -> deja en memoire %02u, laisse tel quel\n", other + 1U);
			return false;
		}
	}
	for (uint8_t tries = 0; tries < STORE_MODELS && model_exists(memory) && !replace; ++tries)
		memory = (uint8_t)((memory + 1U) % STORE_MODELS);
	if (model_exists(memory) && !replace) {
		printf("      ! plus de memoire libre, modele non enregistre\n");
		return false;
	}
	if (!save_record(RECORD_MODEL, memory, wanted, sizeof *wanted, &extra, sizeof extra)) {
		printf("      ! enregistrement impossible\n");
		return false;
	}
	placed[placed_count++] = memory;
	printf("      -> memoire %02u\n", memory + 1U);
	return true;
}

static void write_outputs(const char *directory)
{
	char path[600];
	snprintf(path, sizeof path, "%s/openroyal-demo.bin", directory);
	FILE *file = fopen(path, "wb");
	if (!file || fwrite(flash, 1, sizeof flash, file) != sizeof flash) {
		perror(path);
		exit(1);
	}
	fclose(file);
	snprintf(path, sizeof path, "%s/openroyal-demo.hex", directory);
	file = fopen(path, "w");
	if (!file) {
		perror(path);
		exit(1);
	}
	const uint8_t *const bytes = &flash[0][0];
	uint32_t upper = 0; /* 16 bits de poids fort de l'adresse, annoncés par un enregistrement de type 04 */
	for (uint32_t offset = 0; offset < DATA_SIZE; offset += 16U) {
		const uint32_t address = OUT_START + offset;
		if (address >> 16 != upper) {
			upper = address >> 16;
			fprintf(file, ":02000004%04X%02X\n", (unsigned)upper, (uint8_t)-(uint8_t)(6U + (upper >> 8) + upper));
		}
		bool blank = true;
		for (uint8_t i = 0; i < 16U && blank; ++i)
			blank = bytes[offset + i] == 0xffU;
		if (blank)
			continue; /* flash vierge : rien à écrire */
		uint8_t sum = (uint8_t)(16U + (uint8_t)(address >> 8) + (uint8_t)address);
		fprintf(file, ":10%04X00", (unsigned)(address & 0xffffU));
		for (uint8_t i = 0; i < 16U; ++i) {
			fprintf(file, "%02X", bytes[offset + i]);
			sum = (uint8_t)(sum + bytes[offset + i]);
		}
		fprintf(file, "%02X\n", (uint8_t)-sum);
	}
	fprintf(file, ":00000001FF\n");
	fclose(file);
}

/* Écran d'état du modèle en service, tel que la radio le dessinera */
static void shot(const char *directory, const uint8_t memory)
{
	char path[600], name[MODEL_NAME_LENGTH + 1U];
	uint8_t length = 0;
	for (uint8_t i = 0; i < MODEL_NAME_LENGTH; ++i) {
		const char c = model.name[i];
		name[i] = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '_';
		if (model.name[i] != ' ')
			length = (uint8_t)(i + 1U);
	}
	name[length] = '\0';
	for (unsigned step_index = 0; step_index < DRAW_STEPS; ++step_index) {
		draw_begin((uint8_t)step_index);
		status_draw(0);
		capture_step(step_index);
	}
	snprintf(path, sizeof path, "%s/ecrans/%02u_%s.pbm", directory, memory + 1U, name);
	FILE *const file = fopen(path, "w");
	if (!file) {
		perror(path);
		exit(1);
	}
	capture_write(file);
	fclose(file);
}

static void step(unsigned ticks)
{
	while (ticks--) {
		now_ms = (uint16_t)(now_ms + 10);
		app_control();
		app_run();
		for (int pass = 0; pass < 3; ++pass)
			app_idle();
	}
}

/* Relit l'image comme la radio à la mise en marche, puis met chaque modèle en service tour à tour */
static unsigned verify(const char *directory)
{
	unsigned failures = 0;
	if (store_scan() != STORE_READY) {
		printf("ECHEC : l'image n'est pas reconnue par le stockage\n");
		return 1;
	}
	ui_init();
	app_init();
	ui_skip_splash();
	hf_confirm();
	printf("\nRelecture de l'image, comme a la mise en marche :\n");
	for (uint8_t memory = 0; memory < STORE_MODELS; ++memory) {
		if (!model_exists(memory))
			continue;
		model_select(memory);
		/* Organes au repos selon l'étalonnage de la radio : manches et curseur F au neutre, curseur E en bas, manche
		 * des gaz au ralenti : vertical droit (modes 1 et 3, mesure inversée) ou gauche (modes 2 et 4) */
		const calibration_s *const c = &settings.calibration;
		const bool right = model.stick_mode == 1U || model.stick_mode == 3U;
		for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis)
			axes[axis] = c->center[axis];
		axes[4] = c->low[4];
		axes[3] = right ? c->high[3] : c->center[3];
		axes[1] = right ? c->center[1] : c->low[1];
		throttle_release();
		step(30);
		bool sane = settings.model == memory && model.template_id < TEMPLATE_COUNT;
		for (uint8_t servo = 0; servo < MODEL_SERVOS; ++servo)
			sane = sane && app.output[servo] <= CMD_LIMIT && app.output[servo] >= -CMD_LIMIT;
		printf("  memoire %02u  %.16s  voies 1-8 au repos :", memory + 1U, model.name);
		for (uint8_t servo = 0; servo < 8U; ++servo)
			printf(" %+4d", (app.output[servo] * 100) / CMD_FULL);
		printf(" %%%s\n", sane ? "" : "   ECHEC");
		failures += !sane;
		shot(directory, memory);
	}
	return failures;
}

/* ====================================================================== programme */

static void new_multirotor(const char *name, const uint8_t memory, const uint16_t alarm_seconds, const uint8_t mode)
{
	model_s created;
	char text[120];
	printf("  %s (neuf)\n", name);
	model_from_template(&created, TEMPLATE_MULTI, template_default_order(TEMPLATE_MULTI), name);
	memset(created.name, ' ', MODEL_NAME_LENGTH);
	memcpy(created.name, name, strlen(name));
	created.stick_mode = mode;
	created.assignment = 2U; /* liste MULTI */
	created.timer_alarm[TIMER_SUM] = alarm_seconds;
	snprintf(text, sizeof text, "multirotor, voies A E T R + AUX1 AUX2 Train Gyro, mode %u, alarme du chrono %u min", mode,
	         alarm_seconds / 60U);
	note(text);
	save_model(&created, memory, false);
}

int main(int argc, char **argv)
{
	const char *origin_path = NULL, *base_path = NULL, *directory = NULL;
	for (int i = 1; i < argc; ++i) {
		if (!strcmp(argv[i], "--origine") && i + 1 < argc)
			origin_path = argv[++i];
		else if (!strcmp(argv[i], "--base") && i + 1 < argc)
			base_path = argv[++i];
		else if (argv[i][0] != '-' && !directory)
			directory = argv[i];
		else
			directory = NULL, i = argc;
	}
	if (!directory) {
		fprintf(stderr, "usage: %s [--origine sauvegarde_1.40.bin] [--base dump_openroyal.bin] dossier_de_sortie\n", argv[0]);
		return 2;
	}

	/* --- zone de départ --- */
	memset(flash, 0xff, sizeof flash);
	if (base_path && !load_base(base_path))
		return 1;
	const store_state_e state = store_scan();
	if (state == STORE_FOREIGN) {
		fprintf(stderr, "La zone des reglages de %s contient autre chose que des enregistrements OpenRoyal\n"
		                "(firmware d'origine ?). Rien n'est fabrique : mettre d'abord la radio en OpenRoyal.\n", base_path);
		return 1;
	}
	const bool fresh = state == STORE_BLANK;
	uint16_t stored_length = 0;
	/* Comme app_init : les réglages d'une version antérieure, plus courts, se relisent */
	if (!fresh && (!store_find(RECORD_SETTINGS, 0, &stored_length) || stored_length < SETTINGS_SIZE_MIN
	               || stored_length > sizeof settings)) {
		fprintf(stderr, "Les reglages de %s ne sont pas ceux de cette version du firmware (%u octets, %u a %u attendus).\n"
		                "Rien n'est fabrique : flasher d'abord cette version, la mettre en marche une fois, puis recommencer.\n",
		        base_path, stored_length, (unsigned)SETTINGS_SIZE_MIN, (unsigned)sizeof settings);
		return 1;
	}
	ui_init();
	app_init(); /* zone vierge : réglages d'usine et un premier modèle, comme à la première mise en marche */
	ui_skip_splash();
	printf("%s\n", fresh ? "Depart : zone vierge, reglages d'usine (etalonnage des manches a refaire sur la radio)."
	                     : "Depart : contenu de la radio. Reglages, etalonnage et modeles existants sont gardes.");
	memcpy(table, mixer_definitions(), sizeof table);
	if (!fresh) {
		/* Étalonnage de la radio, jugé comme le fait le firmware à la mise en marche (boot.c, inputs.c) : il doit avoir
		 * été fait par la page guidée, et chaque axe avoir une course suffisante de part et d'autre du neutre */
		static const char *const names[CALIBRATED_AXES] = {"manche droit, horizontal", "manche gauche, vertical",
		                                                   "manche gauche, horizontal", "manche droit, vertical",
		                                                   "curseur E", "curseur F"};
		const calibration_s *const c = &settings.calibration;
		bool complete = true;
		if (!(settings.flags & SET_CALIBRATED))
			printf("\nETALONNAGE A FAIRE sur la radio (Setup, Emetteur, Etalonnage) : elle le demande a chaque mise en marche.\n");
		for (uint8_t axis = 0; axis < CALIBRATED_AXES; ++axis) {
			const int below = c->center[axis] - c->low[axis], above = c->high[axis] - c->center[axis];
			if (calibration_axis(c, axis) == AXIS_GOOD)
				continue;
			if (complete)
				printf("\nETALONNAGE INCOMPLET dans la radio (Setup, Emetteur, Etalonnage : chaque organe aux deux butees) :\n");
			complete = false;
			printf("  %-26s bas %4u, neutre %4u, haut %4u : %s\n", names[axis], c->low[axis], c->center[axis], c->high[axis],
			       below < 64 && above < 64 ? "sans effet" : below < 64 ? "sans effet vers le bas ou la gauche de la mesure"
			       : above < 64 ? "sans effet vers le haut ou la droite de la mesure" : "course trop courte ou neutre hors du milieu");
		}
		/* Listes d'attribution 3 et 4 restées celles d'une version précédente (copies de la liste MOTEUR) : elles
		 * deviennent MULTI et SURFACE, que les multirotors attendent. Une liste retouchée n'est pas modifiée. */
		assignment_s old_default;
		assignment_default(&old_default, 0);
		for (uint8_t index = 2; index <= 3U; ++index)
			if (!memcmp(&settings.list[index], &old_default, sizeof old_default)) {
				assignment_default(&settings.list[index], index);
				printf("\nListe d'attribution %u : c'etait encore une copie de la liste MOTEUR, remplacee par %s.\n", index + 1U,
				       index == 2U ? "MULTI (armement sur N, mode de vol sur J)" : "SURFACE");
			}
	}

	/* --- modèles de la sauvegarde d'origine --- */
	uint8_t next = 0;
	if (origin_path) {
		if (!load(origin_path, origin, sizeof origin))
			return 1;
		origin_loaded = true;
		const uint8_t *const definitions = origin_page(EVO_ID_MIXERS);
		const uint8_t *const evo_settings = origin_page(EVO_ID_SETTINGS);
		printf("\nModeles repris de %s :\n", origin_path);
		for (uint8_t id = 1; id <= EVO_MODELS; ++id) {
			const uint8_t *const page = origin_page(id);
			model_s converted;
			if (!page)
				continue;
			printf("  %.16s (memoire %02u d'origine)\n", page + EVO_NAME, id);
			if (!convert_model(page, definitions, &converted)) {
				printf("      ! page illisible, modele non repris\n");
				continue;
			}
			/* Zone vierge : la mémoire 01 d'origine prend la place du modèle créé d'office à la première mise en marche */
			save_model(&converted, (uint8_t)(id - 1U), fresh && id == 1U);
			if (id > next)
				next = id;
		}
		/* Nom du propriétaire, si la radio n'en a pas encore */
		bool blank = true;
		for (uint8_t i = 0; i < MODEL_NAME_LENGTH; ++i)
			blank = blank && settings.owner[i] == ' ';
		if (blank && evo_settings) {
			for (uint8_t i = 0; i < MODEL_NAME_LENGTH; ++i) {
				const uint8_t code = evo_settings[EVO_OWNER + i];
				settings.owner[i] = code >= 0x20U && code < 0x7fU ? (char)code : ' ';
			}
			printf("\nNom du proprietaire repris : %.16s\n", settings.owner);
		}
	}

	/* --- deux multirotors neufs --- */
	printf("\nModeles ajoutes :\n");
	new_multirotor("Pavo20", next, 4U * 60U, 1U);
	new_multirotor("Quad250", (uint8_t)(next + 1U), 5U * 60U, 1U);

	/* --- table des mixages, réglages, ménage --- */
	if (table_changed && !save_record(RECORD_MIXERS, 0, table, sizeof table, table, 0)) {
		fprintf(stderr, "table des mixages : enregistrement impossible\n");
		return 1;
	}
	if (fresh && placed_count)
		settings.model = placed[0];
	if (!save_record(RECORD_SETTINGS, 0, &settings, sizeof settings, &settings, 0)) {
		fprintf(stderr, "reglages : enregistrement impossible\n");
		return 1;
	}
	while (store_collect()) /* les versions remplacées sont effacées : l'image ne contient que des segments utiles */
		;
	write_outputs(directory);

	unsigned used = 0;
	for (uint8_t segment = 0; segment < FLASH_SEGMENT_COUNT; ++segment)
		used += flash[segment][0] != 0xffU;
	printf("\nImage : %s/openroyal-demo.hex (0x%05lX-0x%05lX), %u segments occupes sur %u, %u modele(s) ajoute(s)%s\n",
	       directory, (unsigned long)OUT_START, (unsigned long)(OUT_START + DATA_SIZE - 1U), used,
	       (unsigned)FLASH_SEGMENT_COUNT, placed_count, table_changed ? ", table des mixages completee" : "");

	const unsigned failures = verify(directory);
	if (failures) {
		printf("%u verification(s) en echec\n", failures);
		return 1;
	}
	printf("toutes les memoires se relisent\n");
	return 0;
}
