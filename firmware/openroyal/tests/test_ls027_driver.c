/*
 * OpenRoyal - test sur PC du pilote de l'écran Sharp LS027B7DH01 (src/ls027.c), de bout en bout.
 *
 * Le pilote réel est compilé avec un faux <msp430.h> (tests/host). En face, un modèle de l'écran écrit d'après la
 * spécification Sharp LCP-2110015A : il suit SCS, DISP et le 5 V, décode chaque trame SPI (mode, adresses bit de
 * poids faible en premier, 400 points, bits de remplissage) et tient à jour sa mémoire de 400x240 points.
 * Le test propose des images bande par bande, comme la boucle principale, et vérifie l'image obtenue, les séquences
 * d'alimentation, l'inversion COM et l'économie d'envois.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "hd.h"
#include "ls027.h"

#ifndef LCD_ROTATE
#define LCD_ROTATE 0
#endif

static unsigned checks;

static void check(const int condition, const char *const what, const long detail)
{
	++checks;
	if (!condition) {
		printf("ECHEC : %s (%ld)\n", what, detail);
		exit(1);
	}
}

/* ------------------------------------------------------------------ matériel simulé */

uint8_t U0CTL, U0BR0, U0BR1, U0MCTL, ME1, IFG1 = UTXIFG0, P3OUT, P4OUT;

static uint8_t u0tctl;
uint8_t *host_u0tctl(void)
{
	u0tctl |= TXEPT; /* l'octet est considéré parti dès qu'il est écrit */
	return &u0tctl;
}

static uint16_t now_ms;
static unsigned long long cycles; /* temps écoulé dans le pilote, en cycles de 125 ns */

uint16_t tick_ms(void)
{
	return now_ms;
}

/* --- modèle de l'écran --- */
static unsigned char memory[LS027_HEIGHT][LS027_WIDTH]; /* 1 = noir */
static int memory_known;      /* la mémoire a été effacée depuis la mise sous tension */
static uint8_t frame[1024];
static unsigned frame_length;
static int selected;
static uint8_t slot;          /* octet en cours d'écriture dans U0TXBUF */
static int slot_pending;
static unsigned long long select_time, last_byte_time, deselect_time;
static int vcom = -1;         /* dernier M1 reçu */
static unsigned frames, written_lines, clears, vcom_changes;
static unsigned long long last_vcom_change_ms;
static int vcom_timed;
static unsigned event_count;  /* ordre des événements d'alimentation */
static unsigned power_event, clear_event, disp_event;
static uint8_t previous_p3, previous_p4;

static unsigned reverse(const unsigned value)
{
	unsigned result = 0;
	for (unsigned bit = 0; bit < 8U; ++bit)
		if (value >> bit & 1U)
			result |= 0x80U >> bit;
	return result;
}

static void frame_end(void)
{
	check(frame_length >= 2U, "trame trop courte", frame_length);
	const unsigned mode = frame[0];
	check((mode & 0x1fU) == 0U, "bits de remplissage du mode", mode);
	check(P4OUT & P4_LCD_RES, "trame sans le 5 V", frames);
	const int m1 = (mode & 0x40U) != 0;
	if (m1 != vcom) {
		if (vcom >= 0 && vcom_timed) {
			const long half = (long)(now_ms - last_vcom_change_ms);
			check(half >= 450 && half <= 600, "demi-période de l'inversion COM (ms)", half);
		}
		if (vcom >= 0)
			vcom_timed = 1;
		last_vcom_change_ms = now_ms;
		vcom = m1;
		++vcom_changes;
	}
	++frames;
	const unsigned long long high_cycles = cycles - select_time;
	if (mode & 0x80U) { /* écriture de lignes */
		check(!(mode & 0x20U), "écriture et effacement ensemble", mode);
		check(memory_known, "écriture avant l'effacement initial", frames);
		check((frame_length - 2U) % 52U == 0U && frame_length >= 54U, "longueur d'une trame d'écriture", frame_length);
		check(high_cycles >= 220U * 8U, "SCS haut 220 µs au moins en écriture", (long)high_cycles);
		for (unsigned offset = 1U; offset + 52U <= frame_length; offset += 52U) {
			const unsigned line = reverse(frame[offset]);
			check(line >= 1U && line <= LS027_HEIGHT, "adresse de ligne", line);
			for (unsigned p = 0; p < LS027_WIDTH; ++p)
				memory[line - 1U][p] = !(frame[offset + 1U + p / 8U] >> (7U - p % 8U) & 1U);
			check(frame[offset + 51U] == 0U, "remplissage après la ligne", line);
			++written_lines;
		}
		check(frame[frame_length - 1U] == 0U, "remplissage de fin de trame", frame_length);
	} else {
		check(frame_length == 2U && frame[1] == 0U, "commande sans donnée : 16 bits", frame_length);
		check(high_cycles >= 12U * 8U, "SCS haut 12 µs au moins", (long)high_cycles);
		if (mode & 0x20U) {
			memset(memory, 0, sizeof memory);
			memory_known = 1;
			++clears;
			clear_event = ++event_count;
		}
	}
}

