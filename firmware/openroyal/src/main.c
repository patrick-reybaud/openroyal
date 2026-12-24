/*
 * OpenRoyal - firmware libre pour Multiplex Royal evo 7.
 *
 * Étape « mise en route » : écran de diagnostic, pour établir sur la radio réelle la table des touches, des
 * interrupteurs et l'affectation des manches (spécification EX-33). Par défaut, vue graphique de la façade
 * (diagview.c) : chaque organe est dessiné à sa place et bouge en direct.
 *
 * Options de compilation :
 *   DIAG_TEXT=1    ancien écran de texte : toutes les mesures brutes en chiffres, contraste au digi-adjusteur 1.
 *   CRSF_ENABLE=1  émet les 4 axes de manche en CRSF vers le module HF (essai sur table uniquement :
 *                  pas de contrôle des gaz, pas de mixage, pas de modèle).
 */
#include "board.h"
#include "crsf.h"
#include "diagview.h"
#include "gfx.h"

#ifndef CRSF_ENABLE
#define CRSF_ENABLE 0
#endif
#ifndef DIAG_TEXT
#define DIAG_TEXT 0
#endif

#define FIRMWARE_VERSION    "0.1"
/* Contraste : le firmware d'origine 1.40 envoie réglage + 0x0F à froid (0x0F sur cette radio) et borne la valeur
 * entre 0x09 et 0x19 ; au-delà l'écran devient entièrement noir. */
#define DEFAULT_CONTRAST    0x0FU
#define CONTRAST_MIN        0x09
#define CONTRAST_MAX        0x19
#define POWER_OFF_DEBOUNCE  100U /* ms d'interrupteur sur arrêt avant extinction */
#define BATTERY_CUTOFF_CV   600U /* 6,00 V */
#define BATTERY_CUTOFF_TIME 5000U

/* Le chien de garde est arrêté avant l'initialisation des variables (fonction insérée dans le démarrage) */
__attribute__((naked, used, section(".crt_0042")))
static void stop_watchdog(void)
{
	WDTCTL = WDTPW | WDTHOLD;
}

static uint8_t contrast = DEFAULT_CONTRAST;
static int16_t encoder_total[2];

#if CRSF_ENABLE
static uint8_t crsf_frame[CRSF_CHANNELS_FRAME];
static crsf_parser_s crsf_parser;
static crsf_link_stats_s link_stats;
static uint16_t stick_center[4];
static uint16_t link_stats_time;
static bool link_up;

static void crsf_start(void)
{
	for (uint8_t axis = 0; axis < 4U; ++axis)
		stick_center[axis] = adc_input(axis);
	hf_uart_init();
	hf_uart_line(true); /* ligne série au repos haut avant la mise sous tension du module */
	P2OUT |= P2_HF_EN;
}

static void crsf_send_channels(void)
{
	uint16_t channels[CRSF_CHANNELS];
	for (uint8_t channel = 0; channel < CRSF_CHANNELS; ++channel)
		channels[channel] = CRSF_VALUE_CENTER;
	/* Échelle provisoire : pas de calibration à ce stade, +/-650 points ADC = +/-100 % */
	for (uint8_t axis = 0; axis < 4U; ++axis) {
		const int16_t delta = (int16_t)(adc_input(axis) - stick_center[axis]);
		channels[axis] = crsf_from_command((int16_t)(((int32_t)delta * 1024) / 650));
	}
	crsf_build_channels(crsf_frame, channels);
	hf_uart_send(crsf_frame, CRSF_CHANNELS_FRAME);
}

static void crsf_receive(void)
{
	uint8_t byte;
	while (hf_uart_read(&byte)) {
		if (crsf_parse_byte(&crsf_parser, byte) && crsf_decode_link_stats(crsf_parser.frame, &link_stats)) {
			link_stats_time = tick_ms();
			link_up = true;
		}
	}
	if (link_up && (uint16_t)(tick_ms() - link_stats_time) > 1000U)
		link_up = false;
}
#endif

#if DIAG_TEXT
static void screen_static(void)
{
	lcd_puts(0, 0, "OPENROYAL " FIRMWARE_VERSION);
	lcd_puts(1, 0, "H1      V1");
	lcd_puts(2, 0, "H2      V2");
	lcd_puts(3, 0, "S1      S2");
	lcd_puts(4, 0, "X9      I7");
	lcd_puts(5, 0, "M0     1     2");
	lcd_puts(6, 0, "M3     4     5");
	lcd_puts(7, 0, "M6     E");
}

