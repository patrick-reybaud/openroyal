/*
 * OpenRoyal - test du relevé des touches (app/inputs.c) au cadencement de la radio.
 *
 * Sur la radio, chaque voie du multiplexeur est convertie une fois toutes les 16 ms (une séquence toutes les 2 ms,
 * huit voies à tour de rôle, ../src/hal.c) et inputs_scan passe toutes les 10 ms. Ce test rejoue ce cadencement à la
 * milliseconde, pour toutes les positions d'un appui par rapport aux conversions et aux relevés, avec des appuis
 * francs, des appuis dont le contact s'établit ou se défait progressivement (la mesure passe alors par les tensions
 * des touches de code inférieur), des rebonds, des relevés en retard, et un contact résistif, dont la mesure rejoint
 * lentement celle de la touche (relevé sur la radio le 24/12/2026, touche Servo).
 *
 * Défaut d'origine (0.12) : l'anti-rebond comparait deux relevés, donc six fois sur dix la même conversion ; une
 * seule mesure de passage validait une autre touche (Servo donnait Chrono, Dossier, flèche du haut).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../app/inputs.h"
#include "../app/platform.h"

/* ------------------------------------------------------------------ matériel simulé */

#define MUX_KEYS 6U
#define REST     20U /* mesure d'une échelle au repos, nœud déchargé */

static uint32_t now;        /* ms */
static uint16_t mux_latest[8];
static bool mux_fresh[8];
static unsigned scan_phase; /* inputs_scan passe quand now % 10 == scan_phase */
static unsigned scan_burst = 1; /* relevés faits coup sur coup à chaque passage (boucle en retard qui se rattrape) */

/* Ce que porte chaque voie : une suite d'appuis sur les voies de touches, une valeur fixe ailleurs */
typedef struct press {
	uint32_t start;
	uint16_t rise, hold, fall; /* ms : établissement du contact, appui franc, relâchement */
	uint16_t level;            /* mesure de la touche, contact établi */
	uint16_t sag, creep;       /* contact résistif : au bout de `rise`, la mesure n'est qu'à level - sag, et rejoint
	                            * level en `creep` ms */
} press_s;
#define PRESSES_MAX 8
static press_s presses[8][PRESSES_MAX];
static unsigned press_count[8];
static uint16_t steady[8] = {3800, 2470, 3800, 2470, REST, REST, REST, 1938};
/* Voie d'interrupteurs : mesure imposée pendant une fenêtre (levier entre deux positions) */
static uint32_t glitch_from, glitch_to;
static uint8_t glitch_channel = 0xff;
static uint16_t glitch_level;

static unsigned noise; /* bruit de mesure, en pas du convertisseur de part et d'autre */
static uint32_t noise_state = 2463534242u;

static uint16_t measure_clean(uint8_t channel, uint32_t t);

static uint16_t measure(const uint8_t channel, const uint32_t t)
{
	const uint16_t value = measure_clean(channel, t);
	if (!noise)
		return value;
	noise_state ^= noise_state << 13;
	noise_state ^= noise_state >> 17;
	noise_state ^= noise_state << 5;
	const int32_t noisy = (int32_t)value + (int32_t)(noise_state % (2u * noise + 1u)) - (int32_t)noise;
	return noisy < 0 ? 0 : noisy > 4095 ? 4095 : (uint16_t)noisy;
}

static uint16_t measure_clean(const uint8_t channel, const uint32_t t)
{
	if (channel == glitch_channel && t >= glitch_from && t < glitch_to)
		return glitch_level;
	uint16_t value = steady[channel];
	for (unsigned index = 0; index < press_count[channel]; ++index) {
		const press_s *const p = &presses[channel][index];
		if (t < p->start)
			continue;
		const uint32_t since = t - p->start;
		const uint32_t settled = (uint32_t)p->rise + p->creep; /* le contact est établi */
		uint32_t part;
		if (since < p->rise)
			part = (uint32_t)(p->level - p->sag) * since / p->rise;
		else if (since < settled)
			part = p->level - p->sag + (uint32_t)p->sag * (since - p->rise) / p->creep;
		else if (since < settled + p->hold)
			part = p->level;
		else if (since < settled + p->hold + p->fall)
			part = (uint32_t)p->level * (settled + p->hold + p->fall - since) / p->fall;
		else
			continue;
		if (part > value)
			value = (uint16_t)part;
	}
	return value;
}

