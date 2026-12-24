/*
 * OpenRoyal - firmware libre pour Multiplex Royal evo 7 (carte 4040370, MSP430F149 d'origine ou MSP430F2618 : mcu.h)
 * Affectation des broches : voir analysis/HARDWARE_MAP.md. [H] = hypothèse à vérifier sur la carte.
 */
#ifndef BOARD_H
#define BOARD_H

#include <msp430.h>
#include <stdbool.h>
#include <stdint.h>
#include "mcu.h"

/*
 * Horloges. SMCLK cadence tous les périphériques (base de temps, liaisons série, écran, flash, buzzer, chien de
 * garde) : 8 MHz, du quartz. MCLK cadence le processeur : 8 MHz du quartz par défaut ; avec CPU_MHZ=12 ou 16
 * (MSP430F2618 seulement), l'oscillateur interne à son réglage d'usine, le quartz restant sur SMCLK.
 * Le MSP430F2618 n'a ni boucle à verrouillage de phase ni multiplicateur : son seul moyen de dépasser le quartz est
 * cet oscillateur, juste à 1 % près à 25 °C. Cela suffit au processeur, puisque rien de ce qui se mesure en temps
 * n'en dépend. Tension d'alimentation minimale (fiche technique) : 2,7 V pour 12 MHz, 3,3 V pour 16 MHz. 3,3 V
 * est la tension nominale de la carte de la Royal evo : 16 MHz y est à la limite, sans marge, et la tension aux
 * broches du microcontrôleur n'a pas été mesurée. La mesurer avant de retenir 16 MHz.
 * F_CPU_HZ ne sert qu'aux attentes comptées en cycles du processeur (__delay_cycles) ; tout le reste se compte en
 * périodes de SMCLK.
 */
#ifndef CPU_MHZ
#define CPU_MHZ 8
#endif
#if CPU_MHZ != 8 && CPU_MHZ != 12 && CPU_MHZ != 16
#error "CPU_MHZ : 8, 12 ou 16"
#endif
#if CPU_MHZ != 8 && !MCU_F2618
#error "CPU_MHZ : le MSP430F149 ne dépasse pas 8 MHz"
#endif
#define F_SMCLK_HZ 8000000UL
#define F_CPU_HZ   (CPU_MHZ * 1000000UL)

/* Port 1 */
#define P1_RC_SENSE   BIT2 /* mesure par temps RC [H] */
#define P1_TRAINER_IN BIT3 /* TA2 : capture PPM écolage */
#define P1_PWR_SW     BIT4 /* haut = interrupteur sur marche */
#define P1_SLEEP_CTRL BIT5 /* bas en marche, haut en veille [H] */
#define P1_DIN_PPM    BIT6 /* TA1 : PPM vers la prise multifonction */

/* Port 2 */
#define P2_HF_EN       BIT0 /* haut = HF active */
#define P2_VBAT_MEAS_N BIT1 /* bas = mesure de tension active [H] */
#define P2_LED         BIT2
#define P2_HF_PPM      BIT3 /* TA1 : PPM vers le module HF. Même ligne de la baie que P3_HF_TXD : voir hf_uart_line */
#define P2_ENC1_B      BIT4
#define P2_ENC1_A      BIT5
#define P2_ENC0_B      BIT6
#define P2_ENC0_A      BIT7
#define P2_ENC_MASK    (P2_ENC0_A | P2_ENC0_B | P2_ENC1_A | P2_ENC1_B)

/* Port 3 */
#define P3_LCD_A0  BIT0
#define P3_LCD_SI  BIT1
#define P3_LCD_CS  BIT2 /* haut pendant l'envoi */
#define P3_LCD_SCL BIT3
#define P3_DIN_TXD BIT4
#define P3_DIN_RXD BIT5
#define P3_HF_TXD  BIT6
#define P3_HF_RXD  BIT7

/* Port 4 */
#define P4_BUZZER  BIT2 /* TB2 */
#define P4_LCD_RES BIT7 /* haut = LCD actif [H] */

/* Port 5 : adresse du multiplexeur analogique sur les 3 bits de poids fort */
#define P5_MUX_MASK 0xe0U
#define P5_MUX_STEP 0x20U

/* Port 6 */
#define P6_MUX_COM BIT6

