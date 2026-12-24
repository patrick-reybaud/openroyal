/*
 * OpenRoyal - couche matérielle : horloges, base de temps, ADC + multiplexeur, encodeurs, buzzer, énergie.
 *
 * Les valeurs de configuration des ports reprennent les états relevés sur le firmware d'origine
 * (analysis/HARDWARE_MAP.md), y compris pour les broches dont le rôle reste une hypothèse.
 */
#include <string.h>
#include "battery.h"
#include "board.h"
#include "trace.h"

#if defined(TRACE) && TRACE
/* ------------------------------------------------------------------ journal de diagnostic (trace.h) */

#define JOURNAL_MAGIC 0x4a54U

trace_journal_s trace_journal __attribute__((section(".noinit")));

void trace_boot(void)
{
	if (trace_journal.magic != JOURNAL_MAGIC) {
		memset(&trace_journal, 0, sizeof trace_journal);
		trace_journal.magic = JOURNAL_MAGIC;
		trace_journal.now.stage = TRACE_NEW;
	}
	trace_life_s *const slot = &trace_journal.boot[trace_journal.count % TRACE_BOOTS];
	*slot = trace_journal.now;
	slot->ifg1 = IFG1;
	slot->fctl3 = FCTL3;
	if (trace_journal.now.stage != TRACE_NEW && trace_journal.deaths[trace_journal.now.stage & 0x1fU] != 0xffU)
		++trace_journal.deaths[trace_journal.now.stage & 0x1fU];
	if (IFG1 & RSTIFG)
		++trace_journal.by_reset_pin;
	++trace_journal.count;
	/* Les indicateurs de cause restent levés d'un reset à l'autre : remis à zéro pour que le prochain ne dise que
	 * la sienne. WDTIFG est laissé à main, OFIFG à clock_init. */
	IFG1 &= (uint8_t)~(PORIFG | RSTIFG | NMIIFG);
	FCTL3 = FWKEY | LOCK; /* efface KEYV ; LOCKA, écrit à 0, ne change pas */
	memset(&trace_journal.now, 0, sizeof trace_journal.now);
	trace_journal.now.stage = TRACE_MAIN;
}

void trace_alive(const uint16_t extra)
{
	trace_journal.now.ticks = tick_ms();
	trace_journal.now.extra = extra;
}
#endif

/* ------------------------------------------------------------------ horloges */

static uint8_t clock_flags;

#if MCU_F2618
/*
 * MSP430F2618 : 8 MHz partout par défaut. L'oscillateur interne est d'abord mis à son réglage d'usine de 8 MHz, puis
 * le quartz (XT2) est démarré et pris pour MCLK et SMCLK s'il oscille. La carte n'a pas de quartz 32 kHz : laissé en service,
 * cet oscillateur resterait en défaut, et ce défaut suffit à retenir MCLK sur l'oscillateur interne (notice de la
 * famille, § 5.2.7) ; la boucle habituelle « effacer OFIFG jusqu'à ce qu'il reste à 0 » ne finirait jamais. ACLK passe
 * donc sur l'oscillateur lent interne, ce qui arrête l'oscillateur 32 kHz. Si son défaut restait levé malgré cela, le
 * processeur tournerait quand même à 8 MHz, à 1 % près, et les périphériques sur le quartz : rien ne s'arrête.
 *
 * CPU_MHZ=12 ou 16 (board.h) : le quartz n'est pris que pour SMCLK, donc pour tous les périphériques, et MCLK reste
 * sur l'oscillateur interne, passé à son réglage d'usine de 12 ou 16 MHz une fois le quartz en service. Sans quartz
 * ou sans ce réglage (mémoire d'information effacée), tout reste à 8 MHz comme ci-dessus : les attentes comptées en
 * cycles sont alors plus longues que prévu, jamais plus courtes.
 */
