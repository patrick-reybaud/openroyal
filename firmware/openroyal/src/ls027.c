/*
 * OpenRoyal - écran Sharp LS027B7DH01 sur l'adaptateur de hardware/ecran_ls027b7dh01 : voir ls027.h.
 *
 * Raccordement, par la nappe 7 conducteurs de l'écran d'origine :
 *   P3.3 SCL -> SCLK    P3.1 SI -> SI    P3.2 CS -> SCS (actif à l'état haut)
 *   P3.0 A0  -> DISP (haut = affichage en marche)
 *   P4.7 RES -> validation de la pompe de charge 5 V de l'écran
 * EXTMODE est à la masse : l'inversion COM est commandée par le bit M1 de chaque commande.
 *
 * SPI : horloge au repos à 0, donnée lue par l'écran sur le front montant. L'écran attend M0 puis le bit de poids
 * faible de l'adresse en premier, et les points de gauche à droite.
 *
 * Fréquence : SMCLK (8 MHz) / LCD_SPI_DIV. La spécification donne 1 MHz en valeur type et 2 MHz au plus, avec un
 * état haut et un état bas de 200 ns au moins. Les signaux passent par 1 kΩ en série sur l'adaptateur, ce qui
 * arrondit les fronts de quelques dizaines de ns : le diviseur 6 (1,33 MHz, états de 375 ns) garde une marge large ;
 * le diviseur 4 (2 MHz, états de 250 ns) est la limite de la spécification, à n'utiliser qu'après essai sur la radio.
 *
 * Deux façons d'envoyer une bande :
 *
 *   par le programme (MSP430F149, ou LCD_DMA=0) : ls027_send note la bande, ls027_step l'envoie octet par octet au
 *   tour de boucle suivant, 2 ms pendant lesquelles rien d'autre ne tourne. Le poids fort part en premier : M0 est le
 *   bit 7 de la commande et l'adresse est envoyée bits retournés.
 *
 *   par le contrôleur DMA (MSP430F2618) : le tampon de hd.h est déjà rangé comme la trame de l'écran ; ls027_send y
 *   pose la commande, les adresses et le remplissage, écrit le premier octet, et le DMA fournit les suivants à
 *   l'USCI_B0 chaque fois qu'elle en demande un. Le processeur ne perd que deux cycles par octet et dessine la bande
 *   suivante pendant ce temps. Image tournée d'un demi-tour (LCD_ROTATE=1) : le DMA lit le tampon à reculons et
 *   l'USCI envoie le poids faible en premier, ce qui retourne lignes et points sans un calcul de plus.
 */
#include "board.h"
#include "hd.h"
#include "ls027.h"

#ifndef LCD_ROTATE
#define LCD_ROTATE 0 /* 1 : image tournée d'un demi-tour, si l'écran s'avère monté tête en bas */
#endif

#ifndef LCD_SPI_DIV
#define LCD_SPI_DIV 6
#endif
#if LCD_SPI_DIV < 4 || LCD_SPI_DIV > 16
#error "LCD_SPI_DIV : de 4 (2 MHz) à 16 (500 kHz)"
#endif

/* Empreintes des bandes (ls027_band) : 1 par défaut. À 0, il ne reste que ls027_send, pour un appelant qui sait
 * lui-même ce qui a changé (firmware complet, app/screen.c) ; le tableau des empreintes n'occupe alors pas la RAM. */
#ifndef LS027_BAND_HASH
#define LS027_BAND_HASH 1
#endif

/* Envoi par le DMA : quand les tampons de dessin sont rangés comme la trame de l'écran */
#define LS027_DMA HD_TRAME

/* Poids faible en premier sur la ligne : seulement avec le DMA et l'image tournée (voir plus haut) */
#define LSB_FIRST (LS027_DMA && LCD_ROTATE)

