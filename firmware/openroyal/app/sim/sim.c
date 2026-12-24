/*
 * OpenRoyal - simulateur PC du firmware complet : remplace le matériel (platform.h), joue des scénarios de touches
 * et écrit une image PBM de l'écran à chaque étape. Sert aussi de test : chaque vérification ratée fait échouer
 * `make sim`.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app.h"
#include "../boot.h"
#include "../devices.h"
#include "../draw.h"
#include "../platform.h"
#include "../screen.h"
#include "../store.h"
#include "../ui.h"
#include "../../src/gfx.h"

/* ------------------------------------------------------------------ matériel simulé */

static uint16_t now_ms;
/* Mesures : 0 = H droit, 1 = V gauche, 2 = H gauche (inversé), 3 = V droit (inversé), 4 = curseur E, 5 = curseur F.
 * Au départ : gaz au ralenti (manche droit en bas, mode 1 : mesure haute) et curseur E en bas. */
static uint16_t axes[7] = {2048, 2048, 2048, 3800, 300, 2048, 0};
static uint16_t mux[8];
static int16_t knob[2];
static uint16_t volts = 742;
static uint8_t flash[FLASH_SEGMENT_COUNT][FLASH_SEGMENT_SIZE];
static unsigned erase_count, sent_frames, tones;
static bool hf, power = true;
static uint8_t last_frame[64];
static uint8_t rx_queue[1024];
static unsigned rx_head, rx_tail;
static unsigned bad_frames; /* trames émises mal formées */
static void fake_request(const uint8_t *frame);
/* Faux module (fake_devices.h) : comme le vrai, il envoie ses statistiques de liaison toutes les 240 ms, avec une
 * qualité nulle tant qu'aucun récepteur n'est lié */
static bool fake_alive;  /* le faux module est en service */
static bool fake_linked; /* un récepteur est lié : il répond aussi */
static bool fake_silent; /* le module ne répond plus (éteint, en panne) */
static uint8_t fake_quality = 100; /* qualité de liaison annoncée quand un récepteur est lié, en % */
static uint16_t fake_stats_at;
static void feed_link_stats(uint8_t quality);

uint16_t tick_ms(void) { return now_ms; }
uint16_t adc_input(uint8_t index) { return axes[index]; }
uint16_t adc_mux(uint8_t channel) { return mux[channel]; }
/* Comme sur la radio : une voie du multiplexeur est convertie toutes les 16 ms, 2 ms après la voie précédente, et une
 * conversion n'est rendue qu'une fois. Le relevé des touches passe toutes les 10 ms : il n'en trouve pas toujours
 * une nouvelle. */
bool adc_mux_new(uint8_t channel, uint16_t *raw)
{
	static uint16_t taken[8];
	const uint16_t round = (uint16_t)((uint16_t)(now_ms - 2u * channel) / 16u);
	*raw = mux[channel];
	if (round == taken[channel])
		return false;
	taken[channel] = round;
	return true;
}
#if BATTERY_FILTER
/* Accu : `volts` est ce que la radio lirait avec le coefficient d'usine. L'étalonnage est celui de la radio
 * (../../src/battery.h), sans le lissage : un scénario voit tout de suite la tension qu'il vient de donner. */
static uint16_t volts_gain = BATTERY_GAIN_NOMINAL;
static uint16_t volts_fine(void)
{
	return (uint16_t)((((uint32_t)volts << 20) + BATTERY_GAIN_NOMINAL / 2u) / BATTERY_GAIN_NOMINAL);
}
uint16_t battery_centivolts(void) { return (uint16_t)((battery_scale(volts_fine(), volts_gain) + 8u) >> 4); }
void battery_calibrate(uint16_t gain) { volts_gain = battery_gain_checked(gain); }
uint16_t battery_gain_for(int16_t centivolts) { return battery_gain_reading(volts_fine(), centivolts); }
#else
uint16_t battery_centivolts(void) { return volts; }
#endif
int16_t encoder_take(uint8_t index) { const int16_t turns = knob[index]; knob[index] = 0; return turns; }
void buzzer_tone(uint16_t hertz, uint16_t duration_ms) { (void)hertz; (void)duration_ms; ++tones; }
void buzzer_pulse(uint16_t hertz, uint16_t duration_ms, uint16_t width_us)
{
	(void)hertz; (void)duration_ms; (void)width_us; ++tones;
}
void buzzer_melody(const uint16_t *notes, uint8_t count) { (void)notes; tones += count; }
static bool led;
void led_set(bool on) { led = on; }
bool power_switch_on(void) { return power; }
uint8_t clock_state(void) { return CLOCK_CRYSTAL; }
void power_shutdown(void) { power = false; }
void hf_uart_init(void) {}
void hf_uart_line(bool on) { (void)on; }
bool hf_uart_busy(void) { return false; }
static uint8_t last_command[16];
static unsigned command_frames;
void hf_uart_send(const uint8_t *data, uint8_t length)
{
	/* Un envoi porte la trame des voies, puis parfois une seconde trame : commande, ou dialogue avec un appareil */
	unsigned at = 0;
	while (at < length) {
		const uint8_t *const frame = data + at;
		const unsigned size = at + 2u <= length ? frame[1] + 2u : 0;
		if (size < 4u || at + size > length || crsf_crc8(frame + 2, (uint8_t)(size - 3u)) != frame[size - 1u]) {
			++bad_frames;
			break;
		}
		if (frame[2] == 0x32) { /* trame de commande */
			memcpy(last_command, frame, size);
			++command_frames;
		} else if (frame[2] == CRSF_TYPE_CHANNELS)
			memcpy(last_frame, frame, size);
		else
			fake_request(frame);
		at += size;
	}
	++sent_frames;
}
bool hf_uart_read(uint8_t *byte)
{
	if (rx_head == rx_tail)
		return false;
	*byte = rx_queue[rx_tail++ % sizeof rx_queue];
	return true;
}
void hf_enable(bool on) { hf = on; }
void watchdog_kick(void) {}
void lcd_start(uint8_t contrast) { (void)contrast; }
void lcd_contrast(uint8_t contrast) { (void)contrast; }
void lcd_off(void) {}
const uint8_t *flash_segment(uint8_t segment) { return flash[segment]; }
/* Programme simulé : des octets quelconques et leur somme de contrôle, comme l'image de la radio. Lu en deux morceaux
 * inégaux, comme le programme du MSP430F2618 (partie basse, partie haute). */
#define PROGRAM_BYTES 49630U
#define PROGRAM_FIRST 30000U
static uint8_t program[PROGRAM_BYTES];
static uint16_t program_sum;
uint8_t program_parts(program_part_s parts[PROGRAM_PARTS_MAX])
{
	parts[0].bytes = program;
	parts[0].length = PROGRAM_FIRST;
	parts[1].bytes = program + PROGRAM_FIRST;
	parts[1].length = PROGRAM_BYTES - PROGRAM_FIRST;
	return 2U;
}
uint16_t program_checksum(void) { return program_sum; }
/* Coupure d'alimentation simulée : après `power_budget` opérations (octet écrit ou effacement), plus rien n'atteint
 * la flash ; l'effacement en cours au moment de la coupure laisse le segment dans un état quelconque. */
static long power_budget = -1;
static uint32_t random_state = 12345;
static uint32_t random_next(void)
{
	random_state = random_state * 1664525u + 1013904223u;
	return random_state >> 8;
}
void flash_erase(uint8_t segment)
{
	if (power_budget == 0)
		return;
	if (power_budget > 0 && --power_budget == 0) {
		for (unsigned i = 0; i < FLASH_SEGMENT_SIZE; ++i)
			flash[segment][i] |= (uint8_t)random_next(); /* effacement interrompu : une partie des bits est remontée */
		return;
	}
	memset(flash[segment], 0xff, FLASH_SEGMENT_SIZE);
	++erase_count;
}
void flash_write(uint8_t segment, uint16_t offset, const uint8_t *data, uint16_t length)
{
	for (uint16_t i = 0; i < length; ++i) {
		if (power_budget == 0)
			return;
		if (power_budget > 0)
			--power_budget;
		flash[segment][offset + i] &= data[i]; /* comme une vraie flash : on ne peut que passer des bits à 0 */
	}
}

/* ------------------------------------------------------------------ outils de scénario */

static const char *directory = ".";
static unsigned shots;

static void set_code(unsigned channel, unsigned code)
{
	static const uint16_t middle[16] = {40, 200, 440, 690, 950, 1200, 1440, 1700, 1975, 2230, 2470, 2730, 3000, 3255, 3500,
	                                    3800};
	mux[channel] = channel <= 3 ? middle[code] : channel <= 5 ? (uint16_t)(code * 256 + 38) : (uint16_t)(code * 256 + 100);
}

static void step(unsigned ticks)
{
	while (ticks--) {
		now_ms = (uint16_t)(now_ms + 10);
		if (fake_alive && hf && !fake_silent && (uint16_t)(now_ms - fake_stats_at) >= 240u) {
			fake_stats_at = now_ms;
			feed_link_stats(fake_linked ? fake_quality : 0);
		}
		app_control();
		app_run();
		ui_input();
		for (int pass = 0; pass < 3; ++pass) {
			app_idle(); /* trois tours de boucle par pas de 10 ms */
			screen_task();
		}
	}
}

/* LED relevée pendant 4,1 s, deux périodes de son rythme le plus lent, à partir d'un début de période et l'éclat de
 * ce début passé : nombre de pas de 10 ms où elle est allumée, nombre d'allumages */
#define LED_WATCH 410u
static unsigned led_lit, led_flashes;
static void led_watch(void)
{
	while ((now_ms & 0x07ffu) >= 10u)
		step(1);
	step(10);
	bool before = led;
	led_lit = led_flashes = 0;
	for (unsigned tick = 0; tick < LED_WATCH; ++tick) {
		step(1);
		led_lit += led;
		led_flashes += led && !before;
		before = led;
	}
}
/* Les quatre rythmes (app.c, led_run), vus par led_watch */
#define LED_IS_STEADY    (led_lit == LED_WATCH && led_flashes == 0)             /* fixe */
#define LED_IS_SEARCHING (led_flashes == 4 && led_lit >= 200 && led_lit <= 212) /* 512 ms sur 1024 */
#define LED_IS_LINKED    (led_flashes == 2 && led_lit >= 12 && led_lit <= 14)   /* 64 ms sur 2048 */
#define LED_IS_ALARM     (led_flashes == 16 && led_lit >= 198 && led_lit <= 212) /* 128 ms sur 256 */

static const uint8_t key_codes[] = {0, 13, 12, 11, 10, 9, 7, 2, 3, 4, 5, 6}; /* inverse de key_map (inputs.c) */

/* Durée d'un appui et d'un relâchement, en pas de 10 ms : une touche est retenue sur deux conversions distinctes de
 * sa voie, relâchée de même, et il s'en fait une toutes les 16 ms (inputs.c) */
#define HOLD 4

static void press(key_e key)
{
	set_code(6, key_codes[key]);
	step(HOLD);
	set_code(6, 0);
	step(HOLD);
}

static void presses(key_e key, unsigned count)
{
	while (count--)
		press(key);
}

static void turn(int steps)
{
	knob[0] = (int16_t)steps; /* encodeur 0 : digi-adjusteur droit */
	step(1);
}

/* Lignes du menu Émetteur à passer pour atteindre la `row`-ième (0 : Sons) dans la liste sans « Tension accu » :
 * cette ligne, présente avec BATTERY_FILTER, suit « Alarme accu » et décale les suivantes */
#define TRANSMITTER_ROW(row) ((row) + ((row) >= 3 ? BATTERY_FILTER : 0))

/* Ouvre la page d'étalonnage : Setup, Émetteur, Étalonnage */
static void open_calibration(void)
{
	press(KEY_SETUP); press(KEY_ENTER); presses(KEY_DOWN, TRANSMITTER_ROW(4)); press(KEY_ENTER);
}

/* Amène un axe à ses deux butées, puis au neutre */
#if UI_TEST_PAGE
/* Ouvre la page de test des organes : Setup, Émetteur, Test organes */
static void open_test(void)
{
	press(KEY_SETUP); press(KEY_ENTER); presses(KEY_DOWN, TRANSMITTER_ROW(5)); press(KEY_ENTER);
}
#endif

static void sweep(unsigned axis)
{
	axes[axis] = 300; step(3);
	axes[axis] = 3800; step(3);
	axes[axis] = 2048; step(2);
}

