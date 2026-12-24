/*
 * OpenRoyal - firmware complet (voilure fixe) : boucle principale sur la radio.
 *
 *   à la cadence d'émission : axes, chaîne de commande, trame CRSF, télémétrie
 *   toutes les 10 ms        : touches, interrupteurs, trims, sons, chronomètres, interface
 *   entre deux              : un pas de rafraîchissement de l'écran par tour de boucle (screen.h)
 */
#include <msp430.h>
#include "app.h"
#include "draw.h"
#include "platform.h"
#include "screen.h"
#include "store.h"
#include "ui.h"
#include "../src/gfx.h"
#include "../src/trace.h"

void board_init(void);
bool power_woke(void); /* ../src/hal.c : ce reset est la remise en marche après une veille */

#define POWER_OFF_DEBOUNCE  100U  /* ms d'interrupteur sur arrêt avant extinction */
#define BATTERY_CUTOFF_CV   600U  /* 6,00 V */
#define BATTERY_CUTOFF_TIME 5000U

/*
 * Mélodie de mise en marche : la, mi, la à l'octave (quinte puis quarte montantes, sans tierce), la dernière note
 * tenue. Moins d'une demi-seconde, jouée pendant que le démarrage se poursuit.
 */
static const uint16_t startup_melody[] = {
	BUZZER_NOTE(880U),  90U, 0, 15U,
	BUZZER_NOTE(1319U), 90U, 0, 15U,
	BUZZER_NOTE(1760U), 220U,
};

/* Le chien de garde est arrêté avant l'initialisation des variables (fonction insérée dans le démarrage) */
__attribute__((naked, used, section(".crt_0042")))
static void stop_watchdog(void)
{
	WDTCTL = WDTPW | WDTHOLD;
}

int main(void)
{
	trace_boot();
	/* Redémarrage par le chien de garde : le modèle est peut-être en vol, on reprend l'émission au plus vite.
	 * La remise en marche après une veille lève le même indicateur (power_shutdown) : elle se reconnaît à sa marque
	 * et passe, elle, par l'écran de démarrage et ses contrôles. */
	const bool woke = power_woke();
	const bool watchdog_reset = (IFG1 & WDTIFG) != 0 && !woke;
	IFG1 &= ~WDTIFG;
	if (woke)
		trace_at(wake_at);
	board_init();
	if (!power_switch_on()) {
		trace(TRACE_SLEEP);
		power_shutdown();
	} /* première mise sous tension ou reset, interrupteur sur arrêt : veille immédiate */
	trace(TRACE_BOARD);

	lcd_start(0x0fU);
	trace(TRACE_LCD);
	ui_init();
	trace(TRACE_UI);
	inputs_init();
	trace(TRACE_INPUTS);
	if (!watchdog_reset)
		buzzer_melody(startup_melody, sizeof startup_melody / (2U * sizeof startup_melody[0]));
	trace(TRACE_MELODY);

	/* Zone de stockage occupée par autre chose que nos enregistrements : rien n'est écrit sans confirmation */
	if (store_scan() == STORE_FOREIGN && !watchdog_reset) {
		ui_ask_format();
		uint16_t tick = tick_ms();
		while (ui_format_pending()) {
			if (!power_switch_on())
				power_shutdown();
			if ((uint16_t)(tick_ms() - tick) >= 10U) {
				tick = tick_ms();
				inputs_scan();
				ui_input();
			}
			screen_task();
		}
		store_scan();
	}
	trace(TRACE_STORE);
	app_init();
	trace(TRACE_APP);
	if (watchdog_reset) {
		app_resume();
		ui_skip_splash();
	}
	lcd_contrast(settings.contrast);

	uint16_t control_timer = tick_ms(), slow_timer = control_timer, power_timer = control_timer;
	uint16_t battery_timer = control_timer;
	trace(TRACE_RUNNING);
	for (;;) {
		const uint16_t now = tick_ms();
		trace_alive(battery_centivolts());
		const uint16_t period = (uint16_t)(1000U / crsf_rates[settings.crsf_rate & 3U]);
		if ((uint16_t)(now - control_timer) >= period) {
			control_timer = now;
			app_control();
		}
		if ((uint16_t)(now - slow_timer) >= 10U) {
			slow_timer = (uint16_t)(slow_timer + 10U);
			app_run();
			ui_input();

			/* Extinction : interrupteur sur arrêt, ou accu sous le seuil de protection */
			if (power_switch_on())
				power_timer = now;
			else if ((uint16_t)(now - power_timer) >= POWER_OFF_DEBOUNCE) {
				trace(TRACE_OFF_SWITCH);
				trace_at(off_at);
				app_shutdown();
			}
			if (battery_centivolts() >= BATTERY_CUTOFF_CV || now < 1000U)
				battery_timer = now;
			else if ((uint16_t)(now - battery_timer) >= BATTERY_CUTOFF_TIME) {
				trace(TRACE_OFF_ACCU);
				app_shutdown();
			}
		}
		app_idle();
		screen_task();
	}
}
