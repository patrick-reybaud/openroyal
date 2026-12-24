/*
 * OpenRoyal - banc de mesure : simulateur du microcontrôleur de la radio, qui compte les cycles d'horloge.
 *
 * Il exécute l'image du firmware (fichiers Intel HEX) et donne ce qu'on ne peut pas mesurer sur la radio sans
 * oscilloscope : la durée d'une fonction, d'un tour de boucle, et le temps qui sépare un appui de touche de l'image
 * complète sur l'écran Sharp LS027B7DH01. Il sert aussi à essayer sur PC ce qui ne peut pas l'être autrement : le
 * chargeur de boot/ face à l'outil de flashage, et l'image complète du firmware derrière ce chargeur.
 *
 * --mcu f149 (défaut) : MSP430F149. Simulé : le processeur (jeu d'instructions complet du MSP430 d'origine, durées de
 * la notice de la famille MSP430x1xx, tableaux 3-14 à 3-16), le multiplieur matériel, l'USART0 en SPI (durée d'un
 * octet selon le diviseur programmé), l'écran Sharp (décodage des trames, image de 400 x 240), l'écriture et
 * l'effacement de la flash. Non simulé : les interruptions et les autres périphériques.
 *
 * --mcu f2618 : MSP430F2618. Simulé en plus : le processeur étendu (adresses de 20 bits, mots d'extension,
 * instructions d'adresse, PUSHM/POPM, décalages multiples ; durées de la notice de la famille MSP430x2xx, tableaux
 * 4-8 à 4-19), l'USCI_B0 en SPI et le contrôleur DMA qui l'alimente, les USCI_A0 et A1 en liaison série, les défauts
 * d'oscillateur, la flash jusqu'à 0x1FFFF avec son verrou et son horloge, le reset par le chien de garde, et les
 * interruptions du Timer A (CCR0), du convertisseur et de l'USCI_A1. L'écran refuse une trame dont la sélection
 * retombe avant la fin du dernier octet.
 *
 * Le firmware mesuré (make bench) est lié avec app/bench/bench_hal.c à la place de src/hal.c et de src/uart_hf.c :
 * le temps pris sur la radio par les interruptions n'y est pas compté. Avec --full, c'est l'image complète de la radio
 * qui tourne, organes au repos, et le simulateur rend compte de ce qu'elle a fait.
 *
 * Ports du banc, dans une zone inoccupée des périphériques (0x01E0 sur le F149, 0x01F8 sur le F2618) :
 *   + 0 (lecture)   millisecondes écoulées, sur 16 bits
 *   + 2 (écriture)  repère : ferme l'intervalle de mesure en cours et en ouvre un autre, numéroté
 *   + 4 (écriture)  fin de la simulation
 *
 * Usage : msp430emu [--mcu f149|f2618] [--symbols table.txt] [--time fonction]... [--screens dossier] [--frames]
 *                   [--full secondes] [--pty] [--cord] [--switch-off] image.hex [autre.hex...]
 *   --frames : date chaque envoi qui change l'écran (pour voir dans quel ordre et à quel rythme une image se forme)
 *   --full n : image complète de la radio pendant n secondes simulées, puis compte rendu (écran, trames CRSF)
 *   --pty    : la liaison série de la prise multifonction (USCI_A0) est reliée à un pseudo-terminal, dont le nom est
 *              affiché ; le simulateur suit alors l'heure réelle. Le module HF simulé renvoie ce qu'il reçoit.
 *   --module-echo : le module HF simulé renvoie chaque octet reçu ; --module-elrs : il répond comme un module
 *              émetteur ExpressLRS (découverte, paramètres, commandes : ../app/sim/fake_devices.h)
 *   --cord   : cordon PC branché (réception série au repos haut) ; --switch-off : interrupteur sur arrêt
 *   table.txt : sortie de « msp430-elf-nm -n » ; les images sont chargées dans l'ordre, la suivante par-dessus.
 */
#define _XOPEN_SOURCE 600
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

/*
 * Base de temps : le pas de 1/48 µs, dans lequel 8, 12 et 16 MHz tombent juste. `cycles` est le temps écoulé en pas,
 * et non un nombre de cycles du processeur : un cycle de MCLK dure mclk_step pas (6 à 8 MHz, 4 à 12 MHz, 3 à
 * 16 MHz), une période de SMCLK smclk_step pas. Sur le MSP430F2618 les deux suivent les registres d'horloge
 * (clock_update) ; le MSP430F149 simulé reste à 8 MHz partout.
 */
#define TIME_HZ  48000000UL
#define REF_STEP 6u /* une période à 8 MHz */

static uint8_t memory[0x100000]; /* 20 bits d'adresse ; le F149 n'en voit que les 64 premiers Ko */
static uint32_t reg[16];         /* 16 bits utiles sur le F149, 20 sur le F2618 */
static uint64_t cycles;          /* temps écoulé, en pas de 1/48 µs */
static unsigned mclk_step = REF_STEP, smclk_step = REF_STEP;
static bool f2618;               /* --mcu f2618 */
static unsigned bench_ports = 0x1e0;

enum { PC = 0, SP = 1, SR = 2, CG = 3 };
enum { FLAG_C = 0x0001, FLAG_Z = 0x0002, FLAG_N = 0x0004, FLAG_CPUOFF = 0x0010, FLAG_V = 0x0100 };

static void fail(const char *const message)
{
	fflush(stdout);
	fprintf(stderr, "msp430emu : %s (PC = 0x%05x, cycle %" PRIu64 ")\n", message, (unsigned)reg[PC],
	        cycles / REF_STEP); /* en périodes de 8 MHz */
	exit(2);
}

/* ------------------------------------------------------------------ écran Sharp LS027B7DH01 */

#define LCD_WIDTH  400
#define LCD_HEIGHT 240
#define LCD_LINE   50

static uint8_t lcd[LCD_HEIGHT][LCD_LINE];
static uint8_t frame[16384];
static unsigned frame_length;
static bool chip_select;

/* Mesures de l'intervalle en cours (entre deux repères) */
static uint64_t interval_start;
static unsigned interval_number;
static unsigned lines_written, lines_changed, frames, frames_written, frames_changed;
static uint64_t first_change, last_change;

static bool show_frames; /* --frames : chaque envoi qui change l'écran est daté */

static double milliseconds(uint64_t count);

static uint8_t reversed(uint8_t value)
{
	uint8_t result = 0;
	for (int bit = 0; bit < 8; ++bit, value >>= 1)
		result = (uint8_t)(result << 1 | (value & 1));
	return result;
}

static void lcd_frame(void)
{
	if (!frame_length)
		return;
	++frames;
	if (frame[0] & 0x20) { /* effacement */
		memset(lcd, 0xff, sizeof lcd);
		return;
	}
	if (!(frame[0] & 0x80))
		return; /* maintien */
	const unsigned changed_before = lines_changed;
	++frames_written;
	if (f2618 && (frame_length < 2 + LCD_LINE + 2 || (frame_length - 2) % (LCD_LINE + 2)))
		fail("écran : une trame d'écriture fait 2 octets de plus qu'un nombre entier de lignes de 52 octets");
	for (unsigned at = 1; at + 1 + LCD_LINE < frame_length; at += LCD_LINE + 2) {
		const unsigned line = reversed(frame[at]);
		if (line < 1 || line > LCD_HEIGHT)
			fail("écran : numéro de ligne hors de 1..240");
		++lines_written;
		if (memcmp(lcd[line - 1], frame + at + 1, LCD_LINE)) {
			memcpy(lcd[line - 1], frame + at + 1, LCD_LINE);
			++lines_changed;
			if (!first_change)
				first_change = cycles;
			last_change = cycles;
		}
	}
	if (lines_changed != changed_before) {
		++frames_changed;
		if (show_frames)
			printf("           envoi utile à %6.1f ms : lignes %3u à %3u\n", milliseconds(cycles - interval_start),
			       reversed(frame[1]), reversed(frame[1]) + (frame_length - 2) / (LCD_LINE + 2) - 1);
	}
}

static const char *screens_directory;

static void lcd_save(const unsigned number)
{
	if (!screens_directory)
		return;
	char path[600];
	snprintf(path, sizeof path, "%s/banc_%02u.pbm", screens_directory, number);
	FILE *const file = fopen(path, "w");
	if (!file) {
		perror(path);
		exit(2);
	}
	fprintf(file, "P1\n%d %d\n", LCD_WIDTH, LCD_HEIGHT); /* PBM en texte : 1 = noir ; écran : 1 = blanc */
	for (unsigned line = 0; line < LCD_HEIGHT; ++line) {
		for (unsigned x = 0; x < LCD_WIDTH; ++x)
			fputc(lcd[line][x >> 3] & (0x80 >> (x & 7)) ? '0' : '1', file);
		fputc('\n', file);
	}
	fclose(file);
}

/* ------------------------------------------------------------------ fonctions chronométrées */

#define TIMED_MAX 16
static struct {
	const char *name;
	uint32_t entry;
	bool running;
	uint32_t return_to, stack;
	uint64_t since, total, longest;
	unsigned calls;
} timed[TIMED_MAX];
static unsigned timed_count;

/* ------------------------------------------------------------------ profil par fonction */

#define SYMBOLS_MAX 4096
static struct {
	uint32_t address;
	char name[48];
	bool library;                       /* fonction d'aide du compilateur : son temps est reporté sur l'appelant */
	uint64_t spent[TIMED_MAX + 1];      /* temps propre, aides comprises ; [0] : tout, [n] : pendant timed[n - 1] */
} symbols[SYMBOLS_MAX];
static unsigned symbol_count;
static uint16_t symbol_of[0x100000]; /* indice + 1 du symbole qui contient chaque adresse */

static void load_symbols(const char *const path)
{
	FILE *const file = fopen(path, "r");
	if (!file) {
		perror(path);
		exit(2);
	}
	char line[256], kind, name[200];
	unsigned address;
	while (fgets(line, sizeof line, file))
		if (sscanf(line, "%x %c %199s", &address, &kind, name) == 3 && (kind == 'T' || kind == 't') &&
		    symbol_count < SYMBOLS_MAX && address < 0x100000) {
			symbols[symbol_count].address = address;
			snprintf(symbols[symbol_count].name, sizeof symbols[symbol_count].name, "%s", name);
			symbols[symbol_count].library = name[0] == '_' || !strncmp(name, "udivmod", 7) || !strncmp(name, "mem", 3);
			++symbol_count;
		}
	fclose(file);
	for (unsigned index = 0; index < symbol_count; ++index) {
		const unsigned end = index + 1 < symbol_count ? symbols[index + 1].address : 0x100000;
		for (unsigned at = symbols[index].address; at < end; ++at)
			symbol_of[at] = (uint16_t)(index + 1);
	}
}

static double milliseconds(const uint64_t count)
{
	return (double)count * 1000.0 / TIME_HZ;
}

static void interval_report(void)
{
	printf("repère %2u  durée %8.1f ms", interval_number, milliseconds(cycles - interval_start));
	if (lines_changed)
		printf("  écran : 1er changement à %6.1f ms, dernier à %6.1f ms, %3u lignes changées sur %3u envoyées, %2u envois utiles sur %2u",
		       milliseconds(first_change - interval_start), milliseconds(last_change - interval_start), lines_changed,
		       lines_written, frames_changed, frames_written);
	else
		printf("  écran : aucun changement, %u lignes envoyées", lines_written);
	printf("\n");
	for (unsigned index = 0; index < timed_count; ++index) {
		if (timed[index].calls)
			printf("           %-16s %5u appels, moyenne %7.3f ms, maximum %7.3f ms, total %7.1f ms\n", timed[index].name,
			       timed[index].calls, milliseconds(timed[index].total) / timed[index].calls,
			       milliseconds(timed[index].longest), milliseconds(timed[index].total));
		timed[index].calls = 0;
		timed[index].total = timed[index].longest = 0;
	}
	lcd_save(interval_number);
}

static void mark(const uint16_t number)
{
	interval_report();
	interval_number = number;
	interval_start = cycles;
	lines_written = lines_changed = frames = frames_written = frames_changed = 0;
	first_change = last_change = 0;
}

/* ------------------------------------------------------------------ périphériques */

/* USART0 en SPI : un registre à décalage et un tampon d'un octet */
static uint64_t shift_end;
static bool buffer_full;

static uint64_t byte_cycles(void)
{
	const unsigned divider = memory[0x74] | memory[0x75] << 8; /* U0BR0, U0BR1 */
	return 8ull * (divider ? divider : 1u) * smclk_step;
}

static void spi_advance(void)
{
	if (buffer_full && cycles >= shift_end) {
		buffer_full = false;
		shift_end += byte_cycles();
	}
}

static void spi_send(const uint8_t value)
{
	spi_advance();
	if (cycles >= shift_end)
		shift_end = cycles + byte_cycles();
	else if (buffer_full)
		fail("SPI : octet écrit alors que le tampon est plein");
	else
		buffer_full = true;
	if (chip_select && frame_length < sizeof frame)
		frame[frame_length++] = value;
}