#include "capture.h"

/* Écran simulé : ce que les envois de screen.c y ont laissé, à comparer à l'image complète.
 * Envoi par le programme (bandes de 6 lignes) : comme le pilote de l'écran Sharp, il ne lit la bande qu'au tour
 * suivant ; le tampon doit être resté intact d'ici là.
 * Envoi par le DMA (deux tampons, DRAW_DOUBLE) : la bande est lue pendant plusieurs tours de boucle, comme la trame
 * qui sort sans le processeur ; un nouvel envoi avant la fin, ou un tampon modifié entre-temps, sont des fautes.
 * Seules les lignes que screen.c envoie (lcd_send_lines) atteignent l'écran simulé : une ligne changée qu'il aurait
 * omise se voit à la comparaison avec l'image complète. */
static unsigned char panel[SCREEN_H][SCREEN_W]; /* 1 = point noir */
static unsigned long panel_sends;
static const uint8_t *panel_pending;
static unsigned panel_step;
static unsigned failures;
#if LCD_LS027 && DRAW_DOUBLE
#define PANEL_TURNS 3U /* tours de boucle que dure un envoi */
static unsigned panel_turns;
static uint8_t panel_sent[HD_BAND_BYTES]; /* la bande telle qu'elle était au départ de l'envoi */
static unsigned panel_first, panel_count; /* lignes de la bande que porte l'envoi en cours */
#endif

static void panel_take(void)
{
#if LCD_LS027
#if DRAW_DOUBLE
	if (memcmp(panel_sent, panel_pending, HD_BAND_BYTES - HD_LINE_GAP)) {
		printf("ECHEC : tampon de dessin modifie pendant son envoi a l'ecran (bande %u)\n", panel_step);
		++failures;
	}
#endif
#if DRAW_DOUBLE
	const unsigned first_line = panel_first, end_line = panel_first + panel_count;
#else
	const unsigned first_line = 0, end_line = HD_BAND_LINES;
#endif
	for (unsigned line = first_line; line < end_line; ++line)
		for (unsigned x = 0; x < SCREEN_W; ++x)
			panel[panel_step * HD_BAND_LINES + line][x] = !(panel_pending[line * HD_LINE_PITCH + x / 8U] >> (7U - x % 8U) & 1U);
#else
	for (unsigned x = 0; x < GFX_WIDTH; ++x)
		for (unsigned bit = 0; bit < 8U; ++bit)
			panel[panel_step * 8U + bit][x] = (panel_pending[x] >> bit) & 1U;
#endif
	panel_pending = NULL;
	++panel_sends;
}

#if LCD_LS027 && DRAW_DOUBLE
void lcd_send_lines(uint8_t step_index, const uint8_t *buffer, uint8_t first, uint8_t count)
{
	if (panel_pending) {
		printf("ECHEC : envoi de la bande %u alors que la bande %u part encore\n", step_index, panel_step);
		++failures;
		panel_take();
	}
	if (!count || first >= HD_BAND_LINES || count > HD_BAND_LINES - first) {
		printf("ECHEC : envoi des lignes %u a %u de la bande %u\n", first, first + count - 1U, step_index);
		++failures;
		return;
	}
	memcpy(panel_sent, buffer, sizeof panel_sent);
	panel_turns = PANEL_TURNS;
	panel_first = first;
	panel_count = count;
	panel_step = step_index;
	panel_pending = buffer;
}
#endif

void lcd_send_page(uint8_t step_index, const uint8_t *buffer)
{
#if LCD_LS027 && DRAW_DOUBLE
	lcd_send_lines(step_index, buffer, 0, HD_BAND_LINES);
#else
	panel_step = step_index;
	panel_pending = buffer;
#if !LCD_LS027
	panel_take(); /* écran d'origine : la page part d'un coup */
#endif
#endif
}
bool lcd_busy(void) { return panel_pending != NULL; }
void lcd_step(void)
{
#if LCD_LS027 && DRAW_DOUBLE
	if (panel_pending && --panel_turns == 0U)
		panel_take();
#else
	if (panel_pending)
		panel_take();
#endif
}

/* Dessine l'écran courant en entier, tranche par tranche. Le tampon de dessin est celui de la radio : une bande qui
 * attend son envoi part d'abord, comme elle le ferait au tour de boucle suivant. */
static void render(void)
{
	while (lcd_busy())
		lcd_step();
#if LCD_LS027
	draw_survey(0, true); /* mesures figées pour l'image, comme au premier relevé d'un tour d'écran */
	ui_draw(0);
#endif
	for (unsigned step_index = 0; step_index < DRAW_STEPS; ++step_index) {
		draw_begin((uint8_t)step_index);
		ui_draw(DRAW_PAGE(step_index));
		capture_step(step_index);
	}
}

/* Laisse le rafraîchissement de la radio aboutir, puis vérifie que l'écran montre au point près l'image complète */
static void check_panel(const int line_number)
{
	screen_changed();
	unsigned turns = 0;
	for (; (turns < 3U * DRAW_STEPS || !screen_settled()) && turns < 5000U; ++turns) {
#if LCD_LS027 && DRAW_DOUBLE
		/* Avec l'envoi par le DMA, l'écran attend la fin d'un enregistrement en flash : la boucle principale de la
		 * radio le fait avancer entre deux pas d'écran (app_idle), ici aussi */
		store_task();
#endif
		screen_task();
	}
	render();
	if (!screen_settled() || memcmp(panel, screen, sizeof panel)) {
		unsigned row = 0;
		while (row < SCREEN_H && !memcmp(panel[row], screen[row], SCREEN_W))
			++row;
		printf("ECHEC ligne %d : l'ecran rafraichi differe de l'image complete (stable : %d, premiere ligne fausse : %u)\n",
		       line_number, (int)screen_settled(), row);
		++failures;
	}
}

static void shot(const char *name)
{
	char path[512];
	check_panel(__LINE__);
	snprintf(path, sizeof path, "%s/%02u_%s.pbm", directory, ++shots, name);
	FILE *file = fopen(path, "w");
	if (!file) {
		perror(path);
		exit(1);
	}
	capture_write(file);
	fclose(file);
}

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			printf("ECHEC ligne %d : %s\n", __LINE__, #condition); \
			++failures; \
		} \
	} while (0)

#if UI_TEST_PAGE && LCD_LS027
/* Page Test des organes sur l'écran Sharp (ui_test.c), après un relevé de l'écran : le disque d'un manche, de 5
 * points de rayon, est-il centré à (right, up) points du milieu de son cadre ? Ses deux diamètres doivent être
 * noirs ; la croix du cadre, qui n'a que 4 points de chaque côté, n'y suffit pas. `frame` : bord gauche du cadre. */
#define LEFT_STICK_FRAME 44
static bool disc_at(const int frame, const int right, const int up)
{
	const int x = (int)SCREEN_LEFT + frame + 46 + right, y = 70 + 46 - up;
	for (int offset = -5; offset <= 5; ++offset)
		if (!screen[y][x + offset] || !screen[y + offset][x])
			return false;
	return true;
}
#endif

static void feed(uint8_t type, const uint8_t *payload, uint8_t length)
{
	uint8_t frame[64] = {CRSF_ADDRESS_RADIO, (uint8_t)(length + 2), type};
	memcpy(frame + 3, payload, length);
	frame[3 + length] = crsf_crc8(frame + 2, (uint8_t)(length + 1));
	for (unsigned i = 0; i < 4u + length; ++i)
		rx_queue[rx_head++ % sizeof rx_queue] = frame[i];
}

static void feed_link_stats(uint8_t quality)
{
	/* Comme un module ExpressLRS : niveaux reçus signés (-60, -62 et -70 dBm), mode 27 (250 Hz), puissance 2 (25 mW) */
	uint8_t frame[14] = {CRSF_ADDRESS_RADIO, 12, CRSF_TYPE_LINK_STATS, 0xc4, 0xc2, quality, 8, 0, 27, 2, 0xba, 99, 6, 0};
	frame[13] = crsf_crc8(frame + 2, 11);
	for (unsigned i = 0; i < sizeof frame; ++i)
		rx_queue[rx_head++ % sizeof rx_queue] = frame[i];
}

#if DEVICES_ENABLED
#include "fake_devices.h"
#else
static void fake_request(const uint8_t *frame) { (void)frame; ++bad_frames; } /* le MSP430F149 ne demande rien */
#endif

/* Digi-adjusteur tourné de `steps` crans, quelques-uns par passe */
static void turns(int steps)
{
	while (steps) {
		const int part = steps > 6 ? 6 : steps < -6 ? -6 : steps;
		turn(part);
		steps -= part;
	}
}

