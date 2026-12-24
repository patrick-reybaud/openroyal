/*
 * OpenRoyal - appareils CRSF : voir devices.h.
 *
 * Déroulement d'une lecture : la radio demande un paramètre par son numéro et un numéro de morceau ; l'appareil rend
 * ce morceau et le nombre de morceaux qui restent. La taille des morceaux est celle que l'appareil choisit : un
 * module ExpressLRS la réduit quand le débit série est faible devant sa cadence radio (6 octets à 115 200 bauds et
 * 250 Hz, 56 à 400 000 bauds), et un récepteur répond par la télémétrie, bien plus lentement. Rien ici ne suppose
 * donc une taille ni un délai : chaque demande est répétée tant que sa réponse n'est pas venue, puis abandonnée.
 */
#include <string.h>
#include "devices.h"
#include "../src/crsf.h"

#if DEVICES_ENABLED

#define TYPE_PING      0x28U
#define TYPE_INFO      0x29U
#define TYPE_ENTRY     0x2bU
#define TYPE_READ      0x2cU
#define TYPE_WRITE     0x2dU
#define TYPE_STATUS    0x2eU /* ExpressLRS */
#define TYPE_MSP_WRITE 0x7cU

#define ADDRESS_BROADCAST 0x00U
#define ORIGIN            CRSF_ADDRESS_RADIO

/* Écriture MSP portée par CRSF, comprise par ExpressLRS : réglages sans passer par les paramètres */
#define MSP_FIRST_FRAME  0x30U /* version 1, début de message */
#define MSP_ELRS_CONFIG  0x2dU
#define MSP_BIND_PHRASE  0x01U

#define ASSEMBLY_SIZE 256U /* plus long paramètre accepté ; au-delà, sa fin est ignorée */
#define RETRIES       4U
#define TIMEOUT_MODULE_MS 400U  /* le module répond en quelques trames */
#define TIMEOUT_REMOTE_MS 2500U /* un appareil du modèle répond par la télémétrie */
#define PING_PERIOD_MS    2000U
#define STATUS_PERIOD_MS  1000U
#define RELOAD_DELAY_MS   200U  /* de l'écriture d'une valeur à la relecture de ce qu'elle a pu changer */
#define QUERY_MIN_MS      200U  /* une commande en cours est interrogée au rythme que donne l'appareil, borné */
#define QUERY_MAX_MS      5000U
#define CLEAR_DELAY_MS    3000U /* durée d'affichage d'un refus du module avant de l'acquitter */
#define FIELD_CLEAR       0x2eU /* ExpressLRS : écrire ce numéro de paramètre acquitte les refus */
#define FLAGS_CRITICAL    0xe0U

typedef enum { PURPOSE_NONE, PURPOSE_LOAD, PURPOSE_FETCH, PURPOSE_COMMAND } purpose_e;

static dev_device_s devices[DEV_MAX];
static uint8_t device_count;
static dev_field_s fields[DEV_FIELDS];
static uint8_t stale[(DEV_FIELDS + 7U) / 8U]; /* paramètres à lire ou à relire */
/* Paramètre en cours de lecture ; garde la liste des choix pendant un réglage. Les ASSEMBLY_TAIL derniers octets
 * restent nuls : une chaîne se termine toujours dans le tampon, et les quelques octets lus après elle aussi. */
#define ASSEMBLY_TAIL 16U
static uint8_t assembly[ASSEMBLY_SIZE + ASSEMBLY_TAIL];
static dev_status_s status;

static struct {
	dev_state_e state;
	uint8_t device;         /* indice de l'appareil ouvert, DEV_MAX si aucun */
	uint8_t count;          /* paramètres suivis : min(annoncés, DEV_FIELDS) */
	bool scanning;
	bool ping_due;
	uint16_t ping_at, status_at, reload_at, clear_at;
	bool clear_armed;       /* un refus du module est affiché : il sera acquitté à clear_at */
	bool reload_wait;       /* une écriture vient de partir : la relecture attend reload_at */
	bool reload_arm;        /* armer ce délai au départ de l'écriture */
	/* lecture en cours */
	purpose_e purpose;
	uint8_t field, chunk;
	uint8_t remaining;      /* morceaux attendus après celui qu'on a demandé, 0xff : inconnu (premier morceau) */
	uint16_t length;        /* octets assemblés */
	bool waiting;           /* une demande est partie, sa réponse est attendue */
	uint16_t sent_at;
	uint8_t retries;
	/* écriture en attente d'émission */
	uint8_t write_field, write_length;
	uint8_t write_value[2];
	bool write_pending;
	bool closing;           /* fermeture demandée : elle attend le départ de l'écriture en cours */
	/* trame préparée d'avance (phrase de liaison) */
	uint8_t raw[DEV_FRAME], raw_length;
} dev;