#if CPU_MHZ == 12
#define FAST_BC1 CALBC1_12MHZ
#define FAST_DCO CALDCO_12MHZ
#elif CPU_MHZ == 16
#define FAST_BC1 CALBC1_16MHZ
#define FAST_DCO CALDCO_16MHZ
#endif
static void clock_init(void)
{
	if (CALBC1_8MHZ != 0xffU) {
		DCOCTL = 0;
		BCSCTL1 = CALBC1_8MHZ;
		DCOCTL = CALDCO_8MHZ;
	}
	BCSCTL3 = XT2S_2 | LFXT1S_2; /* quartz de 3 à 16 MHz ; ACLK sur l'oscillateur lent interne */
	BCSCTL1 &= ~XT2OFF;
	uint8_t steady = 0; /* contrôles successifs sans défaut du quartz */
	for (uint8_t tries = 250U; tries && steady < 5U; --tries) {
		__delay_cycles(16000U); /* 2 ms : le processeur est ici à 8 MHz, quel que soit CPU_MHZ */
		steady = BCSCTL3 & XT2OF ? 0 : (uint8_t)(steady + 1U);
	}
	clock_flags = 0;
	if (steady >= 5U) {
		clock_flags = CLOCK_CRYSTAL;
#ifdef FAST_BC1
		if (FAST_BC1 != 0xffU) {
			BCSCTL2 = SELS; /* SMCLK = XT2 = 8 MHz ; MCLK reste sur l'oscillateur interne */
			/* Prise la plus basse avant de changer de plage, pour ne jamais dépasser la fréquence visée (notice de
			 * la famille, § 5.2.5.2). Le réglage d'usine porte XT2OFF : le quartz doit rester en marche. */
			DCOCTL = 0;
			BCSCTL1 = (uint8_t)(FAST_BC1 & (uint8_t)~XT2OFF);
			DCOCTL = FAST_DCO;
			clock_flags |= CLOCK_FAST;
		} else
#endif
			BCSCTL2 = SELM_2 | SELS; /* MCLK = SMCLK = XT2 = 8 MHz */
	} else
		BCSCTL1 |= XT2OFF;
	IFG1 &= ~OFIFG;
	__delay_cycles(F_CPU_HZ / 10000UL); /* 100 µs : le défaut se relève de lui-même s'il dure */
	if (IFG1 & OFIFG)
		clock_flags |= CLOCK_FAULT;
}
#else
static void clock_init(void)
{
	/* XT2 en marche ; on attend que le défaut d'oscillateur disparaisse avant de basculer dessus */
	BCSCTL1 &= ~XT2OFF;
	do {
		IFG1 &= ~OFIFG;
		for (volatile uint16_t wait = 0; wait < 600U; ++wait)
			continue;
	} while (IFG1 & OFIFG);
	BCSCTL2 = SELM_2 | SELS; /* MCLK = SMCLK = XT2 = 8 MHz */
	clock_flags = CLOCK_CRYSTAL;
}
#endif

uint8_t clock_state(void)
{
	return clock_flags;
}

/* ------------------------------------------------------------------ ports */

static void ports_init(void)
{
	P1OUT = BIT2 | P1_DIN_PPM;
	P1DIR = 0xe7U;
	P1SEL = 0;
	P1IES = P1_PWR_SW; /* front descendant : passage sur arrêt */
	P1IFG = 0;
	P1IE = P1_PWR_SW;

	/* HF coupée, mesure de tension active, LED éteinte.
	 * P2.3 (PPM vers le module) et P3.6 (émission série) vont à la même ligne de la baie HF. HF coupée, P2.3 tient
	 * cette ligne à l'état haut, comme le fait le firmware d'origine ; HF en service, elle la cède à la liaison
	 * série (hf_uart_line dans uart_hf.c), sans quoi les deux sorties se court-circuitent à chaque bit à 0. */
	P2OUT = P2_HF_PPM;
	P2DIR = P2_HF_EN | P2_VBAT_MEAS_N | P2_LED | P2_HF_PPM;
	P2SEL = 0;

	P3OUT = P3_DIN_TXD | P3_HF_TXD;
	P3DIR = P3_LCD_A0 | P3_LCD_CS | P3_DIN_RXD;
	P3SEL = P3_LCD_SI | P3_LCD_SCL;

	P4OUT = 0;
	P4DIR = 0xffU;
	P4SEL = 0;

	P5OUT = P5_MUX_MASK;
	P5DIR = 0xffU;
	P5SEL = 0;

	P6OUT = 0;
	P6DIR = P6_MUX_COM; /* sert à décharger le nœud du multiplexeur quand la fonction analogique est retirée */
	P6SEL = 0xffU;
}

/* ------------------------------------------------------------------ base de temps : Timer A, 2 MHz */

#define TICK_TIMER_COUNTS 2000U /* 1 ms */

static volatile uint16_t ticks;
static volatile bool adc_request;

