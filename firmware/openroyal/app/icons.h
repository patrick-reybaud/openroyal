#ifndef ICONS_H
#define ICONS_H
#include <stdint.h>
#include "../src/model.h"

/* Pictogrammes des types de modèles, un par type : 32 colonnes de 16 points, bit 0 = ligne du haut
 * (tools/gen_icons.py). Avec MODEL_TYPES_MORE, la pelleteuse remplace le char et deux bateaux s'ajoutent. */
#define PICTURE_WIDTH  32U
#define PICTURE_HEIGHT 16U
enum {
	PICTURE_BASIC, PICTURE_ACRO, PICTURE_HOTLINER, PICTURE_DELTA, PICTURE_GLIDER, PICTURE_4FLAPS, PICTURE_VTAIL,
	PICTURE_DLG, PICTURE_MULTI, PICTURE_CAR, PICTURE_BOAT,
#if MODEL_TYPES_MORE
	PICTURE_DIGGER, PICTURE_SAILBOAT, PICTURE_RACEBOAT,
#else
	PICTURE_TANK,
#endif
	PICTURE_COUNT
};
extern const uint16_t model_pictures[PICTURE_COUNT][PICTURE_WIDTH];

uint8_t picture_of_template(uint8_t template_id);

#endif