/* Appelé à chaque octet et à chaque temporisation : relève les fronts des broches */
static void pins(void)
{
	if (slot_pending) { /* l'octet précédent est parti : 8 bits à 1 MHz */
		check(selected, "octet envoyé hors sélection", frame_length);
		check(U0BR0 >= 4U, "horloge SPI au-delà de 2 MHz", U0BR0);
		check(frame_length < sizeof frame, "trame trop longue", frame_length);
		if (!frame_length)
			check(cycles - select_time >= 3U * 8U, "tsSCS : 3 µs avant la première horloge", (long)(cycles - select_time));
		frame[frame_length++] = slot;
		cycles += 8ULL * U0BR0;
		last_byte_time = cycles;
		slot_pending = 0;
	}
	const uint8_t p3 = P3OUT, p4 = P4OUT;
	if ((p4 ^ previous_p4) & P4_LCD_RES) {
		if (p4 & P4_LCD_RES) {
			power_event = ++event_count;
			memory_known = 0;
			vcom = -1; /* écran remis sous tension : polarité COM à reprendre */
			vcom_timed = 0;
			check(!(p3 & (P3_LCD_A0 | P3_LCD_CS)), "DISP et SCS bas à la montée du 5 V", p3);
		} else {
			check(!(p3 & P3_LCD_A0), "DISP bas avant la coupure du 5 V", p3);
			check(!(p3 & P3_LCD_CS), "SCS bas avant la coupure du 5 V", p3);
		}
	}
	if ((p3 ^ previous_p3) & P3_LCD_A0)
		disp_event = ++event_count;
	if ((p3 ^ previous_p3) & P3_LCD_CS) {
		if (p3 & P3_LCD_CS) {
			check(frames == 0U || cycles - deselect_time >= 8U, "twSCSL : SCS bas 1 µs au moins", (long)(cycles - deselect_time));
			selected = 1;
			frame_length = 0;
			select_time = cycles;
		} else {
			check(cycles - last_byte_time >= 8U, "thSCS : 1 µs après la dernière horloge", (long)(cycles - last_byte_time));
			selected = 0;
			deselect_time = cycles;
			frame_end();
		}
	}
	previous_p3 = p3;
	previous_p4 = p4;
}

uint8_t *host_spi_byte(void)
{
	pins();
	slot_pending = 1;
	return &slot;
}

void host_delay(const unsigned long count)
{
	pins();
	cycles += count;
	pins();
}

/* ------------------------------------------------------------------ image d'essai */

static unsigned char picture[LS027_HEIGHT][LS027_WIDTH]; /* 1 = noir, telle que l'utilisateur doit la voir */
static uint8_t lines[HD_BAND_BYTES];