static void tick_init(void)
{
	TACCR0 = TICK_TIMER_COUNTS;
	TACCTL0 = CCIE;
	TACTL = TASSEL_2 | ID_2 | MC_2; /* SMCLK / 4, mode continu */
}

uint16_t tick_ms(void)
{
	uint16_t now;
	do {
		now = ticks;
	} while (now != ticks);
	return now;
}

bool tick_elapsed(uint16_t *const since, const uint16_t period_ms)
{
	const uint16_t now = tick_ms();
	if ((uint16_t)(now - *since) < period_ms)
		return false;
	*since = now;
	return true;
}

static volatile uint16_t buzzer_remaining_ms;
static const uint16_t *volatile melody_next; /* couples (période, durée) restant à jouer */
static volatile uint8_t melody_left;

/*
 * Lance une note, interruptions masquées. `period` et `high` (durée de l'état haut dans chaque période) sont en pas
 * du Timer B, soit 125 ns. Une période nulle donne un silence de la durée demandée.
 */
static void buzzer_start(const uint16_t period, const uint16_t high, const uint16_t duration_ms)
{
	P4SEL &= ~P4_BUZZER; /* broche rendue au port, à 0 */
	TBCTL = 0;
	TBCCTL2 = 0; /* sortie du comparateur remise à 0 : sinon une note arrêtée à l'état haut allonge la première impulsion */
	if (period) {
		TBCCR0 = period - 1U;
		TBCCR2 = period - high;
		TBCCTL2 = OUTMOD_3;
		TBCTL = TBSSEL_2 | MC_1 | TBCLR;
		P4SEL |= P4_BUZZER;
	}
	buzzer_remaining_ms = duration_ms;
}

__attribute__((interrupt(TIMERA0_VECTOR))) static void timer_a0_isr(void)
{
	TACCR0 += TICK_TIMER_COUNTS;
	const uint16_t now = ++ticks;
	/* Une séquence de conversion toutes les 2 ms ; entre deux, fin de la décharge du multiplexeur (adc12_isr) */
	if (!(now & 1U))
		ADC12CTL0 |= ADC12SC;
	else
		P6SEL |= P6_MUX_COM;
	if (buzzer_remaining_ms && --buzzer_remaining_ms == 0U) {
		if (melody_left) { /* note suivante de la mélodie : périodes déjà calculées, aucune division ici */
			const uint16_t period = *melody_next++;
			--melody_left;
			buzzer_start(period, period / 2U, *melody_next++);
		} else {
			buzzer_start(0, 0, 0);
		}
	}
}

/* ------------------------------------------------------------------ ADC12 + multiplexeur */

/* Les 16 registres de configuration et de résultat de l'ADC12, vus comme des tableaux */
#define ADC12_MCTL ((volatile uint8_t *)0x0080U)
#define ADC12_MEM  ((const volatile uint16_t *)0x0140U)

static volatile uint16_t adc_filter[AN_COUNT]; /* ~8 x valeur brute */
static volatile uint16_t adc_current_raw;
static volatile uint16_t adc_mux_raw[MUX_CHANNELS];
static volatile uint8_t adc_mux_fresh[MUX_CHANNELS]; /* voie convertie depuis le dernier adc_mux_new */
#if BATTERY_FILTER
/* Tension de l'accu (battery.h, étage 1) : somme des conversions en cours, dernier bloc terminé et son rang */
static volatile uint16_t vbat_sum, vbat_block;
static volatile uint8_t vbat_count, vbat_blocks;
#endif

