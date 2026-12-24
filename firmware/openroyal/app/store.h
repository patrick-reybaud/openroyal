/*
 * OpenRoyal - stockage en flash (spécification § 9) : un enregistrement par segment de 512 o, en-tête signé et CRC-16.
 * Écriture sûre : la nouvelle version est écrite dans un segment vierge et relue avant la mise au rebut de
 * l'ancienne ; à la lecture, le numéro de séquence le plus récent l'emporte.
 * Écriture par tranches : store_save() ne fait que lancer l'enregistrement, store_task() l'avance d'un pas.
 */
#ifndef STORE_H
#define STORE_H

#include <stdbool.h>
#include <stdint.h>
#include "../src/mcu.h"

enum { RECORD_SETTINGS = 1, RECORD_MIXERS = 2, RECORD_MODEL = 3 };

#define STORE_PAYLOAD_MAX 500U
/* Mémoires de modèles : 36 sur le MSP430F2618 (48 segments, dont 10 de réserve pour réécrire sans effacer en vol),
 * 17 sur le MSP430F149 (22 segments) */
#if MCU_F2618
#define STORE_MODELS      36U
#else
#define STORE_MODELS      17U
#endif

typedef enum { STORE_READY, STORE_BLANK, STORE_FOREIGN } store_state_e;

/* Examine la zone : STORE_FOREIGN si des segments contiennent autre chose que nos enregistrements (EX-103) */
store_state_e store_scan(void);
void store_format(void); /* efface tout ce qui n'est pas un enregistrement valide ; à appeler après store_scan() */

/* Pointeur direct sur les données en flash, ou NULL ; `length` peut être NULL */
const void *store_find(uint8_t type, uint8_t id, uint16_t *length);
/* Lance un enregistrement (false : plus de place). Les données doivent rester lisibles jusqu'à la fin :
 * store_busy() repasse à false, store_failed() dit si la relecture a échoué. Un enregistrement déjà en cours est
 * d'abord mené à son terme. */
bool store_save(uint8_t type, uint8_t id, const void *data, uint16_t length);
void store_task(void);    /* une tranche : moins d'une milliseconde */
bool store_busy(void);
void store_flush(void);   /* termine l'enregistrement en cours sans rendre la main */
bool store_failed(void);  /* vrai une fois après un échec */
bool store_collect(void); /* efface un segment au rebut (suspend le processeur ~15 ms) ; false s'il n'y en a pas */
/* Même chose, les données étant la suite de trois morceaux (un morceau de longueur nulle est ignoré) */
typedef struct store_part { const void *data; uint16_t length; } store_part_s;
bool store_save_parts(uint8_t type, uint8_t id, const store_part_s parts[3]);
void store_remove(uint8_t type, uint8_t id);

uint16_t crc16(const uint8_t *data, uint16_t length, uint16_t crc);

#endif