static void screen_update(void)
{
	const uint16_t volts = battery_centivolts();
	lcd_put_u16(0, 15, volts / 100U, 2);
	lcd_puts(0, 17, ".");
	lcd_put_u16(0, 18, volts % 100U, 2);
	lcd_puts(0, 20, "V");

	lcd_put_u16(1, 3, adc_input(AN_STICK_H1), 4);
	lcd_put_u16(1, 11, adc_input(AN_STICK_V1), 4);
	lcd_put_u16(2, 3, adc_input(AN_STICK_H2), 4);
	lcd_put_u16(2, 11, adc_input(AN_STICK_V2), 4);
	lcd_put_u16(3, 3, adc_input(AN_SLIDER_1), 4);
	lcd_put_u16(3, 11, adc_input(AN_SLIDER_2), 4);
	lcd_put_u16(4, 3, adc_input(AN_EXTRA), 4);
	lcd_put_u16(4, 11, adc_current(), 4);

	lcd_put_u16(5, 2, adc_mux(0), 4);
	lcd_put_u16(5, 8, adc_mux(1), 4);
	lcd_put_u16(5, 14, adc_mux(2), 4);
	lcd_put_u16(6, 2, adc_mux(3), 4);
	lcd_put_u16(6, 8, adc_mux(4), 4);
	lcd_put_u16(6, 14, adc_mux(5), 4);
	lcd_put_u16(7, 2, adc_mux(6), 4);
	lcd_put_s16(7, 8, encoder_total[0], 3);
	lcd_put_s16(7, 13, encoder_total[1], 3);

#if CRSF_ENABLE
	if (link_up) {
		lcd_puts(4, 16, "LQ");
		lcd_put_u16(4, 18, link_stats.uplink_quality, 3);
	} else
		lcd_puts(4, 16, "LQ---");
#endif
}
#else /* vue graphique */

static diag_inputs_s diag_inputs;

static void diag_sample(void)
{
	for (uint8_t axis = 0; axis < 4U; ++axis)
		diag_inputs.stick[axis] = adc_input(axis);
	diag_inputs.slider[0] = adc_input(AN_SLIDER_1);
	diag_inputs.slider[1] = adc_input(AN_SLIDER_2);
	for (uint8_t channel = 0; channel < DIAG_MUX_CODES; ++channel)
		diag_inputs.mux_raw[channel] = adc_mux(channel);
	diag_inputs.encoder[0] = encoder_total[0];
	diag_inputs.encoder[1] = encoder_total[1];
	diag_inputs.centivolts = battery_centivolts();
	diag_track(&diag_inputs);
}

/* Dessine et envoie une tranche de l'image par appel ; les mesures sont figées pour toutes les tranches d'une image.
 * Sur l'écran Sharp, une bande qui a changé part au tour suivant : rien n'est dessiné d'ici là. */
static void diag_task(void)
{
	static uint8_t step;
	if (lcd_busy()) {
		lcd_step();
		return;
	}
	if (step == 0U)
		diag_sample();
	gfx_begin(step);
	diag_draw(&diag_inputs);
	lcd_send_page(step, GFX_BUFFER);
	if (++step >= GFX_STEPS)
		step = 0;
}
#endif

int main(void)
{
	board_init();
	/* Démarré interrupteur sur arrêt (première mise sous tension, reset) : on dort tout de suite */
	if (!power_switch_on())
		power_shutdown();

	lcd_init(contrast);
#if DIAG_TEXT
	screen_static();
#endif
	buzzer_tone(2000U, 80U);

#if DIAG_TEXT
	uint16_t screen_timer = tick_ms();
#endif
	uint16_t power_timer = tick_ms();
	uint16_t battery_timer = tick_ms();
	uint16_t led_timer = tick_ms();
	bool led = false;
#if CRSF_ENABLE
	uint16_t crsf_timer = tick_ms();
	uint16_t crsf_start_timer = tick_ms();
	bool crsf_running = false;
#endif

	for (;;) {
		/* Extinction : interrupteur sur arrêt pendant POWER_OFF_DEBOUNCE sans interruption */
		if (power_switch_on())
			power_timer = tick_ms();
		else if ((uint16_t)(tick_ms() - power_timer) >= POWER_OFF_DEBOUNCE)
			power_shutdown();

		/* Protection de la batterie : sous le seuil pendant BATTERY_CUTOFF_TIME, alarme puis extinction */
		const uint16_t volts = battery_centivolts();
		if (volts >= BATTERY_CUTOFF_CV || tick_ms() < 1000U)
			battery_timer = tick_ms();
		else if ((uint16_t)(tick_ms() - battery_timer) >= BATTERY_CUTOFF_TIME) {
			buzzer_tone(800U, 1000U);
			while (tick_elapsed(&battery_timer, 1200U) == false)
				continue;
			power_shutdown();
		}

		/* Digi-adjusteurs : compteurs de crans ; en écran de texte, le n° 1 règle aussi le contraste */
		const int16_t turn = encoder_take(0);
		encoder_total[0] += turn;
		if (DIAG_TEXT && turn) {
			int16_t value = (int16_t)contrast + turn;
			if (value < CONTRAST_MIN)
				value = CONTRAST_MIN;
			else if (value > CONTRAST_MAX)
				value = CONTRAST_MAX;
			contrast = (uint8_t)value;
			lcd_contrast(contrast);
		}
		encoder_total[1] += encoder_take(1);

#if CRSF_ENABLE
		if (!crsf_running) {
			if ((uint16_t)(tick_ms() - crsf_start_timer) >= 2000U) {
				crsf_start();
				crsf_running = true;
			}
		} else {
			if (tick_elapsed(&crsf_timer, 10U))
				crsf_send_channels(); /* 100 Hz */
			crsf_receive();
		}
#endif

#if DIAG_TEXT
		if (tick_elapsed(&screen_timer, 100U))
			screen_update();
		lcd_task();
#else
		diag_task();
#endif

		if (tick_elapsed(&led_timer, 500U)) {
			led = !led;
			led_set(led);
		}
	}
}
