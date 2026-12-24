/*
 * OpenRoyal - ce que le firmware complet attend du matériel. Réalisé par ../src/hal.c, ../src/uart_hf.c et target.c
 * sur la radio, par sim/sim.c sur PC. Aucune dépendance au MSP430 ici : tout le reste de app/ se compile sur PC.
 */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stdint.h>
#include "../src/mcu.h"

/* --- ../src/hal.c (mêmes signatures que ../src/board.h) --- */
uint16_t tick_ms(void);
uint16_t adc_input(uint8_t index);  /* 0..4095 : H1, V1, H2, V2, curseur E, curseur F, voie 9 */
uint16_t adc_mux(uint8_t channel);  /* 0..4095 brut */
/* Dernière conversion de cette voie du multiplexeur dans *raw ; vrai si elle n'a pas encore été rendue par cette
 * fonction. Une voie est convertie toutes les 16 ms : un anti-rebond doit comparer des conversions, pas des lectures. */
bool adc_mux_new(uint8_t channel, uint16_t *raw);
/* Tension de l'accu en centièmes de volt : lissée et étalonnée (../src/battery.h). Avec BATTERY_FILTER seulement :
 * battery_calibrate donne le coefficient d'étalonnage (0 : celui d'usine), battery_gain_for rend celui qui fait lire
 * la tension donnée à la mesure du moment. */
uint16_t battery_centivolts(void);
void battery_calibrate(uint16_t gain);
uint16_t battery_gain_for(int16_t centivolts);
int16_t encoder_take(uint8_t index);
void buzzer_tone(uint16_t hertz, uint16_t duration_ms);
void buzzer_pulse(uint16_t hertz, uint16_t duration_ms, uint16_t width_us); /* volume réduit : impulsions étroites */
void buzzer_melody(const uint16_t *notes, uint8_t count); /* couples (BUZZER_NOTE(hertz) ou 0 = silence, ms) */
#define BUZZER_NOTE(hertz) ((uint16_t)(8000000UL / (hertz))) /* période d'une note en pas du Timer B (8 MHz) */
void led_set(bool on);
bool power_switch_on(void);
void power_shutdown(void);
/* État des oscillateurs : CLOCK_CRYSTAL si le quartz de 8 MHz est en service, CLOCK_FAULT si un défaut d'oscillateur
 * reste levé, CLOCK_FAST si le processeur tourne plus vite que le quartz, sur l'oscillateur interne (option CPU_MHZ) ;
 * mêmes valeurs que ../src/board.h */
#ifndef CLOCK_CRYSTAL
#define CLOCK_CRYSTAL 0x01U
#define CLOCK_FAULT   0x02U
#define CLOCK_FAST    0x04U
#endif
uint8_t clock_state(void);

/* --- ../src/uart_hf.c --- */
void hf_uart_init(void);
bool hf_uart_busy(void);
void hf_uart_send(const uint8_t *data, uint8_t length);
bool hf_uart_read(uint8_t *byte);
void hf_uart_line(bool on); /* ligne d'émission tenue au repos haut (HF en service) ou rendue au port (HF coupée) */

/* --- target.c ou sim/sim.c --- */
void watchdog_kick(void);      /* sans effet si le firmware est compilé sans chien de garde */
void hf_enable(bool on);
void lcd_start(uint8_t contrast);
void lcd_contrast(uint8_t contrast);  /* sans effet sur l'écran Sharp LS027B7DH01 */
/* Une tranche de l'image, telle que draw.h la rend : page de 132 octets, ou bande de l'écran Sharp.
 * Écran d'origine : la page part d'un coup, lcd_busy() est toujours faux.
 * Écran Sharp, envoi par le programme (MSP430F149) : la bande part au tour suivant, par lcd_step() ; tant que
 * lcd_busy(), `buffer` doit rester intact.
 * Écran Sharp, envoi par le DMA (MSP430F2618) : à n'appeler que si lcd_busy() est faux ; la bande part aussitôt, sans
 * le processeur, et `buffer` doit rester intact tant que lcd_busy() : l'appelant dessine la suite dans l'autre tampon
 * (draw_flip). lcd_step() entretient l'écran (inversion COM). */
void lcd_send_page(uint8_t step, const uint8_t *buffer);
/* Envoi par le DMA seulement : `count` lignes de la bande à partir de sa ligne `first`, le reste du tampon n'est pas
 * lu. Mêmes règles que lcd_send_page ; la durée de l'envoi suit le nombre de lignes. */
void lcd_send_lines(uint8_t step, const uint8_t *buffer, uint8_t first, uint8_t count);
bool lcd_busy(void);
void lcd_step(void);
void lcd_off(void);

#define FLASH_SEGMENT_SIZE 512U

#if MCU_F2618
/* Partage de la flash du MSP430F2618 : ../src/flashmap.h. Réglages et modèles occupent la fin de la flash, par
 * segments de 512 octets ; il en faut au moins 2 + STORE_MODELS + 1 (store.c écrit la nouvelle version d'un
 * enregistrement avant de mettre l'ancienne au rebut). */
#include "../src/flashmap.h"
#define FLASH_SEGMENT_COUNT ((MAP_FLASH_END - MAP_STORE_START) / FLASH_SEGMENT_SIZE) /* 48 : 0x1A000-0x1FFFF */
#else
/* Partage de la flash du MSP430F149 : réglages et modèles de 0x1200 à PROGRAM_START - 1, par segments de 512 octets,
 * puis le programme. PROGRAM_START est la seule définition de cette limite : le Makefile la lit ici pour l'édition
 * de liens et la somme de contrôle, les scripts de flashage aussi. Un segment de moins pour les données, c'est 512
 * octets de plus pour le programme ; il faut au moins 2 + STORE_MODELS + 1 segments. */
#define PROGRAM_START 0x3E00U
#define FLASH_SEGMENT_COUNT ((PROGRAM_START - 0x1200U) / FLASH_SEGMENT_SIZE) /* 22 : 0x1200-0x3DFF */
/* Programme en flash, de PROGRAM_START à 0xFFDD, suivi des 2 octets de sa somme de contrôle */
#define PROGRAM_SIZE (0xFFDEU - PROGRAM_START)
#endif

/* Somme de contrôle du programme (CRC-16 de store.c), rangée dans l'image à la compilation par ../tools/add_crc.py
 * et refaite par l'autotest de mise en marche (boot.c). Le programme est lu par morceaux, dans l'ordre : un seul sur
 * le MSP430F149, quatre sur le MSP430F2618 (partie basse, partie haute, vecteurs, descripteur). program_parts rend
 * leur nombre, 0 si le programme n'est pas décrit comme il devrait. */
#define PROGRAM_PARTS_MAX 4U
typedef struct program_part {
	const uint8_t *bytes;
	uint16_t length;
} program_part_s;
uint8_t program_parts(program_part_s parts[PROGRAM_PARTS_MAX]);
uint16_t program_checksum(void);

const uint8_t *flash_segment(uint8_t segment);            /* lecture directe */
void flash_erase(uint8_t segment);
void flash_write(uint8_t segment, uint16_t offset, const uint8_t *data, uint16_t length);

#endif