#if LSB_FIRST
#define MODE_WRITE 0x01U /* M0 : écriture de lignes */
#define MODE_VCOM  0x02U /* M1 : polarité COM */
#define MODE_CLEAR 0x04U /* M2 : effacement de toute la mémoire */
#else
#define MODE_WRITE 0x80U
#define MODE_VCOM  0x40U
#define MODE_CLEAR 0x20U
#endif

/* Polarité COM inversée toutes les 500 ms : 1 Hz, pour 0,5 à 10 Hz admis. La commande envoyée à chaque inversion
 * tient aussi lieu de trame périodique (1 Hz au moins) quand l'image ne change pas. */
#define COM_HALF_PERIOD_MS 500U

#define POWER_UP_MS 20U /* montée du 5 V de la pompe de charge */
#define FRAME_MS    50U /* « 1 V » de la séquence d'alimentation : une durée de trame, 49,993 ms au moins */

/* Le chien de garde du firmware complet (WATCHDOG=1) expire en 4,1 ms */
#if defined(WATCHDOG) && WATCHDOG
#define KICK() (WDTCTL = WDTPW | WDTCNTCL)
#else
#define KICK() ((void)0)
#endif

/* ------------------------------------------------------------------ liaison SPI : USART0 ou USCI_B0 */

#if MCU_F2618

static void spi_init(void)
{
	UCB0CTL1 = UCSWRST | UCSSEL_2; /* SMCLK */
	/* Maître, 3 fils, 8 bits ; donnée posée un demi-cycle avant le front montant, où l'écran la lit */
	UCB0CTL0 = UCCKPH | (LSB_FIRST ? 0 : UCMSB) | UCMST | UCSYNC;
	UCB0BR0 = LCD_SPI_DIV;
	UCB0BR1 = 0;
	UCB0CTL1 = UCSSEL_2;
}

static void spi_write(const uint8_t value)
{
	while (!(IFG2 & UCB0TXIFG))
		continue;
	UCB0TXBUF = value;
}

/* Attend que le dernier octet écrit soit entièrement sorti : passé du tampon au registre à décalage, puis décalé */
static void spi_drain(void)
{
	while (!(IFG2 & UCB0TXIFG))
		continue;
	while (UCB0STAT & UCBUSY)
		continue;
}

#else

static void spi_init(void)
{
	U0CTL = SWRST;
	U0CTL = CHAR | SYNC | MM | SWRST; /* SPI maître 3 fils, 8 bits */
	U0TCTL = CKPH | SSEL1 | STC;      /* SMCLK ; donnée posée un demi-cycle avant le front montant */
	U0BR0 = LCD_SPI_DIV;
	U0BR1 = 0;
	U0MCTL = 0;
	ME1 |= USPIE0;
	U0CTL &= ~SWRST;
}

static void spi_write(const uint8_t value)
{
	while (!(IFG1 & UTXIFG0))
		continue;
	U0TXBUF = value;
}

static void spi_drain(void)
{
	while (!(U0TCTL & TXEPT))
		continue;
}

#endif

#if LS027_BAND_HASH
static uint16_t band_hash[HD_BANDS]; /* empreinte de la bande que l'écran montre ; 0 : inconnue, à envoyer */
static uint8_t refresh_band;         /* prochaine bande renvoyée d'office */
#endif
#if LS027_DMA
static bool sending;                 /* une trame est partie par le DMA, SCS encore à l'état haut */
#else
static const uint8_t *pending;       /* bande en attente d'envoi, NULL s'il n'y en a pas */
static uint8_t pending_line;         /* numéro de sa première ligne, 1..235 */
#endif
static uint8_t vcom;                 /* 0 ou MODE_VCOM */
static uint16_t com_timer;

static void scs_begin(void)
{
	P3OUT |= P3_LCD_CS;
	__delay_cycles(4U * CPU_MHZ); /* 4 µs. tsSCS : 3 µs au moins */
}