static struct {
	uint8_t field, type;
	int16_t value, low, high;
	uint16_t options, units; /* positions dans `assembly` */
} edit;

static struct {
	uint8_t step;
	uint16_t query_ms;      /* délai avant la prochaine interrogation */
	uint16_t answered_at;
	bool query_due;
	char info[DEV_LINE + 1U];
} command;

/* ------------------------------------------------------------------ textes */

/* Copie d'un texte d'appareil, borné : seuls les caractères ASCII imprimables passent tels quels (les flèches
 * qu'ExpressLRS code en 0xC0 et 0xC1 deviennent ^ et v). Renvoie la longueur écrite ; `out` est terminé par 0. */
static uint8_t copy_text(char *const out, const uint8_t *text, const uint8_t limit, const uint8_t stop)
{
	uint8_t length = 0;
	while (*text && *text != stop && length < limit) {
		const uint8_t byte = *text++;
		out[length++] = byte == 0xc0U ? '^' : byte == 0xc1U ? 'v' : byte < 0x20U || byte > 0x7eU ? '?' : (char)byte;
	}
	out[length] = '\0';
	return length;
}

static uint8_t put_number(char *const out, int32_t value)
{
	char reversed[8];
	uint8_t count = 0, length = 0;
	if (value < 0) {
		out[length++] = '-';
		value = -value;
	}
	do {
		reversed[count++] = (char)('0' + value % 10);
		value /= 10;
	} while (value && count < sizeof reversed);
	while (count)
		out[length++] = reversed[--count];
	out[length] = '\0';
	return length;
}

static uint16_t be16(const uint8_t *const bytes)
{
	return (uint16_t)((uint16_t)bytes[0] << 8 | bytes[1]);
}

/* Fin d'une chaîne dans le tampon d'assemblage : position de son 0 terminal (le tampon en porte toujours un) */
static uint16_t string_end(uint16_t at)
{
	while (assembly[at])
		++at;
	return at;
}

/* Début du choix numéro `index` d'une liste « a;b;c », NULL s'il n'existe pas */
static const uint8_t *option_at(const uint8_t *options, uint8_t index)
{
	while (index && *options) {
		if (*options == ';')
			--index;
		++options;
	}
	return index ? NULL : options;
}

/* Un choix au texte vide n'est pas proposé par l'appareil dans sa configuration du moment */
static bool option_empty(const uint8_t index)
{
	const uint8_t *const option = option_at(&assembly[edit.options], index);
	return !option || !*option || *option == ';';
}

/* Valeur en clair du paramètre décrit par `edit` (qui pointe dans le tampon d'assemblage), `limit` caractères au
 * plus. Renvoie la longueur. */
static uint8_t value_text(char *const out, const uint8_t limit)
{
	uint8_t length = 0;
	out[0] = '\0';
	if (edit.type == DEV_SELECTION) {
		const uint8_t *const option = option_at(&assembly[edit.options], (uint8_t)edit.value);
		if (option)
			length = copy_text(out, option, limit, ';');
	} else {
		char digits[8];
		put_number(digits, edit.value);
		length = copy_text(out, (const uint8_t *)digits, limit, 0);
	}
	return (uint8_t)(length + copy_text(out + length, &assembly[edit.units], (uint8_t)(limit - length), 0));
}

