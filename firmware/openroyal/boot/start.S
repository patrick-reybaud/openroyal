/*
 * OpenRoyal - chargeur : point d'entrée au reset, relais des interruptions, table des vecteurs.
 *
 * Les vecteurs du microcontrôleur sont dans le dernier segment de la flash basse, celui du chargeur. Chaque
 * interruption y arrive sur un relais d'une instruction, qui saute à l'adresse rangée dans la table de vecteurs de
 * l'application (MAP_APP_VECTORS, même ordre que la table du microcontrôleur). Coût : 3 cycles par interruption.
 * Le chargeur lui-même n'autorise aucune interruption.
 */
#include "../src/flashmap.h"

	.section .text.start, "ax", @progbits
	.global _start
	.type _start, @function
_start:
	mov.w	#0x5a80, &0x0120		; chien de garde arrêté
	mov.w	#MAP_RAM_END, r1		; pile en haut de la RAM
	mov.w	&MAP_BOOT_REQUEST, r12		; demande laissée en RAM, lue puis effacée
	mov.w	&MAP_BOOT_REQUEST + 2, r13
	clr.w	&MAP_BOOT_REQUEST
	clr.w	&MAP_BOOT_REQUEST + 2
	bra	#boot_main

	.section .text.relay, "ax", @progbits
	.macro	relay number
relay_\number:
	mov.w	&(MAP_APP_VECTORS + 2 * \number), r0
	.endm
	.irp	number, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30
	relay	\number
	.endr

	.section .vectors, "a", @progbits
	.irp	number, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30
	.word	relay_\number
	.endr
	.word	_start				; vecteur de reset