static void scs_end(void)
{
	spi_drain();
	__delay_cycles(2U * CPU_MHZ); /* 2 µs. thSCS : 1 µs au moins */
	P3OUT &= ~P3_LCD_CS;
	__delay_cycles(2U * CPU_MHZ); /* 2 µs. twSCSL : 1 µs au moins */
}

/* Commande sans donnée : maintien de l'image (mode = 0) ou effacement (MODE_CLEAR) */
static void command(const uint8_t mode)
{
	scs_begin();
	spi_write(mode | vcom);
	spi_write(0);
	scs_end();
}

static void delay_ms(uint8_t milliseconds)
{
	while (milliseconds--) {
		__delay_cycles(F_CPU_HZ / 1000UL);
		KICK();
	}
}

#if LS027_DMA
/* Fin de la trame en cours, s'il y en a une : attendue sans rendre la main (10 ms au plus) */
static void finish(void)
{
	while (ls027_busy())
		continue;
}
#endif

void ls027_start(void)
{
#if LS027_DMA
	DMA0CTL = 0; /* un reset par le chien de garde ne remet pas le DMA à zéro : rien ne doit rester en route */
	sending = false;
#else
	pending = 0;
#endif
	spi_init();

	/* Séquence de mise sous tension (spécification § 6-2) : 5 V, effacement de la mémoire, puis DISP */
	P3OUT &= ~(P3_LCD_A0 | P3_LCD_CS);
	P4OUT |= P4_LCD_RES;
	delay_ms(POWER_UP_MS);
	vcom = 0;
#if LS027_BAND_HASH
	refresh_band = 0;
	for (uint8_t band = 0; band < HD_BANDS; ++band)
		band_hash[band] = 0;
#endif
	command(MODE_CLEAR);
	delay_ms(FRAME_MS);
	P3OUT |= P3_LCD_A0;
	delay_ms(1U); /* DISP monte à travers 1 kΩ et 0,1 µF, puis 30 µs avant la première inversion COM */
	com_timer = tick_ms();
}

void ls027_off(void)
{
	if (!(P4OUT & P4_LCD_RES))
		return; /* déjà éteint */
#if LS027_DMA
	finish();
#else
	pending = 0;
#endif
	command(MODE_CLEAR);
	delay_ms(FRAME_MS);
	P3OUT &= ~P3_LCD_A0;
	delay_ms(FRAME_MS);
	P4OUT &= ~P4_LCD_RES;
}

/* Inversion COM, à cadence régulière. Avec les empreintes, deux bandes sont aussi renvoyées d'office à chaque
 * inversion, à tour de rôle : une bande qui aurait changé sans que son empreinte change, ou une ligne altérée par un
 * parasite, sont ainsi corrigées en 10 s au plus (2 s avec les bandes de 30 lignes). */
static void com_service(void)
{
#if LS027_DMA
	if (sending)
		return; /* la ligne est prise : l'inversion attend la fin de la trame, quelques millisecondes */
#endif
	const uint16_t now = tick_ms();
	if ((uint16_t)(now - com_timer) < COM_HALF_PERIOD_MS)
		return;
	com_timer = now;
	vcom ^= MODE_VCOM;
	command(0);
#if LS027_BAND_HASH
	for (uint8_t count = 2U; count; --count) {
		band_hash[refresh_band] = 0;
		if (++refresh_band >= HD_BANDS)
			refresh_band = 0;
	}
#endif
}

/* L'écran attend le bit de poids faible en premier */
__attribute__((unused)) static uint8_t reversed(uint8_t value)
{
	uint8_t result = 0;
	for (uint8_t count = 8U; count; --count) {
		result = (uint8_t)(result << 1) | (value & 1U);
		value >>= 1;
	}
	return result;
}