/*
 * Décrit dans `edit` le paramètre qui vient d'être assemblé : nature, valeur, bornes, place de ses textes.
 * Disposition : dossier parent, nature, libellé, puis selon la nature
 *   nombre de 8 bits      valeur, minimum, maximum, défaut, unité
 *   nombre de 16 bits     les mêmes sur deux octets, poids fort en tête
 *   liste de choix        choix séparés par « ; », valeur, minimum, maximum, défaut, unité
 *   texte, information    le texte
 *   commande              étape, délai en centièmes de seconde, texte
 *   dossier               numéros de ses paramètres, terminés par 0xFF
 * Renvoie la position de ce qui suit le libellé.
 */
static uint16_t describe(void)
{
	const uint16_t at = (uint16_t)(string_end(2U) + 1U); /* après le libellé */
	edit.type = assembly[1] & (uint8_t)~DEV_HIDDEN;
	edit.value = edit.low = edit.high = 0;
	edit.options = at;
	edit.units = ASSEMBLY_SIZE; /* chaîne vide : queue du tampon, toujours nulle */
	if (at >= dev.length)
		return at;
	switch (edit.type) {
	case DEV_UINT8:
		edit.value = assembly[at];
		edit.low = assembly[at + 1U];
		edit.high = assembly[at + 2U];
		edit.units = (uint16_t)(at + 4U);
		break;
	case DEV_INT8:
		edit.value = (int8_t)assembly[at];
		edit.low = (int8_t)assembly[at + 1U];
		edit.high = (int8_t)assembly[at + 2U];
		edit.units = (uint16_t)(at + 4U);
		break;
	case DEV_UINT16: /* gardé sur 15 bits : au-delà de 32 767, la valeur est bornée */
	case DEV_INT16:
		edit.value = (int16_t)be16(&assembly[at]);
		edit.low = (int16_t)be16(&assembly[at + 2U]);
		edit.high = (int16_t)be16(&assembly[at + 4U]);
		if (edit.type == DEV_UINT16) {
			if (edit.value < 0)
				edit.value = 32767;
			if (edit.high < 0)
				edit.high = 32767;
		}
		edit.units = (uint16_t)(at + 8U);
		break;
	case DEV_SELECTION: {
		const uint16_t after = (uint16_t)(string_end(at) + 1U);
		edit.value = assembly[after];
		edit.low = assembly[after + 1U];
		edit.high = assembly[after + 2U];
		edit.units = (uint16_t)(after + 4U);
		break;
	}
	default:
		break;
	}
	if (edit.units > ASSEMBLY_SIZE)
		edit.units = ASSEMBLY_SIZE;
	return at;
}

/* Range libellé et valeur du paramètre assemblé dans la table */
static void store_field(const uint8_t id)
{
	dev_field_s *const field = &fields[id - 1U];
	char value[DEV_TEXT];
	const uint16_t at = describe();
	uint8_t length = 0;
	value[0] = '\0';
	switch (edit.type) {
	case DEV_UINT8:
	case DEV_INT8:
	case DEV_UINT16:
	case DEV_INT16:
	case DEV_SELECTION:
		length = value_text(value, DEV_TEXT - 3U);
		break;
	case DEV_STRING:
	case DEV_INFO:
		if (at < dev.length)
			length = copy_text(value, &assembly[at], DEV_TEXT - 3U, 0);
		break;
	default:
		break;
	}
	field->parent = assembly[0];
	field->type = assembly[1];
	/* Sans valeur à montrer, le libellé dispose de toute la ligne */
	const uint8_t label = copy_text(field->text, &assembly[2], length ? DEV_LABEL : DEV_LINE, 0);
	const uint8_t room = (uint8_t)(DEV_TEXT - 2U - label);
	if (length > room)
		length = room;
	memcpy(field->text + label + 1U, value, length);
	field->text[label + 1U + length] = '\0';
}

/* ------------------------------------------------------------------ table des paramètres */

static bool is_stale(const uint8_t id)
{
	return (stale[(id - 1U) >> 3] & (1U << ((id - 1U) & 7U))) != 0;
}

static void set_stale(const uint8_t id, const bool on)
{
	if (on)
		stale[(id - 1U) >> 3] |= (uint8_t)(1U << ((id - 1U) & 7U));
	else
		stale[(id - 1U) >> 3] &= (uint8_t)~(1U << ((id - 1U) & 7U));
}

/* Après une écriture : le paramètre, ses voisins du même dossier et le dossier lui-même sont à relire (un réglage
 * change souvent le texte des voisins et le titre du dossier) */
