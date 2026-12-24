/*
 * OpenRoyal - chargeur de démarrage pour le MSP430F2618 (carte Royal evo / ROYALpro).
 *
 * Il occupe la fin de la flash basse (flashmap.h) avec le vecteur de reset, et n'efface jamais ses propres
 * segments. À chaque reset :
 *   - demande laissée en RAM par l'application ou par lui-même : rester ici, ou démarrer l'application ;
 *   - pas d'application : rester ici ;
 *   - interrupteur sur arrêt : démarrer l'application, qui met la radio en veille ;
 *   - cordon PC branché sur la prise multifonction (réception série au repos, donc P3.5 à l'état haut) : rester ici,
 *     30 s au plus si le PC ne demande rien ;
 *   - sinon démarrer l'application.
 * C'est la règle du chargeur Multiplex d'origine (analysis/FIRMWARE_NOTES.md) : cordon branché, on met en marche.
 *
 * Tant qu'il ne reste pas, il ne touche à rien d'autre que le chien de garde : l'application trouve le
 * microcontrôleur dans son état de reset. Quand il reste, il règle l'horloge sur le quartz de 8 MHz et les ports
 * comme le faisait le chargeur d'origine (HF coupée, LED allumée), puis obéit aux demandes de protocol.h.
 * Pas d'interruption ici : les vecteurs appartiennent à l'application (start.S).
 */
#include <msp430.h>
#include <stdbool.h>
#include <stdint.h>
#include "../src/flashmap.h"
#include "protocol.h"

#define CPU_HZ 8000000UL

#define PWR_SWITCH BIT4 /* P1.4 : haut = interrupteur sur marche */
#define HF_EN      BIT0 /* P2.0 : haut = module HF sous tension */
#define VBAT_MEAS  BIT1 /* P2.1 : bas en marche */
#define LED        BIT2 /* P2.2 */
#define DIN_TXD    BIT4 /* P3.4 */
#define DIN_RXD    BIT5 /* P3.5 */
#define HF_TXD     BIT6 /* P3.6 */
#define HF_RXD     BIT7 /* P3.7 */

/* Horloge de la flash : SMCLK / 22 = 364 kHz, au milieu de la plage admise (257 à 476 kHz) */
#define FLASH_CLOCK (FWKEY | FSSEL_2 | 21U)

/* Un tour de la boucle d'attente d'un octet dure 16 cycles, soit 2 µs (mesuré dans le simulateur) */
#define WAIT_100_MS 49000U
#define SILENCE_2_S 20U /* en attentes de 100 ms */
/* Entré dans le chargeur parce que le cordon a paru branché, sans qu'aucune demande valable n'arrive : après ce
 * délai l'application est démarrée. Une broche de détection lue à tort à l'état haut ne bloque donc pas la radio,
 * elle retarde sa mise en marche. Dès la première demande valable, le chargeur reste aussi longtemps qu'on veut. */
#define NOBODY_30_S 300U

#define word_at(address)      (*(const volatile uint16_t *)(uintptr_t)(address))
#define far_byte(address)     (*(volatile uint8_t *)(uintptr_t)(address))

/* Une demande ou une réponse : 4 octets d'en-tête, les données (une adresse et BOOT_DATA_MAX octets au plus), le CRC */
#define FRAME_DATA_MAX (4U + BOOT_DATA_MAX)

/* Rien n'est initialisé avant boot_main : ces tampons ne valent que ce que le code y écrit */
static uint8_t frame[4U + FRAME_DATA_MAX + 2U] __attribute__((section(".noinit")));
#define TO_MODULE_SIZE 2048U /* puissances de 2 */
#define TO_PC_SIZE     1024U
static uint8_t to_module[TO_MODULE_SIZE] __attribute__((section(".noinit")));
static uint8_t to_pc[TO_PC_SIZE] __attribute__((section(".noinit")));
static uint8_t clock_state __attribute__((section(".noinit")));

/* ------------------------------------------------------------------ application */