#if LS027_DMA
/* ------------------------------------------------------------------ envoi par le DMA
 *
 * Trame de N lignes, la bande entière ou une partie (ls027_send_lines) : la commande, puis pour chaque ligne son
 * adresse, ses 50 octets de points et un octet de remplissage, et un dernier octet de remplissage : 52 N + 2 octets. Dans le tampon de hd.h, les points de la ligne
 * i sont en lines + 52 i et deux octets libres les séparent de ceux de la ligne suivante ; deux autres précèdent la
 * première ligne.
 *
 *   image droite    lines - 2 : commande ; juste avant chaque ligne : son adresse (bits retournés) ; juste après :
 *                   remplissage ; le DMA lit de lines - 1 vers la fin ;
 *   image tournée   tout à l'envers : la commande est le dernier octet du tampon, l'adresse de chaque ligne la suit,
 *                   le remplissage la précède ; le DMA lit vers le début.
 * Le premier octet (la commande) est écrit par le programme : le DMA ne part que sur un front de la demande
 * d'émission, et l'USCI au repos la tient déjà levée.
 */

#if !LCD_ROTATE
/* Adresse de la ligne suivante, bits retournés : 1 est ajouté par le poids fort et la retenue descend vers le poids
 * faible. Deux tours de boucle en moyenne, contre huit décalages pour retourner chaque adresse : la préparation
 * d'une trame de 30 lignes, pendant laquelle la liaison ne fait rien, passe de 0,54 à 0,1 ms. */
static uint8_t reversed_next(uint8_t value)
{
	uint8_t bit = 0x80U;
	while (value & bit) {
		value ^= bit;
		bit >>= 1;
	}
	return value | bit;
}
#endif

/* Les lignes `first` à `first + count - 1` de la bande : la trame commence à l'adresse de la première et s'arrête
 * après la dernière, le reste du tampon n'est pas lu. Durée d'une trame : 52 `count` + 2 octets. */
void ls027_send_lines(const uint8_t band, const uint8_t *const lines, const uint8_t first, const uint8_t count)
{
	if (band >= HD_BANDS || !count || first >= HD_BAND_LINES || count > HD_BAND_LINES - first)
		return;
	finish(); /* l'appelant attend normalement que la ligne soit libre (ls027_busy) */
	com_service();
	/* Octet qui précède les points de la ligne en cours */
	uint8_t *gap = (uint8_t *)(uintptr_t)lines + (uint16_t)(first * HD_LINE_PITCH) - 1;
	uint8_t number = (uint8_t)(band * HD_BAND_LINES + first + 1U);
#if LCD_ROTATE
	gap[-1] = 0; /* dernier octet de la trame */
	for (uint8_t left = count; left; --left, ++number, gap += HD_LINE_PITCH) {
		gap[0] = 0;
		gap[HD_LINE_BYTES + 1U] = (uint8_t)(LS027_HEIGHT + 1U - number); /* la ligne n devient la ligne 241 - n */
	}
	const uint8_t *const next = gap - 1; /* après la commande : l'adresse de la dernière ligne du tampon */
#else
	const uint8_t *const next = gap; /* après la commande : l'adresse de la première ligne */
	uint8_t address = reversed(number);
	for (uint8_t left = count; left; --left, gap += HD_LINE_PITCH) {
		gap[0] = address;
		gap[HD_LINE_BYTES + 1U] = 0;
		address = reversed_next(address);
	}
	gap[0] = 0; /* dernier octet de la trame */
#endif
	DMACTL0 = (DMACTL0 & ~DMA0TSEL_15) | DMA0TSEL_13; /* un octet à chaque demande d'émission de l'USCI_B0 */
	DMA0SAL = (uint16_t)(uintptr_t)next;               /* les tampons sont en RAM : adresses de 16 bits */
	DMA0DAL = (uint16_t)(uintptr_t)&UCB0TXBUF;
	DMA0SZ = (uint16_t)(count * HD_LINE_PITCH + 1U);   /* tout sauf la commande, écrite plus bas */
	sending = true;
	scs_begin();
	DMA0CTL = DMADT_0 | (LCD_ROTATE ? DMASRCINCR_2 : DMASRCINCR_3) | DMADSTINCR_0 | DMASRCBYTE | DMADSTBYTE | DMAEN;
	UCB0TXBUF = (uint8_t)(MODE_WRITE | vcom); /* la commande : sa sortie du tampon d'émission lance le DMA */
}

