/*
 * OpenRoyal - décalages sans boucle.
 *
 * Le MSP430 ne décale que d'un bit par instruction, et le compilateur rend tout décalage de plusieurs bits par un appel
 * de bibliothèque qui boucle : une centaine de cycles pour 15 bits sur 16, trois fois plus sur 32 bits. Il en met
 * aussi là où le source n'en montre pas : octet de poids fort lu dans une union, valeur absolue, division par une
 * puissance de 2. Dans ce qui tourne à chaque trame ou à chaque bande de l'écran, les décalages passent par ici, ou
 * sont remplacés par une multiplication, que le multiplieur matériel fait en quelques cycles.
 * Sur PC (tests, simulateur), les mêmes fonctions sont en C ordinaire.
 */
#ifndef BITS_H
#define BITS_H

#include <stdint.h>

/* Octet de poids fort d'un mot : échange des deux octets, une instruction */
static inline uint8_t high_byte(uint16_t word)
{
#ifdef __MSP430__
	__asm__("swpb\t%0" : "+r"(word));
	return (uint8_t)word;
#else
	return (uint8_t)(word >> 8);
#endif
}

/* value / 8, sans signe : trois décalages d'un bit */
static inline uint16_t eighth(uint16_t value)
{
#ifdef __MSP430__
	__asm__("clrc\n\trrc\t%0\n\trra\t%0\n\trra\t%0" : "+r"(value) : : "cc");
	return value;
#else
	return value >> 3;
#endif
}

/* Rotation d'un bit vers la gauche : le bit sorti par le haut rentre par le bas */
static inline uint16_t rotate_1(uint16_t value)
{
#ifdef __MSP430__
	__asm__("rla\t%0\n\tadc\t%0" : "+r"(value) : : "cc");
	return value;
#else
	return (uint16_t)(value << 1 | value >> 15);
#endif
}

/* Les deux octets d'un mot échangés : une instruction */
static inline uint16_t swap_bytes(uint16_t value)
{
#ifdef __MSP430__
	__asm__("swpb\t%0" : "+r"(value));
	return value;
#else
	return (uint16_t)(value << 8 | value >> 8);
#endif
}

/* Quartet de poids fort d'un octet : quatre décalages d'un bit */
static inline uint8_t high_nibble(const uint8_t byte)
{
#ifdef __MSP430__
	uint16_t value = byte & 0xf0U;
	__asm__("rra\t%0\n\trra\t%0\n\trra\t%0\n\trra\t%0" : "+r"(value) : : "cc");
	return (uint8_t)value;
#else
	return (uint8_t)(byte >> 4);
#endif
}

/* Quartet de poids faible d'un octet monté en poids fort : quatre décalages d'un bit */
static inline uint8_t nibble_up(const uint8_t byte)
{
#ifdef __MSP430__
	uint16_t value = byte;
	__asm__("rla\t%0\n\trla\t%0\n\trla\t%0\n\trla\t%0" : "+r"(value) : : "cc");
	return (uint8_t)value;
#else
	return (uint8_t)(byte << 4);
#endif
}

/* Bits 8 à 23 de value : value / 256 pour une valeur sans signe de moins de 2^24, ou la partie entière par défaut de
 * value / 256, à lire comme un entier signé, pour une valeur signée de -2^23 à 2^23 - 1 */
static inline uint16_t shift_8(const uint32_t value)
{
#ifdef __MSP430__
	uint16_t high = (uint16_t)(value >> 16);
	__asm__("swpb\t%0" : "+r"(high)); /* octet 2 en poids fort */
	return (uint16_t)(high & 0xff00U) | high_byte((uint16_t)value);
#else
	return (uint16_t)(value >> 8);
#endif
}

#endif