static void adc_init(void)
{
	/*
	 * La sortie du multiplexeur est échantillonnée 48 µs. Les échelles des touches sont en haute impédance : au
	 * début de l'échantillonnage, le condensateur du convertisseur, resté à la tension de la mesure d'avant, tire
	 * le nœud vers cette tension, et le contact de la touche doit le remonter dans ces 48 µs. Un contact usé de
	 * quelques centaines de kilo-ohms n'y arrive pas : relevé sur la radio le 24/12/2026, la touche Servo lisait
	 * 2688 contact franc et jusqu'à 2394 sinon, dans la plage de la touche voisine. Avec MUX_PRESAMPLE, la sortie
	 * du multiplexeur est convertie deux fois de suite : la première mesure, jetée, amène le condensateur près de
	 * la tension du nœud, la seconde ne le tire presque plus. La place vient de la voie 9, convertie une seule fois.
	 * La mesure qui précède doit rester une tension basse (le courant, 0,25 V) : au repos le nœud flotte et prend
	 * une part de la tension du condensateur, une tension haute y ferait lire une touche.
	 */
	static const uint8_t sequence[16] = {
		INCH_2, INCH_1, INCH_0, INCH_3, INCH_5, INCH_4, INCH_9,
#if MUX_PRESAMPLE
		INCH_2, INCH_1, INCH_0, INCH_3, INCH_5, INCH_4,
		SREF_1 | INCH_7, /* courant batterie, référence interne 1,5 V */
		INCH_6,          /* sortie du multiplexeur : mesure jetée */
#else
		INCH_2, INCH_1, INCH_0, INCH_3, INCH_5, INCH_4, INCH_9,
		SREF_1 | INCH_7, /* courant batterie, référence interne 1,5 V */
#endif
		EOS | INCH_6,    /* sortie du multiplexeur */
	};
	ADC12CTL0 = 0;
	for (uint8_t slot = 0; slot < 16U; ++slot)
		ADC12_MCTL[slot] = sequence[slot];
#if CPU_MHZ == 8
	ADC12CTL1 = SHP | ADC12DIV_1 | ADC12SSEL_2 | CONSEQ_1; /* MCLK / 2 = 4 MHz, séquence de voies */
#else
	ADC12CTL1 = SHP | ADC12DIV_1 | ADC12SSEL_3 | CONSEQ_1; /* SMCLK / 2 = 4 MHz : mêmes durées qu'à 8 MHz */
#endif
	ADC12IFG = 0;
	ADC12IE = BITF; /* interruption en fin de séquence (MEM15) */
	ADC12CTL0 = SHT1_7 | SHT0_7 | MSC | REFON | ADC12ON;
	ADC12CTL0 |= ENC;
}

__attribute__((interrupt(ADC12_VECTOR))) static void adc12_isr(void)
{
	const uint16_t mux_value = ADC12MEM15; /* la lecture acquitte l'interruption */
	const uint8_t channel = P5OUT >> 5U;
	P5OUT += P5_MUX_STEP; /* la voie suivante a jusqu'à la prochaine séquence pour s'établir */
	adc_mux_raw[channel] = mux_value;
	adc_mux_fresh[channel] = 1U;
#if BATTERY_FILTER
	if (channel == MUX_VBAT) {
		vbat_sum += mux_value;
		if (++vbat_count >= BATTERY_BLOCK) {
			vbat_block = vbat_sum;
			vbat_sum = 0;
			vbat_count = 0;
			++vbat_blocks;
		}
	}
#endif

	/*
	 * Comme le firmware d'origine 1.40 (routine 0x74C6) : avant chacune des voies de touches (4, 5 et 6), le
	 * nœud commun est forcé à 0 pour que ces échelles, en circuit ouvert au repos, ne gardent pas la tension de
	 * la voie précédente. La broche redevient analogique au tick suivant, 1 ms avant la conversion.
	 */
	if (channel >= 3U && channel <= 5U)
		P6SEL &= ~P6_MUX_COM;

	const volatile uint16_t *const mem = ADC12_MEM;
	for (uint8_t index = 0; index < AN_COUNT; ++index) {
		/* Deux mesures par séquence ; avec MUX_PRESAMPLE la voie 9 n'en a qu'une, comptée deux fois */
		const uint16_t sum = mem[index] + mem[MUX_PRESAMPLE && index == AN_EXTRA ? index : index + AN_COUNT];
		adc_filter[index] += sum - (adc_filter[index] >> 2U);
	}
	adc_current_raw = MUX_PRESAMPLE ? ADC12MEM13 : ADC12MEM14;
	ADC12IFG = 0;
}

static uint16_t atomic_read(const volatile uint16_t *const value)
{
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	const uint16_t result = *value;
	__bis_SR_register(state);
	return result;
}

uint16_t adc_input(const uint8_t index)
{
	return atomic_read(&adc_filter[index]) >> 3U;
}

uint16_t adc_current(void)
{
	return atomic_read(&adc_current_raw);
}

uint16_t adc_mux(const uint8_t channel)
{
	return atomic_read(&adc_mux_raw[channel]);
}

bool adc_mux_new(const uint8_t channel, uint16_t *const raw)
{
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	const bool fresh = adc_mux_fresh[channel] != 0U;
	adc_mux_fresh[channel] = 0;
	*raw = adc_mux_raw[channel];
	__bis_SR_register(state);
	return fresh;
}