/* Multiplieur matériel : 0x130 MPY, 0x132 MPYS, 0x134 MAC, 0x136 MACS, 0x138 OP2, 0x13A RESLO, 0x13C RESHI */
static uint16_t multiplier_mode;

static uint16_t word_at(const uint16_t address)
{
	return (uint16_t)(memory[address & 0xfffe] | memory[address | 1] << 8);
}

static void set_word(const uint16_t address, const uint16_t value)
{
	memory[address & 0xfffe] = (uint8_t)value;
	memory[address | 1] = (uint8_t)(value >> 8);
}

static void multiply(void)
{
	const uint16_t first = word_at(multiplier_mode), second = word_at(0x138);
	uint32_t product;
	if (multiplier_mode == 0x132 || multiplier_mode == 0x136)
		product = (uint32_t)((int32_t)(int16_t)first * (int16_t)second);
	else
		product = (uint32_t)first * second;
	if (multiplier_mode == 0x134 || multiplier_mode == 0x136) {
		const uint32_t sum = ((uint32_t)word_at(0x13c) << 16 | word_at(0x13a)) + product;
		set_word(0x13e, sum < product ? 1 : 0);
		product = sum;
	} else
		set_word(0x13e, multiplier_mode == 0x132 && (product & 0x80000000u) ? 0xffff : 0);
	set_word(0x13a, (uint16_t)product);
	set_word(0x13c, (uint16_t)(product >> 16));
}

static bool finished;

static uint8_t read_byte(const uint16_t address)
{
	if (address >= 0x200)
		return memory[address];
	switch (address) {
	case 0x02: /* IFG1 : UTXIFG0 quand le tampon d'émission est libre */
		spi_advance();
		return (uint8_t)((memory[address] & 0x7f) | (buffer_full ? 0 : 0x80));
	case 0x71: /* U0TCTL : TXEPT quand tout est parti */
		spi_advance();
		return (uint8_t)((memory[address] & 0xfe) | (!buffer_full && cycles >= shift_end ? 1 : 0));
	case 0x1e0: return (uint8_t)(cycles / (TIME_HZ / 1000));
	case 0x1e1: return (uint8_t)((cycles / (TIME_HZ / 1000)) >> 8);
	default: return memory[address];
	}
}

static void write_byte(const uint16_t address, const uint8_t value)
{
	if (address >= 0x1000) {
		const uint16_t control = word_at(0x128); /* FCTL1 */
		if (control & 0x0002) { /* ERASE : segment de 512 octets, 15 ms pendant lesquels le processeur attend */
			if (address < 0x1100)
				fail("effacement de la mémoire d'information");
			memset(memory + (address & 0xfe00), 0xff, 512);
			cycles += TIME_HZ / 1000 * 15;
		} else if (control & 0x0040) { /* WRT : un octet, 75 µs environ */
			memory[address] &= value;
			cycles += TIME_HZ / 1000000 * 75;
		} else
			fail("écriture dans la flash sans commande d'écriture");
		return;
	}
	if (address >= 0x200) {
		if (address >= 0xa00)
			fail("écriture hors de la RAM");
		memory[address] = value;
		return;
	}
	memory[address] = value;
	switch (address) {
	case 0x19: { /* P3OUT : bit 2 = SCS de l'écran */
		const bool selected = (value & 0x04) != 0;
		if (selected && !chip_select)
			frame_length = 0;
		if (!selected && chip_select)
			lcd_frame();
		chip_select = selected;
		break;
	}
	case 0x77: /* U0TXBUF */
		spi_send(value);
		break;
	default:
		break;
	}
}

static uint16_t read_word(const uint16_t address)
{
	return (uint16_t)(read_byte(address & 0xfffe) | read_byte(address | 1) << 8);
}

static void write_word(const uint16_t address, const uint16_t value)
{
	const uint16_t even = address & 0xfffe;
	if (even >= 0x130 && even <= 0x13e) {
		set_word(even, value);
		if (even <= 0x136)
			multiplier_mode = even;
		else if (even == 0x138)
			multiply();
		return;
	}
	if (even == 0x1e2) {
		mark(value);
		return;
	}
	if (even == 0x1e4) {
		finished = true;
		return;
	}
	if (even >= 0x1000 || even < 0x200) {
		if (even >= 0x1000) {
			write_byte(even, (uint8_t)value); /* un mot : une seule opération de flash, deux octets */
			if (!(word_at(0x128) & 0x0002))
				memory[even | 1] &= (uint8_t)(value >> 8);
			return;
		}
		/* Registres de 16 bits (0x100-0x1FF) : pas d'effet de bord ; registres de 8 bits : octet par octet */
		if (even >= 0x100) {
			set_word(even, value);
			return;
		}
	}
	write_byte(even, (uint8_t)value);
	write_byte(even | 1, (uint8_t)(value >> 8));
}

/* ------------------------------------------------------------------ processeur */

static uint16_t fetch(void)
{
	const uint16_t word = word_at(reg[PC]);
	reg[PC] = (uint16_t)(reg[PC] + 2);
	return word;
}

typedef struct {
	bool is_register, is_constant;
	uint8_t number;   /* registre */
	uint16_t address; /* mémoire */
	uint16_t value;   /* constante */
} operand_s;

/* Catégorie de durée de la source : 0 registre ou constante générée, 1 @Rn, 2 @Rn+, 3 #N, 4 indexé, symbolique, absolu */
static operand_s source(const uint8_t number, const uint8_t mode, const bool byte, uint8_t *const category)
{
	operand_s operand = {0};
	if (number == CG || (number == SR && mode >= 2)) {
		static const uint16_t constants[2][4] = {{0, 0, 4, 8}, {0, 1, 2, 0xffff}};
		operand.is_constant = true;
		operand.value = constants[number == CG][mode];
		*category = 0;
		return operand;
	}
	switch (mode) {
	case 0:
		operand.is_register = true;
		operand.number = number;
		*category = 0;
		break;
	case 1: {
		const uint16_t base = number == SR ? 0 : reg[number]; /* pour le PC : adresse du mot d'extension */
		operand.address = (uint16_t)(base + fetch());
		*category = 4;
		break;
	}
	case 2:
		operand.address = reg[number];
		*category = 1;
		break;
	default:
		operand.address = reg[number];
		reg[number] = (uint16_t)(reg[number] + (byte && number != PC && number != SP ? 1 : 2));
		*category = number == PC ? 3 : 2;
		break;
	}
	return operand;
}

static uint16_t get(const operand_s *const operand, const bool byte)
{
	uint16_t value;
	if (operand->is_constant)
		value = operand->value;
	else if (operand->is_register)
		value = reg[operand->number];
	else
		return byte ? read_byte(operand->address) : read_word(operand->address);
	return byte ? (uint16_t)(value & 0xff) : value;
}

static void put(const operand_s *const operand, const bool byte, const uint16_t value)
{
	if (operand->is_register) {
		if (operand->number != CG)
			reg[operand->number] = byte ? (uint16_t)(value & 0xff) : value;
		if (operand->number == PC)
			reg[PC] &= 0xfffe;
	} else if (byte)
		write_byte(operand->address, (uint8_t)value);
	else
		write_word(operand->address, value);
}

static void set_flags(const uint16_t result, const bool byte, const bool carry, const bool overflow)
{
	const uint16_t sign = byte ? 0x80 : 0x8000, mask = byte ? 0xff : 0xffff;
	reg[SR] &= (uint16_t)~(FLAG_C | FLAG_Z | FLAG_N | FLAG_V);
	if (carry)
		reg[SR] |= FLAG_C;
	if (!(result & mask))
		reg[SR] |= FLAG_Z;
	if (result & sign)
		reg[SR] |= FLAG_N;
	if (overflow)
		reg[SR] |= FLAG_V;
}

static void push(const uint16_t value)
{
	reg[SP] = (uint16_t)(reg[SP] - 2);
	write_word(reg[SP], value);
}

static void step(void)
{
	const uint16_t instruction = fetch();
	if ((instruction & 0xe000) == 0x2000) { /* sauts */
		const bool carry = reg[SR] & FLAG_C, zero = reg[SR] & FLAG_Z, negative = reg[SR] & FLAG_N;
		const bool overflow = (reg[SR] & FLAG_V) != 0;
		bool taken;
		switch (instruction >> 10 & 7) {
		case 0: taken = !zero; break;
		case 1: taken = zero; break;
		case 2: taken = !carry; break;
		case 3: taken = carry; break;
		case 4: taken = negative; break;
		case 5: taken = negative == overflow; break;
		case 6: taken = negative != overflow; break;
		default: taken = true; break;
		}
		if (taken) {
			int offset = instruction & 0x3ff;
			if (offset & 0x200)
				offset -= 0x400;
			reg[PC] = (uint16_t)(reg[PC] + 2 * offset);
		}
		cycles += (uint64_t)(2) * mclk_step;
		return;
	}
	const bool byte = (instruction & 0x0040) != 0;
	const uint16_t sign = byte ? 0x80 : 0x8000, mask = byte ? 0xff : 0xffff;
	uint8_t category;

	if ((instruction & 0xfc00) == 0x1000) { /* un opérande */
		const uint8_t operation = instruction >> 7 & 7;
		if (operation == 6) { /* RETI */
			reg[SR] = read_word(reg[SP]);
			reg[PC] = read_word((uint16_t)(reg[SP] + 2));
			reg[SP] = (uint16_t)(reg[SP] + 4);
			cycles += (uint64_t)(5) * mclk_step;
			return;
		}
		if (operation == 7)
			fail("instruction inconnue");
		const operand_s operand = source(instruction & 15, instruction >> 4 & 3, byte, &category);
		const uint16_t value = get(&operand, byte);
		static const uint8_t other[5] = {1, 3, 3, 0, 4}, push_cost[5] = {3, 4, 5, 4, 5}, call_cost[5] = {4, 4, 5, 5, 5};
		switch (operation) {
		case 0: { /* RRC */
			const uint16_t result = (uint16_t)(value >> 1 | (reg[SR] & FLAG_C ? sign : 0));
			put(&operand, byte, result);
			set_flags(result, byte, value & 1, false);
			cycles += (uint64_t)(other[category]) * mclk_step;
			break;
		}
		case 1: /* SWPB */
			put(&operand, false, (uint16_t)(value << 8 | value >> 8));
			cycles += (uint64_t)(other[category]) * mclk_step;
			break;
		case 2: { /* RRA */
			const uint16_t result = (uint16_t)(value >> 1 | (value & sign));
			put(&operand, byte, result);
			set_flags(result, byte, value & 1, false);
			cycles += (uint64_t)(other[category]) * mclk_step;
			break;
		}
		case 3: { /* SXT */
			const uint16_t result = (uint16_t)(int16_t)(int8_t)value;
			put(&operand, false, result);
			set_flags(result, false, result != 0, false);
			cycles += (uint64_t)(other[category]) * mclk_step;
			break;
		}
		case 4: /* PUSH */
			push(value);
			cycles += (uint64_t)(push_cost[category]) * mclk_step;
			break;
		default: /* CALL */
			push(reg[PC]);
			reg[PC] = value;
			cycles += (uint64_t)(call_cost[category]) * mclk_step;
			break;
		}
		return;
	}
	if (instruction < 0x4000)
		fail("instruction inconnue");

	/* Deux opérandes */
	const uint8_t operation = instruction >> 12;
	const operand_s from = source(instruction >> 8 & 15, instruction >> 4 & 3, byte, &category);
	const uint16_t first = get(&from, byte);
	operand_s to = {0};
	const uint8_t target = instruction & 15;
	if (instruction & 0x0080) {
		const uint16_t base = target == SR ? 0 : reg[target]; /* pour le PC : adresse du mot d'extension */
		to.address = (uint16_t)(base + fetch());
		static const uint8_t cost[5] = {4, 5, 5, 5, 6};
		cycles += (uint64_t)(cost[category]) * mclk_step;
	} else {
		to.is_register = true;
		to.number = target;
		static const uint8_t cost[5] = {1, 2, 2, 2, 3}, cost_pc[5] = {2, 2, 3, 3, 3};
		cycles += (uint64_t)(target == PC ? cost_pc[category] : cost[category]) * mclk_step;
	}
	if (operation == 4) { /* MOV */
		put(&to, byte, first);
		return;
	}
	const uint16_t second = get(&to, byte);
	uint32_t wide;
	uint16_t result;
	switch (operation) {
	case 5: /* ADD */
	case 6: /* ADDC */
		wide = (uint32_t)first + second + (operation == 6 && (reg[SR] & FLAG_C) ? 1 : 0);
		result = (uint16_t)(wide & mask);
		set_flags(result, byte, wide > mask, (~(first ^ second) & (first ^ result) & sign) != 0);
		put(&to, byte, result);
		break;
	case 7: /* SUBC */
	case 8: /* SUB */
	case 9: { /* CMP */
		const uint16_t inverted = (uint16_t)(~first & mask);
		wide = (uint32_t)inverted + second + (operation != 7 || (reg[SR] & FLAG_C) ? 1 : 0);
		result = (uint16_t)(wide & mask);
		set_flags(result, byte, wide > mask, (~(inverted ^ second) & (inverted ^ result) & sign) != 0);
		if (operation != 9)
			put(&to, byte, result);
		break;
	}
	case 10: { /* DADD */
		unsigned carry = reg[SR] & FLAG_C ? 1 : 0;
		result = 0;
		for (int shift = 0; shift < (byte ? 8 : 16); shift += 4) {
			unsigned digit = (first >> shift & 15) + (second >> shift & 15) + carry;
			carry = digit > 9;
			if (carry)
				digit -= 10;
			result |= (uint16_t)(digit << shift);
		}
		set_flags(result, byte, carry, false);
		put(&to, byte, result);
		break;
	}
	case 11: /* BIT */
		result = first & second;
		set_flags(result, byte, (result & mask) != 0, false);
		break;
	case 12: /* BIC */
		put(&to, byte, (uint16_t)(second & ~first));
		break;
	case 13: /* BIS */
		put(&to, byte, second | first);
		break;
	case 14: /* XOR */
		result = first ^ second;
		set_flags(result, byte, (result & mask) != 0, (first & second & sign) != 0);
		put(&to, byte, result);
		break;
	default: /* AND */
		result = first & second;
		set_flags(result, byte, (result & mask) != 0, false);
		put(&to, byte, result);
		break;
	}
}