static bool app_present(void)
{
	return word_at(MAP_APP_INFO) == MAP_APP_MAGIC && word_at(MAP_APP_ENTRY) != 0xffffU;
}

__attribute__((noreturn)) static void run_app(void)
{
	((void (*)(void))(uintptr_t)word_at(MAP_APP_ENTRY))();
	for (;;)
		continue;
}

/* Reset complet (écriture sans mot de passe dans le chien de garde), avec une demande pour le chargeur */
__attribute__((noreturn)) static void restart(const uint16_t request)
{
	*(volatile uint16_t *)MAP_BOOT_REQUEST = request;
	*(volatile uint16_t *)(MAP_BOOT_REQUEST + 2) = (uint16_t)~request;
	WDTCTL = 0;
	for (;;)
		continue;
}

/* ------------------------------------------------------------------ horloge et liaisons série */

/*
 * Horloge : 8 MHz partout.
 *
 * L'oscillateur interne est d'abord mis à son réglage d'usine de 8 MHz, puis le quartz de 8 MHz (XT2) est démarré et
 * pris pour MCLK et SMCLK s'il oscille. Pourquoi les deux : la carte n'a pas de quartz 32 kHz, et le défaut de cet
 * oscillateur absent suffit à retenir MCLK sur l'oscillateur interne (notice de la famille, § 5.2.7). ACLK est donc
 * mis sur l'oscillateur lent interne, ce qui arrête l'oscillateur 32 kHz et devrait lever son défaut ; si ce n'est
 * pas le cas, ou si le quartz ne démarre pas, le processeur tourne quand même à 8 MHz à 1 % près, ce qui suffit à
 * la liaison série. La flash, elle, est cadencée par SMCLK.
 * Rend l'état des oscillateurs pour BOOT_INFO : bit 0 quartz en service, bit 1 défaut d'oscillateur encore levé.
 */
static uint8_t clock_init(void)
{
	uint8_t state = 0;
	if (CALBC1_8MHZ != 0xffU) {
		DCOCTL = 0;
		BCSCTL1 = CALBC1_8MHZ;
		DCOCTL = CALDCO_8MHZ;
	}
	BCSCTL3 = XT2S_2 | LFXT1S_2; /* quartz de 3 à 16 MHz ; ACLK sur l'oscillateur lent interne */
	BCSCTL1 &= ~XT2OFF;
	uint8_t steady = 0; /* contrôles successifs sans défaut du quartz */
	for (uint8_t tries = 250U; tries && steady < 5U; --tries) {
		__delay_cycles(16000U); /* 2 ms */
		steady = BCSCTL3 & XT2OF ? 0 : (uint8_t)(steady + 1U);
	}
	if (steady >= 5U) {
		BCSCTL2 = SELM_2 | SELS; /* MCLK = SMCLK = XT2 */
		state = BOOT_CLOCK_CRYSTAL;
	} else
		BCSCTL1 |= XT2OFF;
	IFG1 &= ~OFIFG;
	__delay_cycles(800U); /* 100 µs : le défaut se relève de lui-même s'il dure */
	if (IFG1 & OFIFG)
		state |= BOOT_CLOCK_FAULT;
	return state;
}

static void uart_pc_init(const uint16_t divider, const uint8_t modulation)
{
	UCA0CTL1 = UCSWRST | UCSSEL_2; /* SMCLK */
	UCA0CTL0 = 0;                  /* 8 bits, sans parité, 1 stop */
	UCA0BR0 = (uint8_t)divider;
	UCA0BR1 = (uint8_t)(divider >> 8);
	UCA0MCTL = modulation;
	UCA0CTL1 = UCSSEL_2;
}

static void uart_module_init(const uint16_t divider, const uint8_t modulation)
{
	UCA1CTL1 = UCSWRST | UCSSEL_2;
	UCA1CTL0 = 0;
	UCA1BR0 = (uint8_t)divider;
	UCA1BR1 = (uint8_t)(divider >> 8);
	UCA1MCTL = modulation;
	UCA1CTL1 = UCSSEL_2;
}

