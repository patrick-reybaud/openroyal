/*
 * OpenRoyal - entrées : organes de la radio -> touches, interrupteurs logiques et fonctions de commande.
 *
 * La table des organes (voies du multiplexeur, bits, codes du clavier, sens des axes) vient du relevé fait sur la
 * radio avec l'écran de diagnostic. Elle est regroupée dans inputs.c, section « carte » : ce qui y reste marqué [S]
 * est une supposition.
 */
#ifndef INPUTS_H
#define INPUTS_H

#include "../src/mixer.h"

typedef enum {
	KEY_NONE,
	KEY_SETUP, KEY_CONTROL, KEY_MIXER, KEY_SERVO, KEY_TIMER, KEY_MEMORY, /* rangée du haut */
	KEY_ASSIGN, KEY_CLEAR, KEY_ENTER, KEY_UP, KEY_DOWN                   /* rangée du bas */
} key_e;

/* Organes utilisables comme source d'une fonction de commande ou comme interrupteur */
typedef enum {
	CTRL_NONE,
	CTRL_STICK_AILERON, CTRL_STICK_ELEVATOR, CTRL_STICK_RUDDER, CTRL_STICK_THROTTLE, /* selon le mode 1 à 4 */
	CTRL_SLIDER_E, CTRL_SLIDER_F,
	CTRL_SWITCH_G, CTRL_SWITCH_H, CTRL_SWITCH_I, CTRL_SWITCH_J, CTRL_SWITCH_K,
	CTRL_SWITCH_L, CTRL_SWITCH_M, CTRL_SWITCH_N, CTRL_SWITCH_O, CTRL_SWITCH_P,
	CTRL_COUNT
} control_e;
#define CTRL_REVERSED 0x80U /* fonction : sens inversé ; interrupteur : actif en position basse */
#define CTRL_MASK     0x1fU

/* Interrupteurs logiques d'une liste d'attribution (notice § 14.3) */
typedef enum {
	LSW_DR_AILERON, LSW_DR_ELEVATOR, LSW_DR_RUDDER, LSW_COMBI, LSW_THROTTLE_CUT,
	LSW_MIX1, LSW_MIX2, LSW_MIX3,
	LSW_PHASE_MAIN,  /* actif : phase 4 */
	LSW_PHASES_123,  /* interrupteur 3 positions : phases 1, 2, 3 */
	LSW_TIMER_WINDOW, LSW_TIMER_SUM, LSW_TIMER_INTERVAL,
	LSW_TEACHER,
	LSW_COUNT
} logic_switch_e;

#define ASSIGNMENT_LISTS 5U
typedef struct assignment {
	uint8_t control[FN_COUNT]; /* control_e | CTRL_REVERSED, par fonction de commande */
	uint8_t logic[LSW_COUNT];  /* control_e | CTRL_REVERSED, par interrupteur logique */
} assignment_s;

#define CALIBRATED_AXES 6U /* H1, V1, H2, V2, curseur E, curseur F */
typedef struct calibration {
	uint16_t low[CALIBRATED_AXES], center[CALIBRATED_AXES], high[CALIBRATED_AXES];
} calibration_s;

void inputs_init(void);
/* À appeler toutes les 10 ms : touches, interrupteurs, trims, axes. Touches, trims et interrupteurs ne suivent que
 * les conversions nouvelles de leur voie (une toutes les 16 ms) : un appui est retenu en 16 à 42 ms. */
void inputs_scan(void);
void inputs_sample(void);               /* axes seuls, à la cadence d'émission */

key_e inputs_key(void);                 /* appui (avec répétition sur les flèches), KEY_NONE sinon */
bool inputs_key_held(key_e key);
key_e inputs_key_down(void);            /* touche enfoncée à l'instant, KEY_NONE sinon */
int8_t inputs_turn(uint8_t knob);       /* crans du digi-adjusteur (0 = gauche, 1 = droit) depuis le dernier appel */
bool inputs_knob_pressed(uint8_t knob); /* front d'appui */

