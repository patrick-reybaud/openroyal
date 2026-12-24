/*
 * OpenRoyal - données d'un modèle et définitions globales (mixages libres).
 *
 * Le découpage reprend celui de la ROYALpro (notice § 11 et 14 à 19) : fonctions de commande, mixages libres
 * définis globalement et réglés par modèle, phases de vol, étalonnage des servos par courbe.
 * Voir spec/FEATURES_ROYALPRO.md. Module sans dépendance matérielle : il se compile aussi sur PC.
 */
#ifndef MODEL_H
#define MODEL_H

#include <stdbool.h>
#include <stdint.h>
#include "mcu.h"

/* Types de modèles ajoutés après la 0.17 : voilier et bateau de course, et la pelleteuse qui prend le rang et le
 * mixage du char. Absents du MSP430F149, dont la flash est pleine : il garde les douze types de la 0.17. */
#ifndef MODEL_TYPES_MORE
#define MODEL_TYPES_MORE MCU_F2618
#endif

#define CMD_FULL  1024 /* +100 % */
#define CMD_LIMIT 1229 /* borne absolue d'une sortie : 120 % */

#define MODEL_NAME_LENGTH 16U
#define MODEL_SERVOS      16U /* voies CRSF ; la ROYALpro 12 en gère 12 */
#define MODEL_MIXERS      5U  /* mixages libres utilisables par modèle */
#define MIXER_PARTS       5U
#define MIXER_DEFINITIONS 14U
#define MIXER_NAME_LENGTH 8U
#define FLIGHT_PHASES     4U
#define TRIM_STEPS        20  /* crans de trim de part et d'autre du neutre */

/* Texte de longueur fixe, complété par des espaces ou des zéros, sans zéro final garanti */
#define FIXED_TEXT __attribute__((nonstring))

/* Fonctions de commande (« éléments de commande » de la ROYALpro, voilure fixe) */
typedef enum function {
	FN_NONE,
	FN_AILERON,
	FN_ELEVATOR,
	FN_RUDDER,
	FN_THROTTLE, /* position de repos = ralenti = -100 % */
	FN_SPOILER,  /* position de repos = rentrés = -100 % */
	FN_FLAP,
	FN_GEAR,
	FN_TOW,
	FN_BRAKE,
	FN_GYRO,
	FN_MIXTURE,
	FN_AUX1,
	FN_AUX2,
	FN_COUNT
} function_e;

/* Source d'une part de mixage : fonction, éventuellement prise avant le trim (« Prof.-Tr », « Gaz -Tr ») */
#define SOURCE_NO_TRIM  0x80U
#define SOURCE_FUNCTION 0x1fU

/* Source d'un servo : rien, une fonction, ou l'un des mixages du modèle */
#define SERVO_SOURCE_MIXER 0x40U /* + rang 0..MODEL_MIXERS-1 */

/* Mode de fonctionnement d'une part de mixage (notice § 14.2.2) ; a et b sont les deux valeurs réglées par modèle */
typedef enum part_type {
	PART_SYMMETRIC,       /* b = course */
	PART_SYMMETRIC_OFFSET,/* a = décalage du neutre, b = course */
	PART_SYMMETRIC_DEAD,  /* a = point mort, b = course */
	PART_ASYMMETRIC,      /* a = course côté positif, b = course côté négatif */
	PART_ONE_SIDED,       /* b = course, depuis la position de repos */
	PART_ONE_SIDED_OFFSET,/* a = position au repos, b = position en butée */
	PART_ONE_SIDED_DEAD,  /* a = point mort, b = course */
	PART_ONE_SIDED_CURVE  /* a = valeur à mi-course, b = valeur en butée */
} part_type_e;

/* Interrupteur d'une part de mixage (notice § 14.2.3) */
typedef enum part_switch {
	PART_ON,
	PART_MIX1,
	PART_MIX2,
	PART_MIX3,
	PART_OFF,
	PART_MIX1_INVERTED,
	PART_MIX2_INVERTED,
	PART_MIX3_INVERTED
} part_switch_e;

