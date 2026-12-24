/*
 * OpenRoyal - liaison SPI de l'écran d'origine (contrôleur ST7565), en écriture seule à 500 kHz : USART0 sur le
 * MSP430F149, USCI_B0 sur le MSP430F2618. Mêmes signaux dans les deux cas : horloge au repos à 0, donnée posée sur le
 * front montant, poids fort en premier, comme le firmware d'origine.
 */
#ifndef ST7565_SPI_H
#define ST7565_SPI_H

#include "board.h"

#if MCU_F2618

static inline void st7565_spi_init(void)
{
	UCB0CTL1 = UCSWRST | UCSSEL_2;      /* SMCLK */
	UCB0CTL0 = UCMSB | UCMST | UCSYNC;  /* maître, 3 fils, 8 bits */
	UCB0BR0 = 16U;                      /* 8 MHz / 16 */
	UCB0BR1 = 0;
	UCB0CTL1 = UCSSEL_2;
}

static inline void st7565_spi_write(const uint8_t value)
{
	while (!(IFG2 & UCB0TXIFG))
		continue;
	UCB0TXBUF = value;
}

/* Attend que le dernier octet écrit soit entièrement sorti */
static inline void st7565_spi_flush(void)
{
	while (!(IFG2 & UCB0TXIFG))
		continue;
	while (UCB0STAT & UCBUSY)
		continue;
}

#else

static inline void st7565_spi_init(void)
{
	U0CTL = SWRST;
	U0CTL = CHAR | SYNC | MM | SWRST; /* SPI maître 3 fils, 8 bits */
	U0TCTL = SSEL1 | STC;             /* SMCLK */
	U0BR0 = 16U;                      /* 8 MHz / 16 */
	U0BR1 = 0;
	U0MCTL = 0;
	ME1 |= USPIE0;
	U0CTL &= ~SWRST;
}

static inline void st7565_spi_write(const uint8_t value)
{
	while (!(IFG1 & UTXIFG0))
		continue;
	U0TXBUF = value;
}

static inline void st7565_spi_flush(void)
{
	while (!(U0TCTL & TXEPT))
		continue;
}

#endif

#endif