static void band_lines(const unsigned band)
{
	memset(lines, 0, sizeof lines);
	for (unsigned line = 0; line < HD_BAND_LINES; ++line)
		for (unsigned x = 0; x < LS027_WIDTH; ++x)
			if (!picture[band * HD_BAND_LINES + line][x])
				lines[line * HD_LINE_BYTES + x / 8U] |= (uint8_t)(0x80U >> x % 8U); /* 1 = blanc */
}

static void compare_screen(const long detail)
{
	for (unsigned y = 0; y < LS027_HEIGHT; ++y)
		for (unsigned x = 0; x < LS027_WIDTH; ++x) {
			const unsigned char got = LCD_ROTATE ? memory[LS027_HEIGHT - 1U - y][LS027_WIDTH - 1U - x] : memory[y][x];
			check(got == picture[y][x], "point de l'écran", detail * 1000000L + (long)y * 1000L + x);
		}
}

/* Une image complète, comme la boucle principale : une bande proposée, puis envoyée au tour suivant si elle a
 * changé, un tour par milliseconde */
static unsigned show(void)
{
	unsigned sent = 0;
	for (unsigned band = 0; band < HD_BANDS; ++band) {
		band_lines(band);
		ls027_band((uint8_t)band, lines);
		++now_ms;
		while (ls027_busy()) {
			const unsigned long long before = cycles;
			ls027_step();
			check(cycles - before <= 4U * 8000U, "une bande part en moins de 4 ms", (long)(cycles - before));
			++now_ms;
			++sent;
			check(sent <= HD_BANDS, "nombre d'envois par image", sent);
		}
	}
	return sent;
}

static uint32_t random_state = 88172645U;
static unsigned random_bit(void)
{
	random_state ^= random_state << 13;
	random_state ^= random_state >> 17;
	random_state ^= random_state << 5;
	return random_state >> 9 & 1U;
}