static void put_byte(const uint8_t byte)
{
	while (!(IFG2 & UCA0TXIFG))
		continue;
	UCA0TXBUF = byte;
}

static void wait_sent(void)
{
	while (!(IFG2 & UCA0TXIFG) || (UCA0STAT & UCBUSY))
		continue;
}

/*
 * Octet reçu du PC, ou -1 après `patience` tours d'attente.
 * Interrupteur resté sur arrêt pendant toute une attente de 100 ms : on quitte le chargeur, l'application mettra la
 * radio en veille. Sans application, on reste : il n'y a personne pour le faire, et le chargeur doit rester joignable.
 */
static int16_t get_byte(uint16_t patience)
{
	bool off = patience >= WAIT_100_MS;
	for (; patience; --patience) {
		if (IFG2 & UCA0RXIFG)
			return UCA0RXBUF;
		if (P1IN & PWR_SWITCH)
			off = false;
	}
	if (off && app_present())
		restart(0);
	return -1;
}

static uint16_t crc16(uint16_t crc, const uint8_t byte)
{
	crc ^= (uint16_t)(byte << 8);
	for (uint8_t bit = 8U; bit; --bit)
		crc = crc & 0x8000U ? (uint16_t)((crc << 1) ^ 0x1021U) : (uint16_t)(crc << 1);
	return crc;
}

/* Réponse : l'état, puis `length` octets déjà rangés dans frame + 4 */
static void reply(const uint8_t status, const uint16_t length)
{
	frame[0] = BOOT_SOF_REPLY;
	frame[1] = status;
	frame[2] = (uint8_t)length;
	frame[3] = (uint8_t)(length >> 8);
	uint16_t crc = 0xffffU;
	for (uint16_t index = 1U; index < 4U + length; ++index)
		crc = crc16(crc, frame[index]);
	frame[4U + length] = (uint8_t)crc;
	frame[5U + length] = (uint8_t)(crc >> 8);
	for (uint16_t index = 0; index < 6U + length; ++index)
		put_byte(frame[index]);
}

/* ------------------------------------------------------------------ flash */