void ls027_send(const uint8_t band, const uint8_t *const lines)
{
	ls027_send_lines(band, lines, 0, HD_BAND_LINES);
}

bool ls027_busy(void)
{
	if (!sending)
		return false;
	if (DMA0CTL & DMAEN)
		return true; /* le DMA se désarme de lui-même après le dernier octet */
	scs_end();       /* les deux derniers octets sortent encore : 12 µs au plus */
	sending = false;
	return false;
}

void ls027_step(void)
{
	(void)ls027_busy();
	com_service();
}

#else
/* ------------------------------------------------------------------ envoi par le programme */

void ls027_send(const uint8_t band, const uint8_t *const lines)
{
	com_service();
	if (band >= HD_BANDS)
		return;
	pending = lines;
	pending_line = (uint8_t)(band * HD_BAND_LINES + 1U);
}

bool ls027_busy(void)
{
	return pending != 0;
}

void ls027_step(void)
{
	com_service();
	if (!pending)
		return;
	const uint8_t *bytes = pending;
	uint8_t number = pending_line;
	scs_begin();
	spi_write(MODE_WRITE | vcom);
	for (uint8_t count = HD_BAND_LINES; count; --count, ++number) {
		KICK();
#if LCD_ROTATE
		/* Demi-tour : la ligne n devient la ligne 241 - n, et ses points partent du dernier au premier */
		spi_write(reversed((uint8_t)(LS027_HEIGHT + 1U - number)));
		bytes += HD_LINE_BYTES;
		for (uint8_t index = HD_LINE_BYTES; index; --index)
			spi_write(reversed(*--bytes));
		bytes += HD_LINE_PITCH;
#else
		spi_write(reversed(number));
		for (uint8_t index = HD_LINE_BYTES; index; --index)
			spi_write(*bytes++);
		bytes += HD_LINE_GAP;
#endif
		spi_write(0); /* 8 bits de remplissage après chaque ligne */
	}
	spi_write(0); /* et 8 de plus après la dernière */
	scs_end();
	KICK();
	pending = 0;
}

#endif

#if LS027_BAND_HASH
/*
 * Empreinte d'une bande. Deux octets d'état, des additions et un ou exclusif sur 8 bits : le MSP430 n'a pas de
 * décalage rapide, et un calcul sur 16 bits avec décalages coûterait plus que le dessin de la bande.
 * À octet d'entrée donné, chaque étape est une bijection sur l'état, et deux octets d'entrée différents donnent deux
 * états différents : le changement d'un seul octet de la bande modifie donc toujours l'empreinte.
 */
static uint16_t hash_of(const uint8_t *bytes)
{
	uint8_t first = 0x15U, second = 0x05U;
	for (uint8_t line = HD_BAND_LINES; line; --line, bytes += HD_LINE_GAP)
		for (uint8_t count = HD_LINE_BYTES; count; --count) {
			const uint8_t sum = (uint8_t)(first + *bytes++);
			first = (uint8_t)(second + sum);
			second = sum ^ first;
		}
	const uint16_t hash = (uint16_t)(first * 256U + second);
	return hash ? hash : 1U; /* 0 veut dire « inconnue » */
}

void ls027_band(const uint8_t band, const uint8_t *const lines)
{
	com_service();
	if (band >= HD_BANDS)
		return;
	KICK();
	const uint16_t hash = hash_of(lines);
	KICK();
	if (band_hash[band] == hash)
		return; /* l'écran montre déjà cette bande */
	band_hash[band] = hash;
	ls027_send(band, lines);
}
#endif