static void stale_around(const uint8_t id)
{
	const uint8_t parent = fields[id - 1U].parent;
	for (uint8_t other = 1U; other <= dev.count; ++other)
		if (fields[other - 1U].type != DEV_NONE && (fields[other - 1U].parent == parent || other == parent))
			set_stale(other, true);
	dev.reload_arm = true;
}

static uint8_t next_stale(void)
{
	for (uint8_t id = 1U; id <= dev.count; ++id)
		if (is_stale(id))
			return id;
	return 0;
}

const char *devices_label(const dev_field_s *const field)
{
	return field->text;
}

const char *devices_value(const dev_field_s *const field)
{
	return field->text + strlen(field->text) + 1U;
}

const dev_field_s *devices_field(const uint8_t id)
{
	if (!id || id > dev.count || fields[id - 1U].type == DEV_NONE)
		return NULL;
	return &fields[id - 1U];
}

static bool shown(const uint8_t id, const uint8_t folder)
{
	const dev_field_s *const field = &fields[id - 1U];
	return field->type != DEV_NONE && !(field->type & DEV_HIDDEN) && field->parent == folder;
}

uint8_t devices_rows(const uint8_t folder)
{
	uint8_t rows = 0;
	for (uint8_t id = 1U; id <= dev.count; ++id)
		if (shown(id, folder))
			++rows;
	return rows;
}

uint8_t devices_row(const uint8_t folder, uint8_t row)
{
	for (uint8_t id = 1U; id <= dev.count; ++id)
		if (shown(id, folder) && !row--)
			return id;
	return 0;
}

bool devices_editable(const uint8_t id)
{
	const dev_field_s *const field = devices_field(id);
	if (!field)
		return false;
	const uint8_t type = field->type & (uint8_t)~DEV_HIDDEN;
	return type <= DEV_INT16 || type == DEV_SELECTION;
}

uint8_t devices_loaded(void)
{
	uint8_t loaded = 0;
	for (uint8_t id = 1U; id <= dev.count; ++id)
		if (fields[id - 1U].type != DEV_NONE)
			++loaded;
	return loaded;
}

/* ------------------------------------------------------------------ appareils */

uint8_t devices_count(void)
{
	return device_count;
}

const dev_device_s *devices_get(const uint8_t index)
{
	return index < device_count ? &devices[index] : NULL;
}

uint8_t devices_find(const uint8_t address)
{
	for (uint8_t index = 0; index < device_count; ++index)
		if (devices[index].address == address)
			return index;
	return DEV_MAX;
}

const dev_device_s *devices_current(void)
{
	return dev.device < device_count ? &devices[dev.device] : NULL;
}

dev_state_e devices_state(void)
{
	return dev.state;
}

const dev_status_s *devices_status(void)
{
	return &status;
}

void devices_reset(void)
{
	memset(&dev, 0, sizeof dev);
	memset(&status, 0, sizeof status);
	memset(&command, 0, sizeof command);
	memset(&edit, 0, sizeof edit);
	device_count = 0;
	dev.device = DEV_MAX;
}

void devices_scan(const bool on)
{
	if (on && !dev.scanning)
		dev.ping_due = true; /* première interrogation sans attendre */
	dev.scanning = on;
}

static void transfer_stop(void)
{
	dev.purpose = PURPOSE_NONE;
	dev.waiting = false;
	dev.retries = 0;
}

static void transfer_start(const purpose_e purpose, const uint8_t field)
{
	dev.purpose = purpose;
	dev.field = field;
	dev.chunk = 0;
	dev.remaining = 0xffU;
	dev.length = 0;
	dev.waiting = false;
	dev.retries = 0;
}

void devices_open(const uint8_t index)
{
	if (index >= device_count)
		return;
	dev.device = index;
	dev.count = devices[index].fields > DEV_FIELDS ? DEV_FIELDS : devices[index].fields;
	for (uint8_t id = 1U; id <= DEV_FIELDS; ++id) {
		fields[id - 1U].type = DEV_NONE;
		set_stale(id, id <= dev.count);
	}
	dev.state = dev.count ? DEV_ST_LOADING : DEV_ST_READY;
	dev.write_pending = dev.closing = false;
	dev.reload_wait = dev.reload_arm = false;
	status.valid = false;
	transfer_stop();
}