int main(int argc, char **argv)
{
	if (argc > 1)
		directory = argv[1];

	for (unsigned i = 0; i < PROGRAM_BYTES; ++i)
		program[i] = (uint8_t)(i * 31u + (i >> 7));
	program_sum = crc16(program + PROGRAM_FIRST, PROGRAM_BYTES - PROGRAM_FIRST, crc16(program, PROGRAM_FIRST, 0xffff));

	/* Interrupteurs au repos : 3 positions au milieu, 2 positions en haut, touches relâchées */
	set_code(0, 0xf);
	set_code(1, 0xa);
	set_code(2, 0xf);
	set_code(3, 0xa);

	/* --- 1. première mise en marche : la zone contient les pages du firmware d'origine --- */
	memset(flash, 0xff, sizeof flash);
	memcpy(flash[4], "\x7d\xff\x04\x04page Multiplex", 18);
	ui_init();
	inputs_init();
	CHECK(store_scan() == STORE_FOREIGN);
	ui_ask_format();
	shot("donnees_etrangeres");
	inputs_scan();
	set_code(6, 4);
	for (int i = 0; i < HOLD; ++i) { now_ms += 10; inputs_scan(); ui_input(); }
	set_code(6, 0);
	for (int i = 0; i < HOLD; ++i) { now_ms += 10; inputs_scan(); ui_input(); }
	shot("confirmation");
	CHECK(ui_format_pending());
	set_code(6, 4);
	for (int i = 0; i < HOLD; ++i) { now_ms += 10; inputs_scan(); ui_input(); }
	set_code(6, 0);
	for (int i = 0; i < HOLD; ++i) { now_ms += 10; inputs_scan(); ui_input(); }
	CHECK(!ui_format_pending());
	CHECK(store_scan() == STORE_BLANK);

	/* --- 2. réglages d'usine, écran d'état --- */
	app_init();
	/* Réglages d'usine : émission sans confirmation. Le scénario repose le HF-Check, option du menu Liaison, pour
	 * continuer d'en vérifier l'écran et les effets ; il sera enregistré avec les réglages. */
	CHECK(!(settings.flags & SET_HF_CHECK) && !app.hf_wait);
	settings.flags |= SET_HF_CHECK;
	app.settings_dirty = true;
	app.hf_wait = true;
	CHECK(store_scan() == STORE_READY);
	CHECK(model_exists(0) && !model_exists(1));
	CHECK(settings.model == 0);
	/* Écran de démarrage : une seconde, sans autotest à attendre ; rien n'est émis avant la fin. Première mise en
	 * marche : les réglages d'usine sont dits, et l'étalonnage, jamais fait, est demandé par un écran d'attention. */
	step(5);
	CHECK(boot_active() && app.starting);
	shot("demarrage");
	step(40);
	CHECK(boot_active() && app.factory_settings && !(settings.flags & SET_CALIBRATED));
	shot("demarrage_reglages_usine");
	step(100);
	CHECK(boot_active() && !app.hf_on && sent_frames == 0);
	shot("demarrage_etalonnage_a_faire");
	press(KEY_DOWN);                                           /* seul ENTER confirme */
	CHECK(boot_active());
	press(KEY_ENTER);
	CHECK(!boot_active() && !app.starting && !app.hf_blocked);
	CHECK(app.hf_wait && !app.hf_on && !hf);

	/* --- 2 bis. étalonnage guidé : rien n'entre dans les réglages avant la fin. Page commentée (MSP430F2618) : une
	 * consigne, les butées, une consigne, les neutres. Sans elle (MSP430F149) : un seul relevé, où le neutre est la
	 * position à l'instant d'ENTER ; le premier ENTER du scénario, qui passe la consigne, y est un ENTER refusé. --- */
	{
		const calibration_s before = settings.calibration;
		const uint16_t rest[6] = {axes[0], axes[1], axes[2], axes[3], axes[4], axes[5]};
#define UNCHANGED (!(settings.flags & SET_CALIBRATED) && !memcmp(&before, &settings.calibration, sizeof before))
		for (unsigned axis = 0; axis < 6; ++axis)
			axes[axis] = 2048;
		open_calibration();
		step(5);
		shot("etalonnage_consigne");
		press(KEY_ENTER);                                      /* le relevé des butées commence */
		step(40);
		shot("etalonnage_depart");                             /* rien n'a bougé : six fois « bouger » */
		for (unsigned axis = 0; axis < 5; ++axis)
			sweep(axis);
		step(40);
		shot("etalonnage_reste_un");                           /* cinq axes cochés, le curseur F ne l'est pas */
		press(KEY_ENTER);                                      /* refusé : le curseur F n'a pas bougé */
		CHECK(UNCHANGED);
		shot("etalonnage_refus");
		/* Une touche de menu au milieu du relevé : on quitte, l'étalonnage en service n'a pas changé */
		press(KEY_MIXER);
		CHECK(UNCHANGED);
		press(KEY_MIXER);

		/* Avec les courses relevées sur la radio (manches : 500 pas de chaque côté ; curseurs : tout le
		 * convertisseur). Manche des gaz au ralenti à l'entrée (mode 1 : manche droit vertical, mesure 3, qui croît
		 * vers le bas) et laissé en bas après ses deux butées ; manche gauche poussé à gauche seulement (mesure 2,
		 * qui croît vers la gauche) ; curseur E monté puis ramené à son cran ; curseur F laissé en haut. */
		axes[3] = 2540;
		open_calibration();
		press(KEY_ENTER);
		axes[0] = 1540; step(3); axes[0] = 2550; step(3); axes[0] = 2048;
		axes[1] = 1540; step(3); axes[1] = 2550; step(3); axes[1] = 2048;
		axes[2] = 2550; step(3); axes[2] = 2048;
		axes[3] = 1540; step(3); axes[3] = 2550;
		axes[4] = 4091; step(3); axes[4] = 2048;
		axes[5] = 1; step(3); axes[5] = 4091;
		step(40);
		/* Butées : gaz et curseur F sont bons, leur course entière est vue, où qu'ils reposent ; il manque une butée
		 * au manche gauche et au curseur E */
		shot("etalonnage_butees_partielles");
		press(KEY_ENTER);                                      /* refusé, sans rien perdre du relevé */
		CHECK(UNCHANGED);
		axes[2] = 1540; step(3); axes[2] = 2048;               /* l'autre côté du manche gauche */
		axes[4] = 1; step(3); axes[4] = 2048;                  /* l'autre bout du curseur E */
		step(40);
		shot("etalonnage_butees_vues");
#if UI_CALIBRATION_GUIDE
		press(KEY_ENTER);                                      /* butées acceptées : consigne des neutres */
		CHECK(UNCHANGED);
		shot("etalonnage_consigne_neutres");
		press(KEY_ENTER);                                      /* le relevé des neutres commence */
		step(40);
		shot("etalonnage_neutres_a_poser");                    /* gaz et curseur F reposent sur une butée : pas cochés */
#endif
		press(KEY_ENTER);                                      /* refusé : ces deux-là n'ont pas de neutre possible */
		CHECK(UNCHANGED);
		shot("etalonnage_refus_neutre");
		/* Le neutre n'a pas à être au milieu de la course : gaz posés à 55 %, curseur F à son cran, à 54 % */
		axes[3] = 2100;
		axes[5] = 2200;
		step(10);
		press(KEY_ENTER);                                      /* trop tôt : ils viennent d'être posés */
		CHECK(UNCHANGED);
		step(40);
		shot("etalonnage_complet");
		press(KEY_ENTER);
		CHECK(settings.flags & SET_CALIBRATED);
		for (unsigned axis = 0; axis < 4; ++axis)
			CHECK(settings.calibration.low[axis] == 1540 && settings.calibration.high[axis] == 2550
			      && settings.calibration.center[axis] == (axis == 3 ? 2100 : 2048));
		for (unsigned axis = 4; axis < 6; ++axis)
			CHECK(settings.calibration.low[axis] == 1 && settings.calibration.high[axis] == 4091
			      && settings.calibration.center[axis] == (axis == 5 ? 2200 : 2048));

		/* Refait dans les règles, avec les courses que suppose la suite du scénario */
		press(KEY_SETUP);                                      /* retour à l'écran d'état */
		for (unsigned axis = 0; axis < 6; ++axis)
			axes[axis] = 2048;
		open_calibration();
		press(KEY_ENTER);
		for (unsigned axis = 0; axis < 6; ++axis)
			sweep(axis);
		step(40);
		press(KEY_ENTER);
#if UI_CALIBRATION_GUIDE
		press(KEY_ENTER);                                      /* consigne des neutres, puis leur relevé */
		step(40);
		press(KEY_ENTER);
#endif
		CHECK(settings.flags & SET_CALIBRATED);
		for (unsigned axis = 0; axis < 6; ++axis)
			CHECK(settings.calibration.low[axis] == 300 && settings.calibration.center[axis] == 2048
			      && settings.calibration.high[axis] == 3800);
		for (unsigned axis = 0; axis < 6; ++axis)
			axes[axis] = rest[axis];
		step(60);                                              /* enregistré sans attendre la sortie du menu */
		{
			uint16_t length;
			const settings_s *const stored = store_find(RECORD_SETTINGS, 0, &length);
			CHECK(stored && (stored->flags & SET_CALIBRATED));
		}
		press(KEY_SETUP);                                      /* retour à l'écran d'état */
#undef UNCHANGED
	}

#if UI_TEST_PAGE && LCD_LS027
	/* --- 2 ter. test des organes, écran Sharp : un manche est montré à sa place étalonnée --- */
	{
		const calibration_s calibration = settings.calibration;
		const uint16_t rest = axes[1];
		/* Manche gauche, axe vertical : comme sur la radio, 510 pas de chaque côté d'un neutre qui n'est pas le milieu
		 * du convertisseur (1930 : 118 pas en dessous) */
		settings.calibration.low[1] = 1420;
		settings.calibration.center[1] = 1930;
		settings.calibration.high[1] = 2440;
		axes[1] = 1930;
		open_test();
		shot("test_organes_neutre");
		CHECK(disc_at(LEFT_STICK_FRAME, 0, 0));                /* manche lâché : le disque est sur la croix du cadre */
		axes[1] = 2440; step(2); check_panel(__LINE__);
		CHECK(disc_at(LEFT_STICK_FRAME, 0, 34));               /* en butée : au bord du cadre, en haut puis en bas */
		axes[1] = 1420; step(2); check_panel(__LINE__);
		CHECK(disc_at(LEFT_STICK_FRAME, 0, -34));
		axes[1] = 1930 + 12; step(2); check_panel(__LINE__);
		CHECK(disc_at(LEFT_STICK_FRAME, 0, 1));                /* 2,4 % de la course : un point d'écart */
		axes[1] = 1930; step(2);
		press(KEY_ENTER); press(KEY_ENTER);
		CHECK(!app.organ_test);
		/* Étalonnage jamais fait : la mesure brute, 16 pas par point autour du milieu du convertisseur. Le même
		 * manche lâché est alors montré 7 points sous la croix. */
		settings.flags &= (uint8_t)~SET_CALIBRATED;
		press(KEY_ENTER);
		CHECK(app.organ_test);
		check_panel(__LINE__);
		CHECK(disc_at(LEFT_STICK_FRAME, 0, -7) && !disc_at(LEFT_STICK_FRAME, 0, 0));
		press(KEY_ENTER); press(KEY_ENTER);
		settings.flags |= SET_CALIBRATED;
		/* Étalonnage refusé à la mise en marche (ici, une butée à 100 pas du neutre) : la mesure brute aussi */
		settings.calibration.high[1] = 2030;
		press(KEY_ENTER);
		check_panel(__LINE__);
		CHECK(disc_at(LEFT_STICK_FRAME, 0, -7));
		press(KEY_ENTER); press(KEY_ENTER);
		CHECK(!app.organ_test);
		settings.calibration = calibration;
		axes[1] = rest;
		press(KEY_SETUP);
		step(5);
	}
#endif

#if UI_TEST_PAGE
	/* --- 2 quater. test des organes : tout ce qui est manœuvré est coché, rien n'est réglé pendant ce temps --- */
	{
		const model_s before = model;
		open_test();
		CHECK(app.organ_test);
		shot("test_organes");
		for (unsigned axis = 0; axis < 6; ++axis)
			sweep(axis);
		axes[3] = 3800;
		axes[4] = 300;
		/* Interrupteurs et appui des digi-adjusteurs : tous les codes des voies 0 à 3 */
		for (unsigned channel = 0; channel < 4; ++channel)
			for (unsigned code = 0; code < 16; ++code) {
				set_code(channel, code);
				step(HOLD);
			}
		set_code(0, 0xf); set_code(1, 0xa); set_code(2, 0xf); set_code(3, 0xa);
		step(HOLD);
		shot("test_organes_en_cours");
		/* Les deux croix de trim, les deux digi-adjusteurs tournés */
		static const uint8_t trim_codes[4] = {3, 9, 6, 12};
		for (unsigned side = 0; side < 2; ++side)
			for (unsigned index = 0; index < 4; ++index) {
				set_code(4 + side, trim_codes[index]); step(HOLD);
				set_code(4 + side, 0); step(HOLD);
			}
		knob[0] = 1; step(1);
		knob[1] = -1; step(1);
		/* Toutes les touches, celles des menus comprises : aucune ne fait sortir, ENTER en dernier */
		for (unsigned key = KEY_SETUP; key <= KEY_DOWN; ++key)
			if (key != KEY_ENTER) {
				press((key_e)key);
				CHECK(app.organ_test);
			}
		press(KEY_CLEAR);                                      /* second REV/CLR : on reste, seul ENTER fait sortir */
		CHECK(app.organ_test);
		press(KEY_ENTER);
		CHECK(app.organ_test);
		shot("test_organes_complet");
		CHECK(!memcmp(&before, &model, sizeof model));         /* les croix de trim n'ont rien réglé */
		press(KEY_ENTER);                                      /* second ENTER : sortie */
		CHECK(!app.organ_test);
		press(KEY_SETUP);
		step(5);
		CHECK(!memcmp(&before, &model, sizeof model));
	}
#endif
	shot("etat_hf_check");
	press(KEY_ENTER); /* HF-Check levé */
	step(5);
	/* Le module est sous tension, mais rien ne lui est envoyé pendant qu'il démarre (300 ms) */
	CHECK(app.hf_on && hf && sent_frames == 0);
	step(30);
	CHECK(sent_frames > 0);
	step(30);
	{
		/* Le numéro de modèle a été annoncé au module : trame de commande, double CRC */
		uint8_t expected[CRSF_COMMAND_MAX];
		CHECK(crsf_build_model_id(expected, 0) == 10);
		CHECK(expected[0] == 0xc8 && expected[1] == 8 && expected[2] == 0x32 && expected[3] == 0xee && expected[4] == 0xea);
		CHECK(expected[5] == 0x10 && expected[6] == 0x05 && expected[7] == 0);
		CHECK(expected[9] == crsf_crc8(expected + 2, 7));
		CHECK(command_frames == 1 && !memcmp(last_command, expected, 10));
	}
	CHECK(!app.inputs.throttle_hold); /* gaz au ralenti : contrôle levé d'office */
	shot("etat_recherche");
	for (int i = 0; i < 30; ++i) { feed_link_stats(100); step(10); }
	CHECK(app.link_up && app.link.uplink_quality == 100);
	shot("etat_liaison");

	/* --- 3. chaîne de commande : manche d'ailerons à fond, sortie du servo 1 --- */
	axes[0] = 3800; /* H droit = ailerons en mode 1 */
	step(5);
	CHECK(app.inputs.control[FN_AILERON] == 1024);
	int moved = 0;
	for (unsigned servo = 0; servo < MODEL_SERVOS; ++servo)
		if (app.output[servo] > 500 || app.output[servo] < -500)
			++moved;
	CHECK(moved >= 1);
	axes[0] = 2048;
	step(5);

	/* --- 4. trim : trois crans vers la droite sur la croix de droite (axe horizontal = ailerons) --- */
	for (int i = 0; i < 3; ++i) { set_code(5, 9); step(HOLD); set_code(5, 0); step(HOLD); }
	const uint8_t ph = app.mix.phase; /* interrupteur des phases au milieu : phase 2, la seule déverrouillée */
	CHECK(ph == 1 && !app.mix.phase_refused);
	CHECK(model.phase[ph].trim[0] == 3);
	shot("etat_trim");
#if UI_FINE
	{
		/* Barre de trim de droite, en bas : le curseur avance d'exactement 3 points par cran. Son index blanc, une
		 * colonne au milieu d'un pavé noir de 9, est à 9 points du trait de neutre pour trois crans, et le curseur
		 * de la barre de gauche est resté sur le sien. */
		const int foot = 221 + 7, right_middle = HD_WIDTH - 35 - 131 + 65, left_middle = 35 + 65;
#define DOT(x, y) screen[(y)][SCREEN_LEFT + (unsigned)(x)]
		CHECK(!DOT(right_middle + 9, foot) && DOT(right_middle + 8, foot) && DOT(right_middle + 10, foot));
		CHECK(DOT(right_middle + 5, foot) && DOT(right_middle + 13, foot));
		CHECK(!DOT(right_middle + 14, foot - 5)); /* liseré blanc au bord du curseur */
		CHECK(!DOT(left_middle, foot) && DOT(left_middle - 4, foot) && DOT(left_middle + 4, foot));
#undef DOT
	}
#endif
#if MCU_F2618
	{
		/* Nom du propriétaire : entier s'il tient à côté du nom de la phase, sinon ses premiers mots entiers */
		char saved[MODEL_NAME_LENGTH];
		memcpy(saved, settings.owner, sizeof saved);
		memcpy(settings.owner, "REYBAUD Patrick ", MODEL_NAME_LENGTH);
		CHECK(owner_shown(15) == 15 && owner_shown(12) == 7 && owner_shown(11) == 7 && owner_shown(7) == 7);
		CHECK(owner_shown(6) == 6 && owner_shown(8) == 7 && owner_shown(16) == 15);
		shot("etat_proprietaire");
		memcpy(settings.owner, "Jean-Christophe ", MODEL_NAME_LENGTH);
		CHECK(owner_shown(12) == 12 && owner_shown(15) == 15);
		memcpy(settings.owner, "A B C           ", MODEL_NAME_LENGTH);
		CHECK(owner_shown(12) == 5 && owner_shown(4) == 3 && owner_shown(2) == 1 && owner_shown(1) == 1);
		memcpy(settings.owner, "                ", MODEL_NAME_LENGTH);
		CHECK(owner_shown(12) == 0);
		memcpy(settings.owner, saved, sizeof saved);
	}
#endif

	/* --- 5. écrans d'état suivants --- */
	press(KEY_DOWN); shot("etat_phase");
	press(KEY_DOWN); shot("etat_chronos");
	press(KEY_DOWN); shot("etat_emetteur");
	{
		/* Télémétrie : accu 11,8 V 12,3 A 450 mAh 62 % ; altitude 123,4 m ; vario +2,50 m/s ; GPS */
		static const uint8_t battery[8] = {0, 118, 0, 123, 0, 0x01, 0xc2, 62};
		static const uint8_t altitude[2] = {(10000 + 1234) >> 8, (10000 + 1234) & 0xff};
		static const uint8_t vario[2] = {0, 250};
		static const uint8_t gps[15] = {0x1c, 0xf2, 0x5a, 0x10, 0x02, 0xd4, 0x9b, 0x20, 0x01, 0xa4, 0x23, 0x28, 0x04, 0x4c, 9};
		feed(CRSF_TYPE_BATTERY, battery, sizeof battery);
		feed(CRSF_TYPE_BARO_ALT, altitude, sizeof altitude);
		feed(CRSF_TYPE_VARIO, vario, sizeof vario);
		feed(CRSF_TYPE_GPS, gps, sizeof gps);
		feed(0x21, (const uint8_t *)"ACRO", 5);
		/* Assiette -12,2° / 45,0° / 123,4° en dix-millièmes de radian ; vitesse air 62,0 km/h ; trois régimes dont
		 * un négatif ; deux températures ; quatre éléments ; heure du GPS */
		static const uint8_t attitude[6] = {0xf7, 0xae, 0x1e, 0xae, 0x54, 0x21};
		static const uint8_t airspeed[2] = {0x02, 0x6c};
		static const uint8_t rpm[10] = {0, 0x00, 0x2e, 0xe0, 0x00, 0xb7, 0x1b, 0xff, 0xfe, 0xd4};
		static const uint8_t temperatures[5] = {0, 0x01, 0x60, 0xff, 0xce};
		static const uint8_t cells[9] = {0, 0x0e, 0x7e, 0x0e, 0xec, 0x0e, 0xce, 0x0e, 0xdd};
		static const uint8_t gps_time[9] = {0x07, 0xea, 12, 24, 10, 42, 7, 0, 0};
		feed(CRSF_TYPE_ATTITUDE, attitude, sizeof attitude);
		feed(CRSF_TYPE_AIRSPEED, airspeed, sizeof airspeed);
		feed(CRSF_TYPE_RPM, rpm, sizeof rpm);
		feed(CRSF_TYPE_TEMP, temperatures, sizeof temperatures);
		feed(CRSF_TYPE_CELLS, cells, sizeof cells);
		feed(CRSF_TYPE_GPS_TIME, gps_time, sizeof gps_time);
		feed_link_stats(100);
		step(5);
		CHECK(app.telemetry.heading == 9000 && app.telemetry.speed_max == 420);
#if TELEMETRY_FULL
		CHECK(app.telemetry.pitch == -122 && app.telemetry.roll == 450 && app.telemetry.yaw == 1234);
		CHECK(app.telemetry.airspeed == 620);
		CHECK(app.telemetry.rpm_count == 3 && app.telemetry.rpm[0] == 12000 && app.telemetry.rpm[1] == 46875L
		      && app.telemetry.rpm[2] == -300);
		CHECK(app.telemetry.temperature_count == 2 && app.telemetry.temperature[0] == 352
		      && app.telemetry.temperature[1] == -50);
		CHECK(app.telemetry.cell_count == 4 && app.telemetry.cell_min == 3710 && app.telemetry.cell_max == 3820
		      && app.telemetry.cells_total == 1513);
		CHECK(app.telemetry.hour == 10 && app.telemetry.minute == 42 && app.telemetry.second == 7);
#endif
		/* Niveaux reçus : octet signé d'ExpressLRS ou valeur changée de signe du protocole, même lecture */
		CHECK(link_rssi_dbm(0xc4) == -60 && link_rssi_dbm(60) == -60 && link_rssi_dbm(0) == 0);
		CHECK(app.telemetry.lq_min == 100 && app.telemetry.rssi_worst == 60);
		CHECK(link_power_mw(app.link.uplink_power) == 25 && !strcmp(link_mode_name(app.link.rf_mode), "250Hz"));
		CHECK(!strcmp(link_mode_name(23), "100Full") && !strcmp(link_mode_name(4), "#004"));
		{
			/* Altitude suivie de la vitesse verticale : sur deux octets en cm/s, ou sur un seul, comprimée */
			telemetry_s probe = {0};
			static const uint8_t wide[] = {0xc8, 6, CRSF_TYPE_BARO_ALT, 0x27, 0x74, 0xff, 0x38, 0};
			static const uint8_t packed[] = {0xc8, 5, CRSF_TYPE_BARO_ALT, 0x27, 0x74, 0x1b, 0};
			static const uint8_t sinking[] = {0xc8, 5, CRSF_TYPE_BARO_ALT, 0x27, 0x74, 0x81, 0};
			CHECK(telemetry_decode(wide, &probe) && probe.altitude == 100 && probe.vario == -200);
#if TELEMETRY_FULL
			CHECK(telemetry_decode(packed, &probe) && probe.vario >= 100 && probe.vario <= 103); /* e^(0,026 x 27) - 1 */
			CHECK(telemetry_decode(sinking, &probe) && probe.vario <= -2600 && probe.vario >= -2620);
#else
			(void)packed;
			(void)sinking;
#endif
		}
		CHECK(app.battery_valid && app.battery.decivolts == 118 && app.battery.remaining_percent == 62);
		CHECK(app.telemetry.altitude == 1234 && app.telemetry.vario == 250);
		CHECK(app.telemetry.latitude == 485644816L && app.telemetry.longitude == 47487776L);
		CHECK(app.telemetry.speed == 420 && app.telemetry.gps_altitude == 100 && app.telemetry.satellites == 9);
		CHECK(!strcmp(app.telemetry.flight_mode, "ACRO"));
		char text[16];
		format_coordinate(text, -485644816L);
		CHECK(!strcmp(text, "-48.56448"));
	}
	press(KEY_DOWN); shot("etat_liaison_mesures");
	press(KEY_DOWN); shot("etat_vol");
	press(KEY_DOWN); shot("etat_gps");
#if TELEMETRY_FULL
	press(KEY_DOWN); shot("etat_capteurs");
#endif
	press(KEY_DOWN);

	/* --- 6. menus --- */
	press(KEY_SETUP); shot("menu_setup");
	press(KEY_ENTER); shot("setup_emetteur");
	press(KEY_DOWN); press(KEY_ENTER); press(KEY_CLEAR);       /* GAZ-CHECK : saisie, remise à OFF */
	shot("saisie_gaz_check");
	CHECK(!(settings.flags & SET_THROTTLE_CHECK));
	press(KEY_UP); press(KEY_ENTER);                           /* retour à ON, fin de saisie */
	CHECK(settings.flags & SET_THROTTLE_CHECK);

	{
		/* Leviers à 2 positions : sens de la valeur (inputs.c), le même que sur l'écran du firmware de diagnostic
		 * (../src/diagview.c). Bit à 0 : N et I en bas, P en bas, K en haut. */
		static const struct {
			uint8_t control, channel, bit;
		} levers[] = {{CTRL_SWITCH_N, 3, 0}, {CTRL_SWITCH_P, 3, 2}, {CTRL_SWITCH_I, 1, 0}, {CTRL_SWITCH_K, 1, 2}};
		int8_t sign[4][2];
		for (unsigned index = 0; index < sizeof levers / sizeof levers[0]; ++index)
			for (unsigned state = 0; state < 2; ++state) {
				set_code(levers[index].channel, 0xa ^ (state << levers[index].bit));
				step(HOLD);
				sign[index][state] = (int8_t)(inputs_control(levers[index].control, 1) > 0 ? 1 : -1);
				set_code(levers[index].channel, 0xa);
				step(HOLD);
			}
		for (unsigned index = 0; index < 4; ++index)
			CHECK(sign[index][0] != sign[index][1]);               /* le levier change bien la valeur */
		CHECK(inputs_control(CTRL_SWITCH_P, 1) < 0 && inputs_control(CTRL_SWITCH_K, 1) > 0);
	}

	press(KEY_CONTROL); shot("menu_commande");
	press(KEY_ENTER);                                          /* AILERON */
	presses(KEY_DOWN, 4); press(KEY_ENTER); turn(40);          /* EXPO +40 % au digi-adjusteur */
	CHECK(model.phase[ph].expo[0] == 40);
	shot("commande_aileron_expo");
	press(KEY_ENTER);

	press(KEY_MIXER); shot("menu_mixage");
	presses(KEY_DOWN, 8); press(KEY_ENTER); shot("mixages_libres");
	press(KEY_ENTER); shot("mixage_1");
	press(KEY_DOWN); press(KEY_ENTER); shot("mixage_1_parts");

	press(KEY_SERVO); shot("menu_servo");
	press(KEY_ENTER); shot("servo_liste");
	press(KEY_ENTER);                                          /* servo 1 */
	presses(KEY_DOWN, 2); press(KEY_ENTER); turn(-30);         /* P1 : 100 -> ... */
	shot("servo_courbe");
	press(KEY_ENTER);
	press(KEY_SERVO); press(KEY_SERVO);
	press(KEY_DOWN); press(KEY_ENTER); shot("servo_attribution");
	press(KEY_SERVO); press(KEY_SERVO);
	presses(KEY_DOWN, 2); press(KEY_ENTER); shot("servo_moniteur");
	press(KEY_ENTER);

	press(KEY_TIMER); shot("menu_timer");
	presses(KEY_DOWN, 2); press(KEY_ENTER); turn(60);          /* alarme du chronomètre somme : 5 min */
	CHECK(model.timer_alarm[TIMER_SUM] == 300);
	press(KEY_ENTER);

	press(KEY_MEMORY); shot("menu_memoire");
	presses(KEY_DOWN, 5); press(KEY_ENTER);                    /* NOUVEAU MODELE */
	press(KEY_ENTER); turn(4); press(KEY_ENTER);               /* Type : PLANEUR */
	shot("nouveau_modele");
	CHECK(ui_work.new_list == 1 && ui_work.new_order == ORDER_MPX); /* liste PLANEUR proposée d'office */
	presses(KEY_DOWN, 4); press(KEY_ENTER); shot("nouveau_confirmer");
	press(KEY_ENTER);
	CHECK(settings.model == 1 && model.template_id == TEMPLATE_GLIDER && model.assignment == 1);
	CHECK(model_exists(0) && model_exists(1));
	shot("etat_modele_2");
	step(200);

	press(KEY_MEMORY); press(KEY_ENTER); shot("memoire_selection");
	press(KEY_ENTER);                                          /* mémoire 01 */
	CHECK(settings.model == 0);
	CHECK(model.phase[ph].trim[0] == 3 && model.phase[ph].expo[0] == 40); /* réglages retrouvés */
	CHECK(model.timer_alarm[TIMER_SUM] == 300);

	press(KEY_MEMORY); presses(KEY_DOWN, 4); press(KEY_ENTER); /* PROPRIETES */
#if UI_TEXT_KEYS
	{
		/* NOM au clavier, comme sur un téléphone (F-701) : « Fox 2 » par-dessus l'ancien nom. Les touches de menu
		 * écrivent au lieu d'ouvrir leur menu ; majuscule d'abord en début de texte et après un espace. */
		const uint8_t old_length = (uint8_t)strnlen(model.name, MODEL_NAME_LENGTH);
		CHECK(old_length > 5);                                 /* il restera de l'ancien nom derrière « Fox 2 » */
		press(KEY_ENTER);
		presses(KEY_CONTROL, 3);                               /* D E F */
		presses(KEY_TIMER, 3);                                 /* m n o */
		presses(KEY_CLEAR, 3);                                 /* v w x */
		presses(KEY_UP, 3);                                    /* y z espace */
		presses(KEY_CONTROL, 4);                               /* D E F 2 */
		CHECK(!memcmp(model.name, "Fox 2", 5) && model.name[5] != ' ');
		shot("saisie_nom");
		press(KEY_ENTER);                                      /* fin : il reste de l'ancien nom, la question est posée */
		CHECK(!memcmp(model.name, "Fox 2", 5) && model.name[5] != ' ');
		shot("saisie_nom_fin");
		press(KEY_MEMORY);                                     /* pendant la question, une touche de menu n'écrit plus */
		CHECK(!memcmp(model.name, "Fox 2", 5) && model.name[5] != ' ');
		press(KEY_MEMORY); presses(KEY_DOWN, 4); press(KEY_ENTER); press(KEY_ENTER);
		knob[1] = 5; step(1);                                  /* digi-adjusteur gauche : curseur derrière « Fox 2 » */
		press(KEY_ENTER); press(KEY_CLEAR);                    /* fin, puis REV/CLR : la fin est effacée */
		CHECK(!strcmp(model.name, "Fox 2"));
		press(KEY_ENTER); press(KEY_ENTER); press(KEY_ENTER);  /* reprise, fin, question : ENTER garde tout */
		CHECK(!strcmp(model.name, "Fox 2"));
		press(KEY_ENTER);                                      /* la saisie était finie : ENTER en ouvre une autre */
		knob[1] = 2; step(1);                                  /* sur le « x » */
		turn(1);                                               /* digi-adjusteur droit : caractère suivant du jeu, « y » */
		knob[1] = 1; step(1);                                  /* un cran : la case suivante, pas deux */
		press(KEY_SERVO);                                      /* « j » à la place de l'espace */
		step(120);                                             /* une seconde : le curseur avance seul */
		press(KEY_SERVO); press(KEY_SERVO);                    /* même touche : « j » puis « k » à la place du « 2 » */
		press(KEY_ENTER);
		CHECK(!strcmp(model.name, "Foyjk"));
		press(KEY_ENTER);                                      /* remise de « Fox 2 » : x, espace, 2 */
		knob[1] = 2; step(1);
		presses(KEY_CLEAR, 3); presses(KEY_UP, 3); presses(KEY_CONTROL, 4);
		press(KEY_ENTER);
		CHECK(!strcmp(model.name, "Fox 2"));
	}
#else
	press(KEY_ENTER); turn(1); press(KEY_ENTER); turn(1);      /* NOM : deux premiers caractères */
	shot("saisie_nom");
#endif
	press(KEY_MEMORY);

	press(KEY_SETUP); presses(KEY_DOWN, 1); press(KEY_ENTER); shot("definitions_mixages");
	press(KEY_ENTER); shot("definition_1");
	press(KEY_DOWN); press(KEY_ENTER); shot("definition_1_part_1");
	press(KEY_SETUP); press(KEY_SETUP);
	presses(KEY_DOWN, 2); press(KEY_ENTER); press(KEY_DOWN); press(KEY_ENTER); shot("attribution_commandes");
	press(KEY_SETUP); press(KEY_SETUP);
	presses(KEY_DOWN, 2); press(KEY_ENTER); presses(KEY_DOWN, 2); press(KEY_ENTER); shot("attribution_interrupteurs");
	press(KEY_SETUP);

	/* --- 6 bis. réglage en vol : l'expo des ailerons attachée au digi-adjusteur droit --- */
	press(KEY_CONTROL); press(KEY_ENTER); presses(KEY_DOWN, 4);
	press(KEY_ASSIGN); shot("digi_attribution");
	turn(1);
	CHECK(model_extra.digi[1].menu != DIGI_NONE && model_extra.digi[0].menu == DIGI_NONE);
	shot("digi_attribue");
	press(KEY_CONTROL);
	step(200);
	shot("etat_digi_verrouille");
	turn(1);                                                   /* verrouillé : le digi-adjusteur fait défiler */
	CHECK(model.phase[ph].expo[0] == 40);
	turn(-1);
	press(KEY_ASSIGN);
	turn(-5);                                                  /* libéré : il règle l'expo */
	CHECK(model.phase[ph].expo[0] == 35);
	shot("etat_digi_libre");
	press(KEY_ASSIGN);
	turn(1); turn(-1);
	CHECK(model.phase[ph].expo[0] == 35);

	/* --- 6 ter. menu Commande dynamique : une fonction sans organe n'est pas proposée --- */
	{
		assignment_s *const list = &settings.list[model.assignment];
		const uint8_t saved = list->control[FN_FLAP];
		list->control[FN_FLAP] = CTRL_NONE;
		press(KEY_CONTROL); shot("commande_sans_flap");
		presses(KEY_DOWN, 5); press(KEY_ENTER);                /* 6e ligne : Train, puisque Flap a disparu */
		shot("commande_train");
		list->control[FN_FLAP] = saved;
		press(KEY_CONTROL);
	}

	/* --- 6 quater. code PIN --- */
	press(KEY_SETUP); presses(KEY_DOWN, 4); press(KEY_ENTER);  /* Utilisateur */
	presses(KEY_DOWN, 2); press(KEY_ENTER);                    /* Code PIN : 1234 */
	turn(1); press(KEY_ENTER); turn(2); press(KEY_ENTER); turn(3); press(KEY_ENTER); turn(4);
	shot("code_pin_saisie");
	press(KEY_ENTER);
	CHECK(settings.pin == 1235 && app.unlocked);
	app.unlocked = false;                                      /* comme après une remise en marche */
	press(KEY_CONTROL); press(KEY_ENTER); presses(KEY_DOWN, 4); press(KEY_ENTER); turn(10);
	CHECK(model.phase[ph].expo[0] == 35);                      /* verrouillé : rien ne bouge */
	shot("code_pin_verrouille");
	press(KEY_SETUP); presses(KEY_DOWN, 4); press(KEY_ENTER); press(KEY_DOWN); press(KEY_ENTER);
#if UI_TEXT_KEYS
	/* Au clavier : chaque touche écrit son chiffre (Setup 1, Control 2, Mixer 3, Servo 4) et le curseur avance */
	press(KEY_SETUP); press(KEY_CONTROL); press(KEY_MIXER);
	press(KEY_DOWN);                                           /* 0 au lieu de 4 : la flèche écrit, elle aussi */
	CHECK(!memcmp(ui_work.code, "1230", 4) && !app.unlocked);
	press(KEY_SERVO);                                          /* le curseur est resté sur le dernier chiffre */
	CHECK(!memcmp(ui_work.code, "1234", 4));
	press(KEY_ENTER);
#else
	turn(1); press(KEY_ENTER); turn(2); press(KEY_ENTER); turn(3); press(KEY_ENTER); turn(4); press(KEY_ENTER);
#endif
	CHECK(app.unlocked);
	press(KEY_DOWN); press(KEY_ENTER); presses(KEY_ENTER, 4);  /* Code PIN : 0000, plus de code */
	CHECK(settings.pin == 0);
	press(KEY_SETUP);

#if BATTERY_FILTER
	/* --- 6 quater bis. tension de l'accu : la mesure s'étalonne en donnant la tension lue au voltmètre --- */
	{
		CHECK(battery_centivolts() == 742 && settings.battery_gain == 0);
		press(KEY_SETUP); press(KEY_ENTER); presses(KEY_DOWN, 3); /* Setup, Émetteur, Tension accu */
		shot("tension_accu");
		press(KEY_ENTER); turn(3);                                 /* le voltmètre dit 7,45 V : trois crans */
		CHECK(battery_centivolts() == 745 && settings.battery_gain > BATTERY_GAIN_NOMINAL);
		shot("tension_accu_saisie");
		press(KEY_CLEAR);                                          /* REV/CLR : retour au coefficient d'usine */
		CHECK(battery_centivolts() == 742 && settings.battery_gain == 0);
		turns(-11);                                                /* 7,31 V, au digi-adjusteur */
		press(KEY_UP); press(KEY_UP); press(KEY_UP);               /* puis 7,34 V, aux flèches */
		CHECK(battery_centivolts() == 734 && settings.battery_gain < BATTERY_GAIN_NOMINAL);
		press(KEY_ENTER);                                          /* fin de saisie */
		turn(1); turn(-1);                                         /* hors saisie, le digi-adjusteur ne règle plus rien */
		CHECK(battery_centivolts() == 734);
		const uint16_t gain = settings.battery_gain;
		volts = 800;                                               /* l'accu vient d'être chargé : même rapport */
		CHECK(battery_centivolts() == 791);
		volts = 742;
		press(KEY_SETUP);                                          /* retour à l'écran d'état : enregistrement */
		step(60);
		uint16_t length;
		const settings_s *const stored = store_find(RECORD_SETTINGS, 0, &length);
		CHECK(stored && length == sizeof settings && stored->battery_gain == gain);
		shot("etat_tension_etalonnee");
		/* Code PIN posé : la tension se consulte, l'étalonnage ne bouge pas */
		settings.pin = 1235;
		app.unlocked = false;
		press(KEY_SETUP); press(KEY_ENTER); presses(KEY_DOWN, 3); press(KEY_ENTER); turn(5); press(KEY_CLEAR);
		CHECK(settings.battery_gain == gain && battery_centivolts() == 734);
		settings.pin = 0;
		app.unlocked = true;
		press(KEY_SETUP);
	}
#endif

	/* --- 6 quinquies. les autres types de modèles : multirotor, voiture --- */
	press(KEY_MEMORY); presses(KEY_DOWN, 5); press(KEY_ENTER);
	press(KEY_ENTER); turn(4); press(KEY_ENTER);               /* Type : de PLANEUR à MULTI */
	CHECK(ui_work.new_template == TEMPLATE_MULTI && ui_work.new_list == 2 && ui_work.new_order == ORDER_FUTABA);
	shot("nouveau_multi");
	presses(KEY_DOWN, 4); press(KEY_ENTER); press(KEY_ENTER);
	CHECK(settings.model == 2 && model.template_id == TEMPLATE_MULTI);
	step(200);
	CHECK(model.servo[2].source == FN_THROTTLE && model.servo[4].source == FN_AUX1); /* A E T R, puis auxiliaires */
	CHECK(app.mix.phase == 1 && !app.mix.phase_refused);       /* pas d'interrupteur de phase : NORMAL */
	set_code(5, 9); step(HOLD); set_code(5, 0); step(HOLD);    /* trim : neutralisé pour un contrôleur de vol */
	CHECK(model.phase[1].trim[0] == 0);
	CHECK(app.output[4] == -1024);                             /* armement au repos : -100 % */
	set_code(3, 0xb); step(HOLD + 1);                          /* interrupteur N basculé, voies recalculées */
	CHECK(app.output[4] == 1024);
	set_code(3, 0xa); step(HOLD);
	shot("etat_multi");

	press(KEY_MEMORY); presses(KEY_DOWN, 5); press(KEY_ENTER);
	press(KEY_ENTER); turn(1); press(KEY_ENTER);               /* Type : VOITURE */
	CHECK(ui_work.new_template == TEMPLATE_CAR && ui_work.new_list == 3);
	shot("nouveau_voiture");
	presses(KEY_DOWN, 4); press(KEY_ENTER); press(KEY_ENTER);
	CHECK(settings.model == 3 && model.template_id == TEMPLATE_CAR && throttle_centered());
	step(200);
	shot("etat_voiture");
	axes[1] = 3000; step(5);                                   /* manche gauche vers le haut : marche avant */
	CHECK(app.output[1] > 400);
	axes[1] = 1000; step(5);                                   /* vers le bas : marche arrière */
	CHECK(app.output[1] < -400);
	axes[1] = 2048;
	axes[0] = 3800; step(5);                                   /* manche droit à droite : direction */
	CHECK(app.output[0] == 1024);
	axes[0] = 2048; step(5);
	set_code(5, 9); step(HOLD); set_code(5, 0); step(HOLD);    /* la croix sous le manche de direction trimme la direction */
	CHECK(model.phase[app.mix.phase].trim[2] == 1);
	press(KEY_MEMORY); press(KEY_ENTER); press(KEY_ENTER);     /* retour à la mémoire 01 */
	CHECK(settings.model == 0);
	step(200);

	/* --- 7. chronomètre somme : gaz au-dessus du quart de course pendant 12 s --- */
	const uint16_t sum_before = app.timer[TIMER_SUM]; /* l'étalonnage a déjà fait passer le manche des gaz par là */
	axes[3] = 1000; /* manche de gaz vers le haut : la mesure diminue */
	step(1200);
	CHECK(app.timer[TIMER_SUM] >= sum_before + 11 && app.timer[TIMER_SUM] <= sum_before + 13);
	axes[3] = 3800;
	step(300);
	CHECK(app.timer[TIMER_SUM] <= sum_before + 13);
	shot("etat_chrono_en_cours");

	/* --- 8. arrêt puis remise en marche : tout est retrouvé depuis la flash --- */
	const uint16_t sum = app.timer[TIMER_SUM];
	app_shutdown();
	CHECK(!power && !hf);
	memset(&model, 0, sizeof model);
	memset(&settings, 0, sizeof settings);
	power = true;
	CHECK(store_scan() == STORE_READY);
	app_init();
	ui_skip_splash();
	CHECK(!app.factory_settings && !app.model_replaced);
	CHECK(settings.model == 0 && model.phase[ph].trim[0] == 3 && model.phase[ph].expo[0] == 35);
	CHECK(model_extra.digi[1].menu != DIGI_NONE); /* l'attribution du digi-adjusteur est enregistrée avec le modèle */
	CHECK(app.timer[TIMER_SUM] == sum);
	CHECK(model_exists(1));

#if BATTERY_FILTER
	/* --- 8 bis. le coefficient d'étalonnage est retrouvé à la mise en marche ; des réglages enregistrés par une
	 * version antérieure (0.13 au plus), plus courts, se relisent avec le coefficient d'usine --- */
	{
		const uint16_t gain = settings.battery_gain;
		CHECK(gain && gain < BATTERY_GAIN_NOMINAL);                /* celui de la partie 6 quater bis */
		battery_calibrate(0);                                      /* comme un microcontrôleur qui redémarre */
		CHECK(battery_centivolts() == 742);
		app_init();
		ui_skip_splash();
		CHECK(!app.factory_settings && settings.battery_gain == gain && battery_centivolts() == 734);

		static settings_s before;
		before = settings;
		CHECK(store_save(RECORD_SETTINGS, 0, &before, SETTINGS_SIZE_MIN)); /* réglages tels que la 0.13 les écrit */
		store_flush();
		memset(&settings, 0xff, sizeof settings);
		app_init();
		ui_skip_splash();
		CHECK(!app.factory_settings && !app.model_replaced);
		CHECK(settings.battery_gain == 0 && battery_centivolts() == 742);
		CHECK(!memcmp(&settings, &before, SETTINGS_SIZE_MIN));     /* tout le reste est gardé, étalonnage des manches compris */
		CHECK(settings.flags & SET_CALIBRATED);
	}
#endif

	/* --- 9. contrôle des gaz : remise en marche manche de gaz en haut --- */
	axes[3] = 1000;
	app_init();
	ui_skip_splash();
	step(5);
	CHECK(app.inputs.throttle_hold);
	shot("attention_gaz");
	axes[3] = 3800;
	step(5);
	CHECK(!app.inputs.throttle_hold);

	/* --- 9 a. mise en marche touche Setup tenue : la radio démarre sans émettre, jusqu'à l'arrêt --- */
	{
		const unsigned frames = sent_frames;
		set_code(6, key_codes[KEY_SETUP]);
		ui_init();
		app_init();
		step(40);
		CHECK(boot_active());
		shot("demarrage_sans_hf");
		set_code(6, 0);
		step(450);
		CHECK(!boot_active() && app.hf_blocked && !app.hf_wait && !app.hf_on && !app.inputs.throttle_hold);
		press(KEY_ENTER); press(KEY_ENTER);                    /* rien à confirmer : ENTER ne lance pas l'émission */
		step(50);
		CHECK(!app.hf_on && sent_frames == frames);
		shot("etat_sans_hf");
		axes[3] = 1000;                                        /* gaz en haut, changement de modèle : pas de contrôle des gaz */
		press(KEY_MEMORY); press(KEY_ENTER); press(KEY_DOWN); press(KEY_ENTER);
		CHECK(settings.model == 1 && !app.inputs.throttle_hold && !app.hf_on && sent_frames == frames);
		press(KEY_MEMORY); press(KEY_ENTER); press(KEY_ENTER); /* retour à la mémoire 01 */
		CHECK(settings.model == 0);
		axes[3] = 3800;
		app_save(); step(50);                                  /* comme à l'arrêt : la mémoire en service est enregistrée */

		/* Réglages d'une radio d'avant la 0.15 : l'ancien bit du HF-Check (0x02), à ON d'usine alors, y est resté.
		 * Il n'a plus d'effet : mise en marche sans touche tenue, la radio émet sans rien demander. */
		{
			const uint8_t flags = settings.flags;
			settings.flags = (uint8_t)((flags & (uint8_t)~SET_HF_CHECK) | 0x02U);
			app.settings_dirty = true;
			app_save(); step(50);
			ui_init();
			app_init();
			step(120);
			CHECK((settings.flags & 0x02U) && !(settings.flags & SET_HF_CHECK));
			CHECK(!boot_active() && !app.hf_wait && !app.hf_blocked && app.hf_on);
			step(60);                                          /* le module a démarré : les trames partent */
			CHECK(sent_frames > frames);
			settings.flags = flags;                            /* le scénario reprend avec le HF-Check en option */
			app.settings_dirty = true;
			app_save(); step(50);
		}

		/* Touche Setup relâchée trop tôt : mise en marche ordinaire, en une seconde */
		set_code(6, key_codes[KEY_SETUP]);
		ui_init();
		app_init();
		step(10);
		set_code(6, 0);
		step(85);
		CHECK(boot_active());
		step(10);
		CHECK(!boot_active() && !app.hf_blocked && app.hf_wait);

		/* Somme de contrôle du programme : en tâche de fond, la mise en marche ne l'attend pas */
		{
			uint8_t percent;
			CHECK(boot_program(&percent) == PROGRAM_CHECKING && percent > 30 && percent < 60);
			step(500);
			CHECK(boot_program(&percent) == PROGRAM_GOOD && percent == 100);
		}

		/* Programme altéré : dit par un écran d'attention quand le calcul aboutit, jusqu'à ENTER ; l'alerte reste
		 * ensuite sur l'écran d'état */
		program[1234] ^= 0x10;
		ui_init();
		app_init();
		step(110);
		CHECK(!boot_active() && !boot_program_alarm());
		step(500);
		CHECK(boot_program(NULL) == PROGRAM_ALTERED && boot_program_alarm());
		shot("attention_programme");
		press(KEY_DOWN);
		CHECK(boot_program_alarm());
		press(KEY_ENTER);                                      /* ne confirme que cela : le HF-Check reste posé */
		CHECK(!boot_program_alarm() && boot_program(NULL) == PROGRAM_ALTERED && app.hf_wait);
		press(KEY_ENTER);
		step(5);
		CHECK(app.hf_on);
		shot("etat_programme_altere");
		program[1234] ^= 0x10;
		/* La page Mesures refait le calcul : Setup, Émetteur, Mesures */
		press(KEY_SETUP); press(KEY_ENTER); presses(KEY_DOWN, TRANSMITTER_ROW(UI_TEST_PAGE ? 6 : 5)); press(KEY_ENTER);
		CHECK(boot_program(NULL) == PROGRAM_CHECKING);
		step(100);
		shot("mesures_calcul");
		step(750);
		CHECK(boot_program(NULL) == PROGRAM_GOOD);
		shot("mesures");
		press(KEY_ENTER); press(KEY_SETUP);

		/* Curseurs en bout de course : leurs mesures vont jusqu'aux butées du convertisseur (relevé sur la radio,
		 * curseur E en bas : 1). Ce n'est pas un défaut */
		axes[4] = 1;
		axes[5] = 4091;
		ui_init();
		app_init();
		step(110);
		CHECK(!boot_active());
		axes[4] = 300;
		axes[5] = 2048;

		/* Mesure d'un manche collée à une butée (fil coupé) : l'écran d'attention nomme l'organe et attend ENTER */
		axes[2] = 0;
		ui_init();
		app_init();
		step(110);
		CHECK(boot_active() && !app.hf_on);
		shot("attention_manche");
		press(KEY_DOWN);
		CHECK(boot_active());
		press(KEY_ENTER);
		CHECK(!boot_active());
		axes[2] = 2048;

		/* Touche autre que Setup tenue depuis la mise en marche */
		set_code(6, key_codes[KEY_MIXER]);
		ui_init();
		app_init();
		step(110);
		CHECK(boot_active());
		shot("attention_touche");
		set_code(6, 0);
		step(HOLD);
		press(KEY_ENTER);
		CHECK(!boot_active());

		/* Deux défauts : chacun son écran, chacun son ENTER */
		axes[2] = 0;
		set_code(6, key_codes[KEY_TIMER]);
		ui_init();
		app_init();
		step(110);
		set_code(6, 0);
		step(HOLD);
		press(KEY_ENTER);
		CHECK(boot_active());
		press(KEY_ENTER);
		CHECK(!boot_active());
		axes[2] = 2048;

		/* Étalonnage dont un axe n'est plus utilisable : demandé au démarrage, l'axe est nommé */
		ui_init();
		app_init();
		settings.calibration.high[1] = (uint16_t)(settings.calibration.center[1] + 20U);
		step(110);
		CHECK(boot_active());
		shot("attention_etalonnage_axe");
		press(KEY_ENTER);
		CHECK(!boot_active());
		settings.calibration.high[1] = 3800;

		/* Une touche abrège l'écran de démarrage, pas les contrôles */
		ui_init();
		app_init();
		step(20);
		CHECK(boot_active());
		press(KEY_DOWN);
		CHECK(!boot_active() && !app.hf_blocked);
		axes[2] = 0;
		ui_init();
		app_init();
		step(5);
		press(KEY_DOWN);
		CHECK(boot_active());
		press(KEY_ENTER);
		CHECK(!boot_active());
		axes[2] = 2048;

		/* Mémoire en service illisible : une autre est mise en service, c'est dit et ENTER est attendu */
		{
			static uint8_t saved[sizeof flash];
			memcpy(saved, flash, sizeof flash);
			const uint8_t *const record = store_find(RECORD_MODEL, settings.model, NULL);
			CHECK(record != NULL);
			flash[(record - &flash[0][0]) / FLASH_SEGMENT_SIZE][(record - &flash[0][0]) % FLASH_SEGMENT_SIZE + 20] ^= 0x01;
			CHECK(store_scan() == STORE_READY);
			ui_init();
			app_init();
			CHECK(app.model_replaced);
			step(110);
			CHECK(boot_active() && !app.hf_on);
			shot("attention_modele");
			press(KEY_ENTER);
			CHECK(!boot_active());
			memcpy(flash, saved, sizeof flash);
			CHECK(store_scan() == STORE_READY);
			ui_init();
			app_init();
			step(110);
			CHECK(!boot_active() && !app.model_replaced && settings.model == 0);
		}
	}

	/* --- 9 bis. assistant de création : un pictogramme par type de modèle, tous différents --- */
	press(KEY_MEMORY); presses(KEY_DOWN, 5); press(KEY_ENTER);
	press(KEY_ENTER); turn(-TEMPLATE_COUNT);                   /* Type : retour au premier */
	{
		static const char *const names[TEMPLATE_COUNT] = {
			"type_avion", "type_acro", "type_hotliner", "type_delta", "type_planeur", "type_4_volets",
			"type_empennage_v", "type_lance_main", "type_multi", "type_voiture", "type_bateau",
#if MODEL_TYPES_MORE
			"type_pelleteuse", "type_voilier", "type_bateau_de_course"};
#else
			"type_char"};
#endif
		static unsigned char seen[TEMPLATE_COUNT][SCREEN_H][SCREEN_W];
		for (unsigned type = 0; type < TEMPLATE_COUNT; ++type) {
			CHECK(ui_work.new_template == type);
			shot(names[type]);
			/* le dessin, dans son cadre à droite de l'écran : unités 98 à 130 en largeur, 28 à 44 en hauteur */
			capture_copy(seen[type], GFX_WIDTH - 34u, 28, 32, 16);
			for (unsigned other = 0; other < type; ++other)
				CHECK(memcmp(seen[type], seen[other], sizeof seen[type]) != 0);
			turn(1);
		}
	}
	press(KEY_ENTER); press(KEY_SETUP);                        /* fin de saisie, sortie sans créer */
	CHECK(settings.model == 0 && !model_exists(4));

	/* --- 10. usure : cent enregistrements d'un modèle modifié ne remplissent pas la zone --- */
	for (int i = 0; i < 100; ++i) {
		model.phase[0].expo[1] = (int8_t)i;
		app.model_dirty = true;
		app_save();
		step(20);
		CHECK(!app.model_dirty && !store_busy() && !app.store_error);
	}
	CHECK(store_scan() == STORE_READY);
	CHECK(((const model_s *)store_find(RECORD_MODEL, 0, NULL))->phase[0].expo[1] == 99);

	/* --- 11. coupure d'alimentation à chaque octet d'un enregistrement, puis pendant les effacements --- */
	{
		static uint8_t snapshot[FLASH_SEGMENT_COUNT][FLASH_SEGMENT_SIZE];
		step(50);
		memcpy(snapshot, flash, sizeof flash);
		const int8_t before = model.phase[0].expo[1];
		unsigned kept = 0, updated = 0, cut;
		for (cut = 1; cut < 2000; ++cut) {
			memcpy(flash, snapshot, sizeof flash);
			CHECK(store_scan() == STORE_READY);
			model.phase[0].expo[1] = (int8_t)(before - 7);
			power_budget = (long)cut;
			store_save(RECORD_MODEL, 0, &model, sizeof model);
			store_flush();
			while (store_collect())
				continue; /* la coupure peut aussi tomber pendant un effacement */
			const bool survived = power_budget != 0;
			power_budget = -1;
			/* remise sous tension */
			const store_state_e state = store_scan();
			if (state == STORE_FOREIGN) /* segment à moitié effacé : écran de confirmation, puis nettoyage */
				store_format();
			uint16_t length;
			const model_s *const stored = store_find(RECORD_MODEL, 0, &length);
			CHECK(stored != NULL);
			if (!stored)
				break;
			const int8_t value = stored->phase[0].expo[1];
			CHECK(value == before || value == (int8_t)(before - 7)); /* l'ancienne version ou la nouvelle, rien d'autre */
			value == before ? ++kept : ++updated;
			CHECK(store_find(RECORD_SETTINGS, 0, NULL) != NULL && model_exists(1));
			/* la zone reste utilisable */
			model.phase[0].expo[1] = (int8_t)(before - 9);
			CHECK(store_save(RECORD_MODEL, 0, &model, sizeof model));
			store_flush();
			CHECK(((const model_s *)store_find(RECORD_MODEL, 0, NULL))->phase[0].expo[1] == (int8_t)(before - 9));
			if (survived)
				break; /* la coupure tombe après la fin : tous les cas sont passés */
		}
		printf("coupures simulees : %u (%u ancienne version, %u nouvelle)\n", cut, kept, updated);
		CHECK(kept > 100 && updated > 0);
		memcpy(flash, snapshot, sizeof flash);
		store_scan();
		app_init();
		ui_skip_splash();
		step(10);
	}

	/* --- 11 bis. appareils CRSF : découverte, lecture, réglage, commandes, phrase de liaison --- */