int main(void)
{
	/* mise en marche : 5 V, effacement, DISP, dans cet ordre */
	ls027_start();
	check((U0CTL & (CHAR | SYNC | MM)) == (CHAR | SYNC | MM) && !(U0CTL & SWRST), "USART0 en SPI maître 8 bits", U0CTL);
	check((U0TCTL & (CKPH | CKPL | SSEL1 | STC)) == (CKPH | SSEL1 | STC), "horloge au repos à 0, donnée lue au front montant", U0TCTL);
	check(U0BR0 == 6U && U0BR1 == 0U, "SPI à 1,33 MHz", U0BR0);
	check(ME1 & USPIE0, "module SPI activé", ME1);
	check(power_event && power_event < clear_event && clear_event < disp_event, "ordre 5 V, effacement, DISP", disp_event);
	check((P3OUT & P3_LCD_A0) && !(P3OUT & P3_LCD_CS), "DISP haut, SCS bas après la mise en marche", P3OUT);
	check(clears == 1U && written_lines == 0U, "un seul effacement à la mise en marche", clears);
	check(cycles >= 70U * 8000ULL, "temporisations de mise en marche", (long)(cycles / 8000U));

	/* image quelconque : tout est envoyé, l'écran montre l'image */
	for (unsigned y = 0; y < LS027_HEIGHT; ++y)
		for (unsigned x = 0; x < LS027_WIDTH; ++x)
			picture[y][x] = (unsigned char)random_bit();
	unsigned sent = show();
	check(sent == HD_BANDS, "40 bandes pour une image entière", sent);
	check(written_lines == LS027_HEIGHT, "240 lignes pour une image entière", written_lines);
	compare_screen(1);

	/* même image : rien n'est renvoyé (pas d'inversion COM dans l'intervalle : moins de 500 ms écoulées) */
	check(now_ms < 400U, "durée simulée de la première image", now_ms);
	written_lines = 0;
	sent = show();
	check(sent == 0U && written_lines == 0U, "image inchangée : aucun envoi", written_lines);

	/* un point change : seule sa bande (6 lignes) est renvoyée */
	picture[135][270] ^= 1U;
	sent = show();
	check(sent == 1U && written_lines == HD_BAND_LINES, "une bande renvoyée pour un point changé", written_lines);
	compare_screen(2);

	/* écran laissé tel quel pendant 10 s : inversion COM régulière, chaque bande renvoyée d'office */
	written_lines = 0;
	const unsigned changes_before = vcom_changes, frames_before = frames;
	for (unsigned turn = 0; turn < 10000U / HD_BANDS; ++turn)
		(void)show();
	const unsigned changes = vcom_changes - changes_before;
	check(changes >= 18U && changes <= 21U, "inversions COM en 10 s", changes);
	check(frames - frames_before >= 10U, "au moins une trame par seconde", (long)(frames - frames_before));
	check(written_lines >= 34U * HD_BAND_LINES && written_lines <= 44U * HD_BAND_LINES, "bandes renvoyées d'office en 10 s", written_lines);
	compare_screen(3);

	/* une ligne altérée dans l'écran (parasite) est corrigée en moins de 11 s */
	memset(memory[LCD_ROTATE ? 139 : 100], 1, LS027_WIDTH);
	for (unsigned turn = 0; turn < 11000U / HD_BANDS; ++turn)
		(void)show();
	compare_screen(4);

	/* images successives, toutes différentes */
	for (unsigned round = 0; round < 20U; ++round) {
		for (unsigned y = 0; y < LS027_HEIGHT; ++y)
			for (unsigned x = 0; x < LS027_WIDTH; ++x)
				picture[y][x] = (unsigned char)(round % 3U == 0U ? ((x / (round + 1U) + y) & 1U) : random_bit());
		(void)show();
		compare_screen(10 + (long)round);
	}

	/* sans bande proposée : l'inversion COM continue */
	const unsigned idle_before = vcom_changes;
	for (unsigned turn = 0; turn < 3000U; ++turn) {
		ls027_step();
		++now_ms;
	}
	check(vcom_changes - idle_before >= 5U, "inversion COM sans bande en attente", (long)(vcom_changes - idle_before));

	/* envoi sans empreinte : la même bande repart à chaque demande, et l'écran garde l'image */
	band_lines(3);
	const unsigned lines_before = written_lines;
	for (unsigned turn = 0; turn < 2U; ++turn) {
		ls027_send(3, lines);
		check(ls027_busy(), "ls027_send : bande en attente", (long)turn);
		ls027_step();
		check(!ls027_busy(), "ls027_send : bande partie", (long)turn);
		++now_ms;
	}
	check(written_lines - lines_before == 2U * HD_BAND_LINES, "ls027_send : envoi sans condition",
	      (long)(written_lines - lines_before));
	compare_screen(50);

	/* arrêt alors qu'une bande attend : effacement, DISP, puis 5 V ; un second appel ne fait rien */
	picture[0][0] ^= 1U;
	band_lines(0);
	ls027_band(0, lines);
	check(ls027_busy(), "une bande en attente", 0);
	const unsigned clears_before = clears;
	event_count = 0;
	clear_event = disp_event = 0;
	ls027_off();
	pins(); /* la coupure du 5 V est la dernière action du pilote : le modèle la relève ici */
	check(clears == clears_before + 1U && clear_event == 1U && disp_event == 2U, "arrêt : effacement puis DISP", disp_event);
	check(!(P4OUT & P4_LCD_RES) && !(P3OUT & (P3_LCD_A0 | P3_LCD_CS)), "arrêt : 5 V, DISP et SCS à 0", P4OUT);
	check(!ls027_busy(), "plus rien en attente après l'arrêt", 0);
	const unsigned frames_at_stop = frames;
	ls027_off();
	pins();
	check(frames == frames_at_stop, "second arrêt sans effet", (long)(frames - frames_at_stop));

	/* remise en marche : l'image est entièrement renvoyée */
	ls027_start();
	written_lines = 0;
	(void)show();
	check(written_lines == LS027_HEIGHT, "image entière renvoyée après remise en marche", written_lines);
	compare_screen(99);

	printf("tests pilote LS027 (LCD_ROTATE=%d) : %u verifications passent, %u trames\n", LCD_ROTATE, checks, frames);
	return 0;
}