#define PART_TYPE_MASK   0x0fU
#define PART_ALTERNATE   0x10U /* option « 2 » : sens inversé d'un servo au suivant */
#define PART_SWITCH_SHIFT 5U
#define PART_OPTIONS(type, alternate, sw) \
	((uint8_t)((type) | ((alternate) ? PART_ALTERNATE : 0U) | ((uint8_t)(sw) << PART_SWITCH_SHIFT)))

typedef struct mixer_part {
	uint8_t source;  /* function_e, plus SOURCE_NO_TRIM ; FN_NONE = part inutilisée */
	uint8_t options; /* PART_OPTIONS() */
} mixer_part_s;

/* Définition globale d'un mixage libre : partagée par tous les modèles qui l'utilisent */
typedef struct mixer_definition {
	char name[MIXER_NAME_LENGTH] FIXED_TEXT;
	mixer_part_s part[MIXER_PARTS];
} mixer_definition_s;

/* Réglages propres à une phase de vol */
#define FIXED_VALUE_OFF (-128)
typedef struct phase_settings {
	int8_t trim[3];       /* crans, -20..+20 : ailerons, profondeur, direction */
	uint8_t travel[3];    /* « Cour », 0..100 % */
	int8_t expo[3];       /* -100..+100 % */
	int8_t fixed_spoiler; /* -100..+100 %, ou FIXED_VALUE_OFF */
	int8_t fixed_flap;
	int8_t combi;         /* Combi-Switch par pas de 2 % : > 0 ailerons vers direction, < 0 direction vers ailerons */
	int8_t differential;  /* -100..+100 % */
	int8_t control_mix;   /* course du mixage de commande, -100..+100 % */
} phase_settings_s;

typedef struct servo_settings {
	uint8_t source; /* FN_NONE, function_e, ou SERVO_SOURCE_MIXER + rang */
	uint8_t points; /* 2, 3 ou 5 points d'étalonnage */
	int8_t trim;    /* « TRM » : décalage parallèle de la courbe, % */
	int8_t point[5];/* P1..P5 en %, pour -100, -50, 0, +50, +100 % de signal */
} servo_settings_s;

typedef struct model_mixer {
	uint8_t definition;           /* rang dans la table globale, 0..MIXER_DEFINITIONS-1 */
	int8_t value[MIXER_PARTS][2]; /* a et b de chaque part, en % */
} model_mixer_s;

enum { TRIM_AXIS_THROTTLE = 3, TRIM_AXES = 4 };
enum { SLOW_THROTTLE, SLOW_SPOILER, SLOW_FLAP, SLOW_GEAR, SLOW_COUNT };
enum { DIFFERENTIAL_OFF, DIFFERENTIAL_ON, DIFFERENTIAL_SPOILER };

/* Options du modèle, rangées dans throttle_flags */
#define THROTTLE_TRIM_HALF 0x01U /* trim de ralenti effectif jusqu'à mi-gaz seulement */
#define THROTTLE_CENTERED  0x02U /* gaz à neutre central (marche avant et arrière) : repos, coupure et contrôle à 0 */
#define MODEL_TRIMS_LOCKED 0x04U /* trims neutralisés : le contrôleur de vol attend des manches centrés */