/* Entrées analogiques, dans l'ordre de la séquence de conversion */
enum {
	AN_STICK_H1, /* A2 : manche droit, horizontal, croissant vers la droite (relevé sur la radio) */
	AN_STICK_V1, /* A1 : manche gauche, vertical, croissant vers le haut */
	AN_STICK_H2, /* A0 : manche gauche, horizontal, croissant vers la gauche */
	AN_STICK_V2, /* A3 : manche droit, vertical, croissant vers le bas */
	AN_SLIDER_1, /* A5 : curseur E (gauche) */
	AN_SLIDER_2, /* A4 : curseur F (droite) */
	AN_EXTRA,    /* voie 9, broche 11 */
	AN_COUNT
};

#define MUX_CHANNELS 8U
#define MUX_VBAT     7U

/* La sortie du multiplexeur est convertie deux fois de suite et seule la seconde mesure est gardée (adc_init, hal.c).
 * Sans effet sur la taille de la séquence ; pas sur le MSP430F149, dont la flash est pleine. */
#ifndef MUX_PRESAMPLE
#define MUX_PRESAMPLE MCU_F2618
#endif

/* --- hal.c --- */
void board_init(void);
uint16_t tick_ms(void);
bool tick_elapsed(uint16_t *since, uint16_t period_ms);

uint16_t adc_input(uint8_t index);   /* 0..4095, filtré */
uint16_t adc_current(void);          /* A7 brut, réf. 1,5 V */
uint16_t adc_mux(uint8_t channel);   /* 0..4095 brut */
bool adc_mux_new(uint8_t channel, uint16_t *raw); /* la même, et vrai si cette conversion n'a pas encore été rendue */
uint16_t battery_centivolts(void);   /* tension batterie en 10 mV : lissée et étalonnée (battery.h) */
void battery_calibrate(uint16_t gain); /* coefficient d'étalonnage ; 0 : celui d'usine. Avec BATTERY_FILTER seulement */
uint16_t battery_gain_for(int16_t centivolts); /* coefficient qui fait lire cette tension à la mesure du moment */

int16_t encoder_take(uint8_t index); /* crans depuis le dernier appel */

void buzzer_tone(uint16_t hertz, uint16_t duration_ms);
void buzzer_pulse(uint16_t hertz, uint16_t duration_ms, uint16_t width_us); /* volume réduit */
void buzzer_melody(const uint16_t *notes, uint8_t count); /* couples (période en pas de 125 ns, ms) */
void led_set(bool on);

bool power_switch_on(void);
void power_shutdown(void);           /* ne revient pas */
/* État des oscillateurs après board_init : CLOCK_CRYSTAL si le quartz de 8 MHz est en service, CLOCK_FAULT si un
 * défaut d'oscillateur reste levé (MSP430F2618 : MCLK est alors tenue sur l'oscillateur interne, réglé à 8 MHz),
 * CLOCK_FAST si le processeur est sur l'oscillateur interne à CPU_MHZ, le quartz sur les périphériques */
#define CLOCK_CRYSTAL 0x01U
#define CLOCK_FAULT   0x02U
#define CLOCK_FAST    0x04U
uint8_t clock_state(void);

/* --- lcd.c ---
 * Écran d'origine (ST7565, 132x64) ou Sharp LS027B7DH01 (make LCD=ls027, ls027.h, 400x240) : même interface. */
#define LCD_COLS 22U
#define LCD_ROWS 8U
void lcd_init(uint8_t contrast);
void lcd_contrast(uint8_t contrast); /* sans effet sur le LS027B7DH01 */
void lcd_off(void);
void lcd_puts(uint8_t row, uint8_t col, const char *text);
void lcd_put_u16(uint8_t row, uint8_t col, uint16_t value, uint8_t digits);
void lcd_put_s16(uint8_t row, uint8_t col, int16_t value, uint8_t digits);
void lcd_task(void);                 /* envoie au plus une ligne de texte modifiée */
void lcd_send_page(uint8_t step, const uint8_t *buffer); /* une tranche de l'image : GFX_BUFFER de gfx.h */
/* Le LS027B7DH01 n'envoie une bande que si elle a changé, au tour suivant : tant que lcd_busy(), `buffer` doit rester
 * intact et lcd_step() l'envoie. Avec l'écran d'origine, la page part d'un coup et lcd_busy() est toujours faux. */
bool lcd_busy(void);
void lcd_step(void);

/* --- uart_hf.c --- */
void hf_uart_init(void);
void hf_uart_line(bool on);          /* ligne d'émission tenue au repos haut, ou rendue au port */
bool hf_uart_busy(void);
void hf_uart_send(const uint8_t *data, uint8_t length);
bool hf_uart_read(uint8_t *byte);
uint16_t hf_uart_overruns(void);

#endif
