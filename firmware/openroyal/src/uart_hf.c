/*
 * OpenRoyal - liaison série vers le module HF (P3.6 émission, P3.7 réception), pour CRSF.
 *
 * HF_WIRES=2 (défaut sur le MSP430F2618) : un fil par sens, comme les câble la baie de la radio et comme l'attend un
 * récepteur ExpressLRS programmé en émetteur. La ligne d'émission est tenue au repos haut tant que la HF est en
 * service (hf_uart_line), et la réception reste ouverte pendant l'émission.
 * HF_WIRES=1 (défaut sur le MSP430F149) : alternat sur un fil, émission et réception réunies côté module. Entre deux
 * trames, la broche d'émission est rendue au port (entrée) pour laisser le module répondre.
 *
 * MSP430F149 : USART1. MSP430F2618 : USCI_A1, dont les interruptions partagent leurs vecteurs avec l'USCI_B1.
 */
#include "board.h"
#include "trace.h"

#ifndef HF_BAUD
#define HF_BAUD 115200UL /* 400000 est aussi reconnu par un émetteur ExpressLRS */
#endif
#ifndef HF_WIRES
#define HF_WIRES (MCU_F2618 ? 2 : 1)
#endif

#define HF_DIVIDER (F_SMCLK_HZ / HF_BAUD)
/* Modulation de l'USCI : partie fractionnaire du diviseur, en huitièmes, arrondie */
#define HF_MODULATION ((uint8_t)(((F_SMCLK_HZ % HF_BAUD) * 8UL + HF_BAUD / 2UL) / HF_BAUD))
#if HF_DIVIDER < 3 || HF_DIVIDER > 65535
#error "HF_BAUD hors de ce que la liaison sait faire à 8 MHz"
#endif

/* Tampon de réception, vidé à la cadence d'émission (20 ms à 50 Hz, soit 230 octets au plus à 115 200 bauds).
 * Un module qui répond au dialogue de réglages envoie d'un trait un morceau de paramètre (64 octets), ses
 * statistiques de liaison et la télémétrie du modèle : 64 octets n'y suffisent plus. Le MSP430F149, qui n'a pas ce
 * dialogue ni cette RAM, garde 64. Puissance de 2, 256 au plus (indices sur un octet). */
#define RX_BUFFER_SIZE (MCU_F2618 ? 256U : 64U)

static const uint8_t *volatile tx_data;
static volatile uint8_t tx_remaining;
static volatile uint8_t rx_buffer[RX_BUFFER_SIZE];
static volatile uint8_t rx_head;
static uint8_t rx_tail;
static volatile uint16_t rx_overruns;

static void store_received(const uint8_t byte)
{
	const uint8_t next = (uint8_t)((rx_head + 1U) & (RX_BUFFER_SIZE - 1U));
	if (next == rx_tail) {
		++rx_overruns;
		return;
	}
	rx_buffer[rx_head] = byte;
	rx_head = next;
}

/*
 * La ligne d'émission de la baie HF est commune à deux broches du microcontrôleur : P3.6 (émission série) et P2.3
 * (PPM, pour les modules sans liaison série). Relevé sur la radio le 24/12/2026 : P2.3 en entrée suit P3.6 ; les
 * deux en sortie à des niveaux opposés, la puce se réinitialise par sa broche de reset (4 octets d'une trame
 * suffisaient) ; aucune des deux ne tenant la ligne, HF coupée, elle se réinitialise aussi, en boucle.
 * Une seule des deux tient donc la ligne à la fois, et le passage se fait sans instant où elle est libre ni
 * instant où elles s'opposent : les deux sont à l'état haut pendant le recouvrement.
 */
static void hf_line_handover(const bool on)
{
	if (on) {
#if HF_WIRES == 2
		P3SEL |= P3_HF_TXD; /* ligne tenue par la liaison série, au repos haut */
#endif
		P2DIR &= ~P2_HF_PPM; /* puis P2.3 la lâche */
	} else {
		P2OUT |= P2_HF_PPM;
		P2DIR |= P2_HF_PPM; /* P2.3 reprend la ligne, à l'état haut */
#if HF_WIRES == 2
		P3SEL &= ~P3_HF_TXD; /* puis P3.6 est rendue au port, en entrée */
#endif
	}
}

#if MCU_F2618
/* ------------------------------------------------------------------ USCI_A1 */

static volatile bool tx_running; /* une trame est en cours : son dernier octet n'a pas encore quitté le tampon */

void hf_uart_init(void)
{
	UCA1CTL1 = UCSWRST | UCSSEL_2; /* SMCLK */
	UCA1CTL0 = 0;                  /* 8 bits, sans parité, 1 stop */
	UCA1BR0 = (uint8_t)HF_DIVIDER;
	UCA1BR1 = (uint8_t)(HF_DIVIDER >> 8);
	UCA1MCTL = (uint8_t)((HF_MODULATION & 7U) << 1);
	UCA1CTL1 = UCSSEL_2;
	tx_running = false;
	P3SEL |= P3_HF_RXD;
	UC1IE |= UCA1RXIE;
}