int16_t inputs_axis(uint8_t axis);      /* axe étalonné, -1024..+1024, positif à droite ou en haut */
int16_t inputs_control(uint8_t control, uint8_t stick_mode); /* organe (control_e | CTRL_REVERSED) */
bool inputs_logic(const assignment_s *list, logic_switch_e logic, uint8_t stick_mode);
uint8_t inputs_moved(void);             /* organe manœuvré à l'instant (sélection rapide), CTRL_NONE sinon */

/* Organe (CTRL_STICK_*) tenu par l'axe 0..3 d'un manche (H gauche, V gauche, H droit, V droit) dans ce mode */
uint8_t stick_organ(uint8_t stick_mode, uint8_t axis);

/* Trims : manche concerné, 0..3 dans l'ordre CTRL_STICK_AILERON..THROTTLE, et sens -1/+1, ou 0 ; `reset` : appui des
 * deux touches */
int8_t inputs_trim(uint8_t stick_mode, uint8_t *axis, bool *reset);

/* Interrupteur 0..9 (G à P) : nombre de positions, 2 ou 3. Sa position se lit par inputs_control(CTRL_SWITCH_G + n) */
uint8_t inputs_switch_positions(uint8_t index);
/* Croix de trim (0 = gauche, 1 = droite) : touches enfoncées à l'instant, TRIM_* réunis */
#define TRIM_LEFT  0x01U
#define TRIM_RIGHT 0x02U
#define TRIM_DOWN  0x04U
#define TRIM_UP    0x08U
uint8_t inputs_trim_keys(uint8_t side);

/*
 * Étalonnage. `calibration_start` part de la position du moment, puis `calibration_track`, appelé à chaque passe,
 * élargit les butées à ce qu'il voit et tient pour neutre la position du moment. C'est la page (ui.c) qui décide de
 * ce qu'elle en retient : sur le MSP430F2618 elle relève d'abord les butées, puis, dans un second temps, les neutres,
 * organes posés là où doit être leur zéro ; sur le MSP430F149, faute de place, un seul relevé, où le neutre est la
 * position à l'instant de la validation.
 * Les tableaux de calibration_s suivent l'ordre des mesures (adc_input) : manche droit horizontal, manche gauche
 * vertical, manche gauche horizontal, manche droit vertical, curseur E, curseur F.
 * Un axe est bon quand sa course dépasse CALIBRATION_SIDE_MIN de chaque côté du neutre. Le neutre n'a pas à être au
 * milieu de la course : c'est la place que l'utilisateur lui a donnée (jusqu'à la version 0.15, le plus petit côté
 * devait faire au moins la moitié du plus grand). Sinon : AXIS_SHORT si l'organe n'a presque pas bougé (course
 * totale sous deux fois ce minimum), AXIS_OFF_CENTER si le neutre est trop près d'une butée (butée jamais atteinte,
 * ou organe sans rappel laissé en bout de course).
 */
#define CALIBRATION_SIDE_MIN 250U /* pas du convertisseur ; relevé sur la radio : 480 à 510 pour un manche */
enum { AXIS_GOOD, AXIS_SHORT, AXIS_OFF_CENTER };
void calibration_default(calibration_s *calibration);
void calibration_start(calibration_s *calibration);
void calibration_track(calibration_s *calibration);
uint8_t calibration_axis(const calibration_s *calibration, uint8_t measure); /* AXIS_* */
uint8_t calibration_faulty(const calibration_s *calibration); /* première mesure à refaire + 1, 0 si tout est bon */
void inputs_use_calibration(const calibration_s *calibration);
extern const char *const measure_names[CALIBRATED_AXES]; /* « Manche gauche horiz. » */
extern const char measure_labels[CALIBRATED_AXES][6];     /* « G hor » */
/* Mesure d'un axe (index de adc_input, ordre de calibration_s) ; *reversed : la mesure décroît quand l'organe va à
 * droite ou en haut */
uint8_t inputs_axis_measure(uint8_t axis, bool *reversed);

void assignment_default(assignment_s *list, uint8_t index);

/* Remplit les entrées de la chaîne de commande pour le modèle courant */
void inputs_to_mixer(const model_s *model, const assignment_s *list, mix_inputs_s *inputs);

extern const char control_names[CTRL_COUNT][4];

#endif