void devices_close(void)
{
	if (dev.write_pending && dev.device < device_count) {
		dev.closing = true; /* la valeur qui vient d'être validée part d'abord (devices_poll) */
		return;
	}
	dev.closing = false;
	dev.device = DEV_MAX;
	dev.count = 0;
	dev.state = DEV_ST_IDLE;
	dev.write_pending = false;
	transfer_stop();
}

/* ------------------------------------------------------------------ réglage */

uint8_t devices_edited(void)
{
	return dev.state == DEV_ST_FETCHING || dev.state == DEV_ST_EDITING || dev.state == DEV_ST_COMMAND ? edit.field : 0;
}

void devices_edit(const uint8_t id)
{
	if (!devices_editable(id) || (dev.state != DEV_ST_READY && dev.state != DEV_ST_LOADING))
		return;
	/* La valeur est relue en entier : le tampon d'assemblage garde alors la liste des choix pendant le réglage */
	edit.field = id;
	transfer_start(PURPOSE_FETCH, id);
	dev.state = DEV_ST_FETCHING;
}

void devices_edit_step(int16_t steps)
{
	if (dev.state != DEV_ST_EDITING)
		return;
	while (steps) {
		const int16_t direction = steps > 0 ? 1 : -1;
		int16_t next = edit.value;
		do { /* les choix vides sont sautés */
			if ((direction > 0 && next >= edit.high) || (direction < 0 && next <= edit.low))
				return;
			next = (int16_t)(next + direction);
		} while (edit.type == DEV_SELECTION && option_empty((uint8_t)next));
		edit.value = next;
		steps = (int16_t)(steps - direction);
	}
}

void devices_edit_text(char *const out)
{
	out[0] = '\0';
	if (dev.state == DEV_ST_EDITING)
		value_text(out, DEV_LINE);
}

static void write_queue(const uint8_t field, const uint8_t first, const uint8_t second, const uint8_t length)
{
	dev.write_field = field;
	dev.write_value[0] = first;
	dev.write_value[1] = second;
	dev.write_length = length;
	dev.write_pending = true;
}

void devices_edit_commit(void)
{
	if (dev.state != DEV_ST_EDITING)
		return;
	if (edit.type == DEV_UINT16 || edit.type == DEV_INT16)
		write_queue(edit.field, (uint8_t)((uint16_t)edit.value >> 8), (uint8_t)edit.value, 2U);
	else
		write_queue(edit.field, (uint8_t)edit.value, 0, 1U);
	/* La ligne montre tout de suite la valeur choisie ; la relecture dira ce que l'appareil en a fait */
	dev_field_s *const field = &fields[edit.field - 1U];
	const uint8_t label = (uint8_t)strlen(field->text);
	value_text(field->text + label + 1U, (uint8_t)(DEV_TEXT - 2U - label));
	stale_around(edit.field);
	dev.state = DEV_ST_READY;
}

void devices_edit_cancel(void)
{
	if (dev.state == DEV_ST_FETCHING || dev.state == DEV_ST_EDITING) {
		transfer_stop();
		dev.state = DEV_ST_READY;
	}
}

/* ------------------------------------------------------------------ commandes */

void devices_command(const uint8_t id)
{
	const dev_field_s *const field = devices_field(id);
	if (!field || (field->type & (uint8_t)~DEV_HIDDEN) != DEV_COMMAND || (dev.state != DEV_ST_READY && dev.state != DEV_ST_LOADING))
		return;
	edit.field = id;
	command.step = DEV_STEP_CLICK;
	command.info[0] = '\0';
	command.query_due = false;
	write_queue(id, DEV_STEP_CLICK, 0, 1U);
	transfer_start(PURPOSE_COMMAND, id);
	dev.state = DEV_ST_COMMAND;
}

uint8_t devices_command_step(void)
{
	return command.step;
}

const char *devices_command_info(void)
{
	return command.info;
}

