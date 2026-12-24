/*
 * OpenRoyal - banc de mesure : matériel de remplacement pour faire tourner le firmware complet dans le simulateur
 * ../../tools/msp430emu.c (make bench). Remplace ../../src/hal.c et ../../src/uart_hf.c ; main.c, target.c et le
 * pilote de l'écran sont ceux de la radio.
 *
 * Les touches sont appuyées selon le scénario ci-dessous ; chaque appui pose un repère, et le simulateur donne pour
 * chacun le temps écoulé jusqu'à la dernière ligne changée à l'écran.
 */
#include <msp430.h>
#include "../inputs.h"
#include "../platform.h"

/* Ports du banc, dans une zone inoccupée des périphériques : 0x01E0 sur le MSP430F149 ; sur le MSP430F2618, où ces
 * adresses sont celles du DMA, 0x01F8 */
#include "../../src/mcu.h"
#if MCU_F2618
#define BENCH_PORTS 0x01f8U
#else
#define BENCH_PORTS 0x01e0U
#endif
#define PORT_MS   (*(volatile uint16_t *)(BENCH_PORTS))
#define PORT_MARK (*(volatile uint16_t *)(BENCH_PORTS + 2U))
#define PORT_END  (*(volatile uint16_t *)(BENCH_PORTS + 4U))

#define PRESS_MS 60U

static const struct {
	uint16_t at_ms;
	uint8_t key;
} script[] = {
	{3000U, KEY_ENTER},    /*  1 : étalonnage à faire, confirmé (mémoires d'une radio pas encore étalonnée) */
	{6000U, KEY_ENTER},    /*  2 : contrôle HF levé */
	{7500U, KEY_DOWN},     /*  3 : écran d'état suivant */
	{9000U, KEY_DOWN},     /*  4 */
	{10500U, KEY_DOWN},    /*  5 */
	{12000U, KEY_SETUP},   /*  6 : menu */
	{13500U, KEY_DOWN},    /*  7 : curseur */
	{14500U, KEY_DOWN},    /*  8 */
	{15500U, KEY_ENTER},   /*  9 : sous-menu */
	{17000U, KEY_DOWN},    /* 10 */
	{18000U, KEY_CONTROL}, /* 11 : autre menu */
	{19500U, KEY_ENTER},   /* 12 */
	{21000U, KEY_DOWN},    /* 13 */
	{22000U, KEY_ENTER},   /* 14 */
	{23500U, KEY_SERVO},   /* 15 */
	{25000U, KEY_ENTER},   /* 16 */
	{26500U, KEY_MEMORY},  /* 17 */
	{28000U, KEY_TIMER},   /* 18 */
	{29500U, KEY_MIXER},   /* 19 */
};
#define SCRIPT_COUNT (sizeof script / sizeof script[0])
#define END_MS 31000U

/* Fréquence du processeur (option CPU_MHZ de ../Makefile, ../../src/board.h) */
#ifndef CPU_MHZ
#define CPU_MHZ 8
#endif

void board_init(void)
{
#if CPU_MHZ != 8
	/* Horloges comme les règle clock_init de ../../src/hal.c : le quartz en service pour les périphériques, le
	 * processeur sur l'oscillateur interne à son réglage d'usine. Le simulateur en déduit la durée d'un cycle. */
	BCSCTL3 = XT2S_2 | LFXT1S_2;
	BCSCTL1 &= ~XT2OFF;
	BCSCTL2 = SELS;
	DCOCTL = 0;
#if CPU_MHZ == 12
	BCSCTL1 = (uint8_t)(CALBC1_12MHZ & (uint8_t)~XT2OFF);
	DCOCTL = CALDCO_12MHZ;
#else
	BCSCTL1 = (uint8_t)(CALBC1_16MHZ & (uint8_t)~XT2OFF);
	DCOCTL = CALDCO_16MHZ;
#endif
#endif
}

uint16_t tick_ms(void)
{
	return PORT_MS;
}

uint16_t adc_input(const uint8_t index)
{
	/* H droit, V gauche, H gauche, V droit (gaz au ralenti en mode 1), curseurs E et F, voie 9 */
	static const uint16_t axes[7] = {2048U, 2048U, 2048U, 3800U, 300U, 2048U, 0U};
	return axes[index];
}

uint16_t adc_mux(const uint8_t channel)
{
	static const uint8_t key_codes[] = {0, 13, 12, 11, 10, 9, 7, 2, 3, 4, 5, 6}; /* inverse de key_map (inputs.c) */
	static uint8_t next;
	static uint16_t pressed_since;
	static uint8_t pressed;
	switch (channel) {
	case 0:
	case 2:
		return 3800U; /* interrupteurs 3 positions au milieu */
	case 1:
	case 3:
		return 2470U; /* interrupteurs 2 positions en haut */
	case 6: {
		const uint16_t now = PORT_MS;
		if (now >= END_MS)
			PORT_END = 0;
		if (pressed && (uint16_t)(now - pressed_since) >= PRESS_MS)
			pressed = 0;
		if (next < SCRIPT_COUNT && now >= script[next].at_ms) {
			pressed = key_codes[script[next].key];
			pressed_since = now;
			PORT_MARK = ++next;
		}
		return (uint16_t)(pressed * 256U + 100U);
	}
	default:
		return 38U;
	}
}

/* Comme sur la radio : une voie du multiplexeur est convertie toutes les 16 ms, 2 ms après la voie précédente, et une
 * conversion n'est rendue qu'une fois. adc_mux est appelée à chaque fois : c'est elle qui déroule le scénario. */
bool adc_mux_new(const uint8_t channel, uint16_t *const raw)
{
	static uint16_t taken[8];
	const uint16_t round = (uint16_t)((uint16_t)(PORT_MS - 2U * channel) >> 4U);
	*raw = adc_mux(channel);
	if (round == taken[channel])
		return false;
	taken[channel] = round;
	return true;
}

uint16_t battery_centivolts(void)
{
	return 742U;
}

void battery_calibrate(const uint16_t gain)
{
	(void)gain;
}

uint16_t battery_gain_for(const int16_t centivolts)
{
	(void)centivolts;
	return 0;
}

int16_t encoder_take(const uint8_t index)
{
	(void)index;
	return 0;
}

void buzzer_tone(const uint16_t hertz, const uint16_t duration_ms)
{
	(void)hertz;
	(void)duration_ms;
}

void buzzer_pulse(const uint16_t hertz, const uint16_t duration_ms, const uint16_t width_us)
{
	(void)hertz;
	(void)duration_ms;
	(void)width_us;
}

void buzzer_melody(const uint16_t *const notes, const uint8_t count)
{
	(void)notes;
	(void)count;
}

void led_set(const bool on)
{
	(void)on;
}

bool power_switch_on(void)
{
	return true;
}

uint8_t clock_state(void)
{
	return CLOCK_CRYSTAL;
}

bool power_woke(void)
{
	return false;
}

void power_shutdown(void)
{
	PORT_END = 0;
	for (;;)
		continue;
}

void hf_uart_init(void)
{
}

void hf_uart_line(const bool on)
{
	(void)on;
}

bool hf_uart_busy(void)
{
	return false;
}

void hf_uart_send(const uint8_t *const data, const uint8_t length)
{
	(void)data;
	(void)length;
}

bool hf_uart_read(uint8_t *const byte)
{
	(void)byte;
	return false;
}
