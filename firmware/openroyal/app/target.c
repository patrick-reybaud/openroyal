/*
 * OpenRoyal - matériel propre au firmware complet : écran, flash de la zone de données, HF.
 * Le reste du matériel est dans ../src/hal.c et ../src/uart_hf.c.
 */
#include <msp430.h>
#include "platform.h"
#include "../src/board.h"
#include "../src/hd.h"
#include "../src/ls027.h"
#include "../src/st7565_spi.h"

/* ------------------------------------------------------------------ écran
 * LCD_LS027=1 : Sharp LS027B7DH01 sur son adaptateur, pilote dans ../src/ls027.c (bandes dessinées à sa résolution).
 * LCD_LS027=0 : écran d'origine, contrôleur ST7565 (../src/st7565_spi.h). */

#ifndef LCD_LS027
#define LCD_LS027 0
#endif

#if LCD_LS027

void lcd_start(const uint8_t contrast)
{
	(void)contrast;
	ls027_start();
}

void lcd_contrast(const uint8_t contrast)
{
	(void)contrast; /* pas de réglage de contraste sur cet écran */
}

void lcd_send_page(const uint8_t step, const uint8_t *const buffer)
{
	ls027_send(step, buffer); /* app/screen.c n'envoie que ce qui a changé */
}

#if HD_TRAME
void lcd_send_lines(const uint8_t step, const uint8_t *const buffer, const uint8_t first, const uint8_t count)
{
	ls027_send_lines(step, buffer, first, count);
}
#endif

bool lcd_busy(void)
{
	return ls027_busy();
}

void lcd_step(void)
{
	ls027_step();
}

void lcd_off(void)
{
	ls027_off();
}

#else

#define spi_write st7565_spi_write
#define spi_flush st7565_spi_flush

static void lcd_command(const uint8_t command)
{
	P3OUT &= ~P3_LCD_A0;
	P3OUT |= P3_LCD_CS;
	spi_write(command);
	spi_flush();
	P3OUT &= ~P3_LCD_CS;
}

static void delay_ms(uint16_t milliseconds)
{
	while (milliseconds--)
		__delay_cycles(F_CPU_HZ / 1000UL);
}

void lcd_contrast(const uint8_t contrast)
{
	/* Bornes du firmware d'origine : au-delà de 0x19 l'écran devient entièrement noir */
	lcd_command(0x81U);
	lcd_command(contrast < 0x09U ? 0x09U : contrast > 0x19U ? 0x19U : contrast);
}

void lcd_start(const uint8_t contrast)
{
	st7565_spi_init(); /* SPI maître 3 fils, 500 kHz */

	P4OUT |= P4_LCD_RES;
	delay_ms(50U);
	lcd_command(0xe2U); /* reset logiciel */
	delay_ms(10U);
	lcd_command(0x2cU); /* alimentation interne, par étapes */
	delay_ms(10U);
	lcd_command(0x2eU);
	delay_ms(10U);
	lcd_command(0x2fU);
	delay_ms(10U);
	lcd_command(0x25U); /* rapport de résistances */
	lcd_contrast(contrast);
	lcd_command(0xc8U); /* sens des lignes */
	lcd_command(0xa0U); /* sens des colonnes */
	lcd_command(0xa6U); /* affichage normal */
	lcd_command(0xa2U); /* biais */
	lcd_command(0xa4U); /* points pilotés par la mémoire */
	lcd_command(0x40U); /* première ligne = 0 */
	static const uint8_t blank[132];
	for (uint8_t page = 0; page < 8U; ++page)
		lcd_send_page(page, blank);
	lcd_command(0xafU); /* affichage en marche */
}

void lcd_send_page(const uint8_t page, const uint8_t *const columns)
{
	lcd_command(0xb0U | page);
	lcd_command(0x10U);
	lcd_command(0x00U);
	P3OUT |= P3_LCD_A0;
	P3OUT |= P3_LCD_CS;
	watchdog_kick();
	for (uint8_t column = 0; column < 132U; ++column) {
		spi_write(columns[column]);
		if (column == 66U)
			watchdog_kick();
	}
	spi_flush();
	P3OUT &= ~P3_LCD_CS;
	watchdog_kick();
}

void lcd_off(void)
{
	lcd_command(0xaeU);
	spi_flush();
	P4OUT &= ~P4_LCD_RES;
	P3OUT &= ~(P3_LCD_A0 | P3_LCD_CS);
}

bool lcd_busy(void)
{
	return false;
}

void lcd_step(void)
{
}

#endif

/* ------------------------------------------------------------------ chien de garde (EX-03)
 * Compilé seulement avec WATCHDOG=1. L'horloge du chien de garde est SMCLK : à 8 MHz, la plus longue échéance
 * possible est 32 768 périodes, soit 4,1 ms. Aucun passage sans watchdog_kick() ne doit donc durer davantage :
 * à vérifier sur la radio (menu Setup, Émetteur, Mesures : durées maximales du calcul et de la boucle) avant de
 * l'activer. Il est suspendu pendant un effacement de flash, qui arrête le processeur une quinzaine de ms. */

#ifndef WATCHDOG
#define WATCHDOG 0
#endif

void watchdog_kick(void)
{
#if WATCHDOG
	WDTCTL = WDTPW | WDTCNTCL; /* SMCLK / 32768 */
#endif
}

static void watchdog_hold(void)
{
	WDTCTL = WDTPW | WDTHOLD;
}

