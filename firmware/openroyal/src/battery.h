/*
 * OpenRoyal - tension de l'accu de l'émetteur : lissage de la mesure, étalonnage, affichage stable.
 *
 * La tension arrive par un pont diviseur sur la voie 7 du multiplexeur, convertie sur 12 bits toutes les 16 ms avec
 * le 3,3 V de la carte pour référence. Une conversion seule suit tout ce qui tire sur l'accu (émission du module HF,
 * buzzer, LED) et tout ce qui agite le 3,3 V ; un pas du convertisseur vaut 4 mV, et l'écran montre le centième de
 * volt. La mesure passe donc par trois étages :
 *
 *   1. bloc     somme de BATTERY_BLOCK conversions, faite dans l'interruption du convertisseur (hal.c) : une moyenne
 *               toutes les 256 ms, au seizième de pas
 *   2. lissage  passe-bas du premier ordre sur ces blocs, constante de temps de 2 s ; un écart franc (accu changé,
 *               alimentation de laboratoire réglée, effondrement de l'accu) est pris aussitôt, de même que les blocs
 *               de la première seconde, pendant laquelle la tension du pont s'établit
 *   3. lecture  conversion en centièmes de volt par le coefficient d'étalonnage, avec une hystérésis d'un quart de
 *               centième : le dernier chiffre ne bat pas quand la tension est à cheval sur deux valeurs
 *
 * Étalonnage : centièmes de volt = conversion x coefficient / 65536. Le coefficient d'usine est celui du firmware
 * d'origine (x 0,383, soit 15,68 V à pleine échelle) ; le vrai dépend des résistances du pont et du régulateur 3,3 V
 * de chaque carte. Il se règle sur la radio en donnant la tension lue au voltmètre (Setup > Émetteur > Tension accu)
 * et s'enregistre avec les réglages.
 *
 * Fonctions pures, les mêmes sur la radio, dans le simulateur et dans les tests (tests/test_battery.c).
 */
#ifndef BATTERY_H
#define BATTERY_H

#include <stdbool.h>
#include <stdint.h>
#include "mcu.h"

/* Sans elle (MSP430F149, où la flash manque) : dernière conversion et coefficient d'usine, comme avant la 0.14 */
#ifndef BATTERY_FILTER
#define BATTERY_FILTER MCU_F2618
#endif

#define BATTERY_BLOCK 16U /* conversions par bloc : leur somme tient sur 16 bits (16 x 4095 = 65520) */

#define BATTERY_GAIN_NOMINAL 25090U /* x 0,383 */
#define BATTERY_GAIN_MIN     18818U /* -25 % : au-delà, ce n'est plus un écart de composants */
#define BATTERY_GAIN_MAX     31362U /* +25 % */
#define BATTERY_VOLTS_MAX    2000   /* centièmes de volt : plus haute tension qu'on puisse donner à l'étalonnage */

#define BATTERY_SETTLE       4U                    /* blocs pris tels quels à la mise en marche : une seconde */
#define BATTERY_SMOOTH_SHIFT 3U                    /* lissage sur 2^3 blocs : constante de temps de 2 s */
#define BATTERY_JUMP         (52U * BATTERY_BLOCK) /* écart pris aussitôt : 52 pas du convertisseur, soit 0,2 V */
#define BATTERY_HYSTERESIS   12U /* seizièmes de centième : la valeur rendue change au-delà de 0,75 centième d'écart */

typedef struct battery_filter {
	uint32_t smooth; /* somme d'un bloc, lissée, x 256 */
	uint16_t shown;  /* dernière tension rendue, en centièmes de volt */
	uint8_t blocks;  /* blocs reçus depuis la mise en marche, compte arrêté à BATTERY_SETTLE */
} battery_filter_s;

/* Coefficient utilisable : celui d'usine pour 0 (jamais étalonné) ou pour une valeur hors bornes (réglages abîmés) */
static inline uint16_t battery_gain_checked(const uint16_t gain)
{
	return gain >= BATTERY_GAIN_MIN && gain <= BATTERY_GAIN_MAX ? gain : BATTERY_GAIN_NOMINAL;
}

/* Avant le premier bloc (premier quart de seconde) : la dernière conversion en tient lieu */
static inline void battery_filter_start(battery_filter_s *const filter, const uint16_t conversion)
{
	if (!filter->blocks)
		filter->smooth = (uint32_t)conversion * (BATTERY_BLOCK * 256UL);
}

/* Étage 2 : un bloc de plus, somme de BATTERY_BLOCK conversions */
static inline void battery_filter_block(battery_filter_s *const filter, const uint16_t block)
{
	const int32_t target = (int32_t)block * 256L;
	const int32_t gap = target - (int32_t)filter->smooth;
	if (filter->blocks < BATTERY_SETTLE) {
		++filter->blocks;
		filter->smooth = (uint32_t)target;
	} else if (gap > (int32_t)BATTERY_JUMP * 256L || gap < -(int32_t)BATTERY_JUMP * 256L)
		filter->smooth = (uint32_t)target;
	else
		filter->smooth = (uint32_t)((int32_t)filter->smooth + gap / (1L << BATTERY_SMOOTH_SHIFT));
}

/* Mesure lissée, en seizièmes de pas du convertisseur (0..65520) */
static inline uint16_t battery_filter_fine(const battery_filter_s *const filter)
{
	return (uint16_t)(filter->smooth >> 8U);
}

/* Tension en seizièmes de centième de volt */
static inline uint16_t battery_scale(const uint16_t fine, const uint16_t gain)
{
	return (uint16_t)(((uint32_t)fine * gain) >> 16U);
}

/* Étage 3 : tension en centièmes de volt. La valeur rendue ne change que si la mesure s'en écarte franchement. */
static inline uint16_t battery_filter_read(battery_filter_s *const filter, const uint16_t gain)
{
	const uint16_t volts = battery_scale(battery_filter_fine(filter), gain);
	const uint16_t centre = (uint16_t)(filter->shown * 16U);
	if (volts > centre + BATTERY_HYSTERESIS || volts + BATTERY_HYSTERESIS < centre)
		filter->shown = (uint16_t)((volts + 8U) >> 4U);
	return filter->shown;
}

/* Coefficient qui fait lire `centivolts` à cette mesure (battery_filter_fine), borné à 25 % de part et d'autre de
 * celui d'usine */
static inline uint16_t battery_gain_reading(const uint16_t fine, const int16_t centivolts)
{
	uint32_t wanted = 1U;
	if (centivolts > BATTERY_VOLTS_MAX)
		wanted = BATTERY_VOLTS_MAX;
	else if (centivolts > 1)
		wanted = (uint32_t)centivolts;
	if (!fine)
		return BATTERY_GAIN_MAX;
	const uint32_t gain = ((wanted << 20U) + fine / 2U) / fine;
	if (gain < BATTERY_GAIN_MIN)
		return BATTERY_GAIN_MIN;
	return gain > BATTERY_GAIN_MAX ? BATTERY_GAIN_MAX : (uint16_t)gain;
}

#endif