static uint32_t long_at(const uint8_t *const bytes)
{
	return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* Ce que le chargeur accepte d'effacer et d'écrire : l'application et les données, jamais lui-même ni la
 * mémoire d'information */
static bool writable(const uint32_t address, const uint32_t length)
{
	const uint32_t end = address + length;
	return (address >= MAP_APP_LOW_START && end <= MAP_BOOT_START) || (address >= MAP_APP_HIGH_START && end <= MAP_FLASH_END);
}

/* Ce qu'il accepte de lire : la mémoire d'information et toute la flash */
static bool readable(const uint32_t address, const uint32_t length)
{
	const uint32_t end = address + length;
	return address < end && ((address >= 0x1000U && end <= MAP_RAM_START) || (address >= MAP_APP_LOW_START && end <= MAP_FLASH_END));
}

static void flash_open(const uint16_t mode)
{
	FCTL2 = FLASH_CLOCK;
	FCTL3 = FWKEY; /* déverrouillage ; le segment A de la mémoire d'information garde son propre verrou */
	FCTL1 = FWKEY | mode;
}

static void flash_close(void)
{
	FCTL1 = FWKEY;
	FCTL3 = FWKEY | LOCK;
}

/* Le processeur est suspendu par le contrôleur de flash pendant l'effacement (13 ms) */
static uint8_t erase_segment(uint32_t address)
{
	if (!writable(address, 1U))
		return BOOT_BAD_RANGE;
	flash_open(ERASE);
	far_byte(address) = 0; /* écriture factice : lance l'effacement du segment */
	flash_close();
	address &= ~(uint32_t)(MAP_SEGMENT - 1U);
	uint32_t end = address + MAP_SEGMENT;
	if (address < MAP_APP_LOW_START)
		address = MAP_APP_LOW_START; /* le premier segment de la flash commence au milieu d'un bloc de 512 */
	for (; address < end; ++address)
		if (far_byte(address) != 0xffU)
			return BOOT_BAD_FLASH;
	return BOOT_OK;
}

static uint8_t write_bytes(const uint32_t address, const uint8_t *const data, const uint16_t length)
{
	if (!length || length > BOOT_DATA_MAX || !writable(address, length))
		return BOOT_BAD_RANGE;
	for (uint16_t index = 0; index < length; ++index)
		if (data[index] != 0xffU) { /* un octet vierge n'a pas à être écrit */
			flash_open(WRT);
			far_byte(address + index) = data[index];
			flash_close();
		}
	for (uint16_t index = 0; index < length; ++index)
		if (far_byte(address + index) != data[index])
			return BOOT_BAD_FLASH;
	return BOOT_OK;
}

/* ------------------------------------------------------------------ passerelle vers le module HF */

/*
 * Les deux liaisons série reliées octet pour octet, pour programmer le module HF depuis le PC (esptool). Chaque sens
 * a sa file d'attente : les deux liaisons ont le même débit nominal, mais l'adaptateur du PC et la radio n'ont pas
 * la même horloge, et un bloc de 1 Ko envoyé d'une traite déborderait d'un octet sans elle.
 * On n'en sort que par l'interrupteur marche/arrêt.
 */
__attribute__((noreturn)) static void bridge(const uint16_t divider, const uint8_t modulation, const uint8_t options)
{
	wait_sent();
	uart_pc_init(divider, modulation);
	uart_module_init(divider, modulation);
	P3SEL |= HF_TXD | HF_RXD; /* la ligne vers le module passe au repos haut avant sa mise sous tension */
	if (options & BRIDGE_CYCLE) {
		P2OUT &= ~HF_EN;
		for (uint8_t count = 50U; count; --count)
			__delay_cycles(CPU_HZ / 100U);
	}
	if (options & BRIDGE_POWER)
		P2OUT |= HF_EN;

	uint16_t module_head = 0, module_tail = 0, pc_head = 0, pc_tail = 0, off_turns = 0;
	for (;;) {
		if (IFG2 & UCA0RXIFG) {
			to_module[module_head] = UCA0RXBUF;
			module_head = (uint16_t)((module_head + 1U) & (TO_MODULE_SIZE - 1U));
			if (!(uint8_t)module_head)
				P2OUT ^= LED; /* la LED clignote au rythme des données */
		}
		if (module_tail != module_head && (UC1IFG & UCA1TXIFG)) {
			UCA1TXBUF = to_module[module_tail];
			module_tail = (uint16_t)((module_tail + 1U) & (TO_MODULE_SIZE - 1U));
		}
		if (UC1IFG & UCA1RXIFG) {
			to_pc[pc_head] = UCA1RXBUF;
			pc_head = (uint16_t)((pc_head + 1U) & (TO_PC_SIZE - 1U));
		}
		if (pc_tail != pc_head && (IFG2 & UCA0TXIFG)) {
			UCA0TXBUF = to_pc[pc_tail];
			pc_tail = (uint16_t)((pc_tail + 1U) & (TO_PC_SIZE - 1U));
		}
		/* Ici l'interrupteur fait toujours sortir, application ou non : c'est la seule issue */
		if (P1IN & PWR_SWITCH)
			off_turns = 0;
		else if (++off_turns >= WAIT_100_MS)
			restart(0);
	}
}

/*
 * Quelques octets envoyés au module HF, et ce qu'il répond dans les 300 ms qui suivent : de quoi demander à un
 * récepteur ExpressLRS de passer dans son chargeur avant d'ouvrir la passerelle. `bytes` est dans `frame`, que la
 * réponse recouvre : l'envoi est fini avant qu'elle commence. Rend le nombre d'octets reçus, rangés dans frame + 4.
 */
static uint16_t module_talk(const uint16_t divider, const uint8_t modulation, const uint8_t options, const uint8_t *bytes,
                            uint8_t count)
{
	if (options & MODULE_OFF) {
		P2OUT &= ~HF_EN;
		P3SEL &= ~(HF_TXD | HF_RXD); /* un module hors tension ne doit pas être alimenté par sa ligne série */
		return 0;
	}
	uart_module_init(divider, modulation);
	P3SEL |= HF_TXD | HF_RXD; /* la ligne vers le module passe au repos haut avant sa mise sous tension */
	P2OUT |= HF_EN;
	(void)UCA1RXBUF;
	for (; count; --count) {
		while (!(UC1IFG & UCA1TXIFG))
			continue;
		UCA1TXBUF = *bytes++;
	}
	uint16_t received = 0;
	for (uint8_t slices = 30U; slices; --slices)
		for (uint16_t turns = 5000U; turns; --turns) /* 10 ms environ */
			if ((UC1IFG & UCA1RXIFG) && received < BOOT_DATA_MAX)
				frame[4U + received++] = UCA1RXBUF;
	return received;
}

/* ------------------------------------------------------------------ demandes */

/* Exécute la demande rangée dans `frame` (commande en [1], `length` octets de données à partir de [4]) */
static void execute(const uint16_t length)
{
	uint8_t *const data = frame + 4;
	const uint32_t address = long_at(data);
	uint8_t status = BOOT_BAD_COMMAND;
	uint16_t answer = 0;
	switch (frame[1]) {
	case BOOT_INFO:
		if (length)
			break;
		data[0] = 'O';
		data[1] = 'R';
		data[2] = BOOT_PROTOCOL;
		data[3] = BOOT_VERSION;
		data[4] = far_byte(0x0ff0U);
		data[5] = far_byte(0x0ff1U);
		for (uint8_t index = 0; index < 4U; ++index) {
			data[6U + index] = (uint8_t)((uint32_t)MAP_BOOT_START >> (8U * index));
			data[10U + index] = (uint8_t)((uint32_t)MAP_STORE_START >> (8U * index));
			data[14U + index] = (uint8_t)((uint32_t)MAP_FLASH_END >> (8U * index));
		}
		data[18] = app_present();
		data[19] = clock_state;
		answer = 20U;
		status = BOOT_OK;
		break;
	case BOOT_ERASE:
		if (length == 4U)
			status = erase_segment(address);
		break;
	case BOOT_WRITE:
		if (length > 4U)
			status = write_bytes(address, data + 4, (uint16_t)(length - 4U));
		break;
	case BOOT_READ: {
		const uint16_t count = (uint16_t)(data[4] | data[5] << 8);
		if (length != 6U)
			break;
		status = BOOT_BAD_RANGE;
		if (count && count <= BOOT_DATA_MAX && readable(address, count)) {
			for (uint16_t index = 0; index < count; ++index)
				data[index] = far_byte(address + index);
			answer = count;
			status = BOOT_OK;
		}
		break;
	}
	case BOOT_CRC: {
		if (length != 8U)
			break;
		uint32_t count = long_at(data + 4);
		status = BOOT_BAD_RANGE;
		if (count < 0x20000UL && readable(address, count)) {
			uint16_t crc = 0xffffU;
			for (uint32_t at = address; count; ++at, --count)
				crc = crc16(crc, far_byte(at));
			data[0] = (uint8_t)crc;
			data[1] = (uint8_t)(crc >> 8);
			answer = 2U;
			status = BOOT_OK;
		}
		break;
	}
	case BOOT_RUN:
		if (length)
			break;
		if (!app_present()) {
			status = BOOT_NO_APP;
			break;
		}
		reply(BOOT_OK, 0);
		wait_sent();
		restart(BOOT_REQUEST_RUN);
	case BOOT_MODULE:
		if (length < 4U || length > 4U + BOOT_MODULE_MAX)
			break;
		answer = module_talk((uint16_t)(data[0] | data[1] << 8), data[2], data[3], data + 4, (uint8_t)(length - 4U));
		status = BOOT_OK;
		break;
	case BOOT_BRIDGE: {
		if (length != 4U)
			break;
		/* Lus avant la réponse, qui se construit dans le même tampon */
		const uint16_t divider = (uint16_t)(data[0] | data[1] << 8);
		const uint8_t modulation = data[2], options = data[3];
		reply(BOOT_OK, 0);
		bridge(divider, modulation, options);
	}
	default:
		break;
	}
	reply(status, answer);
}

/* Mode chargeur : ne revient pas. `by_cord` : on y est entré sur la seule présence du cordon. */
__attribute__((noreturn)) static void loader(const bool by_cord)
{
	clock_state = clock_init();
	P2OUT = LED; /* HF coupée, mesure de l'accu active, LED allumée : les réglages du chargeur d'origine */
	P2DIR = HF_EN | VBAT_MEAS | LED;
	uart_pc_init(BOOT_BAUD_DIVIDER, BOOT_BAUD_MODULATION);
	P3SEL = DIN_TXD | DIN_RXD;

	uint8_t trial = 0;   /* attentes de 100 ms qui restent à un débit qui n'a pas encore fait ses preuves */
	uint16_t nobody = 0; /* attentes de 100 ms sans qu'aucune demande valable ne soit jamais arrivée */
	bool contacted = false;
	for (;;) {
		/* Début d'une demande */
		const int16_t first = get_byte(WAIT_100_MS);
		if (first != BOOT_SOF_REQUEST) {
			if (first < 0) {
				if (trial && !--trial)
					uart_pc_init(BOOT_BAUD_DIVIDER, BOOT_BAUD_MODULATION);
				if (by_cord && !contacted && ++nobody >= NOBODY_30_S && app_present())
					restart(BOOT_REQUEST_RUN);
			}
			continue;
		}
		/* Commande, longueur, données, CRC : un octet qui tarde plus de 100 ms abandonne la demande */
		uint16_t have = 1U, need = 4U, crc = 0xffffU;
		bool complete = true;
		while (have < need) {
			const int16_t byte = get_byte(WAIT_100_MS);
			if (byte < 0) {
				complete = false;
				break;
			}
			frame[have++] = (uint8_t)byte;
			if (have == 4U) {
				const uint16_t length = (uint16_t)(frame[2] | frame[3] << 8);
				if (length > FRAME_DATA_MAX) {
					complete = false;
					break;
				}
				need = (uint16_t)(4U + length + 2U);
			}
		}
		if (!complete)
			continue;
		const uint16_t length = (uint16_t)(need - 6U);
		for (uint16_t index = 1U; index < 4U + length; ++index)
			crc = crc16(crc, frame[index]);
		if (crc != (uint16_t)(frame[4U + length] | frame[5U + length] << 8)) {
			reply(BOOT_BAD_FRAME, 0);
			continue;
		}
		trial = 0; /* une demande valable : le débit en cours est bon */
		contacted = true;
		P2OUT ^= LED;
		if (frame[1] == BOOT_BAUD && length == 3U) {
			const uint16_t divider = (uint16_t)(frame[4] | frame[5] << 8);
			const uint8_t modulation = frame[6];
			reply(BOOT_OK, 0);
			wait_sent();
			uart_pc_init(divider, modulation);
			trial = SILENCE_2_S;
			continue;
		}
		execute(length);
		P2OUT |= LED;
	}
}

/* Appelé par start.S avec les deux mots de la demande, déjà effacés de la RAM */
__attribute__((noreturn)) void boot_main(const uint16_t request, const uint16_t check)
{
	const bool present = app_present();
	if (check == (uint16_t)~request) {
		if (request == BOOT_REQUEST_RUN && present)
			run_app();
		if (request == BOOT_REQUEST_STAY)
			loader(false);
	}
	if (!present)
		loader(false);
	if (!(P1IN & PWR_SWITCH))
		run_app();
	/* Cordon PC : la ligne de réception est au repos, à l'état haut, pendant toute une milliseconde */
	for (uint8_t samples = 50U; samples; --samples) {
		if (!(P3IN & DIN_RXD))
			run_app();
		__delay_cycles(20U);
	}
	loader(true);
}