void hf_uart_line(const bool on)
{
	hf_line_handover(on);
}

bool hf_uart_busy(void)
{
	return tx_running;
}

/* `data` doit rester valide jusqu'à la fin de l'émission */
void hf_uart_send(const uint8_t *const data, const uint8_t length)
{
	if (!length || tx_running)
		return;
	tx_data = data;
	tx_remaining = length;
	tx_running = true;
#if HF_WIRES == 1
	UC1IE &= ~UCA1RXIE; /* on ne s'écoute pas parler */
	P3SEL |= P3_HF_TXD; /* prise de la ligne */
#endif
	UC1IE |= UCA1TXIE; /* le tampon d'émission est libre : l'interruption part aussitôt et envoie le premier octet */
}

__attribute__((interrupt(USCIAB1TX_VECTOR))) static void usci1_tx_isr(void)
{
	trace_isr(TRACE_ISR_TX);
	if (tx_remaining) {
		UCA1TXBUF = *tx_data++;
		--tx_remaining;
		trace_tx();
		trace_isr(0);
		return;
	}
	/* Le dernier octet a quitté le tampon */
	UC1IE &= ~UCA1TXIE;
#if HF_WIRES == 1
	while (UCA1STAT & UCBUSY) /* fin du bit de stop, puis la ligne est rendue */
		continue;
	P3SEL &= ~P3_HF_TXD;
	(void)UCA1RXBUF; /* purge de l'écho éventuel */
	UC1IE |= UCA1RXIE;
#endif
	tx_running = false;
	trace_isr(0);
}

__attribute__((interrupt(USCIAB1RX_VECTOR))) static void usci1_rx_isr(void)
{
	trace_isr(TRACE_ISR_RX);
	if (UCA1STAT & UCOE)
		++rx_overruns;
	const uint8_t byte = UCA1RXBUF; /* la lecture efface aussi les indicateurs d'erreur */
	store_received(byte);
	trace_rx(byte);
	trace_isr(0);
}

#else
/* ------------------------------------------------------------------ USART1 */

void hf_uart_init(void)
{
	U1CTL = SWRST;
	U1CTL = CHAR | SWRST; /* 8N1 */
	U1TCTL = SSEL1;       /* SMCLK */
	U1BR0 = (uint8_t)HF_DIVIDER;
	U1BR1 = (uint8_t)(HF_DIVIDER >> 8);
	U1MCTL = 0;
	ME2 |= UTXE1 | URXE1;
	U1CTL &= ~SWRST;
	P3SEL |= P3_HF_RXD; /* TXD reste en entrée tant qu'on n'émet pas */
	IE2 |= URXIE1;
}

void hf_uart_line(const bool on)
{
	hf_line_handover(on);
}

bool hf_uart_busy(void)
{
	return tx_remaining != 0U || !(U1TCTL & TXEPT);
}

/* `data` doit rester valide jusqu'à la fin de l'émission */
void hf_uart_send(const uint8_t *const data, const uint8_t length)
{
	if (!length || hf_uart_busy())
		return;
	tx_data = data + 1;
	tx_remaining = (uint8_t)(length - 1U);
#if HF_WIRES == 1
	IE2 &= ~URXIE1;     /* on ne s'écoute pas parler */
	P3SEL |= P3_HF_TXD; /* prise de la ligne */
#endif
	U1TXBUF = data[0];
	IE2 |= UTXIE1;
}

__attribute__((interrupt(USART1TX_VECTOR))) static void usart1_tx_isr(void)
{
	if (tx_remaining) {
		U1TXBUF = *tx_data++;
		--tx_remaining;
		return;
	}
	IE2 &= ~UTXIE1;
#if HF_WIRES == 1
	/* Dernier octet en cours de sortie : on attend la fin du bit de stop puis on rend la ligne */
	while (!(U1TCTL & TXEPT))
		continue;
	P3SEL &= ~P3_HF_TXD;
	(void)U1RXBUF; /* purge de l'écho éventuel */
	IE2 |= URXIE1;
#endif
}

__attribute__((interrupt(USART1RX_VECTOR))) static void usart1_rx_isr(void)
{
	if (U1RCTL & OE)
		++rx_overruns;
	store_received(U1RXBUF); /* la lecture efface aussi les indicateurs d'erreur */
}

#endif

bool hf_uart_read(uint8_t *const byte)
{
	if (rx_tail == rx_head)
		return false;
	*byte = rx_buffer[rx_tail];
	rx_tail = (uint8_t)((rx_tail + 1U) & (RX_BUFFER_SIZE - 1U));
	return true;
}

uint16_t hf_uart_overruns(void)
{
	return rx_overruns;
}
