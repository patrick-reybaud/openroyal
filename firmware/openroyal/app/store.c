/*
 * OpenRoyal - stockage en flash : voir store.h.
 *
 * Un enregistrement se fait par tranches, une par appel de store_task() : en-tête, données par paquets de quelques
 * octets, CRC, relecture, puis mise au rebut de l'ancienne version. Mettre au rebut, c'est écraser la signature par
 * des zéros (deux octets, sans effacement) : l'effacement du segment, seul à suspendre le processeur une quinzaine
 * de millisecondes, est remis à plus tard (store_collect, appelé HF coupée et à l'arrêt). Il ne redevient immédiat
 * que s'il ne reste plus aucun segment vierge.
 */
#include <string.h>
#include "store.h"
#include "platform.h"

#define MAGIC   0x4f45U /* « EO », du premier nom du projet (evo-open) : gardée telle quelle, les modèles déjà
                         * enregistrés sur une radio restent lisibles */
#define VERSION 1U
#define HEADER  10U     /* signature, version, type, numéro, réserve, séquence, longueur */

#define WRITE_SLICE  8U  /* octets écrits par appel de store_task : un peu moins d'une milliseconde */
#define VERIFY_SLICE 48U /* octets relus par appel */

enum { SEGMENT_BLANK, SEGMENT_LIVE, SEGMENT_GARBAGE, SEGMENT_FOREIGN };
enum { JOB_IDLE, JOB_HEADER, JOB_DATA, JOB_TAIL, JOB_VERIFY, JOB_RETIRE };

/* Index en RAM, reconstruit par store_scan() */
#define SLOTS (2U + STORE_MODELS)
_Static_assert(FLASH_SEGMENT_COUNT >= SLOTS + 1U, "il faut un segment libre pour reecrire un enregistrement");
static int8_t slot_segment[SLOTS]; /* segment de chaque enregistrement, -1 s'il n'existe pas */
static uint8_t segment_state[FLASH_SEGMENT_COUNT];

static struct {
	uint8_t state, slot, target, part;
	int8_t old;
	store_part_s parts[3];
	uint8_t header[HEADER];
	uint16_t length, written, part_offset, crc, verified, verify_crc;
} job;
static bool failed;

uint16_t crc16(const uint8_t *data, uint16_t length, uint16_t crc)
{
	while (length--) {
		crc ^= (uint16_t)(*data++ << 8);
		for (uint8_t bit = 0; bit < 8U; ++bit)
			crc = crc & 0x8000U ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
	}
	return crc;
}