#if BATTERY_FILTER
/* Tension de l'accu : lissage, étalonnage et lecture stable sont décrits dans battery.h */
static battery_filter_s vbat_filter;
static uint16_t vbat_gain = BATTERY_GAIN_NOMINAL;

/* Étage 2 : le bloc terminé depuis le dernier passage, s'il y en a un */
static void battery_update(void)
{
	static uint8_t taken;
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	const uint8_t blocks = vbat_blocks;
	const uint16_t block = vbat_block;
	__bis_SR_register(state);
	if (blocks != taken) {
		taken = blocks;
		battery_filter_block(&vbat_filter, block);
	} else if (!vbat_filter.blocks)
		battery_filter_start(&vbat_filter, adc_mux(MUX_VBAT));
}

uint16_t battery_centivolts(void)
{
	battery_update();
	return battery_filter_read(&vbat_filter, vbat_gain);
}

void battery_calibrate(const uint16_t gain)
{
	vbat_gain = battery_gain_checked(gain);
}

uint16_t battery_gain_for(const int16_t centivolts)
{
	battery_update();
	return battery_gain_reading(battery_filter_fine(&vbat_filter), centivolts);
}
#else
uint16_t battery_centivolts(void)
{
	/* lecture x 0,383 : coefficient du firmware d'origine (battery.h), sans lissage ni étalonnage */
	return (uint16_t)(((uint32_t)adc_mux(MUX_VBAT) * BATTERY_GAIN_NOMINAL) >> 16U);
}
#endif

/* ------------------------------------------------------------------ encodeurs en quadrature (port 2) */

static volatile int8_t encoder_steps[2];
static uint8_t encoder_state[2];

static void encoders_init(void)
{
	const uint8_t pins = P2IN;
	encoder_state[0] = (pins >> 6U) & 3U;
	encoder_state[1] = (pins >> 4U) & 3U;
	P2IES = pins & P2_ENC_MASK; /* chaque broche attend le front opposé à son niveau actuel */
	P2IFG = 0;
	P2IE = P2_ENC_MASK;
}

/* +1 / -1 pour une transition valide entre deux états (A,B), 0 sinon */
static const int8_t encoder_table[16] = {0, 1, -1, 0, -1, 0, 0, 1, 1, 0, 0, -1, 0, -1, 1, 0};

__attribute__((interrupt(PORT2_VECTOR))) static void port2_isr(void)
{
	const uint8_t pins = P2IN;
	P2IES = (P2IES & ~P2_ENC_MASK) | (pins & P2_ENC_MASK);
	P2IFG &= ~P2_ENC_MASK;
	for (uint8_t index = 0; index < 2U; ++index) {
		const uint8_t state = (pins >> (index ? 4U : 6U)) & 3U;
		encoder_steps[index] += encoder_table[(uint8_t)(encoder_state[index] << 2U) | state];
		encoder_state[index] = state;
	}
}

int16_t encoder_take(const uint8_t index)
{
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	/* 4 transitions par cran : on ne rend que les crans entiers */
	const int8_t detents = encoder_steps[index] / 4;
	encoder_steps[index] -= (int8_t)(detents * 4);
	__bis_SR_register(state);
	return detents;
}

/* ------------------------------------------------------------------ buzzer (Timer B, sortie TB2) et LED */

/*
 * Son à volume réduit : chaque période ne porte qu'une impulsion de `width_us` microsecondes au lieu d'un demi-cycle.
 * Plus l'impulsion est étroite, plus le son est faible. Une largeur nulle ou supérieure au demi-cycle donne le
 * signal carré habituel (volume maximal).
 */
void buzzer_pulse(const uint16_t hertz, const uint16_t duration_ms, const uint16_t width_us)
{
	if (hertz < 200U || !duration_ms)
		return;
	const uint16_t period = (uint16_t)(F_SMCLK_HZ / hertz);
	uint16_t high = width_us < 4096U ? (uint16_t)(width_us * (uint16_t)(F_SMCLK_HZ / 1000000UL)) : 0U;
	if (!high || high > period / 2U)
		high = period / 2U;
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	melody_left = 0;
	buzzer_start(period, high, duration_ms);
	__bis_SR_register(state);
}

void buzzer_tone(const uint16_t hertz, const uint16_t duration_ms)
{
	buzzer_pulse(hertz, duration_ms, 0);
}

