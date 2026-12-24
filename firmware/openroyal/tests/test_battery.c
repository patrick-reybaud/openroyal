/*
 * OpenRoyal - test de la mesure de tension de l'accu (src/battery.h) : lissage, lecture stable, étalonnage.
 *
 * Le convertisseur est rejoué comme sur la radio : une conversion de la voie de l'accu toutes les 16 ms, sommées par
 * blocs de 16 (ce que fait l'interruption de hal.c), un bloc toutes les 256 ms. Le bruit est tiré d'un générateur
 * à graine fixe : le test rend toujours le même résultat.
 */
#include <stdio.h>
#include <stdlib.h>
#include "battery.h"

static unsigned checks, failures;

static void expect(const char *const what, const bool ok, const long detail)
{
	++checks;
	if (!ok) {
		if (++failures <= 20U)
			printf("RATÉ : %s (%ld)\n", what, detail);
	}
}

/* ------------------------------------------------------------------ radio rejouée */

static battery_filter_s filter;
static uint16_t gain;
static uint16_t sum;
static unsigned count;
static uint32_t random_state;

static void restart(void)
{
	filter = (battery_filter_s){0};
	gain = BATTERY_GAIN_NOMINAL;
	sum = 0;
	count = 0;
	random_state = 12345U;
}

/* Entier de -spread à +spread, tirage uniforme */
static int noise(const int spread)
{
	random_state = random_state * 1664525U + 1013904223U;
	return spread ? (int)((random_state >> 8U) % (unsigned)(2 * spread + 1)) - spread : 0;
}

/* Une conversion de plus (0..4095) : étage 1, puis étage 2 quand le bloc est complet */
static void convert(int value)
{
	if (value < 0)
		value = 0;
	if (value > 4095)
		value = 4095;
	if (!filter.blocks)
		battery_filter_start(&filter, (uint16_t)value);
	sum = (uint16_t)(sum + value);
	if (++count >= BATTERY_BLOCK) {
		battery_filter_block(&filter, sum);
		sum = 0;
		count = 0;
	}
}

static uint16_t read_volts(void)
{
	return battery_filter_read(&filter, gain);
}

/* Conversion idéale d'une tension en millivolts, au seizième de pas, avec le coefficient d'usine */
static double steps_of(const double millivolts)
{
	return millivolts / 10.0 * 65536.0 / BATTERY_GAIN_NOMINAL;
}

/* `seconds` de mesure d'une tension fixe (en seizièmes de pas) avec du bruit ; rend le nombre de changements de la
 * tension lue une fois la mesure établie, et range les extrêmes lus dans *low et *high */
static unsigned settle_and_watch(const unsigned fine, const int spread, const unsigned seconds, uint16_t *const low,
                                 uint16_t *const high)
{
	unsigned changes = 0;
	uint16_t last = 0;
	*low = 0xffffU;
	*high = 0;
	/* La partie fractionnaire du pas est rendue par un tramage régulier : 16 conversions dont `fine % 16` valent le
	 * pas supérieur */
	for (unsigned sample = 0; sample < (10U + seconds) * 1000U / 16U; ++sample) {
		const int base = (int)(fine / 16U) + ((sample % 16U) < (fine % 16U) ? 1 : 0);
		convert(base + noise(spread));
		const uint16_t shown = read_volts();
		if (sample < 10U * 1000U / 16U) { /* dix secondes d'établissement */
			last = shown;
			continue;
		}
		if (shown != last)
			++changes;
		last = shown;
		if (shown < *low)
			*low = shown;
		if (shown > *high)
			*high = shown;
	}
	return changes;
}