#if DEVICES_ENABLED
	{
		char text[DEV_LINE + 1];
		press(KEY_SETUP);                                      /* le scénario précédent a laissé le menu Setup ouvert */
		press(KEY_ENTER);                                      /* HF-Check levé */
		fake_alive = true;
		step(100);
		/* Le module répond, sans récepteur : il est vu, la liaison n'est pas établie, pas d'alarme de liaison */
		CHECK(app.hf_on && app.module_up && !app.link_up && bad_frames == 0);
		{
			const unsigned before = tones;
			step(400);
			CHECK(tones == before);
		}

		/* Setup > Liaison > Appareils : le module répond à l'interrogation, le curseur se pose sur lui */
		press(KEY_SETUP); presses(KEY_DOWN, 3); press(KEY_ENTER);
		shot("menu_liaison");
		presses(KEY_DOWN, 3); press(KEY_ENTER);
		step(30);
		CHECK(devices_count() == 1 && devices_get(0)->address == DEV_ADDRESS_MODULE && devices_get(0)->elrs);
		CHECK(devices_get(0)->fields == 16 && !strcmp(devices_get(0)->name, "GEPR Nano PA100"));
		shot("appareils_liste");
		press(KEY_ENTER);
		step(100);
		CHECK(devices_state() == DEV_ST_READY && devices_loaded() == 16);
		CHECK(devices_rows(0) == 9); /* le paramètre masqué par le module n'est pas montré */
		CHECK(!strcmp(devices_label(devices_field(1)), "Packet Rate")
		      && !strcmp(devices_value(devices_field(1)), "250Hz(-108dBm)"));
		CHECK(!strcmp(devices_value(devices_field(2)), "Std (1:64)"));
		CHECK(!strcmp(devices_label(devices_field(7)), "TX Power (100)") && !*devices_value(devices_field(7)));
		CHECK(!strcmp(devices_label(devices_field(11)), "100mW 2G4 CE LIMIT"));
		CHECK(!strcmp(devices_label(devices_field(16)), "4.1.0 ISM2G4") && !strcmp(devices_value(devices_field(16)), "a9d4a9"));
		step(150); /* lecture finie : l'état du module est demandé chaque seconde */
		CHECK(devices_status()->valid && devices_status()->good == 250 && !(devices_status()->flags & DEV_FLAG_CONNECTED));
		shot("appareils_module");

		/* Dossier « TX Power » : la puissance passe de 100 à 25 mW, le titre du dossier suit */
		presses(KEY_DOWN, 5); press(KEY_ENTER);
		shot("appareils_puissance");
		press(KEY_ENTER);                                      /* Max Power : relu, puis en réglage */
		step(20);
		CHECK(devices_state() == DEV_ST_EDITING && devices_edited() == 8);
		devices_edit_text(text);
		CHECK(!strcmp(text, "100mW"));
		press(KEY_UP);                                         /* déjà au maximum du module */
		devices_edit_text(text);
		CHECK(!strcmp(text, "100mW"));
		press(KEY_DOWN); press(KEY_DOWN);
		devices_edit_text(text);
		CHECK(!strcmp(text, "25mW") && module_params[7].value == 3); /* rien n'est écrit avant la validation */
		shot("appareils_reglage");
		press(KEY_ENTER);
		step(60);
		CHECK(module_params[7].value == 1 && fake_writes == 1);
		CHECK(devices_state() == DEV_ST_READY && !strcmp(devices_value(devices_field(8)), "25mW"));
		CHECK(!strcmp(devices_label(devices_field(7)), "TX Power (25)"));

		/* Cadence : les choix que le module laisse vides (interdits à ce débit série) sont sautés ; REV/CLR abandonne */
		press(KEY_CLEAR);
		presses(KEY_UP, 5); press(KEY_ENTER);
		step(20);
		CHECK(devices_state() == DEV_ST_EDITING && devices_edited() == 1);
		press(KEY_UP);
		devices_edit_text(text);
		CHECK(!strcmp(text, "D250(-104dBm)"));
		press(KEY_UP);
		devices_edit_text(text);
		CHECK(!strcmp(text, "D250(-104dBm)"));
		shot("appareils_cadence");
		press(KEY_CLEAR);
		step(30);
		CHECK(module_params[0].value == 3 && fake_writes == 1 && devices_state() == DEV_ST_READY);

		/* Commande d'appairage : le texte du module pendant qu'elle dure, puis retour aux réglages */
		presses(KEY_DOWN, 7); press(KEY_ENTER);
		step(20);
		CHECK(devices_state() == DEV_ST_COMMAND && devices_command_step() == DEV_STEP_RUNNING);
		CHECK(!strcmp(devices_command_info(), "Binding..."));
		shot("appareils_appairage");
		step(300);
		CHECK(devices_state() == DEV_ST_READY);

		/* WiFi du module : il demande confirmation ; non, puis oui, puis arrêt */
		press(KEY_UP); press(KEY_ENTER);
		press(KEY_ENTER);
		step(20);
		CHECK(devices_state() == DEV_ST_COMMAND && devices_command_step() == DEV_STEP_ASK);
		CHECK(!strcmp(devices_command_info(), "Enter WiFi Update?"));
		shot("appareils_wifi_question");
		press(KEY_CLEAR);
		step(30);
		CHECK(devices_state() == DEV_ST_READY && !fake_wifi);
		press(KEY_ENTER);
		step(20);
		press(KEY_ENTER);
		step(30);
		CHECK(fake_wifi && devices_state() == DEV_ST_COMMAND && devices_command_step() == DEV_STEP_RUNNING);
		shot("appareils_wifi");
		step(400);                                             /* interrogé au rythme donné, il dit qu'il tourne toujours */
		CHECK(fake_wifi && devices_state() == DEV_ST_COMMAND);
		press(KEY_CLEAR);
		step(30);
		CHECK(!fake_wifi && devices_state() == DEV_ST_READY);

		/* Un récepteur se lie : il apparaît dans la liste, ses réglages passent par le module */
		fake_linked = true;
		press(KEY_CLEAR); press(KEY_CLEAR);
		step(250);
		CHECK(devices_count() == 2 && app.link_up);
		shot("appareils_deux");
		press(KEY_DOWN); press(KEY_ENTER);
		step(100);
		CHECK(devices_current() && devices_current()->address == DEV_ADDRESS_RECEIVER && devices_loaded() == 5);
		CHECK(!strcmp(devices_value(devices_field(2)), "100mW") && !strcmp(devices_value(devices_field(3)), "12"));
		presses(KEY_DOWN, 2); press(KEY_ENTER);                /* Model Id : un nombre, borné à 63 */
		step(20);
		CHECK(devices_state() == DEV_ST_EDITING);
		presses(KEY_UP, 3); press(KEY_ENTER);
		step(40);
		CHECK(receiver_params[2].value == 15 && !strcmp(devices_value(devices_field(3)), "15"));
		shot("appareils_recepteur");

		/* Module à 115 200 bauds et 250 Hz : morceaux de 6 octets, deux réponses perdues, trois en double */
		press(KEY_CLEAR);
		step(30);
		fake_chunk = 6;
		fake_drop = 2;
		fake_duplicate = 3;
		press(KEY_ENTER);
		step(500);
		CHECK(devices_current() && devices_current()->address == DEV_ADDRESS_MODULE);
		CHECK(devices_state() == DEV_ST_READY && devices_loaded() == 16 && !fake_drop && !fake_duplicate);
		CHECK(!strcmp(devices_value(devices_field(1)), "250Hz(-108dBm)") && !strcmp(devices_value(devices_field(8)), "25mW"));
		CHECK(!strcmp(devices_label(devices_field(12)), "WiFi Connectivity"));
		CHECK(devices_status()->flags & DEV_FLAG_CONNECTED);
		presses(KEY_DOWN, 7); press(KEY_ENTER);                /* la réponse d'une commande arrive aussi en morceaux */
		step(40);
		CHECK(devices_state() == DEV_ST_COMMAND && !strcmp(devices_command_info(), "Binding..."));
		step(300);
		CHECK(devices_state() == DEV_ST_READY);

		/* Réglage que le module refuse, récepteur lié : son avertissement est montré, puis acquitté */
		presses(KEY_UP, 5); press(KEY_ENTER);
		step(60);
		CHECK(devices_state() == DEV_ST_EDITING && devices_edited() == 3);
		press(KEY_UP); press(KEY_ENTER);
		step(250);
		CHECK((devices_status()->flags & DEV_FLAG_REFUSED) && !strcmp(devices_status()->message, "Not while connected"));
		CHECK(module_params[2].value == 0 && !strcmp(devices_value(devices_field(3)), "Wide"));
		shot("appareils_refus");
		step(400);
		CHECK(fake_clears == 1 && !(devices_status()->flags & DEV_FLAG_REFUSED));

		/* Le module se tait : les demandes sont répétées, puis l'écran le dit ; à son retour, tout est relu */
		fake_silent = true;
		press(KEY_ENTER);
		step(100);
		CHECK(devices_state() == DEV_ST_FETCHING);
		step(250);
		CHECK(devices_state() == DEV_ST_LOST && !app.module_up && !app.link_up);
		shot("appareils_sans_reponse");
		fake_silent = false;
		{
			const unsigned before = command_frames;
			step(100);
			CHECK(app.module_up && devices_state() == DEV_ST_IDLE);
			CHECK(command_frames == before + 1); /* le module revenu attend son numéro de modèle pour émettre */
		}
		press(KEY_ENTER);
		step(250);
		CHECK(devices_count() == 2);
		fake_chunk = 56;
		press(KEY_CLEAR);                                      /* quitte la page : retour au menu Liaison */
		step(20);
		CHECK(devices_state() == DEV_ST_IDLE && !devices_current());

		{
			const unsigned requests = fake_requests;
			step(300);
			CHECK(fake_requests == requests); /* page fermée : plus rien n'est demandé au module */
		}

		/* Phrase de liaison saisie sur la radio : « vol 42 » */
		press(KEY_DOWN); press(KEY_ENTER);
		press(KEY_ENTER);
#if UI_TEXT_KEYS
		/* Au clavier (F-701) : minuscules d'abord dans une phrase ; un cran du digi-adjusteur gauche laisse l'espace */
		press(KEY_CLEAR);                                      /* v */
		presses(KEY_TIMER, 3);                                 /* m n o */
		presses(KEY_SERVO, 3);                                 /* j k l */
		knob[1] = 1; step(1);
		presses(KEY_SERVO, 4);                                 /* j k l 4 */
		presses(KEY_CONTROL, 4);                               /* d e f 2 */
		shot("phrase_saisie");
		press(KEY_ENTER);                                      /* rien derrière le curseur : fin sans question */
#else
		/* Sans clavier : caractères défilés, deux ENTER sur des espaces finissent la saisie */
		turns(22); press(KEY_ENTER);
		turns(15); press(KEY_ENTER);
		turns(12); press(KEY_ENTER);
		press(KEY_ENTER);
		turns(57); press(KEY_ENTER);
		turns(55); press(KEY_ENTER);
		shot("phrase_saisie");
		press(KEY_ENTER); press(KEY_ENTER);
#endif
		CHECK(!memcmp(ui_work.phrase, "vol 42              ", UI_PHRASE_LENGTH));
		press(KEY_DOWN); press(KEY_ENTER);
		shot("phrase_confirmation");
		press(KEY_ENTER);
		step(10);
		CHECK(!strcmp(fake_phrase, "vol 42") && fake_phrase_target == DEV_ADDRESS_MODULE);
		press(KEY_DOWN); press(KEY_ENTER); press(KEY_ENTER);
		step(10);
		CHECK(fake_phrase_target == DEV_ADDRESS_RECEIVER);
		/* Trop courte : refusée, rien ne part */
		memcpy(ui_work.phrase, "abc                 ", UI_PHRASE_LENGTH);
		fake_phrase[0] = '\0';
		press(KEY_ENTER); press(KEY_ENTER);
		step(10);
		CHECK(!fake_phrase[0]);
		shot("phrase_trop_courte");
#if UI_TEXT_KEYS
		/* Signes d'une phrase : sur les deux flèches, après leurs lettres, ou par le digi-adjusteur droit. Curseur
		 * derrière le dernier caractère : plus rien ne s'écrit. Fin de saisie avec un reste : la question. */
		presses(KEY_UP, 2); press(KEY_ENTER);                  /* la phrase « abc » */
		knob[1] = 3; step(1);                                  /* digi-adjusteur gauche : derrière « abc » */
		presses(KEY_DOWN, 2);                                  /* / - */
		presses(KEY_UP, 8);                                    /* y z espace 9 Y Z espace _ */
		press(KEY_ASSIGN);                                     /* s */
		turns(-1);                                             /* digi-adjusteur droit : « r », le curseur reste */
		press(KEY_MEMORY);                                     /* p, dans la case suivante */
		step(120);                                             /* une seconde : le curseur avance seul */
		presses(KEY_MEMORY, 2);                                /* même touche : p puis q, dans la case d'après */
		CHECK(!memcmp(ui_work.phrase, "abc-_rpq            ", UI_PHRASE_LENGTH));
		knob[1] = 20; step(1);                                 /* au bout du champ */
		press(KEY_SETUP); turn(3);                             /* ni touche ni défilement n'écrivent plus */
		CHECK(!memcmp(ui_work.phrase, "abc-_rpq            ", UI_PHRASE_LENGTH));
		shot("phrase_champ_plein");
		knob[1] = -1; step(1);
		press(KEY_SETUP);                                      /* a, dans la dernière case */
		press(KEY_ENTER);
		CHECK(!memcmp(ui_work.phrase, "abc-_rpq           a", UI_PHRASE_LENGTH));
		press(KEY_ENTER);
		knob[1] = 8; step(1);
		press(KEY_ENTER);                                      /* fin : le « a » est derrière le curseur */
		shot("phrase_effacer_fin");
		press(KEY_CLEAR);                                      /* REV/CLR l'efface ; la phrase garde ses espaces */
		CHECK(!memcmp(ui_work.phrase, "abc-_rpq            ", UI_PHRASE_LENGTH));
		press(KEY_DOWN); press(KEY_ENTER); press(KEY_ENTER);   /* vers le module : les signes partent tels quels */
		step(10);
		CHECK(!strcmp(fake_phrase, "abc-_rpq") && fake_phrase_target == DEV_ADDRESS_MODULE);
#endif
		press(KEY_SETUP);
		CHECK(bad_frames == 0);
	}
