/*
 * OpenRoyal - interface : écrans d'état et menus.
 *
 * Même logique d'utilisation que la ROYALpro (six menus appelés chacun par une touche, écrans d'état que l'on fait
 * défiler, valeurs modifiées par les flèches ou un digi-adjusteur), décrite par des tables propres au projet
 * (ui_menus.c). Les textes, la police et la mise en page sont ceux d'OpenRoyal.
 */
#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>
#include "../src/mcu.h"
#include "telemetry.h"

/* Page des appareils CRSF (module HF, récepteur) et de leurs réglages : absente du MSP430F149, comme le dialogue
 * qu'elle montre (devices.h) */
#ifndef UI_DEVICES
#define UI_DEVICES MCU_F2618
#endif

/* Où se trouve la variable d'un élément de menu */
enum {
	B_NONE,
	B_MODEL,   /* modèle courant */
	B_MODEL_A, /* idem, + indice a (tableau d'octets) */
	B_PHASE,   /* réglages de la phase de vol active */
	B_PHASE_A,
	B_SERVO,   /* servo a */
	B_MIXER,   /* mixage a du modèle */
	B_MIXVAL,  /* valeurs de la part b du mixage a */
	B_DEF,     /* définition de mixage en cours d'édition */
	B_DEFPART, /* part b de cette définition */
	B_SET,     /* réglages de l'émetteur */
	B_LIST_A,  /* liste d'attribution affichée, + indice a */
	B_TIMER_A, /* alarme du chronomètre a (16 bits) */
	B_UI       /* variables de travail de l'interface */
};

/* Nature d'un élément */
enum {
	IT_LINK,    /* arg = menu visé ; low >= 0 : indice transmis au sous-menu */
	IT_LABEL,   /* intertitre */
	IT_S8,      /* octet signé, low..high ; arg = unité */
	IT_U8,      /* octet non signé, low..high (bornes 0..127) ; arg = unité */
	IT_ENUM,    /* arg = liste de textes, valeurs 0..high */
	IT_NAME,    /* texte de `high` caractères */
	IT_TIME,    /* durée en secondes sur 16 bits, affichée mm:ss */
	IT_ACTION,  /* arg = action ; low = 1 : demande confirmation */
	IT_SOURCE,  /* source d'un servo : fonction ou mixage du modèle */
	IT_CONTROL, /* organe de la radio, avec inversion */
	IT_PARTSRC, /* source d'une part de mixage, avec option « avant trim » */
	IT_INFO,    /* valeur calculée, non modifiable ; arg = information */
	IT_PAGE,    /* arg = écran particulier */
	IT_CODE,    /* saisie d'un code à 4 chiffres ; arg = 0 : déverrouiller, 1 : définir le code PIN */
	IT_BATTERY  /* tension de l'accu mesurée ; la régler sur celle d'un voltmètre étalonne la mesure (battery.h) */
};

enum { U_NONE, U_PERCENT, U_TENTHS_S, U_DECIVOLT, U_DOUBLE, U_POINTS, U_SECONDS, U_ONE_BASED };

typedef struct item {
	const char *label;
	uint8_t type, base, offset, arg;
	int8_t low, high;
	uint8_t mask; /* champ de bits dans l'octet ; 0 = octet entier */
} item_s;

/* Options d'un menu */
#define M_GRAPH_SERVO 0x01U /* courbe du servo a dans la partie droite */
#define M_GRAPH_EXPO  0x02U /* courbe d'expo de l'axe a */
#define M_DEFINITION  0x04U /* charge la définition de mixage a à l'entrée, l'enregistre à la sortie */
#define M_INDEX_TITLE 0x08U /* le titre est suivi du numéro de l'indice courant */
#define M_PICTURE     0x10U /* dessin du type de modèle choisi dans la partie droite */

/* Libellé des lignes d'un menu répété */
enum { LBL_NONE, LBL_SERVO, LBL_MODEL, LBL_DEFINITION, LBL_MIXER, LBL_FUNCTION, LBL_LOGIC, LBL_PART, LBL_PHASE };

typedef struct menu {
	const char *title;
	const item_s *items;
	uint8_t count;
	uint8_t repeat; /* 0 : menu ordinaire ; sinon l'unique élément est répété ce nombre de fois */
	uint8_t labels; /* LBL_* des lignes répétées */
	uint8_t flags;  /* M_* */
} menu_s;

extern const menu_s menus[];
extern const uint8_t menu_count;
extern const char *const *const text_lists[];
extern const char *const function_names[];
extern const char *const phase_names[];
extern const char *const logic_names[];