/* ================================================================== MSP430F2618
 *
 * Mémoire : périphériques sous 0x200, mémoire d'information 0x1000-0x10FF, RAM 0x1100-0x30FF, flash 0x3100-0x1FFFF.
 */

#define X_MASK      0xfffffu
#define X_RAM_START 0x1100u
#define X_RAM_END   0x3100u
static unsigned long x_stack_low = X_RAM_END; /* plus bas pointeur de pile vu en RAM */
#define X_FLASH_END 0x20000u

/* --- entrées de la radio simulée */
static bool cord_present;        /* cordon PC : réception série de la prise au repos haut */
static bool switch_on = true;    /* interrupteur marche/arrêt */
static uint32_t switch_off_at_ms, switch_on_at_ms; /* bascules programmées, 0 : aucune */
static bool full_image;          /* --full : image complète, avec src/hal.c */
static bool use_pty;             /* --pty */
#define KEYS_MAX 32
static struct {
	uint32_t at_ms;
	uint8_t code;
} keys[KEYS_MAX];
static unsigned key_count;
#define KEY_MS 60u

static uint32_t x_ms(void)
{
	return (uint32_t)(cycles / (TIME_HZ / 1000));
}

static bool power_switch(void)
{
	const uint32_t now = x_ms();
	if (switch_on_at_ms && now >= switch_on_at_ms)
		return true;
	if (switch_off_at_ms && now >= switch_off_at_ms)
		return false;
	return switch_on;
}

/* --- compte rendu */
static unsigned long x_resets, x_interrupts, x_segments_erased, x_bytes_programmed, x_dma_bytes, x_spi_program_bytes;
static unsigned long x_app_starts, x_sleeps;
static bool x_in_boot = true;
static uint32_t x_boot_start = 0xf000u; /* début du chargeur : lu dans son image */

/* --- oscillateurs (notice de la famille MSP430x2xx, § 5.2.7) */
static uint64_t xt2_started;
static bool ofifg = true; /* levé à la mise sous tension */

/* Pas d'un cycle de l'oscillateur interne : 12 ou 16 MHz quand la plage (RSELx) et la prise (DCOCTL) sont celles de
 * l'étalonnage d'usine correspondant, 8 MHz pour tout autre réglage (le réglage de reset, 1 MHz environ, compris :
 * le simulateur ne s'en sert que pour la veille, où rien n'est chronométré) */
static unsigned dco_step(void)
{
	const uint8_t range = memory[0x57] & 0x0f, tap = memory[0x56];
	if (memory[0x10fb] != 0xff && range == (memory[0x10fb] & 0x0f) && tap == memory[0x10fa])
		return 4; /* CALBC1_12MHZ, CALDCO_12MHZ */
	if (memory[0x10f9] != 0xff && range == (memory[0x10f9] & 0x0f) && tap == memory[0x10f8])
		return 3; /* CALBC1_16MHZ, CALDCO_16MHZ */
	return REF_STEP;
}

static uint16_t ta_now(void);
static void ta_schedule(void);
static uint64_t ta_origin;
static uint16_t ta_base;

/* Après une écriture dans DCOCTL, BCSCTL1 ou BCSCTL2 : MCLK suit SELMx (quartz XT2, sinon oscillateur interne) et
 * DIVMx, SMCLK suit SELS et DIVSx. Le compteur du Timer A, cadencé par SMCLK, garde sa valeur. */
static void clock_update(void)
{
	const uint16_t counter = ta_now();
	const uint8_t control = memory[0x58];
	mclk_step = ((control & 0xc0) == 0x80 ? REF_STEP : dco_step()) << (control >> 4 & 3);
	smclk_step = (control & 0x08 ? REF_STEP : dco_step()) << (control >> 1 & 3);
	ta_base = counter;
	ta_origin = cycles;
	ta_schedule();
}

static bool xt2_fault(void)
{
	const bool on = !(memory[0x57] & 0x80) || (memory[0x58] & 0x88);
	if (!on)
		return false;
	if ((memory[0x53] & 0xc0) != 0x80)
		return true; /* plage du quartz non réglée pour 8 MHz (XT2Sx) */
	return cycles - xt2_started < TIME_HZ / 1000 * 2; /* 2 ms de démarrage */
}

/* Pas de quartz 32 kHz sur la carte : l'oscillateur LFXT1 reste en défaut, sauf si l'oscillateur lent interne le
 * remplace (LFXT1Sx = 2), ce qui l'arrête */
static bool lfxt1_fault(void)
{
	return (memory[0x53] & 0x30) != 0x20;
}

static bool x_ofifg(void)
{
	if (xt2_fault() || lfxt1_fault())
		ofifg = true;
	return ofifg;
}

/* --- USCI_B0 en SPI, alimentée par le programme ou par le canal 0 du DMA */
static uint64_t b0_shift_end;
static bool b0_full;
static uint8_t b0_pending;
static uint32_t dma_source;
static uint16_t dma_left;

/* Sélection de l'écran : instants de sa montée et de sa retombée, pour les durées minimales de la spécification
 * Sharp (tsSCS 3 µs avant le premier octet, thSCS 1 µs après le dernier, twSCSL 1 µs à l'état bas). Le pilote les
 * tient par des attentes comptées en cycles du processeur : elles doivent suivre sa fréquence. */
static uint64_t scs_rise, scs_fall;
#define MICROSECOND (TIME_HZ / 1000000UL)

static uint64_t b0_byte_cycles(void)
{
	const unsigned divider = memory[0x6a] | memory[0x6b] << 8;
	return 8ull * (divider ? divider : 1u) * smclk_step;
}

/* Un octet entre dans le registre à décalage : l'écran le reçoit, dans l'ordre des bits de la ligne */
static void b0_capture(uint8_t value)
{
	if (!(memory[0x68] & 0x20))
		value = reversed(value); /* UCMSB à 0 : poids faible en premier */
	if (chip_select && !frame_length && cycles - scs_rise < 3 * MICROSECOND)
		fail("écran : premier octet moins de 3 µs après la montée de SCS");
	if (chip_select && frame_length < sizeof frame)
		frame[frame_length++] = value;
}

/* Front montant de la demande d'émission (le tampon vient de se vider) : le DMA, s'il est armé sur elle, y range
 * l'octet suivant. Deux cycles de transfert et leur synchronisation sont pris au processeur. */
static void dma_feed(void)
{
	const uint16_t control = word_at(0x1d0);
	if (!(control & 0x0010) || (word_at(0x122) & 15) != 13)
		return;
	if (memory[0x01] & 0x08)
		return; /* UCB0TXIE à 1 : la demande ne déclenche pas le DMA */
	if ((control & 0x70c0) != 0x00c0 || (control & 0x0c00))
		fail("DMA : seul le transfert simple d'octets vers une adresse fixe est simulé");
	if (word_at(0x1d6) != 0x006f || (word_at(0x1d8) & 15))
		fail("DMA : destination autre que UCB0TXBUF");
	b0_pending = memory[dma_source & X_MASK];
	b0_full = true;
	if ((control & 0x0300) == 0x0300)
		++dma_source;
	else if ((control & 0x0300) == 0x0200)
		--dma_source;
	cycles += (uint64_t)(4) * mclk_step;
	++x_dma_bytes;
	if (--dma_left == 0)
		set_word(0x1d0, (uint16_t)((control & ~0x0010) | 0x0008)); /* DMAEN retombe, DMAIFG se lève */
}

static void b0_advance(void)
{
	while (b0_full && cycles >= b0_shift_end) {
		b0_full = false;
		b0_capture(b0_pending);
		b0_shift_end += b0_byte_cycles();
		dma_feed();
	}
}

static void b0_write(const uint8_t value)
{
	b0_advance();
	if (memory[0x69] & 1)
		fail("SPI : octet écrit alors que l'USCI_B0 est en reset");
	if (b0_full)
		fail("SPI : octet écrit alors que le tampon d'émission est plein");
	++x_spi_program_bytes;
	if (cycles >= b0_shift_end) {
		b0_shift_end = cycles + b0_byte_cycles();
		b0_capture(value);
		dma_feed(); /* le tampon est aussitôt libre : front montant de la demande */
	} else {
		b0_full = true;
		b0_pending = value;
	}
}

static bool b0_busy(void)
{
	b0_advance();
	return b0_full || cycles < b0_shift_end;
}

/* --- USCI_A0 (prise multifonction) et USCI_A1 (module HF) en liaison série */
typedef struct {
	uint8_t base;       /* adresse de UCAxCTL0 */
	uint64_t shift_end; /* émission */
	bool full;
	uint8_t pending;
	bool rx_flag;       /* réception */
	uint8_t rx_byte;
	uint64_t rx_next;
	unsigned long sent, received, overruns;
} uart_s;
static uart_s uart0 = {.base = 0x60}, uart1 = {.base = 0xd0};

static int pty_fd = -1;

/* Module HF simulé : il renvoie chaque octet reçu, un temps d'octet plus tard */
#define ECHO_SIZE 4096u
static struct {
	uint8_t byte;
	uint64_t at;
} echo[ECHO_SIZE];
static unsigned echo_head, echo_tail;
static bool module_echo;

/* Module ExpressLRS simulé (--module-elrs) : plus bas, après les fonctions de la liaison */
static bool module_elrs;
static void elrs_frame(const uint8_t *frame);

/* Trames CRSF vues sur la liaison vers le module (image complète) */
static uint8_t crsf_frame[64];
static unsigned crsf_length;
static unsigned long crsf_good, crsf_bad, crsf_channels, crsf_commands;
static uint64_t crsf_first, crsf_last;

static uint8_t crsf_crc(const uint8_t *data, unsigned length)
{
	uint8_t crc = 0;
	while (length--) {
		crc ^= *data++;
		for (int bit = 0; bit < 8; ++bit)
			crc = (uint8_t)(crc & 0x80 ? crc << 1 ^ 0xd5 : crc << 1);
	}
	return crc;
}

static void crsf_byte(const uint8_t byte)
{
	if (crsf_length == 0 && byte != 0xee && byte != 0xc8)
		return;
	if (crsf_length == 1 && (byte < 2 || byte > 62)) {
		crsf_length = 0;
		++crsf_bad;
		return;
	}
	crsf_frame[crsf_length++] = byte;
	if (crsf_length < 2 || crsf_length < crsf_frame[1] + 2u)
		return;
	if (crsf_crc(crsf_frame + 2, crsf_length - 3) == crsf_frame[crsf_length - 1]) {
		++crsf_good;
		if (crsf_frame[2] == 0x16)
			++crsf_channels;
		else if (crsf_frame[2] == 0x32)
			++crsf_commands;
		if (!crsf_first)
			crsf_first = cycles;
		crsf_last = cycles;
		if (module_elrs)
			elrs_frame(crsf_frame);
	} else
		++crsf_bad;
	crsf_length = 0;
}

static uint64_t uart_byte_cycles(const uart_s *const uart)
{
	const unsigned divider = memory[uart->base + 2] | memory[uart->base + 3] << 8;
	return 10ull * (divider ? divider : 1u) * smclk_step;
}

/*
 * Module ExpressLRS simulé : le vrai binaire de la radio reçoit les réponses du faux module du simulateur PC
 * (../app/sim/fake_devices.h, inclus ici avec le peu qu'il attend de son hôte). Comme le vrai module, il ne parle
 * qu'après une trame reçue, commence ses trames par 0xC8, et envoie ses statistiques de liaison toutes les 240 ms,
 * qualité nulle faute de récepteur.
 */