/*
 * Suite de notes jouée en tâche de fond par l'interruption de base de temps. `notes` : `count` couples
 * (période en pas de 125 ns, durée en ms, jamais nulle) ; une période nulle est un silence. Le tableau doit rester
 * valide jusqu'à la fin. Tout autre son demandé entre-temps interrompt la mélodie.
 */
void buzzer_melody(const uint16_t *const notes, const uint8_t count)
{
	if (!count)
		return;
	const uint16_t state = __get_SR_register() & GIE;
	__disable_interrupt();
	melody_next = notes + 2;
	melody_left = (uint8_t)(count - 1U);
	buzzer_start(notes[0], notes[0] / 2U, notes[1]);
	__bis_SR_register(state);
}

void led_set(const bool on)
{
	if (on)
		P2OUT |= P2_LED;
	else
		P2OUT &= ~P2_LED;
}

/* ------------------------------------------------------------------ énergie */

/*
 * Marque posée par power_shutdown avant son reset de remise en marche. Ce reset passe par une écriture interdite
 * dans le chien de garde et lève donc WDTIFG, comme une vraie expiration : sans cette marque, le firmware prenait
 * chaque mise en marche pour un redémarrage en vol, sautait l'écran de démarrage et ses contrôles et émettait
 * aussitôt (relevé sur la radio le 24/12/2026 : IFG1 = WDTIFG après une remise en marche). En RAM non initialisée,
 * la marque survit au reset ; elle ne sert qu'une fois.
 */
#define WAKE_MARK 0x57a4U
static uint16_t wake_mark __attribute__((section(".noinit")));

bool power_woke(void)
{
	const bool woke = wake_mark == WAKE_MARK;
	wake_mark = 0;
	return woke;
}

__attribute__((interrupt(PORT1_VECTOR))) static void port1_isr(void)
{
	P1IFG = 0;
	__bic_SR_register_on_exit(LPM4_bits); /* réveil si l'on dormait */
}

/* Niveau instantané : l'anti-rebond est fait par l'appelant, un parasite ne doit jamais éteindre la radio */
bool power_switch_on(void)
{
	return (P1IN & P1_PWR_SW) != 0;
}

/*
 * Arrêt : le MSP430 reste alimenté en permanence, c'est donc au firmware d'éteindre la radio et de dormir.
 * États de veille repris du firmware d'origine. Au retour de l'interrupteur, redémarrage complet par reset.
 */
void power_shutdown(void)
{
	__disable_interrupt();
	trace_at(sleep_at);
	P2OUT &= ~P2_HF_EN; /* HF coupée en premier */
	lcd_off();

	TACTL = 0;
	TACCTL0 = 0;
	TBCTL = 0;
	ADC12CTL0 &= ~ENC;
	ADC12CTL0 = 0; /* convertisseur et référence coupés */
	ADC12IE = 0;
#if MCU_F2618
	DMA0CTL = 0;
	UCA0CTL1 = UCSWRST;
	UCA1CTL1 = UCSWRST;
	UCB0CTL1 = UCSWRST;
	IE1 = 0;
	IE2 = 0;
	UC1IE = 0;
#else
	ME1 = 0;
	ME2 = 0;
	IE1 = 0;
	IE2 = 0;
#endif

	P1OUT = P1_SLEEP_CTRL;
	P1DIR = 0xe7U;
	P1SEL = 0;
	P2OUT = P2_VBAT_MEAS_N;
	P2DIR = 0xf7U;
	P2SEL = 0;
	P2IE = 0;
	P3OUT = 0;
	P3DIR = 0xafU;
	P3SEL = 0;
	P4OUT = 0;
	P4DIR = 0xffU;
	P4SEL = 0;
	P5OUT = 0;
	P6OUT = 0;
	P6DIR = 0x7fU;

	/* DCO seul, quartz arrêté */
	BCSCTL2 = 0;
	BCSCTL1 |= XT2OFF;
#if MCU_F2618
	DCOCTL = 0x60U; /* l'oscillateur interne à son réglage de reset, 1 MHz environ : celui de la veille du F149 */
	BCSCTL1 = 0x87U;
#endif

	for (;;) {
		P1IES = 0; /* front montant : retour sur marche */
		P1IFG = 0;
		P1IE = P1_PWR_SW;
		if (P1IN & P1_PWR_SW)
			break; /* l'interrupteur est déjà revenu */
		__bis_SR_register(LPM4_bits | GIE);
		__disable_interrupt();
		/* anti-rebond grossier sur l'horloge DCO (~800 kHz) */
		for (volatile uint16_t wait = 0; wait < 4000U; ++wait)
			continue;
		if (P1IN & P1_PWR_SW)
			break;
	}
	trace_add(TRACE_WAKE);
	wake_mark = WAKE_MARK;
	WDTCTL = 0; /* écriture sans mot de passe : reset immédiat, redémarrage propre */
	for (;;)
		continue;
}