typedef struct model {
	char name[MODEL_NAME_LENGTH] FIXED_TEXT;
	uint8_t template_id;
	uint8_t stick_mode;      /* 1..4 */
	uint8_t assignment;      /* liste d'attribution, 0..4 */
	uint8_t servo_order;     /* servo_order_e */

	uint8_t phase_name[FLIGHT_PHASES];
	uint8_t phase_locked;    /* un bit par phase */
	uint8_t phase_fade;      /* durée de passage : 0, 1, 2 ou 4 s */
	phase_settings_s phase[FLIGHT_PHASES];

	uint8_t dual_rate[3];          /* 10..100 % */
	uint8_t trim_step[TRIM_AXES];  /* 0..3 : 0,5 / 1,5 / 2,5 / 3,5 % par cran */
	int8_t throttle_trim;          /* crans */
	int8_t throttle_expo;
	uint8_t throttle_flags;
	uint8_t slow[SLOW_COUNT];      /* dixièmes de seconde pour toute la course, 0..60 */
	uint8_t differential_mode;

	uint8_t control_mix_source;    /* function_e */
	uint8_t control_mix_target;    /* function_e */
	uint8_t control_mix_switch;    /* part_switch_e */

	model_mixer_s mixer[MODEL_MIXERS];
	servo_settings_s servo[MODEL_SERVOS];

	uint16_t timer_alarm[3];       /* fenêtre, somme, intervalle, en secondes */
	uint16_t timer_sum;            /* état mémorisé du chronomètre somme */
	uint16_t operating_minutes;    /* temps d'utilisation du modèle */
} model_s;

/* Un modèle doit tenir dans un segment de flash de 512 o avec son en-tête et son CRC (spécification EX-100) */
_Static_assert(sizeof(model_s) <= 500U, "modele trop gros pour un segment de flash");

/* Modèles de base (notice § 21) et ordres de branchement des servos (§ 21.3) */
typedef enum template_id {
	TEMPLATE_BASIC,
	TEMPLATE_ACRO,
	TEMPLATE_HOTLINER,
	TEMPLATE_DELTA,
	TEMPLATE_GLIDER,
	TEMPLATE_4FLAPS,
	/* Ajouts d'OpenRoyal : les rangs ci-dessus ne changent pas, des modèles enregistrés les portent */
	TEMPLATE_VTAIL,  /* avion à empennage en V */
	TEMPLATE_DLG,    /* planeur lancé-main : deux ailerons, profondeur, direction */
	TEMPLATE_MULTI,  /* multirotor ou tout engin à contrôleur de vol : voies directes */
	TEMPLATE_CAR,    /* voiture : direction, gaz avec marche arrière */
	TEMPLATE_BOAT,   /* bateau : gouvernail, gaz avec marche arrière */
	TEMPLATE_TANK,   /* engin à chenilles ou à deux moteurs : gaz et direction mélangés. C'est la pelleteuse
	                  * (MODEL_TYPES_MORE), qui y ajoute quatre voies pour la tourelle et le bras ; le char sinon */
#if MODEL_TYPES_MORE
	TEMPLATE_SAILBOAT, /* voilier : gouvernail, treuil des voiles sur toute la course du manche des gaz */
	TEMPLATE_RACEBOAT, /* bateau de course : gouvernail, gaz sans marche arrière (ralenti en bas, contrôlé au départ) */
#endif
	TEMPLATE_COUNT
} template_id_e;

/* Famille d'un modèle de base : elle fixe la liste d'attribution proposée et le pictogramme */
typedef enum model_category {
	CATEGORY_PLANE,
	CATEGORY_GLIDER,
	CATEGORY_MULTI,
	CATEGORY_SURFACE,
	CATEGORY_COUNT
} model_category_e;

typedef enum servo_order {
	ORDER_MPX,
	ORDER_FUTABA,
	ORDER_JR,
	ORDER_COUNT
} servo_order_e;

enum { MIXER_ELEVATOR, MIXER_VTAIL, MIXER_DELTA, MIXER_AILERON, MIXER_FLAP, MIXER_TANK };

/* Les cinq mixages prédéfinis de la notice (§ 22.2), le mixage CHENILL+ d'OpenRoyal (CHAR+ jusqu'à la 0.17), puis
 * huit définitions vides */
extern const mixer_definition_s mixer_factory_definitions[MIXER_DEFINITIONS];

/* Remplit `model` à partir d'un modèle de base ; `name` est tronqué à MODEL_NAME_LENGTH */
void model_from_template(model_s *model, template_id_e template_id, servo_order_e order, const char *name);
model_category_e template_category(uint8_t template_id);
servo_order_e template_default_order(uint8_t template_id); /* ordre des voies proposé à la création */

#endif
