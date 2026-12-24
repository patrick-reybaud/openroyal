/*
 * OpenRoyal - état et logique du firmware complet (voilure fixe) : réglages, modèle courant, chaîne de commande,
 * chronomètres, sons, liaison CRSF. Sans dépendance matérielle directe : passe par platform.h.
 */
#ifndef APP_H
#define APP_H

#include "inputs.h"
#include "telemetry.h"
#include "../src/battery.h"
#include "../src/crsf.h"

#define APP_VERSION "0.19"

#define SET_THROTTLE_CHECK 0x01U
/* 0x02 : ancien HF-Check, à ON dans les réglages d'usine jusqu'à la 0.13. Ignoré depuis la 0.15, pour qu'une radio
 * réglée avant émette dès la mise en marche, comme une radio neuve. Ne pas réutiliser ce bit. */
#define SET_HF_CHECK       0x08U /* confirmation avant d'émettre : option du menu Liaison, à OFF d'usine */
#define SET_CALIBRATED     0x04U /* manches et curseurs étalonnés par la page guidée : sinon, demandé au démarrage */
#define CONTRAST_MIN 0x09
#define CONTRAST_MAX 0x19

typedef struct settings {
	char owner[MODEL_NAME_LENGTH] FIXED_TEXT;
	uint8_t contrast;      /* CONTRAST_MIN..CONTRAST_MAX */
	uint8_t sound;         /* sound_mode_e */
	uint8_t flags;         /* SET_* */
	uint8_t battery_alarm; /* dixièmes de volt, 60..80 */
	uint8_t crsf_rate;     /* 0..3 : 50, 100, 150, 250 Hz */
	uint8_t model;         /* mémoire courante, 0..STORE_MODELS-1 */
	uint8_t lq_alarm;      /* seuil de qualité de liaison en %, 0 = pas d'alarme */
	uint8_t edited_list;   /* liste d'attribution affichée dans le menu Setup */
	uint16_t minutes;      /* compteur de l'émetteur */
	uint16_t pin;          /* code PIN + 1 ; 0 = pas de code : toute modification est libre */
	calibration_s calibration;
	assignment_s list[ASSIGNMENT_LISTS];
#if BATTERY_FILTER
	/* Ajouté par la version 0.14. Les réglages d'une version antérieure, plus courts, se relisent : ce qui suit `list`
	 * y prend la valeur zéro (app_init). Tout nouveau réglage s'ajoute donc ici, à la fin, avec zéro pour valeur
	 * d'usine. Rien de tel sur le MSP430F149, dont les réglages gardent leur taille. */
	uint16_t battery_gain; /* coefficient d'étalonnage de la tension de l'accu (../src/battery.h) ; 0 : celui d'usine */
#endif
} settings_s;
#define SETTINGS_SIZE_MIN 204U /* taille des réglages jusqu'à la version 0.13 : jusqu'à `list` compris */

typedef enum { SOUND_BATTERY, SOUND_TRIM, SOUND_TIMERS, SOUND_ALL } sound_mode_e;
typedef enum { TIMER_WINDOW, TIMER_SUM, TIMER_INTERVAL, TIMER_COUNT } timer_e;

/* Réglages d'un modèle propres au firmware complet, enregistrés à la suite de model_s */
typedef struct digi_assignment {
	uint8_t menu, row, a, b; /* élément de menu réglé par le digi-adjusteur ; menu = DIGI_NONE : libre */
} digi_assignment_s;
#define DIGI_NONE 0xffU
typedef struct model_extra {
	digi_assignment_s digi[2]; /* 0 = gauche, 1 = droit */
	uint8_t reserved[8];
} model_extra_s;

typedef struct app_state {
	mix_inputs_s inputs;
	mix_state_s mix;
	int16_t output[MODEL_SERVOS];  /* sorties de la chaîne de commande */
	uint16_t timer[TIMER_COUNT];   /* secondes */
	bool timer_running[TIMER_COUNT];
	bool hf_on;                    /* émission en cours */
	bool hf_wait;                  /* HF-Check : en attente de confirmation */
	bool starting;                 /* écran de démarrage : rien n'est émis avant la fin de l'autotest */
	bool hf_blocked;               /* mise en marche sans émission (touche Setup tenue) : rien avant l'arrêt */
	bool factory_settings;         /* pas de réglages lisibles à la mise en marche : réglages d'usine */
	bool model_replaced;           /* la mémoire en service ne s'est pas relue : une autre a pris sa place */
	bool link_up;                  /* un récepteur répond : statistiques récentes, qualité de liaison non nulle */
	bool module_up;                /* le module HF répond sur sa liaison série */
	bool battery_low;
	bool model_dirty, settings_dirty;
	bool store_error;              /* un enregistrement a échoué */
	bool restarted;                /* redémarrage par le chien de garde : reprise sans contrôles de mise en marche */
	bool unlocked;                 /* code PIN saisi depuis la mise en marche */
	uint8_t control_ms, loop_ms;   /* durées maximales relevées : un calcul des voies, un tour de boucle */
	uint8_t servo_test;            /* 0 = arrêté, sinon durée d'un aller en secondes */
	bool organ_test;               /* page de test des organes : les touches de trim ne règlent rien */
	crsf_link_stats_s link;
	crsf_battery_s battery;
	bool battery_valid;
	telemetry_s telemetry;
	uint16_t crc_errors;
} app_state_s;

extern settings_s settings;
extern model_s model;
extern model_extra_s model_extra;
extern app_state_s app;
extern mixer_definition_s mixer_edit; /* copie de travail de la définition en cours d'édition */

const mixer_definition_s *mixer_definitions(void);
void mixer_edit_load(uint8_t index);
void mixer_edit_save(uint8_t index);

void app_init(void);         /* charge réglages et modèle ; la zone de stockage doit être prête */
void app_resume(void);       /* après app_init, redémarrage par le chien de garde : émission reprise sans contrôles */
void app_started(bool silent); /* fin de l'écran de démarrage ; `silent` : pas d'émission jusqu'à l'arrêt */
void app_first_start(void);  /* zone vierge : réglages d'usine */
void app_control(void);      /* à la cadence d'émission : axes, chaîne de commande, trame des voies, télémétrie */
void app_run(void);          /* toutes les 10 ms : touches, interrupteurs, trims, sons, chronomètres, alarmes */
void app_idle(void);         /* à chaque tour de boucle : avance l'enregistrement en cours, une tranche à la fois */
void app_save(void);         /* demande l'enregistrement de ce qui a changé (fait par app_idle) */
void app_shutdown(void);

bool model_exists(uint8_t memory);
const char *model_name(uint8_t memory); /* MODEL_NAME_LENGTH caractères, ou NULL */
void model_select(uint8_t memory);
bool model_create(uint8_t memory, uint8_t template_id, uint8_t order, uint8_t stick_mode, uint8_t list);
bool model_copy(uint8_t from, uint8_t to);
void model_erase(uint8_t memory);

/* Trim de la fonction pilotée par un manche (CTRL_STICK_*) dans la liste d'attribution du modèle, ou NULL */
int8_t *trim_of_organ(uint8_t organ);
bool throttle_centered(void);

void hf_confirm(void);       /* lève le HF-Check */
void link_bind(void);        /* demande au module de passer en appairage */
void throttle_release(void); /* lève le contrôle des gaz */
void timers_reset(void);
void sound_beeps(uint8_t count, uint16_t hertz, uint8_t category);
void sound_click(void); /* « tic » très discret d'un cran de digi-adjusteur, si « Sons » vaut « Tout » */

extern const uint16_t crsf_rates[4];

#endif