/* ------------------------------------------------------------------ initialisation */

void board_init(void)
{
	ports_init();
	clock_init();
	adc_init();
	tick_init();
	encoders_init();
	__enable_interrupt();
}

/*
 * Interruptions non utilisées. Aucune n'est autorisée ; si l'une se déclenchait malgré tout, son vecteur ne doit
 * pas rester vide : on redémarre proprement par une écriture interdite dans le chien de garde.
 */
#define UNUSED_VECTOR(vector, name) \
	__attribute__((interrupt(vector))) static void name(void) \
	{ \
		trace((uint8_t)(TRACE_VECTOR | (vector))); \
		WDTCTL = 0; \
	}
#if MCU_F2618
/* Tous les vecteurs, réservés compris : le chargeur relaie chaque interruption vers la table de l'application, et
 * une case vide y enverrait le processeur n'importe où. Les USCI_A1/B1 sont à uart_hf.c. */
UNUSED_VECTOR(RESERVED0_VECTOR, unused_0_isr)
UNUSED_VECTOR(RESERVED1_VECTOR, unused_1_isr)
UNUSED_VECTOR(RESERVED2_VECTOR, unused_2_isr)
UNUSED_VECTOR(RESERVED3_VECTOR, unused_3_isr)
UNUSED_VECTOR(RESERVED4_VECTOR, unused_4_isr)
UNUSED_VECTOR(RESERVED5_VECTOR, unused_5_isr)
UNUSED_VECTOR(RESERVED6_VECTOR, unused_6_isr)
UNUSED_VECTOR(RESERVED7_VECTOR, unused_7_isr)
UNUSED_VECTOR(RESERVED8_VECTOR, unused_8_isr)
UNUSED_VECTOR(RESERVED9_VECTOR, unused_9_isr)
UNUSED_VECTOR(RESERVED10_VECTOR, unused_10_isr)
UNUSED_VECTOR(RESERVED11_VECTOR, unused_11_isr)
UNUSED_VECTOR(RESERVED12_VECTOR, unused_12_isr)
UNUSED_VECTOR(RESERVED13_VECTOR, unused_13_isr)
UNUSED_VECTOR(DAC12_VECTOR, unused_dac12_isr)
UNUSED_VECTOR(DMA_VECTOR, unused_dma_isr)
UNUSED_VECTOR(RESERVED20_VECTOR, unused_20_isr)
UNUSED_VECTOR(USCIAB0TX_VECTOR, unused_usci0_tx_isr)
UNUSED_VECTOR(USCIAB0RX_VECTOR, unused_usci0_rx_isr)
UNUSED_VECTOR(TIMERA1_VECTOR, unused_timer_a1_isr)
UNUSED_VECTOR(WDT_VECTOR, unused_wdt_isr)
UNUSED_VECTOR(COMPARATORA_VECTOR, unused_comparator_isr)
UNUSED_VECTOR(TIMERB1_VECTOR, unused_timer_b1_isr)
UNUSED_VECTOR(TIMERB0_VECTOR, unused_timer_b0_isr)
UNUSED_VECTOR(NMI_VECTOR, unused_nmi_isr)
#else
UNUSED_VECTOR(TIMERA1_VECTOR, unused_timer_a1_isr)
UNUSED_VECTOR(USART0TX_VECTOR, unused_usart0_tx_isr)
UNUSED_VECTOR(USART0RX_VECTOR, unused_usart0_rx_isr)
UNUSED_VECTOR(WDT_VECTOR, unused_wdt_isr)
UNUSED_VECTOR(COMPARATORA_VECTOR, unused_comparator_isr)
UNUSED_VECTOR(TIMERB1_VECTOR, unused_timer_b1_isr)
UNUSED_VECTOR(TIMERB0_VECTOR, unused_timer_b0_isr)
#endif