uint16_t tick_ms(void) { return (uint16_t)now; }
uint16_t adc_input(uint8_t index) { (void)index; return 2048; }
uint16_t adc_mux(uint8_t channel) { return mux_latest[channel]; }
bool adc_mux_new(uint8_t channel, uint16_t *raw)
{
	const bool fresh = mux_fresh[channel];
	mux_fresh[channel] = false;
	*raw = mux_latest[channel];
	return fresh;
}
int16_t encoder_take(uint8_t index) { (void)index; return 0; }

/* ------------------------------------------------------------------ déroulement */

#define EVENTS_MAX 64
static uint8_t key_events[EVENTS_MAX];
static unsigned key_event_count;
static int8_t trim_events[EVENTS_MAX]; /* -1, +1 ; 2 = retour au neutre */
static unsigned trim_event_count;
static int16_t watched_min, watched_max; /* position de l'interrupteur surveillé, à chaque relevé */
static uint8_t watched = CTRL_NONE;

static void scan(void)
{
	inputs_scan();
	const key_e key = inputs_key();
	if (key != KEY_NONE && key_event_count < EVENTS_MAX)
		key_events[key_event_count++] = (uint8_t)key;
	uint8_t axis;
	bool reset;
	const int8_t trim = inputs_trim(1U, &axis, &reset);
	if (trim && trim_event_count < EVENTS_MAX)
		trim_events[trim_event_count++] = reset ? 2 : trim;
	if (watched != CTRL_NONE) {
		const int16_t position = inputs_control(watched, 1U);
		if (position < watched_min)
			watched_min = position;
		if (position > watched_max)
			watched_max = position;
	}
}

static void run(const uint32_t ms)
{
	for (uint32_t end = now + ms; now < end;) {
		++now;
		if (!(now & 1U)) { /* une séquence toutes les 2 ms, une voie du multiplexeur par séquence */
			const uint8_t channel = (uint8_t)((now >> 1U) & 7U);
			mux_latest[channel] = measure(channel, now);
			mux_fresh[channel] = true;
		}
		if (now % 10U == scan_phase)
			for (unsigned pass = 0; pass < scan_burst; ++pass)
				scan();
	}
}

/* Radio au repos depuis une seconde, à l'instant `offset` du cycle commun des conversions et des relevés (80 ms) */
static void restart(const unsigned offset, const unsigned phase)
{
	memset(presses, 0, sizeof presses);
	memset(press_count, 0, sizeof press_count);
	memset(mux_latest, 0, sizeof mux_latest);
	memset(mux_fresh, 0, sizeof mux_fresh);
	glitch_channel = 0xff;
	watched = CTRL_NONE;
	scan_phase = phase;
	now = 0;
	for (uint8_t channel = 0; channel < 8U; ++channel)
		mux_latest[channel] = steady[channel];
	inputs_init();
	run(1040U + offset);
	key_event_count = trim_event_count = 0;
}

static void press(const uint8_t channel, const uint32_t after, const uint16_t rise, const uint16_t hold,
                  const uint16_t fall, const uint16_t level)
{
	press_s *const p = &presses[channel][press_count[channel]++];
	p->start = now + after;
	p->rise = rise;
	p->hold = hold;
	p->fall = fall;
	p->level = level;
	p->sag = p->creep = 0;
}