void devices_command_answer(const bool confirm)
{
	if (dev.state != DEV_ST_COMMAND)
		return;
	if (confirm && command.step != DEV_STEP_ASK)
		return;
	write_queue(edit.field, confirm ? DEV_STEP_CONFIRM : DEV_STEP_CANCEL, 0, 1U);
	command.step = DEV_STEP_CLICK; /* en attente de la réponse de l'appareil */
	command.query_due = false;
	transfer_start(PURPOSE_COMMAND, edit.field);
}

static void command_finish(void)
{
	transfer_stop();
	stale_around(edit.field);
	dev.state = DEV_ST_READY;
}

/* ------------------------------------------------------------------ phrase de liaison */

bool devices_bind_phrase(const uint8_t address, const char *const phrase, const uint8_t length)
{
	if (dev.raw_length || length > DEV_PHRASE || length + 11U > DEV_FRAME)
		return false;
	uint8_t *const frame = dev.raw;
	uint8_t at = 0, checksum;
	frame[at++] = CRSF_ADDRESS_MODULE;
	frame[at++] = (uint8_t)(length + 9U); /* du type au CRC inclus */
	frame[at++] = TYPE_MSP_WRITE;
	frame[at++] = address;
	frame[at++] = ORIGIN;
	frame[at++] = MSP_FIRST_FRAME;
	frame[at++] = (uint8_t)(length + 1U); /* sous-commande + phrase */
	frame[at++] = MSP_ELRS_CONFIG;
	frame[at++] = MSP_BIND_PHRASE;
	memcpy(frame + at, phrase, length);
	at = (uint8_t)(at + length);
	checksum = 0; /* somme MSP : ou exclusif de la taille, de la fonction et des données */
	for (uint8_t index = 6U; index < at; ++index)
		checksum ^= frame[index];
	frame[at++] = checksum;
	frame[at] = crsf_crc8(frame + 2, (uint8_t)(at - 2U));
	dev.raw_length = (uint8_t)(at + 1U);
	return true;
}

/* ------------------------------------------------------------------ réception */

static void device_info(const uint8_t address, const uint8_t *const data, const uint8_t length)
{
	uint8_t name = 0;
	while (name < length && data[name])
		++name;
	if (name + 15U > length) /* nom, son 0, puis série, matériel, logiciel (4 octets chacun), nombre, version */
		return;
	uint8_t index = devices_find(address);
	if (index == DEV_MAX) {
		if (device_count >= DEV_MAX)
			return;
		index = device_count++;
	}
	dev_device_s *const device = &devices[index];
	const uint8_t *const tail = data + name + 1U;
	device->address = address;
	copy_text(device->name, data, DEV_NAME, 0);
	device->elrs = tail[0] == 'E' && tail[1] == 'L' && tail[2] == 'R' && tail[3] == 'S';
	device->fields = tail[12];
}

static void field_complete(void)
{
	const purpose_e purpose = dev.purpose;
	/* Fin de tampon toujours nulle : aucune recherche de fin de chaîne ne sort du paramètre */
	memset(assembly + dev.length, 0, sizeof assembly - dev.length);
	transfer_stop();
	if (dev.length < 3U)
		return;
	if (purpose == PURPOSE_COMMAND) {
		const uint16_t at = (uint16_t)(string_end(2U) + 1U);
		command.step = assembly[at];
		/* Délai donné par l'appareil, en centièmes de seconde. Un module ExpressLRS annonce 2 s, et laisse sans
		 * réponse une interrogation venue plus tôt. */
		command.query_ms = (uint16_t)(assembly[at + 1U] * 10U);
		if (command.query_ms < QUERY_MIN_MS)
			command.query_ms = QUERY_MIN_MS;
		if (command.query_ms > QUERY_MAX_MS)
			command.query_ms = QUERY_MAX_MS;
		copy_text(command.info, &assembly[at + 2U], DEV_LINE, 0);
		command.query_due = true;
		if (command.step == DEV_STEP_IDLE)
			command_finish();
		return;
	}
	store_field(dev.field);
	set_stale(dev.field, false);
	if (purpose == PURPOSE_FETCH) {
		const uint8_t type = edit.type;
		dev.state = type <= DEV_INT16 || type == DEV_SELECTION ? DEV_ST_EDITING : DEV_ST_READY;
	} else if (dev.state == DEV_ST_LOADING && !next_stale())
		dev.state = DEV_ST_READY;
}

