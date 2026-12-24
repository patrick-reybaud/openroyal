/*
 * OpenRoyal - page « Test des organes » : ce que l'utilisateur a manœuvré depuis qu'il y est entré, et son dessin sur
 * l'écran Sharp LS027B7DH01, qui reprend la façade de la radio (ui_test.c). Le suivi lui-même est dans ui.c.
 */
#ifndef UI_TEST_H
#define UI_TEST_H

#include "inputs.h"

typedef struct test_organs {
	uint16_t start[CALIBRATED_AXES]; /* mesure brute de chaque axe (ordre de inputs_axis) à l'entrée dans la page, */
	uint16_t low[CALIBRATED_AXES];   /* puis la plus petite et la plus grande vues depuis */
	uint16_t high[CALIBRATED_AXES];
	uint8_t axis[CALIBRATED_AXES];  /* butées atteintes : bit 0 bas ou gauche, bit 1 haut ou droite */
	uint8_t lever[10];              /* positions vues d'un interrupteur : bit 0 bas, bit 1 milieu, bit 2 haut */
	uint16_t keys;                  /* bit k : la touche k (key_e) a été vue enfoncée */
	uint8_t trims;                  /* TRIM_* de la croix gauche, et de la croix droite décalés de 4 bits */
	uint8_t knobs;                  /* bits 0 et 1 : digi-adjusteur gauche, droit tourné ; bits 2 et 3 : enfoncé */
	uint8_t turns[2];               /* crans tournés par chaque digi-adjusteur, pour le repère de son dessin */
	uint16_t pad_low, pad_high;     /* mesure brute du clavier pendant le dernier appui : la plus petite, la plus
	                                 * grande ; 0 et 0 tant qu'aucune touche n'a été enfoncée */
	uint16_t pad_kept;              /* celle qui a fait retenir la touche ; 0 si le contact n'a rien fait retenir */
	bool pad_down;                  /* une touche du clavier fait contact */
	bool calibrated;                /* à l'entrée dans la page : étalonnage fait et cohérent. Manches et curseurs sont
	                                 * alors montrés à leur place étalonnée, sinon d'après leur mesure brute */
} test_organs_s;

#define TEST_AXIS_LOW  1U
#define TEST_AXIS_HIGH 2U
#define TEST_LEVER_DOWN   1U
#define TEST_LEVER_MIDDLE 2U
#define TEST_LEVER_UP     4U

/* Dessin de la page aux points de l'écran Sharp ; `left` : nombre d'organes qui n'ont pas encore répondu */
void ui_test_draw(const test_organs_s *organs, uint8_t left);

#endif