static uint16_t word_at(const uint8_t *bytes)
{
	return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static bool is_blank(const uint8_t *segment)
{
	for (uint16_t i = 0; i < FLASH_SEGMENT_SIZE; ++i)
		if (segment[i] != 0xffU)
			return false;
	return true;
}

/* Longueur des données si le segment porte un enregistrement valide, sinon -1 */
static int16_t valid_length(const uint8_t *segment)
{
	if (word_at(segment) != MAGIC || segment[2] != VERSION)
		return -1;
	const uint16_t length = word_at(segment + 8);
	if (length > STORE_PAYLOAD_MAX)
		return -1;
	if (crc16(segment, (uint16_t)(HEADER + length), 0xffffU) != word_at(segment + HEADER + length))
		return -1;
	return (int16_t)length;
}

static int8_t slot_of(const uint8_t type, const uint8_t id)
{
	if (type == RECORD_SETTINGS && id == 0U)
		return 0;
	if (type == RECORD_MIXERS && id == 0U)
		return 1;
	if (type == RECORD_MODEL && id < STORE_MODELS)
		return (int8_t)(2U + id);
	return -1;
}

/* Met un segment au rebut sans l'effacer : sa signature est écrasée par des zéros */
static void retire(const uint8_t segment)
{
	static const uint8_t zeros[2] = {0, 0};
	flash_write(segment, 0, zeros, 2U);
	segment_state[segment] = SEGMENT_GARBAGE;
}

store_state_e store_scan(void)
{
	bool any = false, foreign = false;
	job.state = JOB_IDLE;
	for (uint8_t slot = 0; slot < SLOTS; ++slot)
		slot_segment[slot] = -1;
	for (uint8_t index = 0; index < FLASH_SEGMENT_COUNT; ++index) {
		const uint8_t *const segment = flash_segment(index);
		const uint16_t magic = word_at(segment);
		if (is_blank(segment)) {
			segment_state[index] = SEGMENT_BLANK;
			continue;
		}
		if (magic != MAGIC && magic != 0U) {
			segment_state[index] = SEGMENT_FOREIGN; /* jamais écrit ni effacé sans store_format() */
			foreign = true;
			continue;
		}
		const int8_t slot = valid_length(segment) < 0 ? -1 : slot_of(segment[3], segment[4]);
		if (slot < 0) {
			segment_state[index] = SEGMENT_GARBAGE; /* au rebut, ou écriture interrompue par une coupure */
			continue;
		}
		any = true;
		segment_state[index] = SEGMENT_LIVE;
		const int8_t known = slot_segment[slot];
		if (known < 0)
			slot_segment[slot] = (int8_t)index;
		else if ((int16_t)(word_at(segment + 6) - word_at(flash_segment((uint8_t)known) + 6)) > 0) {
			/* Deux versions (coupure avant la mise au rebut) : la plus récente l'emporte */
			slot_segment[slot] = (int8_t)index;
			retire((uint8_t)known);
		} else
			retire(index);
	}
	return foreign ? STORE_FOREIGN : any ? STORE_READY : STORE_BLANK;
}

void store_format(void)
{
	/* Efface tout ce qui n'est pas un enregistrement valide : les données d'un autre firmware, mais aussi un
	 * segment laissé à moitié effacé par une coupure. Nos enregistrements, eux, sont conservés. */
	store_flush();
	for (uint8_t index = 0; index < FLASH_SEGMENT_COUNT; ++index)
		if (segment_state[index] == SEGMENT_FOREIGN || segment_state[index] == SEGMENT_GARBAGE) {
			flash_erase(index);
			segment_state[index] = SEGMENT_BLANK;
		}
}

bool store_collect(void)
{
	for (uint8_t index = 0; index < FLASH_SEGMENT_COUNT; ++index)
		if (segment_state[index] == SEGMENT_GARBAGE) {
			flash_erase(index);
			segment_state[index] = SEGMENT_BLANK;
			return true;
		}
	return false;
}

const void *store_find(const uint8_t type, const uint8_t id, uint16_t *const length)
{
	const int8_t slot = slot_of(type, id);
	if (slot < 0 || slot_segment[slot] < 0)
		return NULL;
	const uint8_t *const segment = flash_segment((uint8_t)slot_segment[slot]);
	if (length)
		*length = word_at(segment + 8);
	return segment + HEADER;
}

static int8_t blank_segment(void)
{
	for (uint8_t index = 0; index < FLASH_SEGMENT_COUNT; ++index)
		if (segment_state[index] == SEGMENT_BLANK)
			return (int8_t)index;
	return -1;
}

bool store_save_parts(const uint8_t type, const uint8_t id, const store_part_s parts[3])
{
	const int8_t slot = slot_of(type, id);
	const uint16_t length = (uint16_t)(parts[0].length + parts[1].length + parts[2].length);
	if (slot < 0 || length > STORE_PAYLOAD_MAX)
		return false;
	store_flush(); /* un seul enregistrement à la fois */
	const int8_t old = slot_segment[slot];
	if (old >= 0) {
		/* Inchangé : pas d'usure inutile */
		const uint8_t *existing = flash_segment((uint8_t)old);
		bool same = word_at(existing + 8) == length;
		existing += HEADER;
		for (uint8_t part = 0; part < 3U && same; existing += parts[part].length, ++part)
			same = !memcmp(existing, parts[part].data, parts[part].length);
		if (same)
			return true;
	}
	int8_t target = blank_segment();
	if (target < 0 && store_collect()) /* plus de segment vierge : effacement immédiat d'un segment au rebut */
		target = blank_segment();
	if (target < 0)
		return false;

	const uint16_t sequence = old >= 0 ? (uint16_t)(word_at(flash_segment((uint8_t)old) + 6) + 1U) : 1U;
	job.header[0] = (uint8_t)MAGIC;
	job.header[1] = (uint8_t)(MAGIC >> 8);
	job.header[2] = VERSION;
	job.header[3] = type;
	job.header[4] = id;
	job.header[5] = 0;
	job.header[6] = (uint8_t)sequence;
	job.header[7] = (uint8_t)(sequence >> 8);
	job.header[8] = (uint8_t)length;
	job.header[9] = (uint8_t)(length >> 8);
	memcpy(job.parts, parts, sizeof job.parts);
	job.slot = (uint8_t)slot;
	job.target = (uint8_t)target;
	job.old = old;
	job.length = length;
	job.written = job.part_offset = 0;
	job.part = 0;
	job.state = JOB_HEADER;
	segment_state[target] = SEGMENT_GARBAGE; /* jusqu'à la relecture : une coupure le laissera au rebut */
	return true;
}

bool store_save(const uint8_t type, const uint8_t id, const void *const data, const uint16_t length)
{
	const store_part_s parts[3] = {{data, length}, {data, 0}, {data, 0}};
	return store_save_parts(type, id, parts);
}

void store_task(void)
{
	switch (job.state) {
	case JOB_HEADER:
		flash_write(job.target, 0, job.header, HEADER);
		job.crc = crc16(job.header, HEADER, 0xffffU);
		job.state = JOB_DATA;
		break;
	case JOB_DATA: {
		while (job.part < 3U && job.part_offset >= job.parts[job.part].length) {
			++job.part;
			job.part_offset = 0;
		}
		if (job.part >= 3U) {
			job.state = JOB_TAIL;
			break;
		}
		/* Le CRC est calculé sur les octets effectivement écrits : si la source change entre deux tranches,
		 * l'enregistrement reste cohérent avec lui-même (et l'appelant le refera, puisqu'il a changé). */
		uint8_t slice[WRITE_SLICE];
		uint16_t count = (uint16_t)(job.parts[job.part].length - job.part_offset);
		if (count > WRITE_SLICE)
			count = WRITE_SLICE;
		memcpy(slice, (const uint8_t *)job.parts[job.part].data + job.part_offset, count);
		flash_write(job.target, (uint16_t)(HEADER + job.written), slice, count);
		job.crc = crc16(slice, count, job.crc);
		job.part_offset = (uint16_t)(job.part_offset + count);
		job.written = (uint16_t)(job.written + count);
		break;
	}
	case JOB_TAIL: {
		const uint8_t tail[2] = {(uint8_t)job.crc, (uint8_t)(job.crc >> 8)};
		flash_write(job.target, (uint16_t)(HEADER + job.length), tail, 2U);
		job.verified = 0;
		job.verify_crc = 0xffffU;
		job.state = JOB_VERIFY;
		break;
	}
	case JOB_VERIFY: {
		const uint8_t *const segment = flash_segment(job.target);
		const uint16_t total = (uint16_t)(HEADER + job.length);
		uint16_t count = (uint16_t)(total - job.verified);
		if (count > VERIFY_SLICE)
			count = VERIFY_SLICE;
		job.verify_crc = crc16(segment + job.verified, count, job.verify_crc);
		job.verified = (uint16_t)(job.verified + count);
		if (job.verified < total)
			break;
		if (job.verify_crc == job.crc && word_at(segment + total) == job.crc && word_at(segment) == MAGIC) {
			slot_segment[job.slot] = (int8_t)job.target;
			segment_state[job.target] = SEGMENT_LIVE;
			job.state = JOB_RETIRE;
		} else {
			retire(job.target); /* écriture ratée : l'ancienne version reste la bonne */
			failed = true;
			job.state = JOB_IDLE;
		}
		break;
	}
	case JOB_RETIRE:
		if (job.old >= 0)
			retire((uint8_t)job.old);
		job.state = JOB_IDLE;
		break;
	default:
		break;
	}
}

bool store_busy(void)
{
	return job.state != JOB_IDLE;
}

void store_flush(void)
{
	while (job.state != JOB_IDLE)
		store_task();
}

bool store_failed(void)
{
	const bool result = failed;
	failed = false;
	return result;
}

void store_remove(const uint8_t type, const uint8_t id)
{
	const int8_t slot = slot_of(type, id);
	store_flush();
	if (slot >= 0 && slot_segment[slot] >= 0) {
		retire((uint8_t)slot_segment[slot]);
		slot_segment[slot] = -1;
	}
}
