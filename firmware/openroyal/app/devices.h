/*
 * OpenRoyal - appareils CRSF : le module HF, le récepteur et les autres appareils de la liaison se décrivent
 * eux-mêmes (nom, liste de paramètres rangés en dossiers). Ce module les découvre, lit leurs paramètres, les règle
 * et lance leurs commandes : c'est ce que fait le « script Lua » d'ExpressLRS sur une radio EdgeTX, ici dans le
 * firmware. Rien n'y est propre à un appareil : un paramètre ajouté par une version future du module apparaît sans
 * modifier OpenRoyal. Deux compléments propres à ExpressLRS : sa trame d'état, et l'envoi d'une phrase de liaison.
 *
 * Sans dépendance matérielle : reçoit les trames validées (devices_frame), rend les trames à émettre (devices_poll).
 * Formats : description publique du protocole CRSF ; comportement du module relevé dans ExpressLRS 4.1.0.
 */
#ifndef DEVICES_H
#define DEVICES_H

#include <stdbool.h>
#include <stdint.h>
#include "../src/mcu.h"

/* Absent du MSP430F149 : ni la flash ni la RAM (1,7 Ko pour la table des paramètres) n'y suffisent */
#ifndef DEVICES_ENABLED
#define DEVICES_ENABLED MCU_F2618
#endif

#define DEV_MAX     4U  /* appareils retenus : module, récepteur, deux autres */
#define DEV_FIELDS  48U /* paramètres retenus par appareil ; les suivants sont ignorés */
#define DEV_NAME    16U /* caractères gardés du nom d'un appareil */
#define DEV_TEXT    28U /* libellé et valeur d'un paramètre, l'un derrière l'autre, chacun terminé par 0 */
#define DEV_LABEL   13U /* caractères gardés du libellé d'un paramètre qui a une valeur ; 21 pour un dossier */
#define DEV_LINE    21U /* caractères d'une ligne d'écran, marge déduite */
#define DEV_FRAME   48U /* plus longue trame à émettre (phrase de liaison) */

#define DEV_ADDRESS_MODULE   0xeeU
#define DEV_ADDRESS_RECEIVER 0xecU

/* Nature d'un paramètre, telle que l'appareil la donne */
enum {
	DEV_UINT8 = 0, DEV_INT8 = 1, DEV_UINT16 = 2, DEV_INT16 = 3, DEV_FLOAT = 8, DEV_SELECTION = 9, DEV_STRING = 10,
	DEV_FOLDER = 11, DEV_INFO = 12, DEV_COMMAND = 13,
	DEV_NONE = 0x7f /* pas encore lu */
};
#define DEV_HIDDEN 0x80U /* masqué par l'appareil */

typedef struct dev_device {
	uint8_t address;
	uint8_t fields;            /* nombre de paramètres annoncé */
	bool elrs;                 /* appareil ExpressLRS : il signe son numéro de série */
	char name[DEV_NAME + 1U];
} dev_device_s;

typedef struct dev_field {
	uint8_t parent;            /* dossier qui le contient, 0 = racine */
	uint8_t type;              /* DEV_*, plus DEV_HIDDEN */
	char text[DEV_TEXT];       /* « libellé\0valeur\0 » */
} dev_field_s;

/* État général du dialogue */
typedef enum {
	DEV_ST_IDLE,     /* rien d'ouvert */
	DEV_ST_LOADING,  /* lecture des paramètres de l'appareil ouvert */
	DEV_ST_READY,    /* paramètres lus (une relecture partielle peut tourner en fond) */
	DEV_ST_FETCHING, /* relecture du paramètre que l'on va régler */
	DEV_ST_EDITING,  /* réglage en cours : devices_edit_* */
	DEV_ST_COMMAND,  /* commande lancée : devices_command_* */
	DEV_ST_LOST      /* l'appareil ne répond plus */
} dev_state_e;