enum { DEV_UINT8 = 0, DEV_SELECTION = 9, DEV_FOLDER = 11, DEV_INFO = 12, DEV_COMMAND = 13 };
enum { DEV_STEP_IDLE, DEV_STEP_CLICK, DEV_STEP_RUNNING, DEV_STEP_ASK, DEV_STEP_CONFIRM, DEV_STEP_CANCEL, DEV_STEP_QUERY };
#define DEV_HIDDEN           0x80u
#define DEV_ADDRESS_MODULE   0xeeu
#define DEV_ADDRESS_RECEIVER 0xecu
#define DEV_FLAG_CONNECTED   0x01u
#define DEV_FLAG_REFUSED     0x20u
#define CRSF_ADDRESS_RADIO   0xeau
static bool fake_linked, fake_silent;
static unsigned bad_frames;
static uint16_t now_ms;
static uint64_t elrs_free_at, elrs_stats_at;

static void feed(const uint8_t type, const uint8_t *const payload, const uint8_t length)
{
	uint8_t frame[70] = {0xc8, (uint8_t)(length + 2u), type};
	memcpy(frame + 3, payload, length);
	frame[3u + length] = crsf_crc(frame + 2, length + 1u);
	uint64_t at = cycles + 2 * uart_byte_cycles(&uart1);
	if (at < elrs_free_at)
		at = elrs_free_at; /* à la suite de la trame précédente */
	for (unsigned index = 0; index < 4u + length; ++index) {
		echo[echo_head % ECHO_SIZE].byte = frame[index];
		echo[echo_head % ECHO_SIZE].at = at;
		++echo_head;
		at += uart_byte_cycles(&uart1);
	}
	elrs_free_at = at;
}

#include "../app/sim/fake_devices.h"

static void elrs_frame(const uint8_t *const frame)
{
	now_ms = (uint16_t)(cycles / (TIME_HZ / 1000u));
	if (cycles - elrs_stats_at >= 240u * (TIME_HZ / 1000u)) {
		static const uint8_t stats[10] = {0, 0, 0, 0, 0, 27, 2, 0, 0, 0};
		elrs_stats_at = cycles;
		feed(0x14, stats, sizeof stats);
	}
	if (frame[2] != 0x16 && frame[2] != 0x32)
		fake_request(frame);
}

/* Un octet part sur la ligne */
static void uart_emit(uart_s *const uart, const uint8_t value, const uint64_t at)
{
	++uart->sent;
	if (uart == &uart0) {
		if (pty_fd >= 0) {
			const ssize_t written = write(pty_fd, &value, 1);
			(void)written;
		}
		return;
	}
	if (module_echo) {
		echo[echo_head % ECHO_SIZE].byte = value;
		echo[echo_head % ECHO_SIZE].at = at + 2 * uart_byte_cycles(uart);
		++echo_head;
	}
	crsf_byte(value);
}

static void uart_advance(uart_s *const uart)
{
	while (uart->full && cycles >= uart->shift_end) {
		uart->full = false;
		uart_emit(uart, uart->pending, uart->shift_end);
		uart->shift_end += uart_byte_cycles(uart);
	}
}

static void uart_write(uart_s *const uart, const uint8_t value)
{
	uart_advance(uart);
	/* Sur la carte, P2.3 (PPM vers le module) et P3.6 (émission série) vont à la même broche de la baie HF : si P2.3
	 * est en sortie pendant une trame, les deux se court-circuitent à chaque bit qui les oppose, et la vraie puce
	 * se réinitialise (relevé sur la radio le 24/12/2026) */
	if (uart == &uart1 && (memory[0x1b] & 0x40) && (memory[0x2a] & 0x08))
		fail("module HF : trame émise sur P3.6 alors que P2.3, reliée à la même ligne, est en sortie");
	if (memory[uart->base + 1] & 1)
		fail("liaison série : octet écrit alors que l'USCI est en reset");
	if (uart->full)
		fail("liaison série : octet écrit alors que le tampon d'émission est plein");
	if (cycles >= uart->shift_end) {
		uart->shift_end = cycles + uart_byte_cycles(uart);
		uart_emit(uart, value, cycles);
	} else {
		uart->full = true;
		uart->pending = value;
	}
}

/* Réception : les octets qui attendent sont tenus pour arrivés l'un derrière l'autre, au débit de la liaison. Un
 * octet que le programme n'a pas lu quand le suivant arrive est perdu, comme sur la radio. */
static void uart_receive(uart_s *const uart)
{
	if (cycles < uart->rx_next || (memory[uart->base + 1] & 1))
		return;
	uint8_t byte = 0;
	bool got = false;
	if (uart == &uart0) {
		if (pty_fd >= 0)
			got = read(pty_fd, &byte, 1) == 1;
	} else if (echo_tail != echo_head && cycles >= echo[echo_tail % ECHO_SIZE].at) {
		byte = echo[echo_tail++ % ECHO_SIZE].byte;
		got = true;
	}
	if (!got) {
		uart->rx_next = cycles + uart_byte_cycles(uart) / 2;
		return;
	}
	if (uart->rx_flag) {
		++uart->overruns;
		memory[uart->base + 5] |= 0x20; /* UCOE */
	}
	uart->rx_byte = byte;
	uart->rx_flag = true;
	uart->rx_next = cycles + uart_byte_cycles(uart);
	++uart->received;
}

/* --- Timer A en mode continu : interruption de CCR0 (ta_origin et ta_base : plus haut, avec les horloges) */
static uint64_t ta_event = UINT64_MAX;
static bool ta_running;

/* Durée d'un pas du compteur : le firmware le cadence par SMCLK */
static unsigned ta_divider(void)
{
	return (1u << (word_at(0x160) >> 6 & 3)) * smclk_step;
}

static uint16_t ta_now(void)
{
	return ta_running ? (uint16_t)(ta_base + (cycles - ta_origin) / ta_divider()) : ta_base;
}

static void ta_schedule(void)
{
	if (!ta_running) {
		ta_event = UINT64_MAX;
		return;
	}
	const uint64_t ticks = (cycles - ta_origin) / ta_divider();
	const uint16_t ahead = (uint16_t)(word_at(0x172) - (uint16_t)(ta_base + ticks));
	ta_event = ta_origin + (ticks + (ahead ? ahead : 0x10000u)) * ta_divider();
}

static void ta_control(const uint16_t value)
{
	const uint16_t current = ta_now();
	set_word(0x160, (uint16_t)(value & ~0x0004));
	ta_base = value & 0x0004 ? 0 : current; /* TACLR */
	ta_origin = cycles;
	const unsigned mode = value >> 4 & 3;
	if (mode && mode != 2)
		fail("Timer A : seul le mode continu est simulé");
	ta_running = mode == 2;
	ta_schedule();
}

/* --- convertisseur : une séquence de 16 mesures par demande, interruption de fin de séquence */
static uint64_t adc_done = UINT64_MAX;
#define ADC_SEQUENCE_PERIODS 3280u /* 16 mesures de 205 périodes de l'horloge du convertisseur */

/* Durée d'une séquence, d'après ADC12CTL1 : source (MCLK ou SMCLK ; l'oscillateur du convertisseur et ACLK sont
 * comptés à 8 MHz) et diviseur. La fiche technique limite cette horloge à 6,3 MHz. */
static uint64_t adc_sequence_time(void)
{
	const uint16_t control = word_at(0x1a2);
	const unsigned source = control >> 3 & 3, divider = (control >> 5 & 7) + 1u;
	const unsigned step = (source == 2 ? mclk_step : source == 3 ? smclk_step : REF_STEP) * divider;
	if (TIME_HZ / step > 6300000UL)
		fail("convertisseur : horloge au-dessus de 6,3 MHz");
	return (uint64_t)ADC_SEQUENCE_PERIODS * step;
}

static uint16_t x_key_measure(void)
{
	const uint32_t now = x_ms();
	for (unsigned index = 0; index < key_count; ++index)
		if (now >= keys[index].at_ms && now < keys[index].at_ms + KEY_MS)
			return (uint16_t)(keys[index].code * 256u + 100u);
	return 100u;
}

static void adc_complete(void)
{
	/* Organes au repos, comme app/bench/bench_hal.c : manches au neutre, gaz au ralenti, curseur E en bas */
	static const uint16_t axes[7] = {2048, 2048, 2048, 3800, 300, 2048, 0};
	static const uint16_t mux[8] = {3800, 2470, 3800, 2470, 38, 38, 0, 1938};
	/* Entrée de chaque emplacement de la séquence, lue dans ADC12MCTLx : A2, A1, A0, A3, A5, A4 et la voie 9 sont
	 * les organes, dans cet ordre ; A7 le courant de l'accu, au repos ; A6 la sortie du multiplexeur */
	static const uint8_t organ[16] = {[2] = 0, [1] = 1, [0] = 2, [3] = 3, [5] = 4, [4] = 5, [9] = 6};
	const unsigned channel = memory[0x31] >> 5;
	const uint16_t mux_value = channel == 6 ? x_key_measure() : mux[channel];
	for (unsigned slot = 0; slot < 16; ++slot) {
		const unsigned input = memory[0x80 + slot] & 0x0f;
		set_word((uint16_t)(0x140 + 2 * slot), input == 6 ? mux_value : input == 7 ? 675 : axes[organ[input]]);
	}
	set_word(0x1a4, 0xffff);
	adc_done = UINT64_MAX;
}

/* --- reset par le chien de garde : les registres retrouvent leur état de reset, la RAM et la flash restent */
static void x_puc(void)
{
	static const uint8_t cleared[] = {0x00, 0x01, 0x06, 0x1a, 0x1b, 0x1e, 0x1f, 0x22, 0x25, 0x26, 0x2a, 0x2d, 0x2e,
	                                  0x32, 0x33, 0x36, 0x37, 0x58};
	for (unsigned index = 0; index < sizeof cleared; ++index)
		memory[cleared[index]] = 0;
	memory[0x61] = memory[0x69] = memory[0xd1] = memory[0xd9] = 0x01; /* USCI en reset */
	memory[0x56] = 0x60;                                 /* DCOCTL et RSELx : réglage de reset de l'oscillateur */
	memory[0x57] = (uint8_t)((memory[0x57] & 0xf0) | 0x07);
	clock_update();
	uart0.full = uart1.full = uart0.rx_flag = uart1.rx_flag = false;
	b0_full = false;
	if (chip_select) { /* les ports repassent en entrée : la sélection de l'écran retombe */
		chip_select = false;
		frame_length = 0;
	}
	set_word(0x128, 0x9600);
	set_word(0x12c, (uint16_t)(0x9618 | (word_at(0x12c) & 0x0040)));
	set_word(0x120, 0x6900);
	reg[SR] = 0;
	reg[PC] = word_at(0xfffe);
	++x_resets;
	x_in_boot = true;
}

/* --- flash */
static void x_flash_write(const uint32_t address, const uint8_t value, const bool word, const uint8_t high)
{
	const uint16_t control = word_at(0x128), lock = word_at(0x12c), clock = word_at(0x12a);
	if (lock & 0x0010)
		fail("écriture en flash alors qu'elle est verrouillée");
	const bool info = address < 0x1100;
	if (info && address >= 0x10c0 && (lock & 0x0040))
		fail("écriture dans le segment A de la mémoire d'information, verrouillé");
	/* Horloge de la flash : la source (MCLK si FSSEL = 1, sinon SMCLK) divisée par FN + 1 doit tomber entre 257 et
	 * 476 kHz. `divider` : durée d'une de ses périodes, en pas. */
	const unsigned divider = ((clock & 0x3f) + 1u) * ((clock >> 6 & 3) == 1 ? mclk_step : smclk_step);
	const unsigned long hertz = TIME_HZ / divider;
	if (hertz < 257000 || hertz > 476000)
		fail("horloge de la flash hors de 257-476 kHz");
	if (control & 0x0002) { /* ERASE : le segment entier, 4819 périodes pendant lesquelles le processeur attend */
		const uint32_t size = info ? 64 : 512;
		uint32_t start = address & ~(size - 1);
		uint32_t end = start + size;
		if (!info && start < X_RAM_END)
			start = X_RAM_END;
		memset(memory + start, 0xff, end - start);
		cycles += 4819ull * divider;
		++x_segments_erased;
	} else if (control & 0x0040) { /* WRT : un octet ou un mot, 30 périodes */
		memory[address] &= value;
		if (word)
			memory[address + 1] &= high;
		cycles += 30ull * divider;
		x_bytes_programmed += word ? 2 : 1;
	} else
		fail("écriture dans la flash sans commande d'écriture");
}