static void entry(const uint8_t address, const uint8_t *const data, const uint8_t length)
{
	const dev_device_s *const device = devices_current();
	if (!device || device->address != address || dev.purpose == PURPOSE_NONE || length < 2U || data[0] != dev.field)
		return;
	const uint8_t remaining = data[1];
	if (dev.remaining != 0xffU && remaining != dev.remaining) {
		/* Ce n'est pas le morceau attendu. Un de plus qu'attendu : réponse en double du morceau précédent (demande
		 * répétée après un retard), ignorée. Autre chose : l'appareil a changé la taille de ses morceaux (un
		 * module ExpressLRS le fait quand sa cadence change) ; la lecture reprend au début. */
		if (remaining != (uint8_t)(dev.remaining + 1U) && dev.purpose != PURPOSE_COMMAND) {
			dev.chunk = 0;
			dev.remaining = 0xffU;
			dev.length = 0;
			dev.waiting = false;
		}
		return;
	}
	uint8_t take = (uint8_t)(length - 2U);
	if (dev.length + take > ASSEMBLY_SIZE)
		take = (uint8_t)(ASSEMBLY_SIZE - dev.length);
	memcpy(assembly + dev.length, data + 2, take);
	dev.length = (uint16_t)(dev.length + take);
	dev.waiting = false;
	dev.retries = 0;
	if (remaining) {
		++dev.chunk;
		dev.remaining = (uint8_t)(remaining - 1U);
	} else
		field_complete();
}

void devices_frame(const uint8_t *const frame)
{
	if (frame[1] < 5U) /* type, destinataire, émetteur, un octet au moins, CRC */
		return;
	const uint8_t *const data = frame + 5;
	const uint8_t length = (uint8_t)(frame[1] - 4U);
	switch (frame[2]) {
	case TYPE_INFO:
		device_info(frame[4], data, length);
		break;
	case TYPE_ENTRY:
		entry(frame[4], data, length);
		break;
	case TYPE_STATUS:
		/* trames rejetées, trames correctes (2 octets), indicateurs, avertissement en clair */
		if (length < 5U)
			break;
		status.valid = true;
		status.bad = data[0];
		status.good = be16(data + 1);
		status.flags = data[3];
		{
			uint8_t text = 0;
			while (text + 4U < length && text < sizeof status.message - 1U && data[4U + text] >= 0x20U
			       && data[4U + text] < 0x7fU) {
				status.message[text] = (char)data[4U + text];
				++text;
			}
			status.message[text] = '\0';
		}
		break;
	default:
		break;
	}
}

/* ------------------------------------------------------------------ émission */

static uint8_t build(uint8_t *const out, const uint8_t type, const uint8_t destination, const uint8_t *const payload,
                     const uint8_t length)
{
	out[0] = CRSF_ADDRESS_MODULE;
	out[1] = (uint8_t)(length + 4U); /* type, destinataire, émetteur, charge, CRC */
	out[2] = type;
	out[3] = destination;
	out[4] = ORIGIN;
	if (length)
		memcpy(out + 5, payload, length);
	out[5U + length] = crsf_crc8(out + 2, (uint8_t)(length + 3U));
	return (uint8_t)(length + 6U);
}

static uint8_t build_write(uint8_t *const out, const uint8_t address, const uint8_t field, const uint8_t first,
                           const uint8_t second, const uint8_t length)
{
	const uint8_t payload[3] = {field, first, second};
	return build(out, TYPE_WRITE, address, payload, (uint8_t)(1U + length));
}