/* Étapes d'une commande, telles que l'appareil les donne */
enum { DEV_STEP_IDLE, DEV_STEP_CLICK, DEV_STEP_RUNNING, DEV_STEP_ASK, DEV_STEP_CONFIRM, DEV_STEP_CANCEL, DEV_STEP_QUERY };

/* État d'un module ExpressLRS (trame 0x2E) */
#define DEV_FLAG_CONNECTED 0x01U /* récepteur lié */
#define DEV_FLAG_MISMATCH  0x04U /* numéro de modèle différent de celui du récepteur */
#define DEV_FLAG_ARMED     0x08U /* voie 5 haute : le module se tient pour armé */
#define DEV_FLAG_REFUSED   0x20U /* réglage refusé : récepteur lié */
#define DEV_FLAG_BAUD      0x40U /* cadence refusée : débit série trop bas */
typedef struct dev_status {
	bool valid;
	uint8_t bad;       /* trames de la radio rejetées par le module, sur la dernière seconde */
	uint16_t good;     /* trames reçues correctes */
	uint8_t flags;     /* DEV_FLAG_* */
	char message[22];  /* avertissement en clair du module, vide s'il n'y en a pas */
} dev_status_s;

/* --- liaison (app.c) --- */
void devices_reset(void);                         /* HF mise en route ou coupée : tout est oublié */
void devices_frame(const uint8_t *frame);         /* trame reçue, validée ; ignorée si elle ne concerne pas le dialogue */
/* Trame à émettre maintenant, s'il y en a une : écrite dans `out` (DEV_FRAME octets), longueur rendue */
uint8_t devices_poll(uint8_t *out, uint16_t now_ms);

/* --- découverte --- */
void devices_scan(bool on);                       /* tant que `on` : les appareils sont interrogés régulièrement */
uint8_t devices_count(void);
const dev_device_s *devices_get(uint8_t index);
uint8_t devices_find(uint8_t address);            /* indice de l'appareil, DEV_MAX s'il n'est pas connu */

/* --- paramètres de l'appareil ouvert --- */
void devices_open(uint8_t index);
void devices_close(void);
dev_state_e devices_state(void);
const dev_device_s *devices_current(void);        /* NULL si aucun appareil n'est ouvert */
uint8_t devices_loaded(void);                     /* paramètres lus, sur devices_current()->fields */
const dev_field_s *devices_field(uint8_t id);     /* 1..DEV_FIELDS ; NULL si inconnu ou pas encore lu */
const char *devices_label(const dev_field_s *field);
const char *devices_value(const dev_field_s *field);
uint8_t devices_rows(uint8_t folder);             /* paramètres visibles du dossier */
uint8_t devices_row(uint8_t folder, uint8_t row); /* numéro du `row`-ième, 0 s'il n'existe pas */
bool devices_editable(uint8_t id);

/* --- réglage d'une valeur --- */
void devices_edit(uint8_t id);                    /* DEV_ST_FETCHING, puis DEV_ST_EDITING quand la valeur est relue */
uint8_t devices_edited(void);                     /* numéro du paramètre en réglage ou en commande, 0 sinon */
void devices_edit_step(int16_t steps);
void devices_edit_text(char *out);                /* valeur en cours, DEV_LINE caractères au plus */
void devices_edit_commit(void);
void devices_edit_cancel(void);

/* --- commande --- */
void devices_command(uint8_t id);                 /* DEV_ST_COMMAND */
uint8_t devices_command_step(void);               /* DEV_STEP_* rendu par l'appareil ; DEV_STEP_CLICK : pas de réponse encore */
const char *devices_command_info(void);           /* texte de l'appareil */
void devices_command_answer(bool confirm);        /* confirme ce que l'appareil demande, ou annule la commande */

/* --- ExpressLRS --- */
const dev_status_s *devices_status(void);
/* Phrase de liaison envoyée à l'appareil d'adresse `address` : il en tire son identifiant et redémarre.
 * `length` de 0 à DEV_PHRASE ; false si la trame précédente n'est pas encore partie. */
#define DEV_PHRASE 32U
bool devices_bind_phrase(uint8_t address, const char *phrase, uint8_t length);

#endif