/* --- accès mémoire */
static uint8_t x_read_byte(const uint32_t address)
{
	if (address >= 0x200)
		return memory[address & X_MASK];
	switch (address) {
	case 0x02: /* IFG1 : défaut d'oscillateur */
		return (uint8_t)((memory[0x02] & ~0x02) | (x_ofifg() ? 0x02 : 0));
	case 0x03: /* IFG2 : USCI_A0 et USCI_B0 */
		uart_advance(&uart0);
		b0_advance();
		return (uint8_t)((memory[0x03] & 0xf0) | (uart0.rx_flag ? 0x01 : 0) | (uart0.full ? 0 : 0x02) | (b0_full ? 0 : 0x08));
	case 0x07: /* UC1IFG : USCI_A1 */
		uart_advance(&uart1);
		return (uint8_t)((memory[0x07] & 0xf0) | (uart1.rx_flag ? 0x01 : 0) | (uart1.full ? 0 : 0x02) | 0x08);
	case 0x18: /* P3IN : cordon PC sur P3.5 ; les sorties se relisent */
		return (uint8_t)((memory[0x19] & memory[0x1a]) | (!(memory[0x1a] & 0x20) && cord_present ? 0x20 : 0));
	case 0x20: /* P1IN : interrupteur sur P1.4 */
		return (uint8_t)((memory[0x21] & memory[0x22]) | (power_switch() ? 0x10 : 0));
	case 0x53: /* BCSCTL3 : défauts des deux oscillateurs à quartz */
		return (uint8_t)((memory[0x53] & 0xfc) | (xt2_fault() ? 0x02 : 0) | (lfxt1_fault() ? 0x01 : 0));
	case 0x65: /* UCA0STAT */
		uart_advance(&uart0);
		return (uint8_t)((memory[0x65] & 0xfe) | (uart0.full || cycles < uart0.shift_end ? 1 : 0));
	case 0x66: /* UCA0RXBUF */
		uart0.rx_flag = false;
		memory[0x65] &= (uint8_t)~0x20;
		return uart0.rx_byte;
	case 0x6d: /* UCB0STAT */
		return (uint8_t)((memory[0x6d] & 0xfe) | (b0_busy() ? 1 : 0));
	case 0xd5: /* UCA1STAT */
		uart_advance(&uart1);
		return (uint8_t)((memory[0xd5] & 0xfe) | (uart1.full || cycles < uart1.shift_end ? 1 : 0));
	case 0xd6: /* UCA1RXBUF */
		uart1.rx_flag = false;
		memory[0xd5] &= (uint8_t)~0x20;
		return uart1.rx_byte;
	default:
		if (address == bench_ports)
			return (uint8_t)x_ms();
		if (address == bench_ports + 1)
			return (uint8_t)(x_ms() >> 8);
		return memory[address];
	}
}

static uint16_t x_read_word(const uint32_t address)
{
	const uint32_t even = address & 0xffffeu;
	if (even >= 0x200)
		return (uint16_t)(memory[even] | memory[even + 1] << 8);
	if (even >= 0x140 && even <= 0x15e) { /* la lecture d'une mesure efface son indicateur */
		set_word(0x1a4, (uint16_t)(word_at(0x1a4) & ~(1u << ((even - 0x140) / 2))));
		return word_at((uint16_t)even);
	}
	if (even == 0x170)
		return ta_now();
	if (even == 0x1d0)
		b0_advance(); /* DMA0CTL : DMAEN retombe quand le dernier octet est parti */
	if (even >= 0x100 && even != bench_ports)
		return word_at((uint16_t)even);
	return (uint16_t)(x_read_byte(even) | x_read_byte(even + 1) << 8);
}

static void x_write_byte(const uint32_t address, const uint8_t value)
{
	if (address >= X_RAM_START && address < X_RAM_END) {
		memory[address] = value;
		return;
	}
	if (address >= 0x1000) {
		if (address >= X_FLASH_END)
			fail("écriture hors de la mémoire");
		x_flash_write(address, value, false, 0);
		return;
	}
	if (address >= 0x200)
		fail("écriture hors de la RAM");
	switch (address) {
	case 0x02: /* IFG1 */
		ofifg = (value & 0x02) != 0;
		memory[0x02] = value;
		break;
	case 0x19: { /* P3OUT : bit 2 = SCS de l'écran */
		const bool selected = (value & 0x04) != 0;
		if (selected && !chip_select) {
			if (scs_fall && cycles - scs_fall < MICROSECOND)
				fail("écran : SCS remontée moins de 1 µs après sa retombée");
			scs_rise = cycles;
			frame_length = 0;
		}
		if (!selected && chip_select) {
			if (b0_busy())
				fail("écran : SCS relâchée avant la fin du dernier octet");
			if (frame_length && cycles - b0_shift_end < MICROSECOND)
				fail("écran : SCS relâchée moins de 1 µs après le dernier octet");
			scs_fall = cycles;
			lcd_frame();
		}
		chip_select = selected;
		memory[address] = value;
		break;
	}
	case 0x57: /* BCSCTL1 : mise en marche de XT2, plage de l'oscillateur interne */
		if ((memory[0x57] & 0x80) && !(value & 0x80))
			xt2_started = cycles;
		memory[address] = value;
		clock_update();
		break;
	case 0x56: /* DCOCTL */
	case 0x58: /* BCSCTL2 : sources et diviseurs de MCLK et de SMCLK */
		memory[address] = value;
		clock_update();
		break;
	case 0x61: /* UCA0CTL1 */
	case 0xd1: { /* UCA1CTL1 */
		uart_s *const uart = address == 0x61 ? &uart0 : &uart1;
		if (value & 1) {
			uart->full = uart->rx_flag = false;
			uart->shift_end = 0;
		}
		memory[address] = value;
		break;
	}
	case 0x69: /* UCB0CTL1 */
		if (value & 1) {
			b0_full = false;
			b0_shift_end = 0;
		}
		memory[address] = value;
		break;
	case 0x67:
		uart_write(&uart0, value);
		break;
	case 0xd7:
		uart_write(&uart1, value);
		break;
	case 0x6f:
		b0_write(value);
		break;
	default:
		memory[address] = value;
		break;
	}
}

static void x_write_word(const uint32_t address, const uint16_t value)
{
	const uint32_t even = address & 0xffffeu;
	if (even >= X_RAM_START && even < X_RAM_END) {
		memory[even] = (uint8_t)value;
		memory[even + 1] = (uint8_t)(value >> 8);
		return;
	}
	if (even >= 0x1000) {
		if (even >= X_FLASH_END)
			fail("écriture hors de la mémoire");
		x_flash_write(even, (uint8_t)value, true, (uint8_t)(value >> 8));
		return;
	}
	if (even >= 0x200)
		fail("écriture hors de la RAM");
	if (even < 0x100) {
		x_write_byte(even, (uint8_t)value);
		x_write_byte(even + 1, (uint8_t)(value >> 8));
		return;
	}
	if (even == bench_ports + 2) {
		mark(value);
		return;
	}
	if (even == bench_ports + 4) {
		finished = true;
		return;
	}
	switch (even) {
	case 0x120: /* WDTCTL : sans son mot de passe, reset, et WDTIFG levé (relevé sur la radio : IFG1 = 0x83) */
		if (value >> 8 != 0x5a) {
			x_puc();
			memory[0x02] |= 0x01;
		} else
			set_word(0x120, (uint16_t)(0x6900 | (value & 0xff)));
		return;
	case 0x128:
	case 0x12a:
	case 0x12c:
		if (value >> 8 != 0xa5) {
			x_puc();
			return;
		}
		if (even == 0x12c) /* FCTL3 : LOCKA bascule quand on y écrit 1 */
			set_word(0x12c, (uint16_t)(0x9600 | (value & 0x0010) | ((word_at(0x12c) ^ value) & 0x0040)));
		else
			set_word((uint16_t)even, (uint16_t)(0x9600 | (value & 0xff)));
		return;
	case 0x130: case 0x132: case 0x134: case 0x136:
		set_word((uint16_t)even, value);
		multiplier_mode = (uint16_t)even;
		return;
	case 0x138:
		set_word(0x138, value);
		multiply();
		return;
	case 0x160:
		ta_control(value);
		return;
	case 0x172:
		set_word(0x172, value);
		ta_schedule();
		return;
	case 0x1a0: /* ADC12CTL0 : ADC12SC lance une séquence si le convertisseur est en marche et autorisé */
		if ((value & 0x0013) == 0x0013)
			adc_done = cycles + adc_sequence_time();
		set_word(0x1a0, (uint16_t)(value & ~0x0001));
		return;
	case 0x1d0: { /* DMA0CTL */
		b0_advance();
		const bool was = (word_at(0x1d0) & 0x0010) != 0;
		set_word(0x1d0, value);
		if (!was && (value & 0x0010)) { /* armement : adresse et taille sont recopiées */
			dma_source = word_at(0x1d2) | (uint32_t)(word_at(0x1d4) & 15) << 16;
			dma_left = word_at(0x1da);
			if (!dma_left)
				set_word(0x1d0, (uint16_t)(value & ~0x0010));
		}
		return;
	}
	case 0x1d2: /* DMA0SA, DMA0DA : une écriture de 16 bits efface les 4 bits de poids fort */
	case 0x1d6:
		set_word((uint16_t)even, value);
		set_word((uint16_t)(even + 2), 0);
		return;
	default:
		set_word((uint16_t)even, value);
		return;
	}
}

/* --- processeur étendu (MSP430X) */

static uint16_t x_fetch(void)
{
	const uint16_t word = (uint16_t)(memory[reg[PC] & X_MASK] | memory[(reg[PC] + 1) & X_MASK] << 8);
	reg[PC] = (reg[PC] + 2) & X_MASK;
	return word;
}

static uint32_t x_read_address(const uint32_t address)
{
	return x_read_word(address) | (uint32_t)(x_read_word((address + 2) & X_MASK) & 15) << 16;
}

static void x_write_address(const uint32_t address, const uint32_t value)
{
	x_write_word(address, (uint16_t)value);
	x_write_word((address + 2) & X_MASK, (uint16_t)(value >> 16 & 15));
}

typedef struct {
	uint8_t kind; /* 0 registre, 1 constante, 2 mémoire */
	uint8_t number;
	uint32_t address, value;
} xoperand_s;

static uint32_t x_mask(const unsigned bits)
{
	return bits == 20 ? 0xfffffu : bits == 16 ? 0xffffu : 0xffu;
}

/* Adresse d'un opérande indexé, symbolique ou absolu. Sans mot d'extension, un index ajouté à un registre qui
 * pointe sous 64 Ko y reste (calcul sur 16 bits) ; avec, l'index a 20 bits. */
static uint32_t x_indexed(const unsigned number, const bool extended, const unsigned high)
{
	const uint32_t base = number == SR ? 0 : reg[number]; /* pour le PC : adresse du mot d'index */
	const uint16_t index = x_fetch();
	if (extended)
		return (base + ((uint32_t)high << 16 | index)) & X_MASK;
	if (number == SR)
		return index;
	if (base < 0x10000u)
		return (base + index) & 0xffffu;
	return (base + (uint32_t)(int32_t)(int16_t)index) & X_MASK;
}

/* Catégorie de durée : 0 registre ou constante générée, 1 @Rn, 2 @Rn+, 3 #N, 4 indexé, symbolique, absolu */
static xoperand_s x_source(const unsigned number, const unsigned mode, const unsigned bits, const bool extended,
                           const unsigned high, uint8_t *const category)
{
	xoperand_s operand = {0};
	if (number == CG || (number == SR && mode >= 2)) {
		static const uint32_t constants[2][4] = {{0, 0, 4, 8}, {0, 1, 2, 0xfffffu}};
		operand.kind = 1;
		operand.value = constants[number == CG][mode];
		*category = 0;
		return operand;
	}
	switch (mode) {
	case 0:
		operand.number = (uint8_t)number;
		*category = 0;
		break;
	case 1:
		operand.kind = 2;
		operand.address = x_indexed(number, extended, high);
		*category = 4;
		break;
	case 2:
		operand.kind = 2;
		operand.address = reg[number];
		*category = 1;
		break;
	default:
		if (number == PC) {
			const uint16_t low = x_fetch();
			operand.kind = 1;
			operand.value = extended ? ((uint32_t)high << 16 | low) : low;
			*category = 3;
		} else {
			operand.kind = 2;
			operand.address = reg[number];
			reg[number] = (reg[number] + (bits == 20 ? 4u : bits == 16 || number == SP ? 2u : 1u)) & X_MASK;
			*category = 2;
		}
		break;
	}
	return operand;
}

static uint32_t x_get(const xoperand_s *const operand, const unsigned bits)
{
	if (operand->kind == 0)
		return reg[operand->number] & x_mask(bits);
	if (operand->kind == 1)
		return operand->value & x_mask(bits);
	return bits == 20 ? x_read_address(operand->address) : bits == 16 ? x_read_word(operand->address)
	                                                                  : x_read_byte(operand->address);
}