/* ------------------------------------------------------------------ HF */

void hf_enable(const bool on)
{
	if (on) {
		hf_uart_line(true); /* ligne série au repos haut avant la mise sous tension du module */
		P2OUT |= P2_HF_EN;
	} else {
		P2OUT &= ~P2_HF_EN;
		hf_uart_line(false); /* module hors tension : il ne doit pas être alimenté par sa ligne série */
	}
}

/* ------------------------------------------------------------------ flash de la zone des réglages et modèles
 * Le code s'exécute depuis la flash : le processeur est suspendu pendant chaque effacement (une quinzaine de
 * millisecondes) et chaque octet écrit. Les interruptions sont coupées le temps de l'opération.
 * MSP430F2618 : la zone est au-dessus de 64 Ko (flashmap.h), atteinte par des pointeurs de 20 bits. */

#if MCU_F2618
#define DATA_BASE   MAP_STORE_START
#define FLASH_CLOCK (FWKEY | FSSEL_2 | 21U) /* SMCLK 8 MHz / 22 = 364 kHz */
#else
#define DATA_BASE   0x1200U
#define FLASH_CLOCK (FWKEY | FSSEL_1 | 19U) /* MCLK 8 MHz / 20 = 400 kHz */
#endif

const uint8_t *flash_segment(const uint8_t segment)
{
#if MCU_F2618
	return (const uint8_t *)(uintptr_t)(DATA_BASE + (uint32_t)segment * FLASH_SEGMENT_SIZE);
#else
	return (const uint8_t *)(DATA_BASE + (uint16_t)segment * FLASH_SEGMENT_SIZE);
#endif
}

static uint16_t flash_begin(void)
{
#if LCD_LS027 && HD_TRAME
	/* Pas d'écriture en flash pendant que le DMA envoie une trame à l'écran : rien dans la notice ne dit que les
	 * deux peuvent se chevaucher. app/screen.c ne lance pas d'envoi pendant un enregistrement ; il ne reste à
	 * attendre ici que la fin d'une trame déjà partie, 10 ms au plus, une fois. */
	while (ls027_busy())
		continue;
#endif
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	FCTL2 = FLASH_CLOCK;
	FCTL3 = FWKEY; /* déverrouillage */
	return state;
}

static void flash_end(const uint16_t state)
{
	FCTL1 = FWKEY;
	FCTL3 = FWKEY | LOCK;
	__bis_SR_register(state);
}

void flash_erase(const uint8_t segment)
{
	if (segment >= FLASH_SEGMENT_COUNT)
		return;
	watchdog_hold();
	const uint16_t state = flash_begin();
	FCTL1 = FWKEY | ERASE;
	*(volatile uint8_t *)(uintptr_t)flash_segment(segment) = 0; /* écriture factice : lance l'effacement du segment */
	flash_end(state);
	watchdog_kick();
}

void flash_write(const uint8_t segment, const uint16_t offset, const uint8_t *data, uint16_t length)
{
	if (segment >= FLASH_SEGMENT_COUNT || offset + length > FLASH_SEGMENT_SIZE)
		return;
	volatile uint8_t *target = (volatile uint8_t *)(uintptr_t)flash_segment(segment) + offset;
	while (length--) {
		/* Octet par octet : les interruptions (tick, réception série) sont servies entre deux écritures */
		const uint16_t state = flash_begin();
		FCTL1 = FWKEY | WRT;
		*target++ = *data++;
		flash_end(state);
	}
}

/* ------------------------------------------------------------------ programme et sa somme de contrôle */

#if MCU_F2618
#define word_at(address) (*(const uint16_t *)(uintptr_t)(address))

/* Étendue donnée par le descripteur que ../tools/add_crc.py range en MAP_APP_INFO (flashmap.h) */
uint8_t program_parts(program_part_s parts[PROGRAM_PARTS_MAX])
{
	const uint16_t low_end = word_at(MAP_APP_INFO + 2U), high_size = word_at(MAP_APP_INFO + 4U);
	if (word_at(MAP_APP_INFO) != MAP_APP_MAGIC || low_end < MAP_APP_LOW_START || low_end > MAP_APP_INFO ||
	    high_size > MAP_STORE_START - MAP_APP_HIGH_START)
		return 0; /* descripteur absent ou incohérent : programme altéré */
	parts[0].bytes = (const uint8_t *)(uintptr_t)MAP_APP_LOW_START;
	parts[0].length = (uint16_t)(low_end - MAP_APP_LOW_START);
	parts[1].bytes = (const uint8_t *)(uintptr_t)MAP_APP_HIGH_START;
	parts[1].length = high_size;
	parts[2].bytes = (const uint8_t *)(uintptr_t)MAP_APP_VECTORS;
	parts[2].length = 64U;
	parts[3].bytes = (const uint8_t *)(uintptr_t)MAP_APP_INFO;
	parts[3].length = 6U;
	return 4U;
}

uint16_t program_checksum(void)
{
	return word_at(MAP_APP_INFO + 6U);
}
#else
uint8_t program_parts(program_part_s parts[PROGRAM_PARTS_MAX])
{
	parts[0].bytes = (const uint8_t *)PROGRAM_START;
	parts[0].length = PROGRAM_SIZE;
	return 1U;
}

uint16_t program_checksum(void)
{
	const uint8_t *const stored = (const uint8_t *)PROGRAM_START + PROGRAM_SIZE;
	return (uint16_t)(stored[0] | stored[1] << 8);
}
#endif