uint8_t devices_poll(uint8_t *const out, const uint16_t now)
{
	if (dev.raw_length) { /* phrase de liaison : une fois, telle quelle */
		const uint8_t length = dev.raw_length;
		memcpy(out, dev.raw, length);
		dev.raw_length = 0;
		return length;
	}
	const dev_device_s *const device = devices_current();
	if (device) {
		const uint8_t address = device->address;
		const uint16_t timeout = address == DEV_ADDRESS_MODULE ? TIMEOUT_MODULE_MS : TIMEOUT_REMOTE_MS;
		if (dev.write_pending) {
			dev.write_pending = false;
			if (dev.reload_arm) {
				dev.reload_arm = false;
				dev.reload_wait = true;
				dev.reload_at = (uint16_t)(now + RELOAD_DELAY_MS);
			}
			if (dev.purpose == PURPOSE_COMMAND) { /* la réponse de l'appareil est attendue */
				dev.waiting = true;
				dev.sent_at = now;
			}
			const uint8_t length = build_write(out, address, dev.write_field, dev.write_value[0], dev.write_value[1],
			                                   dev.write_length);
			if (dev.closing)
				devices_close();
			return length;
		}
		if (dev.reload_arm) { /* commande terminée : même délai avant la relecture */
			dev.reload_arm = false;
			dev.reload_wait = true;
			dev.reload_at = (uint16_t)(now + RELOAD_DELAY_MS);
		}
		if (dev.purpose != PURPOSE_NONE) {
			if (dev.waiting) {
				if ((uint16_t)(now - dev.sent_at) < timeout)
					return 0;
				if (++dev.retries > RETRIES) {
					const purpose_e purpose = dev.purpose;
					transfer_stop();
					if (purpose == PURPOSE_COMMAND) /* l'appareil s'est tu (passage en WiFi, redémarrage) */
						command_finish();
					else
						dev.state = DEV_ST_LOST;
					return 0;
				}
			}
			dev.waiting = true;
			dev.sent_at = now;
			if (dev.purpose == PURPOSE_COMMAND) /* morceau suivant de la réponse, ou réponse non reçue */
				return build_write(out, address, dev.field, DEV_STEP_QUERY, 0, 1U);
			const uint8_t payload[2] = {dev.field, dev.chunk};
			return build(out, TYPE_READ, address, payload, 2U);
		}
		if (dev.state == DEV_ST_COMMAND) {
			/* Commande en cours d'exécution : l'appareil est interrogé au rythme qu'il a donné */
			if (command.query_due) {
				command.query_due = false;
				command.answered_at = now;
			}
			if (command.step != DEV_STEP_ASK && (uint16_t)(now - command.answered_at) >= command.query_ms) {
				transfer_start(PURPOSE_COMMAND, edit.field);
				dev.waiting = true;
				dev.sent_at = now;
				return build_write(out, address, edit.field, DEV_STEP_QUERY, 0, 1U);
			}
			return 0;
		}
		if (dev.state == DEV_ST_LOADING || dev.state == DEV_ST_READY) {
			if (dev.reload_wait && (int16_t)(now - dev.reload_at) < 0)
				return 0;
			dev.reload_wait = false;
			const uint8_t id = next_stale();
			if (id) {
				transfer_start(PURPOSE_LOAD, id);
				dev.waiting = true;
				dev.sent_at = now;
				const uint8_t payload[2] = {id, 0};
				return build(out, TYPE_READ, address, payload, 2U);
			}
			if (device->elrs && address == DEV_ADDRESS_MODULE) {
				/* Un refus du module (« Not while connected », « Baud rate too low ») reste levé tant qu'il n'est
				 * pas acquitté : il l'est après avoir été montré quelques secondes */
				if (status.valid && (status.flags & FLAGS_CRITICAL)) {
					if (!dev.clear_armed) {
						dev.clear_armed = true;
						dev.clear_at = (uint16_t)(now + CLEAR_DELAY_MS);
					} else if ((int16_t)(now - dev.clear_at) >= 0) {
						dev.clear_armed = false;
						status.flags &= (uint8_t)~FLAGS_CRITICAL;
						status.message[0] = '\0';
						return build_write(out, address, FIELD_CLEAR, 0, 0, 1U);
					}
				} else
					dev.clear_armed = false;
				/* Rien à lire : l'état du module, une fois par seconde (écriture du paramètre 0) */
				if ((uint16_t)(now - dev.status_at) >= STATUS_PERIOD_MS) {
					dev.status_at = now;
					return build_write(out, address, 0, 0, 0, 1U);
				}
			}
		}
	}
	if (dev.scanning && (dev.ping_due || (uint16_t)(now - dev.ping_at) >= PING_PERIOD_MS)) {
		dev.ping_due = false;
		dev.ping_at = now;
		return build(out, TYPE_PING, ADDRESS_BROADCAST, NULL, 0);
	}
	return 0;
}

#endif