/* Un résultat rangé dans un registre en efface les bits au-dessus de sa taille */
static void x_put(const xoperand_s *const operand, const unsigned bits, const uint32_t value)
{
	if (operand->kind == 0) {
		if (operand->number == CG)
			return;
		if (operand->number == PC)
			reg[PC] = value & (bits == 20 ? 0xffffeu : 0xfffeu);
		else if (operand->number == SR)
			reg[SR] = value & (bits == 8 ? 0xffu : 0xffffu);
		else
			reg[operand->number] = value & x_mask(bits);
	} else if (bits == 20)
		x_write_address(operand->address, value);
	else if (bits == 16)
		x_write_word(operand->address, (uint16_t)value);
	else
		x_write_byte(operand->address, (uint8_t)value);
}

static void x_flags(const uint32_t result, const unsigned bits, const bool carry, const bool overflow)
{
	reg[SR] &= (uint32_t)~(FLAG_C | FLAG_Z | FLAG_N | FLAG_V);
	if (carry)
		reg[SR] |= FLAG_C;
	if (!(result & x_mask(bits)))
		reg[SR] |= FLAG_Z;
	if (result >> (bits - 1) & 1)
		reg[SR] |= FLAG_N;
	if (overflow)
		reg[SR] |= FLAG_V;
}

/* Opération à deux opérandes (codes 4 à 15 du MSP430) sur `bits` bits */
static void x_alu(const unsigned operation, const xoperand_s *const from, const xoperand_s *const to, const unsigned bits)
{
	const uint32_t mask = x_mask(bits), sign = 1u << (bits - 1);
	const uint32_t first = x_get(from, bits);
	if (operation == 4) { /* MOV */
		x_put(to, bits, first);
		return;
	}
	const uint32_t second = x_get(to, bits);
	uint32_t wide, result;
	switch (operation) {
	case 5: /* ADD */
	case 6: /* ADDC */
		wide = first + second + (operation == 6 && (reg[SR] & FLAG_C) ? 1 : 0);
		result = wide & mask;
		x_flags(result, bits, wide > mask, (~(first ^ second) & (first ^ result) & sign) != 0);
		x_put(to, bits, result);
		break;
	case 7: /* SUBC */
	case 8: /* SUB */
	case 9: { /* CMP */
		const uint32_t inverted = ~first & mask;
		wide = inverted + second + (operation != 7 || (reg[SR] & FLAG_C) ? 1 : 0);
		result = wide & mask;
		x_flags(result, bits, wide > mask, (~(inverted ^ second) & (inverted ^ result) & sign) != 0);
		if (operation != 9)
			x_put(to, bits, result);
		break;
	}
	case 10: { /* DADD */
		unsigned carry = reg[SR] & FLAG_C ? 1 : 0;
		result = 0;
		for (unsigned shift = 0; shift < bits; shift += 4) {
			unsigned digit = (first >> shift & 15) + (second >> shift & 15) + carry;
			carry = digit > 9;
			if (carry)
				digit -= 10;
			result |= digit << shift;
		}
		x_flags(result, bits, carry, false);
		x_put(to, bits, result);
		break;
	}
	case 11: /* BIT */
		result = first & second;
		x_flags(result, bits, (result & mask) != 0, false);
		break;
	case 12: /* BIC */
		x_put(to, bits, second & ~first);
		break;
	case 13: /* BIS */
		x_put(to, bits, second | first);
		break;
	case 14: /* XOR */
		result = first ^ second;
		x_flags(result, bits, (result & mask) != 0, (first & second & sign) != 0);
		x_put(to, bits, result);
		break;
	default: /* AND */
		result = first & second;
		x_flags(result, bits, (result & mask) != 0, false);
		x_put(to, bits, result);
		break;
	}
}

static void x_push_word(const uint16_t value)
{
	reg[SP] = (reg[SP] - 2) & X_MASK;
	x_write_word(reg[SP], value);
}

/* Instructions d'adresse (code 0xxx) : MOVA, CMPA, ADDA, SUBA et décalages multiples */
static void x_address_instruction(const uint16_t word)
{
	const unsigned source = word >> 8 & 15, operation = word >> 4 & 15, target = word & 15;
	const uint32_t to_pc = target == PC ? 0xffffeu : X_MASK;
	uint32_t value;
	switch (operation) {
	case 0: /* MOVA @Rsrc, Rdst */
		reg[target] = x_read_address(reg[source]) & to_pc;
		cycles += (uint64_t)(3) * mclk_step;
		return;
	case 1: /* MOVA @Rsrc+, Rdst ; RETA quand Rsrc est la pile et Rdst le PC */
		value = x_read_address(reg[source]);
		reg[source] = (reg[source] + 4) & X_MASK;
		reg[target] = value & to_pc;
		cycles += (uint64_t)(3) * mclk_step;
		return;
	case 2: /* MOVA &abs20, Rdst */
		reg[target] = x_read_address((uint32_t)source << 16 | x_fetch()) & to_pc;
		cycles += (uint64_t)(4) * mclk_step;
		return;
	case 3: { /* MOVA x(Rsrc), Rdst */
		const uint32_t base = reg[source];
		reg[target] = x_read_address((base + (uint32_t)(int32_t)(int16_t)x_fetch()) & X_MASK) & to_pc;
		cycles += (uint64_t)(4) * mclk_step;
		return;
	}
	case 4:
	case 5: { /* RRCM, RRAM, RLAM, RRUM : 1 à 4 positions, sur 20 bits (.A) ou 16 */
		const unsigned count = (word >> 10 & 3) + 1, bits = operation == 4 ? 20 : 16;
		const uint32_t mask = x_mask(bits), sign = 1u << (bits - 1);
		uint32_t shifted = reg[target] & mask;
		bool carry = (reg[SR] & FLAG_C) != 0;
		for (unsigned step_index = 0; step_index < count; ++step_index) {
			const bool out_low = shifted & 1, out_high = (shifted & sign) != 0;
			switch (word >> 8 & 3) {
			case 0: /* RRCM : la retenue entre par le haut */
				shifted = shifted >> 1 | (carry ? sign : 0);
				carry = out_low;
				break;
			case 1: /* RRAM : le signe est gardé */
				shifted = shifted >> 1 | (shifted & sign);
				carry = out_low;
				break;
			case 2: /* RLAM */
				shifted = shifted << 1 & mask;
				carry = out_high;
				break;
			default: /* RRUM : un zéro entre par le haut */
				shifted >>= 1;
				carry = out_low;
				break;
			}
		}
		reg[target] = shifted;
		x_flags(shifted, bits, carry, false);
		cycles += (uint64_t)(count) * mclk_step;
		return;
	}
	case 6: /* MOVA Rsrc, &abs20 */
		x_write_address((uint32_t)target << 16 | x_fetch(), reg[source]);
		cycles += (uint64_t)(4) * mclk_step;
		return;
	case 7: { /* MOVA Rsrc, x(Rdst) */
		const uint32_t base = reg[target];
		x_write_address((base + (uint32_t)(int32_t)(int16_t)x_fetch()) & X_MASK, reg[source]);
		cycles += (uint64_t)(4) * mclk_step;
		return;
	}
	case 8: /* MOVA #imm20, Rdst ; BRA quand Rdst est le PC */
		reg[target] = ((uint32_t)source << 16 | x_fetch()) & to_pc;
		cycles += (uint64_t)(target == PC ? 3 : 2) * mclk_step;
		return;
	case 12: /* MOVA Rsrc, Rdst */
		reg[target] = reg[source] & to_pc;
		cycles += (uint64_t)(target == PC ? 2 : 1) * mclk_step;
		return;
	default:
		break;
	}
	/* CMPA, ADDA, SUBA : opérande immédiat (9, 10, 11) ou registre (13, 14, 15) */
	const bool immediate = operation < 12;
	const uint32_t first = immediate ? ((uint32_t)source << 16 | x_fetch()) : reg[source];
	const uint32_t second = reg[target];
	const unsigned kind = operation & 3; /* 1 CMPA, 2 ADDA, 3 SUBA */
	uint32_t wide;
	if (kind == 2)
		wide = first + second;
	else
		wide = (~first & X_MASK) + second + 1;
	const uint32_t result = wide & X_MASK;
	const uint32_t operand = kind == 2 ? first : ~first & X_MASK;
	x_flags(result, 20, wide > X_MASK, (~(operand ^ second) & (operand ^ result) & 0x80000u) != 0);
	if (kind != 1)
		reg[target] = result & to_pc;
	cycles += (uint64_t)(immediate ? 3 : target == PC ? 2 : 1) * mclk_step;
}

/* CALLA : l'adresse de retour est empilée sur deux mots, poids fort d'abord */
static void x_calla(const uint16_t word)
{
	const unsigned mode = word >> 4 & 15, number = word & 15;
	uint32_t target;
	switch (mode) {
	case 4:
		target = reg[number];
		cycles += (uint64_t)(4) * mclk_step;
		break;
	case 5: {
		const uint32_t base = reg[number];
		target = x_read_address((base + (uint32_t)(int32_t)(int16_t)x_fetch()) & X_MASK);
		cycles += (uint64_t)(6) * mclk_step;
		break;
	}
	case 6:
		target = x_read_address(reg[number]);
		cycles += (uint64_t)(5) * mclk_step;
		break;
	case 7:
		target = x_read_address(reg[number]);
		reg[number] = (reg[number] + 4) & X_MASK;
		cycles += (uint64_t)(5) * mclk_step;
		break;
	case 8:
		target = x_read_address((uint32_t)number << 16 | x_fetch());
		cycles += (uint64_t)(6) * mclk_step;
		break;
	case 9: {
		const uint32_t base = reg[PC];
		target = x_read_address((base + ((uint32_t)number << 16 | x_fetch())) & X_MASK);
		cycles += (uint64_t)(6) * mclk_step;
		break;
	}
	case 11:
		target = (uint32_t)number << 16 | x_fetch();
		cycles += (uint64_t)(4) * mclk_step;
		break;
	default:
		fail("instruction inconnue (CALLA)");
		return;
	}
	x_push_word((uint16_t)(reg[PC] >> 16));
	x_push_word((uint16_t)reg[PC]);
	reg[PC] = target & 0xffffeu;
}

/* Instructions à un opérande : RRC, SWPB, RRA, SXT, PUSH, CALL, et leurs formes étendues */
static void x_single(const uint16_t word, const bool extended, const uint16_t extension)
{
	const unsigned operation = word >> 7 & 7, mode = word >> 4 & 3, number = word & 15;
	const bool byte = (word & 0x0040) != 0;
	const bool by_register = extended && mode == 0;
	unsigned bits, repeat = 1, high = 0;
	bool zero_carry = false;
	if (!extended)
		bits = byte ? 8 : 16;
	else if (operation == 1 || operation == 3)
		bits = extension & 0x40 ? 16 : 20; /* SWPBX, SXTX */
	else
		bits = extension & 0x40 ? (byte ? 8 : 16) : 20;
	if (by_register) {
		repeat = (extension & 0x80 ? reg[extension & 15] & 15 : extension & 15) + 1u;
		zero_carry = (extension & 0x100) != 0;
	} else if (extended)
		high = extension >> 7 & 15;
	uint8_t category;
	const xoperand_s operand = x_source(number, mode, bits, extended, high, &category);
	const uint32_t mask = x_mask(bits), sign = 1u << (bits - 1);
	if (!extended) {
		static const uint8_t shift_cost[5] = {1, 3, 3, 0, 4}, push_cost[5] = {3, 3, 3, 3, 4}, call_cost[5] = {3, 4, 4, 4, 4};
		cycles += (uint64_t)(operation == 4 ? push_cost[category] : operation == 5 ? call_cost[category] : shift_cost[category]) * mclk_step;
	} else if (by_register)
		cycles += (uint64_t)(operation == 4 ? (bits == 20 ? 5 : 4) : 1 + repeat) * mclk_step;
	else {
		static const uint8_t word_cost[5] = {4, 4, 4, 4, 5}, address_cost[5] = {6, 6, 6, 6, 7};
		cycles += (uint64_t)(bits == 20 ? address_cost[category] : word_cost[category]) * mclk_step;
	}
	for (; repeat; --repeat) {
		uint32_t value = x_get(&operand, bits), result;
		if (zero_carry)
			reg[SR] &= (uint32_t)~FLAG_C;
		switch (operation) {
		case 0: /* RRC */
			result = value >> 1 | (reg[SR] & FLAG_C ? sign : 0);
			x_put(&operand, bits, result);
			x_flags(result, bits, value & 1, false);
			break;
		case 1: /* SWPB */
			result = (value << 8 & 0xff00u) | (value >> 8 & 0xffu) | (bits == 20 ? value & 0xf0000u : 0);
			x_put(&operand, bits, result);
			break;
		case 2: /* RRA */
			result = value >> 1 | (value & sign);
			x_put(&operand, bits, result);
			x_flags(result, bits, value & 1, false);
			break;
		case 3: /* SXT : dans un registre, le signe de l'octet bas s'étend jusqu'au bit 19 */
			result = value & 0x80 ? (value | 0xfff00u) : (value & 0xffu);
			if (operand.kind == 0 && !extended)
				reg[operand.number] = result & X_MASK;
			else
				x_put(&operand, bits, result & mask);
			x_flags(result, bits, (result & mask) != 0, false);
			break;
		case 4: /* PUSH */
			if (bits == 20) {
				reg[SP] = (reg[SP] - 4) & X_MASK;
				x_write_address(reg[SP], value);
			} else {
				reg[SP] = (reg[SP] - 2) & X_MASK;
				if (bits == 8)
					x_write_byte(reg[SP], (uint8_t)value);
				else
					x_write_word(reg[SP], (uint16_t)value);
			}
			break;
		case 5: /* CALL : adresses de 16 bits */
			x_push_word((uint16_t)reg[PC]);
			reg[PC] = value & 0xfffeu;
			break;
		default:
			fail("instruction inconnue");
			break;
		}
	}
}

