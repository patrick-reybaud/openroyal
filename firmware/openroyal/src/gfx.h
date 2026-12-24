/*
 * OpenRoyal - dessin sur l'écran 132x64, rendu page par page (spécification § 6.6).
 *
 * L'écran est découpé en 8 pages de 8 lignes. Il n'y a pas d'image complète en RAM : la scène est redessinée
 * pour chaque page dans un tampon de 132 octets, et tout ce qui tombe hors de la page courante est ignoré.
 * Sans dépendance matérielle : se compile aussi sur PC (aperçu, tests).
 */
#ifndef GFX_H
#define GFX_H

#include <stdint.h>

#define GFX_WIDTH  132U
#define GFX_HEIGHT 64U
#define GFX_PAGES  8U

/*
 * Écran Sharp LS027B7DH01 (LCD_LS027=1) : gfx_hd.c remplace gfx.c. Les mêmes fonctions, avec les mêmes coordonnées
 * sur la grille de 132 x 64 unités, dessinent aux points de l'écran (400 x 240) dans le tampon de hd.h, par bandes
 * de 6 lignes : gfx_begin() reçoit alors un numéro de bande, et gfx_page_buffer n'existe pas.
 */
#ifndef LCD_LS027
#define LCD_LS027 0
#endif
#if LCD_LS027
#include "hd.h"
int16_t gfx_hd_x(uint8_t x); /* unités -> points de l'écran */
int16_t gfx_hd_y(uint8_t y);
#define GFX_STEPS  HD_BANDS /* tranches d'une image : 40 bandes de 6 lignes, 5 par ligne de texte */
#define GFX_BUFFER hd_band
#else
extern uint8_t gfx_page_buffer[GFX_WIDTH]; /* un octet par colonne, bit 0 = ligne du haut de la page */
#define GFX_STEPS  GFX_PAGES /* tranches d'une image : 8 pages de 8 lignes */
#define GFX_BUFFER gfx_page_buffer
#endif

void gfx_begin(uint8_t step);                                    /* efface le tampon et choisit la tranche */
void gfx_fill(uint8_t x, uint8_t y, uint8_t width, uint8_t height); /* rectangle plein */
void gfx_rect(uint8_t x, uint8_t y, uint8_t width, uint8_t height); /* contour */
void gfx_text(uint8_t x, uint8_t y, const char *string);         /* petite police, pas de 4 unités */
void gfx_number(uint8_t x, uint8_t y, uint16_t value, uint8_t digits);

#endif