/* Appui dont le contact est résistif : la mesure saute à `sag` pas sous celle de la touche, la rejoint en `creep`
 * ms, y reste `hold` ms, puis retombe d'un coup */
static void press_creeping(const uint8_t channel, const uint32_t after, const uint16_t sag, const uint16_t creep,
                           const uint16_t hold, const uint16_t level)
{
	press(channel, after, 0, hold, 0, level);
	press_s *const p = &presses[channel][press_count[channel] - 1U];
	p->sag = sag;
	p->creep = creep;
}

/* ------------------------------------------------------------------ vérifications */

static unsigned failures, checks;
static const char *const key_names[] = {"-", "Setup", "Commande", "Mixage", "Servo", "Chrono", "Dossier",
                                        "Attribution", "REV/CLR", "ENTER", "haut", "bas"};

static void expect_keys(const char *const what, const uint8_t *const wanted, const unsigned count, const int detail)
{
	++checks;
	if (key_event_count == count && !memcmp(key_events, wanted, count))
		return;
	if (++failures > 12U)
		return;
	printf("ÉCHEC %s (%d) : attendu", what, detail);
	for (unsigned index = 0; index < count; ++index)
		printf(" %s", key_names[wanted[index]]);
	printf(count ? ", obtenu" : " rien, obtenu");
	for (unsigned index = 0; index < key_event_count; ++index)
		printf(" %s", key_names[key_events[index]]);
	printf(key_event_count ? "\n" : " rien\n");
}

static void expect(const char *const what, const bool good, const int detail)
{
	++checks;
	if (!good && ++failures <= 12U)
		printf("ÉCHEC %s (%d)\n", what, detail);
}

/* Niveaux du clavier : code de la touche x 256 + 96, milieu de la plage que les deux firmwares d'origine acceptent
 * (1.40 : mesure / 256 ; 3.56 : (mesure + 64) / 256). `shift` déplace le niveau dans cette plage. */
static const uint8_t key_codes[] = {0, 13, 12, 11, 10, 9, 7, 2, 3, 4, 5, 6}; /* ordre de key_e */
static uint16_t key_level(const key_e key, const int shift)
{
	return (uint16_t)(key_codes[key] * 256 + 96 + shift);
}

/* Niveaux des croix de trim, même raisonnement (1.40 : (mesure + 90) / 256 ; 3.56 : (mesure + 154) / 256) */
static uint16_t trim_level(const uint8_t code, const int shift)
{
	return (uint16_t)(code * 256 + 6 + shift);
}