/* Instructions à deux opérandes et leurs formes étendues */
static void x_double(const uint16_t word, const bool extended, const uint16_t extension)
{
	const unsigned operation = word >> 12, source = word >> 8 & 15, mode = word >> 4 & 3, target = word & 15;
	const bool byte = (word & 0x0040) != 0, to_memory = (word & 0x0080) != 0;
	const bool by_register = extended && mode == 0 && !to_memory;
	const unsigned bits = !extended ? (byte ? 8 : 16) : extension & 0x40 ? (byte ? 8 : 16) : 20;
	unsigned repeat = 1, high_source = 0, high_target = 0;
	bool zero_carry = false;
	if (by_register) {
		repeat = (extension & 0x80 ? reg[extension & 15] & 15 : extension & 15) + 1u;
		zero_carry = (extension & 0x100) != 0;
	} else if (extended) {
		high_source = extension >> 7 & 15;
		high_target = extension & 15;
	}
	uint8_t category;
	const xoperand_s from = x_source(source, mode, bits, extended, high_source, &category);
	xoperand_s to = {0};
	const bool light = operation == 4 || operation == 9 || operation == 11; /* MOV, CMP, BIT : un cycle de moins */
	if (to_memory) {
		to.kind = 2;
		to.address = x_indexed(target, extended, high_target);
		if (!extended) {
			static const uint8_t cost[5] = {4, 5, 5, 5, 6};
			cycles += (uint64_t)(cost[category] - (light ? 1 : 0)) * mclk_step;
		} else if (bits == 20) {
			static const uint8_t cost[5] = {7, 9, 9, 8, 10};
			cycles += (uint64_t)(cost[category] - (light ? 2 : 0)) * mclk_step;
		} else {
			static const uint8_t cost[5] = {5, 6, 6, 6, 7};
			cycles += (uint64_t)(cost[category] - (light ? 1 : 0)) * mclk_step;
		}
	} else {
		to.number = (uint8_t)target;
		if (!extended) {
			static const uint8_t cost[5] = {1, 2, 2, 2, 3}, cost_pc[5] = {2, 3, 3, 3, 3};
			cycles += (uint64_t)(target == PC ? cost_pc[category] : cost[category]) * mclk_step;
		} else if (by_register)
			cycles += (uint64_t)(1 + repeat) * mclk_step;
		else if (bits == 20) {
			static const uint8_t cost[5] = {2, 4, 4, 3, 5};
			cycles += (uint64_t)(cost[category] + (target == PC ? 1 : 0)) * mclk_step;
		} else {
			static const uint8_t cost[5] = {2, 3, 3, 3, 4};
			cycles += (uint64_t)(cost[category] + (target == PC ? 1 : 0)) * mclk_step;
		}
	}
	for (; repeat; --repeat) {
		if (zero_carry)
			reg[SR] &= (uint32_t)~FLAG_C;
		x_alu(operation, &from, &to, bits);
	}
}

static void x_step(void)
{
	uint16_t word = x_fetch(), extension = 0;
	bool extended = false;
	if ((word & 0xf800) == 0x1800) { /* mot d'extension : il précède l'instruction qu'il complète */
		extended = true;
		extension = word;
		word = x_fetch();
	}
	if ((word & 0xe000) == 0x2000) { /* sauts */
		const bool carry = reg[SR] & FLAG_C, zero = reg[SR] & FLAG_Z, negative = reg[SR] & FLAG_N;
		const bool overflow = (reg[SR] & FLAG_V) != 0;
		bool taken;
		switch (word >> 10 & 7) {
		case 0: taken = !zero; break;
		case 1: taken = zero; break;
		case 2: taken = !carry; break;
		case 3: taken = carry; break;
		case 4: taken = negative; break;
		case 5: taken = negative == overflow; break;
		case 6: taken = negative != overflow; break;
		default: taken = true; break;
		}
		if (taken) {
			int offset = word & 0x3ff;
			if (offset & 0x200)
				offset -= 0x400;
			reg[PC] = (uint32_t)((int32_t)reg[PC] + 2 * offset) & X_MASK;
		}
		cycles += (uint64_t)(2) * mclk_step;
		return;
	}
	if (word >= 0x4000) {
		x_double(word, extended, extension);
		return;
	}
	if (extended && word >= 0x1400)
		fail("mot d'extension devant une instruction qui n'en prend pas");
	if (word < 0x1000) {
		x_address_instruction(word);
		return;
	}
	if (word < 0x1300) {
		x_single(word, extended, extension);
		return;
	}
	if (word == 0x1300) { /* RETI : le mot d'état porte les 4 bits de poids fort du PC */
		const uint16_t status = x_read_word(reg[SP]);
		reg[SR] = status & 0x0fffu;
		reg[PC] = (x_read_word((reg[SP] + 2) & X_MASK) | (uint32_t)(status >> 12) << 16) & 0xffffeu;
		reg[SP] = (reg[SP] + 4) & X_MASK;
		cycles += (uint64_t)(3) * mclk_step;
		return;
	}
	if (word < 0x1400) {
		x_calla(word);
		return;
	}
	if (word < 0x1800) { /* PUSHM, POPM : plusieurs registres, de 20 bits (.A) ou de 16 */
		const unsigned count = (word >> 4 & 15) + 1, number = word & 15;
		const bool wide = !(word & 0x0100), pop = (word & 0x0200) != 0;
		for (unsigned index = 0; index < count; ++index) {
			if (!pop) {
				const uint32_t value = reg[(number - index) & 15];
				if (wide) {
					reg[SP] = (reg[SP] - 4) & X_MASK;
					x_write_address(reg[SP], value);
				} else
					x_push_word((uint16_t)value);
			} else {
				const unsigned to = (number + index) & 15;
				if (wide) {
					reg[to] = x_read_address(reg[SP]);
					reg[SP] = (reg[SP] + 4) & X_MASK;
				} else {
					reg[to] = x_read_word(reg[SP]);
					reg[SP] = (reg[SP] + 2) & X_MASK;
				}
			}
		}
		cycles += (uint64_t)(2 + (wide ? 2 * count : count)) * mclk_step;
		return;
	}
	fail("instruction inconnue");
}

/* Interruption en attente la plus prioritaire, si elles sont autorisées : le processeur empile son PC et son mot
 * d'état, puis saute à l'adresse rangée dans le vecteur */
static bool x_interrupt(void)
{
	if (!(reg[SR] & 0x0008))
		return false;
	uint16_t vector = 0;
	if ((word_at(0x162) & 0x0011) == 0x0011) { /* Timer A, CCR0 : seule source de son vecteur, effacée d'office */
		vector = 0xfff2;
		set_word(0x162, (uint16_t)(word_at(0x162) & ~0x0001));
	} else if (word_at(0x1a4) & word_at(0x1a6))
		vector = 0xffea; /* convertisseur */
	else if (memory[0x23] & memory[0x25])
		vector = 0xffe4; /* port 1 */
	else if (uart1.rx_flag && (memory[0x06] & 0x01))
		vector = 0xffe2; /* USCI_A1, réception */
	else if (!uart1.full && (memory[0x06] & 0x02) && !(memory[0xd1] & 1))
		vector = 0xffe0; /* USCI_A1, émission */
	if (!vector)
		return false;
	x_push_word((uint16_t)reg[PC]);
	x_push_word((uint16_t)((reg[PC] >> 16) << 12 | (reg[SR] & 0x0fffu)));
	reg[SR] = 0;
	reg[PC] = word_at(vector);
	cycles += (uint64_t)(5) * mclk_step;
	++x_interrupts;
	return true;
}

/* Ce qui avance avec le temps : compteur, convertisseur, liaisons, interrupteur */
static void x_events(void)
{
	static bool switch_before = true;
	if (cycles >= ta_event) {
		set_word(0x162, (uint16_t)(word_at(0x162) | 0x0001));
		ta_event += 0x10000ull * ta_divider();
	}
	if (cycles >= adc_done)
		adc_complete();
	if (b0_full)
		b0_advance();
	uart_advance(&uart0);
	uart_advance(&uart1);
	uart_receive(&uart0);
	uart_receive(&uart1);
	const bool now_on = power_switch();
	if (now_on != switch_before) { /* front sur P1.4 : montant si P1IES y vaut 0, descendant sinon */
		if (((memory[0x24] & 0x10) != 0) == !now_on)
			memory[0x23] |= 0x10;
		switch_before = now_on;
	}
}

/* ------------------------------------------------------------------ chargement et boucle */

/* Charge une image (ou ne fait que la parcourir si `store` est faux). Rend sa plus basse adresse. */
static unsigned load_hex(const char *const path, const bool store)
{
	FILE *const file = fopen(path, "r");
	if (!file) {
		perror(path);
		exit(2);
	}
	char line[600];
	unsigned lowest = 0x100000, base = 0;
	while (fgets(line, sizeof line, file)) {
		unsigned count, address, type;
		if (line[0] != ':' || sscanf(line + 1, "%2x%4x%2x", &count, &address, &type) != 3)
			continue;
		if (type == 4 || type == 2) { /* adresse étendue : 16 bits de poids fort, ou segment */
			unsigned upper;
			if (sscanf(line + 9, "%4x", &upper) != 1)
				fail("fichier HEX illisible");
			base = type == 4 ? upper << 16 : upper << 4;
			continue;
		}
		if (type != 0)
			continue;
		address += base;
		if (count && address < lowest)
			lowest = address;
		for (unsigned index = 0; index < count; ++index) {
			unsigned value;
			if (sscanf(line + 9 + 2 * index, "%2x", &value) != 1 || address + index > (f2618 ? 0xfffffu : 0xffffu))
				fail("fichier HEX illisible");
			if (store)
				memory[address + index] = (uint8_t)value;
		}
	}
	fclose(file);
	return lowest;
}

static unsigned sort_scope;

static int by_cost(const void *const a, const void *const b)
{
	const uint64_t first = symbols[*(const unsigned *)a].spent[sort_scope];
	const uint64_t second = symbols[*(const unsigned *)b].spent[sort_scope];
	return first < second ? 1 : first > second ? -1 : 0;
}

static void profile_report(const unsigned scope, const char *const title)
{
	static unsigned order[SYMBOLS_MAX];
	uint64_t total = 0;
	for (unsigned index = 0; index < symbol_count; ++index) {
		order[index] = index;
		total += symbols[index].spent[scope];
	}
	if (!total)
		return;
	sort_scope = scope;
	qsort(order, symbol_count, sizeof order[0], by_cost);
	printf("\n%s : %.0f ms, par fonction (aides du compilateur comptées chez l'appelant)\n", title, milliseconds(total));
	for (unsigned index = 0; index < 18 && index < symbol_count && symbols[order[index]].spent[scope]; ++index)
		printf("  %5.1f %%  %8.1f ms  %s\n", 100.0 * (double)symbols[order[index]].spent[scope] / (double)total,
		       milliseconds(symbols[order[index]].spent[scope]), symbols[order[index]].name);
}

/* État de reset du MSP430F2618 : périphériques, RAM vide, identifiant de la puce, étalonnage d'usine */
static void x_power_on(void)
{
	memset(memory, 0, 0x200);
	memset(memory + X_RAM_START, 0, X_RAM_END - X_RAM_START);
	memory[0x0ff0] = 0xf2; /* F241x, F261x */
	memory[0x0ff1] = 0x6f;
	memory[0x10f8] = 0x95; /* CALDCO_16MHZ, CALBC1_16MHZ, puis 12 et 8 MHz : valeurs plausibles, XT2OFF à 1 comme */
	memory[0x10f9] = 0x8f; /* l'usine les écrit */
	memory[0x10fa] = 0x9a;
	memory[0x10fb] = 0x8e;
	memory[0x10fc] = 0x92;
	memory[0x10fd] = 0x8d;
	memory[0x53] = 0x05;   /* BCSCTL3 */
	memory[0x56] = 0x60;   /* DCOCTL */
	memory[0x57] = 0x87;   /* BCSCTL1 : XT2 arrêté */
	memory[0x61] = memory[0x69] = memory[0xd1] = memory[0xd9] = 0x01;
	set_word(0x120, 0x6900);
	set_word(0x128, 0x9600);
	set_word(0x12a, 0x9642);
	set_word(0x12c, 0x9658);
	bench_ports = 0x1f8;
}