#endif

	/* --- 12. cent mille actions au hasard : aucune ne doit faire sortir l'interface de ses tables --- */
	{
		press(KEY_ENTER); /* HF-Check */
		unsigned long drawn = 0;
		for (unsigned long action = 0; action < 100000ul; ++action) {
			const uint32_t dice = random_next() % 100u;
			if (dice < 45)
				press((key_e)(1 + random_next() % 11u));
			else if (dice < 70)
				turn((int)(random_next() % 9u) - 4);
			else if (dice < 75) {
				knob[1] = (int16_t)((int)(random_next() % 5u) - 2);
				step(1);
			} else if (dice < 85)
				set_code(random_next() % 4u, random_next() % 16u); /* interrupteurs, appui des digi-adjusteurs */
			else if (dice < 90) {
				set_code(4 + random_next() % 2u, random_next() % 16u); /* croix de trim */
				step(2);
				set_code(4, 0);
				set_code(5, 0);
			} else if (dice < 97)
				axes[random_next() % 6u] = (uint16_t)(random_next() % 4096u);
			else
				step(1 + random_next() % 120u);
			if (action % 7u == 0) {
				check_panel(__LINE__);
				++drawn;
			}
			for (unsigned servo = 0; servo < MODEL_SERVOS; ++servo)
				if (app.output[servo] > CMD_LIMIT || app.output[servo] < -CMD_LIMIT) {
					CHECK(!"sortie hors bornes");
					action = 100000ul;
				}
			if (settings.model >= STORE_MODELS || model.stick_mode < 1 || model.stick_mode > 4
			    || model.assignment >= ASSIGNMENT_LISTS || settings.edited_list >= ASSIGNMENT_LISTS) {
				CHECK(!"reglage hors bornes");
				break;
			}
		}
		step(300);
		CHECK(!store_busy());
		CHECK(store_scan() == STORE_READY);
		CHECK(store_find(RECORD_SETTINGS, 0, NULL) != NULL && model_exists(settings.model));
		printf("actions au hasard : 100000, %lu ecrans dessines, memoire %u, %u effacements\n", drawn, settings.model + 1u,
		       erase_count);
	}

	/* --- 13. LED d'état : un rythme par état de la liaison (EX-51) --- */
	{
		/* Quoi qu'aient laissé les actions au hasard : seuils connus, émission en attente d'ENTER, et un accu chargé
		 * quel que soit son étalonnage (25 % au plus de part et d'autre : 10 V et 5 V restent du bon côté de 7 V) */
		settings.lq_alarm = 70;
		settings.battery_alarm = 70;
		volts = 1000;
		fake_alive = fake_linked = false;
		app.hf_blocked = false;
		app.hf_wait = true;
		step(150);
		CHECK(!app.hf_on && !app.battery_low);
		led_watch();
		CHECK(LED_IS_STEADY);                                  /* HF coupée */

		hf_confirm();                                          /* émission, module muet */
		step(100);
		CHECK(app.hf_on && !app.module_up && !app.link_up);
		led_watch();
		CHECK(LED_IS_SEARCHING);
		fake_alive = true;                                     /* le module répond, sans récepteur : même rythme */
		step(100);
		CHECK(app.module_up && !app.link_up);
		led_watch();
		CHECK(LED_IS_SEARCHING);

		fake_linked = true;                                    /* récepteur lié, qualité 100 % */
		step(100);
		CHECK(app.link_up && !app.battery_low);
		led_watch();
		CHECK(LED_IS_LINKED);

		/* Liaison établie mais une alarme : qualité sous le seuil (70 %), puis accu de la radio faible depuis 5 s.
		 * Le MSP430F149 n'a pas ce rythme, faute de flash : il garde l'éclat bref. */
		fake_quality = 40;
		step(100);
		CHECK(app.link_up && app.link.uplink_quality == 40);
		led_watch();
#if MCU_F2618
		CHECK(LED_IS_ALARM);
#else
		CHECK(LED_IS_LINKED);
#endif
		settings.lq_alarm = 0;                                 /* alarme de liaison débrayée : rien à signaler */
		led_watch();
		CHECK(LED_IS_LINKED);
		settings.lq_alarm = 70;
		fake_quality = 100;
		volts = 500;
		step(700);
		CHECK(app.link_up && app.battery_low);
		led_watch();
#if MCU_F2618
		CHECK(LED_IS_ALARM);
#else
		CHECK(LED_IS_LINKED);
#endif
		volts = 1000;
		step(150);
		CHECK(!app.battery_low);
		led_watch();
		CHECK(LED_IS_LINKED);

		fake_linked = false;                                   /* récepteur perdu : de nouveau le clignotement régulier */
		step(150);
		CHECK(app.hf_on && !app.link_up);
		led_watch();
		CHECK(LED_IS_SEARCHING);
		volts = 742;
	}

	CHECK(bad_frames == 0);
#if DEVICES_ENABLED
	printf("faux module : %u demandes, %u ecritures, %u demandes d'etat\n", fake_requests, fake_writes, fake_status_requests);
#endif
	printf("%u images dans %s, %u effacements de segment, %u trames CRSF, %u bips\n", shots, directory, erase_count,
	       sent_frames, tones);
	if (failures) {
		printf("%u verification(s) en echec\n", failures);
		return 1;
	}
	printf("toutes les verifications passent\n");
	return 0;
}
