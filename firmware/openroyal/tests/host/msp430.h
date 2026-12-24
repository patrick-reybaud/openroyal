/*
 * OpenRoyal - faux <msp430.h> pour compiler src/ls027.c sur PC (tests/test_ls027_driver.c).
 * Les registres sont des variables ; un octet écrit dans U0TXBUF et chaque temporisation passent par le test,
 * qui y relève l'état des broches. Seuls les registres et bits dont le pilote se sert sont définis.
 */
#ifndef HOST_MSP430_H
#define HOST_MSP430_H

#include <stdint.h>

#define BIT0 0x01U
#define BIT1 0x02U
#define BIT2 0x04U
#define BIT3 0x08U
#define BIT4 0x10U
#define BIT5 0x20U
#define BIT6 0x40U
#define BIT7 0x80U

/* U0CTL */
#define SWRST 0x01U
#define MM    0x02U
#define SYNC  0x04U
#define CHAR  0x10U
/* U0TCTL */
#define TXEPT 0x01U
#define STC   0x02U
#define SSEL1 0x20U
#define CKPL  0x40U
#define CKPH  0x80U
/* ME1, IFG1 */
#define USPIE0  0x40U
#define UTXIFG0 0x80U

extern uint8_t U0CTL, U0BR0, U0BR1, U0MCTL, ME1, IFG1, P3OUT, P4OUT;

uint8_t *host_u0tctl(void);            /* U0TCTL : le matériel y tient TXEPT à 1 quand l'émetteur est vide */
#define U0TCTL (*host_u0tctl())

uint8_t *host_spi_byte(void);          /* emplacement de l'octet envoyé */
void host_delay(unsigned long cycles); /* temporisation, en cycles de 125 ns */
#define U0TXBUF (*host_spi_byte())
#define __delay_cycles(cycles) host_delay(cycles)

#endif