static volatile sig_atomic_t interrupted;

static void on_signal(const int number)
{
	(void)number;
	interrupted = 1;
}

/* Pseudo-terminal relié à la liaison série de la prise multifonction : son nom est affiché, l'outil PC l'ouvre
 * comme un port série */
static void open_pty(void)
{
	pty_fd = posix_openpt(O_RDWR | O_NOCTTY);
	if (pty_fd < 0 || grantpt(pty_fd) || unlockpt(pty_fd)) {
		perror("pseudo-terminal");
		exit(2);
	}
	const char *const name = ptsname(pty_fd);
	/* Côté esclave en mode brut dès maintenant : rien n'y est transformé ni renvoyé en écho */
	const int slave = open(name, O_RDWR | O_NOCTTY);
	if (slave >= 0) {
		struct termios settings;
		if (!tcgetattr(slave, &settings)) {
			cfmakeraw(&settings);
			tcsetattr(slave, TCSANOW, &settings);
		}
		/* gardé ouvert : le pseudo-terminal survit à la fermeture du port par l'outil PC */
	}
	fcntl(pty_fd, F_SETFL, fcntl(pty_fd, F_GETFL) | O_NONBLOCK);
	printf("liaison série de la prise multifonction : %s\n", name);
	fflush(stdout);
}

/* Avec --pty, le simulateur ne va pas plus vite que la radio : les délais du chargeur gardent leur sens */
static void follow_clock(void)
{
	static struct timespec start;
	static bool started;
	static uint64_t origin;
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	if (!started) {
		start = now;
		origin = cycles;
		started = true;
		return;
	}
	const double elapsed = (double)(now.tv_sec - start.tv_sec) + (double)(now.tv_nsec - start.tv_nsec) / 1e9;
	const double simulated = (double)(cycles - origin) / TIME_HZ;
	if (simulated > elapsed + 0.0005) {
		const double wait = simulated - elapsed;
		const struct timespec pause = {(time_t)wait, (long)((wait - (double)(time_t)wait) * 1e9)};
		nanosleep(&pause, NULL);
	}
}

static void x_report(void)
{
	const bool crystal = (memory[0x58] & 0x08) && !xt2_fault(); /* le quartz cadence SMCLK, donc les périphériques */
	printf("\nMSP430F2618 simulé pendant %.1f ms\n", milliseconds(cycles));
	printf("  resets : %lu ; passages du chargeur à l'application : %lu ; mises en veille : %lu ; interruptions : %lu\n",
	       x_resets, x_app_starts, x_sleeps, x_interrupts);
	printf("  horloge : %s, défaut d'oscillateur %s\n", crystal ? "quartz de 8 MHz en service" : "oscillateur interne",
	       x_ofifg() ? "levé (MCLK retenue sur l'oscillateur interne)" : "absent");
	printf("  processeur : %lu MHz, %s ; périphériques : %lu MHz\n", TIME_HZ / 1000000UL / mclk_step,
	       (memory[0x58] & 0xc0) == 0x80 ? "sur le quartz" : "sur l'oscillateur interne", TIME_HZ / 1000000UL / smclk_step);
	printf("  flash : %lu segments effacés, %lu octets écrits\n", x_segments_erased, x_bytes_programmed);
	/* Point le plus bas atteint par la pile, interruptions comprises : à comparer à la fin des variables (_end) */
	printf("  pile : descendue jusqu'à 0x%04lX, soit %lu octets sous le sommet de la RAM\n", x_stack_low,
	       (unsigned long)X_RAM_END - x_stack_low);
	printf("  écran : %u trames, dont %u d'écriture ; SPI : %lu octets par le programme, %lu par le DMA\n", frames,
	       frames_written, x_spi_program_bytes, x_dma_bytes);
	printf("  prise multifonction : %lu octets émis, %lu reçus, %lu perdus\n", uart0.sent, uart0.received, uart0.overruns);
	printf("  module HF : %lu octets émis, %lu reçus, %lu perdus ; trames CRSF valables : %lu (voies : %lu, commandes : %lu), "
	       "fausses : %lu\n", uart1.sent, uart1.received, uart1.overruns, crsf_good, crsf_channels, crsf_commands, crsf_bad);
	if (module_elrs)
		printf("  module ExpressLRS simulé : %u demandes, %u écritures, puissance d'indice %u, trames mal formées : %u\n",
		       fake_requests, fake_writes, module_params[7].value, bad_frames);
	if (crsf_channels > 1)
		printf("  cadence des trames de voies : %.1f Hz\n",
		       (double)(crsf_good - 1) * TIME_HZ / (double)(crsf_last - crsf_first));
	unsigned black = 0;
	for (unsigned line = 0; line < LCD_HEIGHT; ++line)
		for (unsigned index = 0; index < LCD_LINE; ++index)
			for (unsigned bit = 0; bit < 8; ++bit)
				black += !(lcd[line][index] >> bit & 1);
	printf("  image de l'écran : %u points noirs\n", black);
}

int main(int argc, char **argv)
{
	const char *images[8];
	unsigned image_count = 0;
	double full_seconds = 0;
	for (int index = 1; index < argc; ++index) {
		if (!strcmp(argv[index], "--mcu") && index + 1 < argc) {
			++index;
			if (!strcmp(argv[index], "f2618"))
				f2618 = true;
			else if (strcmp(argv[index], "f149")) {
				fprintf(stderr, "msp430emu : --mcu f149 ou f2618\n");
				return 2;
			}
		} else if (!strcmp(argv[index], "--symbols") && index + 1 < argc)
			load_symbols(argv[++index]);
		else if (!strcmp(argv[index], "--time") && index + 1 < argc && timed_count < TIMED_MAX)
			timed[timed_count++].name = argv[++index];
		else if (!strcmp(argv[index], "--frames"))
			show_frames = true;
		else if (!strcmp(argv[index], "--screens") && index + 1 < argc)
			screens_directory = argv[++index];
		else if (!strcmp(argv[index], "--full") && index + 1 < argc) {
			full_image = true;
			full_seconds = atof(argv[++index]);
		} else if (!strcmp(argv[index], "--module-echo"))
			module_echo = true; /* le module HF simulé renvoie chaque octet reçu : la réception travaille */
		else if (!strcmp(argv[index], "--module-elrs"))
			module_elrs = true; /* le module HF simulé répond comme un émetteur ExpressLRS */
		else if (!strcmp(argv[index], "--pty"))
			use_pty = module_echo = true;
		else if (!strcmp(argv[index], "--cord"))
			cord_present = true;
		else if (!strcmp(argv[index], "--switch-off"))
			switch_on = false;
		else if (!strcmp(argv[index], "--switch-off-at") && index + 1 < argc)
			switch_off_at_ms = (uint32_t)atol(argv[++index]);
		else if (!strcmp(argv[index], "--switch-on-at") && index + 1 < argc)
			switch_on_at_ms = (uint32_t)atol(argv[++index]);
		else if (!strcmp(argv[index], "--key") && index + 1 < argc && key_count < KEYS_MAX) {
			unsigned at, code;
			if (sscanf(argv[++index], "%u:%u", &at, &code) != 2) {
				fprintf(stderr, "msp430emu : --key instant_ms:code\n");
				return 2;
			}
			keys[key_count].at_ms = at;
			keys[key_count++].code = (uint8_t)code;
		} else if (argv[index][0] == '-') {
			fprintf(stderr, "msp430emu : option inconnue %s\n", argv[index]);
			return 2;
		} else if (image_count < sizeof images / sizeof images[0])
			images[image_count++] = argv[index];
	}
	if (!image_count) {
		fprintf(stderr, "usage : msp430emu [--mcu f149|f2618] [--symbols table] [--time fonction]... [--screens dossier] "
		                "[--full secondes] [--pty] [--cord] image.hex...\n");
		return 2;
	}
	memset(memory, 0xff, sizeof memory);
	memset(lcd, 0xff, sizeof lcd);
	if (f2618) {
		x_power_on();
		/* Les images sont chargées dans l'ordre : chargeur, réglages et modèles, application */
		for (unsigned index = 0; index < image_count; ++index) {
			const unsigned lowest = load_hex(images[index], true);
			if (lowest >= 0xe000 && lowest < 0x10000)
				x_boot_start = lowest;
		}
		if (word_at(0xfffe) == 0xffff) {
			fprintf(stderr, "msp430emu : pas de vecteur de reset ; donner aussi l'image du chargeur (build/boot)\n");
			return 2;
		}
	} else {
		memset(memory, 0, 0xa00);
		/* La dernière image est le programme : les précédentes (sauvegarde d'une radio) ne donnent que ce qui est
		 * rangé avant lui, réglages et modèles, et jamais les restes de leur propre programme. */
		const unsigned program = load_hex(images[image_count - 1], false);
		for (unsigned index = 0; index + 1 < image_count; ++index)
			load_hex(images[index], true);
		if (program < 0xffe0)
			memset(memory + program, 0xff, 0xffe0 - program); /* les vecteurs, eux, restent (reset du chargeur) */
		load_hex(images[image_count - 1], true);
	}
	for (unsigned index = 0; index < timed_count; ++index) {
		bool found = false;
		for (unsigned symbol = 0; symbol < symbol_count; ++symbol)
			if (!strcmp(symbols[symbol].name, timed[index].name)) {
				timed[index].entry = symbols[symbol].address;
				found = true;
			}
		if (!found)
			fprintf(stderr, "msp430emu : fonction %s absente de la table des symboles\n", timed[index].name);
	}
	if (use_pty) {
		if (!f2618) {
			fprintf(stderr, "msp430emu : --pty demande --mcu f2618\n");
			return 2;
		}
		open_pty();
		signal(SIGTERM, on_signal);
		signal(SIGINT, on_signal);
	}
	reg[PC] = word_at(0xfffe);
	unsigned user = 0; /* indice + 1 de la dernière fonction du firmware exécutée */
	uint64_t next_clock = 0;
	bool asleep = false;
	while (!finished && !interrupted) {
		const uint32_t at = reg[PC];
		for (unsigned index = 0; index < timed_count; ++index) {
			if (timed[index].running && at == timed[index].return_to && reg[SP] == timed[index].stack) {
				const uint64_t spent = cycles - timed[index].since;
				timed[index].running = false;
				timed[index].total += spent;
				++timed[index].calls;
				if (spent > timed[index].longest)
					timed[index].longest = spent;
			}
			if (timed[index].entry && at == timed[index].entry && !timed[index].running) {
				timed[index].running = true;
				if (f2618) { /* adresse de retour sur deux mots */
					timed[index].return_to = word_at((uint16_t)reg[SP]) | (uint32_t)(word_at((uint16_t)(reg[SP] + 2)) & 15) << 16;
					timed[index].stack = reg[SP] + 4;
				} else {
					timed[index].return_to = word_at((uint16_t)reg[SP]);
					timed[index].stack = (uint16_t)(reg[SP] + 2);
				}
				timed[index].since = cycles;
			}
		}
		const uint64_t before = cycles;
		if (f2618 && reg[SP] >= X_RAM_START && reg[SP] < x_stack_low)
			x_stack_low = reg[SP];
		if (!f2618) {
			step();
			if (reg[SR] & FLAG_CPUOFF)
				fail("processeur mis en veille");
		} else {
			if (reg[SR] & FLAG_CPUOFF) {
				/* En veille : le temps passe jusqu'à une interruption */
				if (!asleep) {
					asleep = true;
					++x_sleeps;
					printf("veille à %.1f ms\n", milliseconds(cycles));
				}
				if (!(reg[SR] & 0x0008))
					fail("processeur en veille, interruptions masquées : plus rien ne le réveillera");
				cycles += (uint64_t)(16) * mclk_step;
			} else {
				asleep = false;
				x_step();
			}
			x_events();
			x_interrupt();
			if (x_in_boot && reg[PC] < x_boot_start) {
				x_in_boot = false;
				++x_app_starts;
			}
			if (full_image && cycles > (uint64_t)(full_seconds * TIME_HZ))
				finished = true;
			if (use_pty && cycles >= next_clock) {
				follow_clock();
				next_clock = cycles + TIME_HZ / 2000;
			}
		}
		if (symbol_of[at] && !symbols[symbol_of[at] - 1].library)
			user = symbol_of[at];
		if (user) {
			symbols[user - 1].spent[0] += cycles - before;
			for (unsigned index = 0; index < timed_count; ++index)
				if (timed[index].running)
					symbols[user - 1].spent[index + 1] += cycles - before;
		}
		if (!use_pty && cycles > (uint64_t)TIME_HZ * 600)
			fail("plus de 10 minutes simulées");
	}
	interval_report();
	profile_report(0, "Tout le programme");
	for (unsigned index = 0; index < timed_count; ++index) {
		char title[80];
		snprintf(title, sizeof title, "Pendant %s", timed[index].name);
		profile_report(index + 1, title);
	}
	if (f2618)
		x_report();
	return 0;
}