/* Identifiants des menus racines : même ordre que les touches KEY_SETUP..KEY_MEMORY */
enum { MENU_SETUP, MENU_CONTROL, MENU_MIXER, MENU_SERVO, MENU_TIMER, MENU_MEMORY, MENU_ROOTS };

/* Variables de travail (base B_UI) */
#define UI_PHRASE_LENGTH 20 /* caractères d'une phrase de liaison saisie sur la radio : une ligne d'écran */
typedef struct ui_work {
	uint8_t new_template, new_order, new_mode, new_list;
	char code[4]; /* code en cours de saisie */
#if UI_DEVICES
	/* phrase de liaison en cours de saisie, complétée par des espaces : jamais enregistrée */
	char phrase[UI_PHRASE_LENGTH] __attribute__((nonstring));
#endif
} ui_work_s;
extern ui_work_s ui_work;

enum { ACT_SELECT, ACT_COPY, ACT_ERASE, ACT_CREATE, ACT_TIMERS_RESET, ACT_DEFAULT_LIST, ACT_BIND, ACT_RESET_SENSORS,
       ACT_PHRASE_MODULE, ACT_PHRASE_RECEIVER };
enum { INFO_MODEL_TIME, INFO_HOURS, INFO_MEMORY, INFO_VERSION, INFO_FREE };
enum { PAGE_MONITOR, PAGE_CALIBRATION, PAGE_RAW, PAGE_TEST, PAGE_DEVICES };

/* Page d'étalonnage commentée : écran de consigne, jauge à bornes qui garde la trace des butées atteintes, conseil
 * sur la ligne de chaque organe (« bouger », « vers > », « milieu ») et organe nommé quand ENTER est refusé. Sans
 * elle (MSP430F149, où la flash manque), le relevé est le même, avec une jauge centrée sur la course relevée et la
 * coche de chaque axe pour seul guide. */
#ifndef UI_CALIBRATION_GUIDE
#define UI_CALIBRATION_GUIDE MCU_F2618
#endif

/* Page de test des organes : absente du MSP430F149, où la flash du programme est presque pleine */
#ifndef UI_TEST_PAGE
#define UI_TEST_PAGE MCU_F2618
#endif

/* Saisie de texte au clavier, comme sur un téléphone (F-701) : pendant la saisie d'un nom, d'une phrase de liaison
 * ou d'un code, les dix touches à légende écrivent au lieu d'ouvrir un menu ou d'agir. Absente du MSP430F149, où la
 * flash du programme est pleine : les caractères s'y choisissent en les faisant défiler. */
#ifndef UI_TEXT_KEYS
#define UI_TEXT_KEYS MCU_F2618
#endif

void ui_init(void);
void ui_skip_splash(void); /* redémarrage par le chien de garde : ni écran de démarrage ni autotest */
void ui_ask_format(void); /* zone de stockage occupée par d'autres données : écran de confirmation (EX-103) */
bool ui_format_pending(void);
void ui_input(void);      /* toutes les 10 ms, après app_run() */
uint8_t ui_focus_page(void); /* ligne de texte (1 à 7) de la ligne de menu sélectionnée, 0 hors d'un menu */
void ui_draw(uint8_t page); /* dessine l'écran courant dans la page ouverte par draw_begin(page) */
void ui_message(const char *text); /* message bref : barre de titre d'un menu, ligne d'alerte de l'écran d'état */
const char *ui_current_message(void);
/* Digi-adjusteur (0 = gauche, 1 = droit) : libellé et valeur de ce qu'il règle ; false s'il est libre */
bool ui_digi(uint8_t knob, const char **label, char *value);
bool ui_digi_unlocked(void);

/* ui_devices.c */
void devices_page_enter(void);
void devices_page_leave(void);
bool devices_page_input(uint8_t key, int8_t turn, bool locked); /* false : la page est quittée */
void devices_page_draw(void);

/* ui_status.c */
#define STATUS_SCREENS (TELEMETRY_FULL ? 8U : 7U)
#if MCU_F2618
uint8_t owner_shown(uint8_t room); /* caractères du nom du propriétaire à montrer dans `room` cases, par mots entiers */
#endif
void status_draw(uint8_t screen);
bool attention_draw(void); /* programme altéré, contrôle des gaz ou HF-Check en attente : écran d'attention, true */
/* Écran d'attention : deux lignes de texte, puis l'action attendue, en surbrillance */
void ui_attention(const char *first, const char *second, const char *action);

#endif
