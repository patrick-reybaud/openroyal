/*
 * OpenRoyal - écran Sharp LS027B7DH01 (2,7", 400x240, à mémoire) monté à la place de l'écran d'origine, sur
 * l'adaptateur de hardware/ecran_ls027b7dh01. Valeurs de la spécification Sharp LCP-2110015A.
 *
 * L'image est dessinée à la résolution de l'écran, par bandes de 6 lignes (hd.h). L'écran garde son image : seules
 * les bandes qui ont changé lui sont envoyées, chacune en une fois (environ 2 ms), au tour de boucle suivant par
 * ls027_step(). Deux façons de savoir ce qui a changé :
 *   ls027_band  le pilote compare l'empreinte des points de la bande à celle du dernier envoi (firmware de
 *               diagnostic) ; absent si LS027_BAND_HASH=0 ;
 *   ls027_send  l'appelant le sait déjà, la bande part sans condition (firmware complet, app/screen.c).
 */
#ifndef LS027_H
#define LS027_H

#include <stdbool.h>
#include <stdint.h>

#define LS027_WIDTH  400U
#define LS027_HEIGHT 240U

void ls027_start(void);                              /* alimentation 5 V, effacement, affichage en marche */
void ls027_off(void);                                /* effacement, affichage et 5 V coupés */
void ls027_band(uint8_t band, const uint8_t *lines); /* propose une bande ; `lines` reste lu tant que ls027_busy() */
void ls027_send(uint8_t band, const uint8_t *lines); /* envoie une bande ; `lines` reste lu tant que ls027_busy() */
/* Envoi par le DMA seulement (HD_TRAME, hd.h) : `count` lignes de la bande à partir de la ligne `first` (0 = la
 * première). Pour l'appelant qui sait quelles lignes ont changé : le temps d'envoi suit le nombre de lignes. */
void ls027_send_lines(uint8_t band, const uint8_t *lines, uint8_t first, uint8_t count);
bool ls027_busy(void);                               /* une bande attend d'être envoyée */
void ls027_step(void);                               /* envoie la bande en attente, entretient l'inversion COM */

#endif