int main(void)
{
	/* 1. Sans bruit, coefficient d'usine : la valeur du firmware d'origine (lecture x 0,383), arrondie au plus près
	 * au lieu d'être tronquée */
	for (unsigned conversion = 0; conversion <= 4095U; conversion += 7U) {
		restart();
		for (unsigned sample = 0; sample < 64U; ++sample)
			convert((int)conversion);
		const unsigned before = (unsigned)(((uint32_t)conversion * 25090UL) >> 16U);
		const unsigned exact = (unsigned)(((uint32_t)conversion * 25090UL + 32768UL) >> 16U);
		const unsigned shown = read_volts();
		expect("valeur du firmware d'origine", shown == exact && shown >= before && shown <= before + 1U, (long)conversion);
	}

	/* 2. Mise en marche : la première conversion donne déjà la tension, sans montée depuis zéro (le contrôle de
	 * l'accu à 0,3 s et la coupure de protection lisent une vraie valeur) */
	restart();
	convert(1938);
	expect("première conversion", read_volts() == 742U, read_volts());
	for (unsigned sample = 1; sample < 16U; ++sample) {
		convert(1938);
		expect("avant le premier bloc", read_volts() == 742U, (long)sample);
	}
	expect("premier bloc", filter.blocks == 1U && read_volts() == 742U, read_volts());
	restart();
	expect("aucune conversion encore", read_volts() == 0U, read_volts());

	/* La tension du pont s'établit pendant les premières conversions (ici 40 %, 80 %, 95 % puis la vraie valeur) :
	 * une seconde après la mise en marche la lecture est juste, sans attendre le lissage */
	restart();
	convert(775);
	convert(1550);
	convert(1841);
	for (unsigned sample = 3; sample < 4U * BATTERY_BLOCK; ++sample)
		convert(1938);
	expect("juste après une seconde", read_volts() == 742U, read_volts());
	/* et dès le deuxième bloc, à un demi-seconde */
	restart();
	convert(775);
	for (unsigned sample = 1; sample < 2U * BATTERY_BLOCK; ++sample)
		convert(1938);
	expect("juste après une demi-seconde", read_volts() == 742U, read_volts());

	/* 3. Bruit : pour des tensions de 7,400 à 7,440 V par pas de 0,6 mV (toutes les positions par rapport aux
	 * centièmes), la tension lue ne bouge pas, même à cheval sur deux centièmes */
	static const int spreads[] = {0, 2, 4, 8};
	for (unsigned spread = 0; spread < sizeof spreads / sizeof spreads[0]; ++spread) {
		unsigned moved = 0, worst = 0, total = 0;
		for (unsigned fine = (unsigned)(steps_of(7400.0) * 16.0); fine <= (unsigned)(steps_of(7440.0) * 16.0); fine += 2U) {
			restart();
			random_state += fine;
			uint16_t low, high;
			const unsigned changes = settle_and_watch(fine, spreads[spread], 120U, &low, &high);
			const double truth = fine / 16.0 * BATTERY_GAIN_NOMINAL / 65536.0; /* centièmes de volt */
			expect("tension lue proche de la vraie", low + 1.0 >= truth && high <= truth + 1.0, (long)fine);
			expect("au plus deux centièmes voisins", high - low <= 1, (long)fine);
			if (changes)
				++moved;
			if (changes > worst)
				worst = changes;
			++total;
		}
		printf("  bruit de +-%d pas (+-%d mV) : sur %u tensions suivies 2 min, %u ont vu leur dernier chiffre changer"
		       " (%u fois au plus)\n", spreads[spread], spreads[spread] * 4, total, moved, worst);
		/* Sans bruit, rien ne bouge. Jusqu'à +-4 pas (+-16 mV), un seul changement au plus en deux minutes : la
		 * lecture, partie du mauvais côté d'une limite, passe une fois au centième voisin et y reste, sans jamais
		 * faire l'aller-retour. À +-8 pas (64 mV crête à crête), pas plus d'un changement par demi-minute. */
		expect("dernier chiffre stable", worst <= (spreads[spread] == 0 ? 0U : spreads[spread] <= 4 ? 1U : 4U),
		       spreads[spread]);
		expect("peu de tensions concernées", moved * 4U <= total, (long)moved);
	}

	/* La même mesure sans lissage (firmware jusqu'à la 0.13) : avec +-4 pas de bruit, la valeur change sans arrêt */
	{
		unsigned changes = 0;
		unsigned last = 0;
		restart();
		for (unsigned sample = 0; sample < 120U * 1000U / 16U; ++sample) {
			const unsigned shown = (unsigned)(((uint32_t)(1938 + noise(4)) * 25090UL) >> 16U);
			if (sample && shown != last)
				++changes;
			last = shown;
		}
		printf("  sans lissage, même bruit de +-4 pas : %u changements en 2 min\n", changes);
		expect("référence sans lissage", changes > 1000U, (long)changes);
	}

	/* 4. Ondulation lente : 20 mV crête à crête à 1 Hz (LED qui clignote, trames d'émission) : un centième au plus */
	{
		restart();
		uint16_t low = 0xffffU, high = 0;
		for (unsigned sample = 0; sample < 60U * 1000U / 16U; ++sample) {
			const unsigned ms = sample * 16U;
			convert((int)(steps_of(7420.0) + ((ms / 500U) & 1U ? 2.6 : -2.6) + 0.5) + noise(2));
			const uint16_t shown = read_volts();
			if (ms < 10000U)
				continue;
			if (shown < low)
				low = shown;
			if (shown > high)
				high = shown;
		}
		expect("ondulation de 20 mV", high - low <= 1, high - low);
	}

	/* 5. Écart franc (accu changé, effondrement) : pris au bloc suivant, un quart de seconde */
	restart();
	for (unsigned sample = 0; sample < 320U; ++sample)
		convert(1938); /* 7,42 V */
	expect("avant la chute", read_volts() == 742U, read_volts());
	for (unsigned sample = 0; sample < 32U; ++sample)
		convert(1541); /* 5,90 V : sous la coupure de protection */
	expect("chute franche suivie en une demi-seconde", read_volts() == 590U, read_volts());
	for (unsigned sample = 0; sample < 32U; ++sample)
		convert(2194); /* 8,40 V */
	expect("remontée franche", read_volts() == 840U, read_volts());

	/* 6. Petit écart (50 mV, sous le seuil de prise immédiate) : rejoint en moins de dix secondes, sans dépassement */
	restart();
	for (unsigned sample = 0; sample < 320U; ++sample)
		convert(1938);
	{
		uint16_t last = read_volts();
		bool monotonic = true;
		unsigned reached = 0;
		for (unsigned sample = 0; sample < 20U * 1000U / 16U; ++sample) {
			convert(1925); /* 7,37 V */
			const uint16_t shown = read_volts();
			if (shown > last)
				monotonic = false;
			if (shown == 737U && !reached)
				reached = sample * 16U;
			last = shown;
		}
		expect("petit écart rejoint", last == 737U && reached && reached < 10000U, (long)reached);
		expect("sans dépassement", monotonic, 0);
	}

	/* 7. Décharge lente (1 mV/s) : la lecture descend centième par centième, sans jamais remonter */
	restart();
	{
		uint16_t last = 0;
		bool monotonic = true;
		unsigned steps = 0;
		for (unsigned sample = 0; sample < 100U * 1000U / 16U; ++sample) {
			const double millivolts = 7420.0 - sample * 0.016;
			const double exact = steps_of(millivolts);
			/* tramage : la partie fractionnaire devient une proportion de conversions au pas supérieur */
			const int conversion = (int)exact + ((sample * 7U % 16U) < (unsigned)((exact - (int)exact) * 16.0) ? 1 : 0);
			convert(conversion + noise(2));
			const uint16_t shown = read_volts();
			if (sample > 64U) {
				if (shown > last)
					monotonic = false;
				if (shown < last)
					++steps;
			}
			last = shown;
		}
		expect("décharge : jamais de remontée", monotonic, 0);
		expect("décharge : dix centièmes en cent secondes", steps >= 9U && steps <= 10U, (long)steps);
		expect("décharge : retard d'un centième au plus", last >= 732U && last <= 733U, last);
	}

	/* 8. Étalonnage : le coefficient calculé fait lire exactement la tension donnée, cran par cran */
	for (unsigned conversion = 1500U; conversion <= 2400U; conversion += 13U) {
		restart();
		for (unsigned sample = 0; sample < 64U; ++sample)
			convert((int)conversion);
		const uint16_t factory = read_volts();
		for (int offset = -30; offset <= 30; ++offset) { /* jusqu'à 0,30 V de part et d'autre : 4 % à 7,4 V */
			const int16_t wanted = (int16_t)(factory + offset);
			gain = battery_gain_reading(battery_filter_fine(&filter), wanted);
			expect("la tension lue est celle donnée", read_volts() == (uint16_t)wanted, (long)conversion * 100 + offset);
		}
		/* un cran à la fois, dans les deux sens, comme le fait le menu */
		gain = BATTERY_GAIN_NOMINAL;
		(void)read_volts();
		for (int click = 0; click < 40; ++click) {
			const uint16_t before = read_volts();
			gain = battery_gain_reading(battery_filter_fine(&filter), (int16_t)(before + (click < 20 ? 1 : -1)));
			expect("un cran, un centième", read_volts() == before + (click < 20 ? 1 : -1), (long)conversion * 100 + click);
		}
		expect("retour au départ", read_volts() == factory, (long)conversion);
	}

	/* L'étalonnage tient sur toute la plage : coefficient réglé à 7,50 V pour une carte qui lit 3 % trop bas */
	{
		const double real_gain = BATTERY_GAIN_NOMINAL * 1.03; /* ce qu'il faudrait à cette carte */
		restart();
		for (unsigned sample = 0; sample < 64U; ++sample)
			convert((int)(750.0 * 65536.0 / real_gain + 0.5));
		expect("carte qui lit trop bas", read_volts() < 750U - 20U, read_volts());
		gain = battery_gain_reading(battery_filter_fine(&filter), 750);
		expect("étalonnée à 7,50 V", read_volts() == 750U, read_volts());
		for (unsigned centivolts = 600U; centivolts <= 900U; centivolts += 25U) {
			for (unsigned sample = 0; sample < 64U; ++sample)
				convert((int)(centivolts * 65536.0 / real_gain + 0.5));
			const int error = (int)read_volts() - (int)centivolts;
			expect("juste de 6 à 9 V", error >= -1 && error <= 1, (long)centivolts);
		}
	}

	/* 9. Bornes : coefficient limité à 25 % de part et d'autre, aucune division par zéro, réglages abîmés ignorés */
	expect("coefficient d'usine pour 0", battery_gain_checked(0) == BATTERY_GAIN_NOMINAL, 0);
	expect("coefficient hors bornes ignoré", battery_gain_checked(0xffffU) == BATTERY_GAIN_NOMINAL
	       && battery_gain_checked(BATTERY_GAIN_MIN - 1U) == BATTERY_GAIN_NOMINAL
	       && battery_gain_checked(BATTERY_GAIN_MAX + 1U) == BATTERY_GAIN_NOMINAL, 0);
	expect("coefficient dans les bornes gardé", battery_gain_checked(BATTERY_GAIN_MIN) == BATTERY_GAIN_MIN
	       && battery_gain_checked(BATTERY_GAIN_MAX) == BATTERY_GAIN_MAX && battery_gain_checked(26000U) == 26000U, 0);
	expect("pas de mesure : borne haute", battery_gain_reading(0, 742) == BATTERY_GAIN_MAX, 0);
	expect("tension demandée nulle ou négative : borne basse", battery_gain_reading(31008U, 0) == BATTERY_GAIN_MIN
	       && battery_gain_reading(31008U, -5) == BATTERY_GAIN_MIN, 0);
	expect("tension demandée énorme : borne haute", battery_gain_reading(31008U, 32767) == BATTERY_GAIN_MAX, 0);
	expect("mesure 7,42 V donnée pour 9,90 V : borne haute", battery_gain_reading(31008U, 990) == BATTERY_GAIN_MAX, 0);
	expect("mesure 7,42 V donnée pour 5,00 V : borne basse", battery_gain_reading(31008U, 500) == BATTERY_GAIN_MIN, 0);

	/* Pleine échelle : rien ne déborde, avec le plus grand coefficient permis */
	restart();
	gain = BATTERY_GAIN_MAX;
	for (unsigned sample = 0; sample < 64U; ++sample)
		convert(4095);
	expect("pleine échelle", battery_filter_fine(&filter) == 65520U && read_volts() == 1960U, read_volts());
	for (unsigned sample = 0; sample < 64U; ++sample)
		convert(0);
	expect("retour à zéro", read_volts() == 0U, read_volts());

	if (failures) {
		printf("test_battery : %u vérifications ratées sur %u\n", failures, checks);
		return 1;
	}
	printf("test_battery : %u vérifications passées\n", checks);
	return 0;
}
