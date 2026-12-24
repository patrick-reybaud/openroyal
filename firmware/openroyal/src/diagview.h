/*
 * OpenRoyal - écran de diagnostic graphique : la façade de la radio, chaque organe à sa place, animé en direct.
 * Sans dépendance matérielle : se compile aussi sur PC (aperçu par `make preview`).
 */
#ifndef DIAGVIEW_H
#define DIAGVIEW_H

#include <stdint.h>

#define DIAG_MUX_CODES 7U /* voies 0 à 6 du multiplexeur : interrupteurs, trims, clavier */

typedef struct {
	uint16_t stick[4];   /* H1 (A2), V1 (A1), H2 (A0), V2 (A3) : 0..4095 */
	uint16_t slider[2];  /* A5, A4 : 0..4095 */
	uint16_t mux_raw[DIAG_MUX_CODES];
	int16_t encoder[2];  /* crans cumulés */
	uint16_t centivolts; /* tension batterie, en 10 mV */
} diag_inputs_s;

/* Code 0..15 d'une voie du multiplexeur, avec les seuils du firmware d'origine 1.40 */
uint8_t diag_mux_code(uint8_t channel, uint16_t raw);

/* À appeler une fois par image, avant le dessin : repère la dernière voie du multiplexeur qui a changé */
void diag_track(const diag_inputs_s *inputs);

/* Dessine la scène dans la page courante de gfx */
void diag_draw(const diag_inputs_s *inputs);

#endif