int main(void)
{
	static const uint16_t slopes[] = {0, 1, 2, 3, 5, 8, 13, 20, 40};
	static const int shifts[] = {0, -80, 80};

	/* 1. Appui bref : chaque touche, à tous les instants du cycle, contact franc ou progressif */
	for (unsigned key = KEY_SETUP; key <= KEY_DOWN; ++key)
		for (unsigned shift = 0; shift < 3U; ++shift)
			for (unsigned slope = 0; slope < sizeof slopes / sizeof slopes[0]; ++slope)
				for (unsigned offset = 0; offset < 80U; ++offset) {
					restart(offset, offset % 7U);
					press(MUX_KEYS, 5U, slopes[slope], 60U, slopes[slope], key_level((key_e)key, shifts[shift]));
					run(400U);
					const uint8_t wanted = (uint8_t)key;
					expect_keys("appui bref", &wanted, 1U, (int)(key * 10000U + slopes[slope] * 100U + offset));
				}

	/* 2. Appui très bref, 40 ms de contact franc : il est retenu quand même */
	for (unsigned key = KEY_SETUP; key <= KEY_DOWN; ++key)
		for (unsigned offset = 0; offset < 80U; ++offset) {
			restart(offset, offset % 10U);
			press(MUX_KEYS, 5U, 0, 40U, 0, key_level((key_e)key, 0));
			run(300U);
			const uint8_t wanted = (uint8_t)key;
			expect_keys("appui de 40 ms", &wanted, 1U, (int)(key * 100U + offset));
		}

	/* 3. Deux appuis rapprochés (60 ms de contact, 50 ms de repos) : deux événements, pas un de plus */
	for (unsigned offset = 0; offset < 80U; ++offset) {
		restart(offset, offset % 10U);
		press(MUX_KEYS, 5U, 3U, 60U, 3U, key_level(KEY_SERVO, 0));
		press(MUX_KEYS, 121U, 3U, 60U, 3U, key_level(KEY_SERVO, 0));
		run(500U);
		static const uint8_t wanted[] = {KEY_SERVO, KEY_SERVO};
		expect_keys("deux appuis rapprochés", wanted, 2U, (int)offset);
	}

	/* 4. Rebond : le contact s'ouvre 6 ms au milieu de l'appui, une conversion tombe dedans */
	for (unsigned offset = 0; offset < 80U; ++offset) {
		restart(offset, offset % 10U);
		press(MUX_KEYS, 5U, 0, 60U, 0, key_level(KEY_ENTER, 0));
		press(MUX_KEYS, 71U, 0, 60U, 0, key_level(KEY_ENTER, 0));
		run(400U);
		const uint8_t wanted = KEY_ENTER;
		expect_keys("rebond", &wanted, 1U, (int)offset);
	}

	/* 5. Une seconde touche enfoncée pendant l'appui (la tension change) : ignorée jusqu'au relâchement */
	for (unsigned offset = 0; offset < 80U; ++offset) {
		restart(offset, offset % 10U);
		press(MUX_KEYS, 5U, 0, 100U, 0, key_level(KEY_TIMER, 0));
		press(MUX_KEYS, 105U, 0, 200U, 0, key_level(KEY_MIXER, 0));
		press(MUX_KEYS, 400U, 0, 80U, 0, key_level(KEY_MIXER, 0));
		run(700U);
		static const uint8_t wanted[] = {KEY_TIMER, KEY_MIXER};
		expect_keys("seconde touche pendant l'appui", wanted, 2U, (int)offset);
	}

	/* 6. Répétition : une flèche tenue se répète après 0,5 s, les autres touches non */
	restart(0, 0);
	press(MUX_KEYS, 5U, 2U, 1000U, 2U, key_level(KEY_DOWN, 0));
	run(1300U);
	expect("répétition de la flèche", key_event_count >= 6U && key_event_count <= 8U, (int)key_event_count);
	for (unsigned index = 0; index < key_event_count; ++index)
		expect("répétition : même touche", key_events[index] == KEY_DOWN, (int)index);
	restart(0, 0);
	press(MUX_KEYS, 5U, 2U, 1000U, 2U, key_level(KEY_SERVO, 0));
	run(1300U);
	{
		const uint8_t wanted = KEY_SERVO;
		expect_keys("touche de menu tenue", &wanted, 1U, 0);
	}

	/* 7. Relevés en retard : deux relevés coup sur coup à chaque passage ne valident pas une mesure de passage */
	scan_burst = 2;
	for (unsigned slope = 1; slope < sizeof slopes / sizeof slopes[0]; ++slope)
		for (unsigned offset = 0; offset < 80U; ++offset) {
			restart(offset, offset % 10U);
			press(MUX_KEYS, 5U, slopes[slope], 60U, slopes[slope], key_level(KEY_SERVO, 0));
			run(400U);
			const uint8_t wanted = KEY_SERVO;
			expect_keys("relevés doublés", &wanted, 1U, (int)(slopes[slope] * 100U + offset));
		}
	scan_burst = 1;

	/* 8. Touche tenue à la mise en marche : connue, mais sans événement avant d'avoir été relâchée */
	memset(presses, 0, sizeof presses);
	memset(press_count, 0, sizeof press_count);
	now = 0;
	scan_phase = 0;
	key_event_count = 0;
	press(MUX_KEYS, 0, 0, 500U, 0, key_level(KEY_SETUP, 0));
	press(MUX_KEYS, 700U, 0, 100U, 0, key_level(KEY_ENTER, 0));
	mux_latest[MUX_KEYS] = key_level(KEY_SETUP, 0);
	inputs_init();
	expect("touche tenue à la mise en marche : connue", inputs_key_down() == KEY_SETUP, 0);
	run(300U);
	expect("touche tenue à la mise en marche : toujours tenue", inputs_key_held(KEY_SETUP), 0);
	expect("touche tenue à la mise en marche : pas d'événement", key_event_count == 0U, 0);
	run(700U);
	{
		const uint8_t wanted = KEY_ENTER;
		expect_keys("touche après la mise en marche", &wanted, 1U, 0);
	}

	/* 9. Croix de trim : un pas par appui, jamais de retour au neutre par une mesure de passage */
	static const uint8_t trim_codes[] = {3, 9, 6, 12};
	static const int8_t trim_steps[] = {-1, 1, -1, 1};
	for (unsigned side = 0; side < 2U; ++side)
		for (unsigned which = 0; which < 4U; ++which)
			for (unsigned shift = 0; shift < 3U; ++shift)
				for (unsigned slope = 0; slope < sizeof slopes / sizeof slopes[0]; ++slope)
					for (unsigned offset = 0; offset < 80U; ++offset) {
						restart(offset, offset % 7U);
						press((uint8_t)(4U + side), 5U, slopes[slope], 60U, slopes[slope],
						      trim_level(trim_codes[which], shifts[shift]));
						run(400U);
						expect("trim : un pas", trim_event_count == 1U && trim_events[0] == trim_steps[which],
						       (int)(trim_codes[which] * 10000U + slopes[slope] * 100U + offset));
					}

	/* 10. Les deux touches d'un axe : un pas pour la première, puis le retour au neutre ; relâcher l'une des deux
	 * ne donne pas de pas */
	for (unsigned offset = 0; offset < 80U; ++offset) {
		restart(offset, offset % 10U);
		press(4U, 5U, 0, 100U, 0, trim_level(3U, 0));   /* gauche seule */
		press(4U, 105U, 0, 200U, 0, trim_level(5U, 0)); /* gauche et droite */
		press(4U, 305U, 0, 100U, 0, trim_level(9U, 0)); /* droite seule : la gauche est relâchée */
		run(700U);
		expect("trim : retour au neutre", trim_event_count == 2U && trim_events[0] == -1 && trim_events[1] == 2,
		       (int)offset);
	}

	/* 11. Trim tenu : le pas se répète */
	restart(0, 0);
	press(5U, 5U, 2U, 1000U, 2U, trim_level(12U, 0));
	run(300U);
	expect("trim tenu : touche vue", inputs_trim_keys(1U) == TRIM_UP, 0);
	run(1000U);
	expect("trim tenu : répétition", trim_event_count >= 6U && trim_event_count <= 8U, (int)trim_event_count);
	expect("trim relâché", inputs_trim_keys(1U) == 0U, 0);

	/* 12. Interrupteurs : une conversion prise pendant la bascule de G ne fait pas bouger J, sur la même voie */
	for (unsigned offset = 0; offset < 80U; ++offset) {
		restart(offset, offset % 10U);
		watched = CTRL_SWITCH_J;
		watched_min = watched_max = 0;
		glitch_channel = 0;
		glitch_from = now + 5U;
		glitch_to = now + 21U;  /* 16 ms : une conversion exactement */
		glitch_level = 1700U;   /* code 7 : J lu en bas, G au milieu */
		steady[0] = 3500U;      /* code 14 : G en haut, J au milieu */
		run(200U);
		expect("interrupteur J immobile", watched_min == 0 && watched_max == 0, (int)offset);
		expect("interrupteur G basculé", inputs_control(CTRL_SWITCH_G, 1U) == 1024, (int)offset);
		steady[0] = 3800U;
	}

	/* 13. Mesures bruitées et repos qui ne lit pas 0 (230 au clavier, 150 aux trims, tenus pour le repos par le
	 * découpage d'avant) : même résultat. Bruit de 6 pas de part et d'autre : sur la radio, la touche Servo,
	 * contact établi, redonne 2688 ou 2689 d'un appui à l'autre (relevé du 24/12/2026), et deux conversions ne
	 * concordent qu'à 16 pas près (PAD_STABLE, app/inputs.c). */
	noise = 6;
	steady[MUX_KEYS] = 200;
	steady[4] = steady[5] = 120;
	for (unsigned key = KEY_SETUP; key <= KEY_DOWN; ++key)
		for (unsigned slope = 0; slope < sizeof slopes / sizeof slopes[0]; ++slope)
			for (unsigned offset = 0; offset < 80U; ++offset) {
				restart(offset, offset % 7U);
				press(MUX_KEYS, 5U, slopes[slope], 80U, slopes[slope], key_level((key_e)key, 0));
				press(MUX_KEYS, 205U, slopes[slope], 80U, slopes[slope], key_level((key_e)key, 0));
				press(5U, 5U, slopes[slope], 80U, slopes[slope], trim_level(12U, 0));
				run(500U);
				const uint8_t wanted[] = {(uint8_t)key, (uint8_t)key};
				expect_keys("mesures bruitées", wanted, 2U, (int)(key * 10000U + slopes[slope] * 100U + offset));
				expect("trim, mesures bruitées", trim_event_count == 1U && trim_events[0] == 1,
				       (int)(slopes[slope] * 100U + offset));
			}
	noise = 0;
	steady[MUX_KEYS] = steady[4] = steady[5] = REST;

	/* 14. Contact résistif. Relevé sur la radio le 24/12/2026, page Test des organes : la touche Servo donne 2688
	 * contact établi, mais sa mesure la plus basse pendant un appui a été de 2394, 2538 ou 2614 selon l'appui. 2394
	 * est dans la plage de Chrono (2240 à 2495) : tant que la mesure monte, ce n'est pas Chrono. Même chose de plus
	 * bas, par la plage de Dossier (1728 à 2239). La touche retenue est Servo, ou aucune si l'appui s'arrête avant
	 * que le contact soit établi ; jamais une autre. */
	static const uint16_t sags[] = {294, 700};
	static const uint16_t creeps[] = {20, 40, 60, 100, 150, 200, 250};
	for (unsigned sag = 0; sag < 2U; ++sag)
		for (unsigned creep = 0; creep < sizeof creeps / sizeof creeps[0]; ++creep)
			for (unsigned offset = 0; offset < 80U; ++offset) {
				const uint8_t wanted = KEY_SERVO;
				restart(offset, offset % 7U);
				press_creeping(MUX_KEYS, 5U, sags[sag], creeps[creep], 80U, 2688U);
				run(700U);
				expect_keys("contact résistif", &wanted, 1U, (int)(sags[sag] * 10000U + creeps[creep] * 100U + offset));
				/* le doigt est retiré avant la fin : rien, plutôt qu'une autre touche */
				restart(offset, offset % 7U);
				press_creeping(MUX_KEYS, 5U, sags[sag], creeps[creep], 0, 2688U);
				run(700U);
				expect("contact résistif, appui écourté", key_event_count == 0U
				       || (key_event_count == 1U && key_events[0] == KEY_SERVO),
				       (int)(sags[sag] * 10000U + creeps[creep] * 100U + offset));
			}

	if (failures) {
		printf("test_inputs : %u vérifications ratées sur %u\n", failures, checks);
		return 1;
	}
	printf("test_inputs : %u vérifications passées\n", checks);
	return 0;
}
