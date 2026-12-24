/*
 * OpenRoyal - chaîne de commande : fonctions de commande -> mixages libres -> servos.
 * Module sans dépendance matérielle : il se compile aussi sur PC pour les tests.
 */
#ifndef MIXER_H
#define MIXER_H

#include "model.h"

/* Interrupteurs logiques utilisés par la chaîne de commande (liste d'attribution, notice § 22.1) */
#define MIX_SWITCH_DR_AILERON   0x01U
#define MIX_SWITCH_DR_ELEVATOR  0x02U
#define MIX_SWITCH_DR_RUDDER    0x04U
#define MIX_SWITCH_COMBI        0x08U
#define MIX_SWITCH_THROTTLE_CUT 0x10U
#define MIX_SWITCH_MIX1         0x20U
#define MIX_SWITCH_MIX2         0x40U
#define MIX_SWITCH_MIX3         0x80U

typedef struct mix_inputs {
	int16_t control[FN_COUNT]; /* -1024..+1024 ; gaz et aérofreins : -1024 = position de repos */
	uint8_t switches;          /* MIX_SWITCH_* */
	uint8_t phase;             /* phase de vol demandée, 0..3 */
	bool throttle_hold;        /* contrôle des gaz non levé : les gaz restent au ralenti */
} mix_inputs_s;

typedef struct mix_state {
	int32_t slow[SLOW_COUNT]; /* valeurs lissées, en 1/64 d'unité de commande */
	uint16_t fade;            /* avancement du passage de phase, 0..1024 */
	uint8_t phase;            /* phase active */
	uint8_t previous;         /* phase quittée, tant que fade < 1024 */
	bool phase_refused;       /* la phase demandée est verrouillée */
	bool started;
} mix_state_s;

/* À appeler au changement de modèle : la première exécution partira des valeurs courantes, sans lissage */
void mix_reset(mix_state_s *state);

/*
 * Calcule les MODEL_SERVOS sorties (-CMD_LIMIT..+CMD_LIMIT, 1024 = 100 %).
 * `definitions` est la table globale des MIXER_DEFINITIONS mixages libres ; `elapsed_ms` le temps écoulé
 * depuis l'appel précédent.
 */
void mix_run(mix_state_s *state, const model_s *model, const mixer_definition_s *definitions,
             const mix_inputs_s *inputs, uint16_t elapsed_ms, int16_t *outputs);

/* Éléments exposés pour les tests et pour l'affichage des courbes dans les menus */
int16_t mix_expo(int16_t value, int8_t expo);
int16_t mix_part(uint8_t type, int16_t value, int8_t a, int8_t b);
int16_t mix_servo_curve(const servo_settings_s *servo, int16_t value);
int16_t mix_trim(int8_t steps, uint8_t step_index);

#endif
