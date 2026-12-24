#ifndef PICTURES_HD_H
#define PICTURES_HD_H
#include <stdint.h>
#include "icons.h"

/* Pictogrammes des types de modèles pour l'écran Sharp LS027B7DH01, dans une case de 90 x 60 points
 * (tools/gen_pictures_hd.py), dans l'ordre de l'énumération PICTURE_* ; format décrit dans ../src/hd.c. Chaque dessin
 * est rogné à son encombrement : c'est draw_picture qui le centre dans la case. Le MSP430F149 garde les dessins de
 * la 0.17, tous à la taille de la case (pictures_hd_f149.c) : sa flash est pleine. */
#define PICTURE_HD_WIDTH  90U
#define PICTURE_HD_HEIGHT 60U
extern const uint8_t *const pictures_hd[PICTURE_COUNT];

/* Pictogrammes des six touches de menu, dans l'ordre des touches (Setup, Commande, Mixage, Servo, Timer, Mémoire) :
 * 22 x 22 points, pour le titre des menus et le clavier de la page de test */
#define MENU_ICONS   6U
#define MENU_ICON_HD 22
extern const uint8_t *const menu_icons_hd[MENU_ICONS];

#endif
