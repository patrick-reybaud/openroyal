/*
 * OpenRoyal - dessin à la résolution de l'écran Sharp LS027B7DH01 (400 x 240), rendu bande par bande.
 *
 * Il n'y a pas d'image complète en RAM (12 000 octets) : l'image est découpée en bandes, et la scène est redessinée
 * pour chaque bande dans un tampon, tel que l'écran le reçoit (une ligne = 50 octets, point de gauche en poids fort,
 * 1 = blanc) ; tout ce qui tombe hors de la bande est ignoré. Deux géométries, selon le microcontrôleur (mcu.h) :
 *
 *   MSP430F149  (2 Ko de RAM)  40 bandes de 6 lignes, un tampon de 300 octets ;
 *   MSP430F2618 (8 Ko de RAM)  8 bandes de 30 lignes, soit une ligne de texte par bande : la scène n'est parcourue
 *                              qu'une fois par ligne de texte au lieu de cinq. Deux tampons de 1 562 octets : pendant
 *                              que le contrôleur DMA envoie l'un à l'écran, la bande suivante se dessine dans l'autre
 *                              (hd_flip). Chaque tampon est rangé comme la trame de l'écran, avec la place de
 *                              l'adresse et du remplissage de chaque ligne (HD_LINE_GAP) : il part sans recopie.
 *
 * Sans dépendance matérielle : se compile aussi sur PC.
 *
 * Coordonnées en points de l'écran, origine en haut à gauche de la zone visible dans la fenêtre du boîtier :
 * x de 0 à 379, y de 0 à 239. La marge cachée par le boîtier (LCD_LEFT points à gauche) est ajoutée ici.
 */
#ifndef HD_H
#define HD_H

#include <stdbool.h>
#include <stdint.h>
#include "mcu.h"

#define HD_WIDTH      380
#define HD_HEIGHT     240
#define HD_LINE_BYTES 50U /* octets de points d'une ligne */

/* HD_TRAME : tampons rangés comme la trame de l'écran, pour un envoi par le DMA (défaut sur le MSP430F2618) */
#ifndef HD_TRAME
#define HD_TRAME MCU_F2618
#endif

#if HD_TRAME
#define HD_BAND_LINES 30U /* une ligne de texte */
#define HD_LINE_GAP   2U  /* après les points de chaque ligne : place du remplissage et de l'adresse de la suivante */
#define HD_BAND_LEAD  2U  /* avant la première ligne : place de la commande et de son adresse */
#define HD_BUFFERS    2U
#else
#define HD_BAND_LINES 6U
#define HD_LINE_GAP   0U
#define HD_BAND_LEAD  0U
#define HD_BUFFERS    1U
#endif
#define HD_BANDS      (240U / HD_BAND_LINES)
#define HD_LINE_PITCH (HD_LINE_BYTES + HD_LINE_GAP)     /* d'une ligne à la suivante dans le tampon */
#define HD_BAND_BYTES (HD_BAND_LINES * HD_LINE_PITCH)   /* de la première ligne à la fin du tampon */
#define HD_BUFFER_BYTES (HD_BAND_LEAD + HD_BAND_BYTES)

/* HD_SHADES : deux gris. L'écran n'a que du noir et du blanc, un point à la fois : un gris est un semis de points
 * noirs, un sur deux (HD_GREY, en damier) ou un sur quatre (HD_LIGHT, en quinconce), posé sur ce qui est déjà
 * dessiné sans le blanchir. Le semis tient à l'écran et non à la zone : deux zones grises voisines se raccordent.
 * Absent du MSP430F149, dont la flash est pleine. */
#ifndef HD_SHADES
#define HD_SHADES MCU_F2618
#endif

enum { HD_BLACK, HD_WHITE, HD_INVERT, HD_GREY, HD_LIGHT };

/* Points de la bande en cours de dessin : la ligne n commence en hd_band + n * HD_LINE_PITCH */
#if HD_TRAME
extern uint8_t *hd_band;
/* Passe au tampon suivant : à appeler après avoir confié hd_band à l'écran, qui le lit pendant tout l'envoi */
void hd_flip(void);
#else
extern uint8_t hd_band[HD_BAND_BYTES];
#define hd_flip() ((void)0)
#endif

void hd_begin(uint8_t band);  /* efface le tampon (blanc) et choisit la bande à dessiner */
uint8_t hd_band_index(void);  /* bande en cours */
bool hd_blank(void);          /* le tampon est entièrement blanc */
/* Marges blanches du tampon : nombre de lignes entièrement blanches en haut, et en bas. Tampon entièrement blanc :
 * HD_BAND_LINES des deux côtés. Sert à ne pas renvoyer à l'écran des lignes blanches qu'il montre déjà blanches. */
void hd_margins(uint8_t *top, uint8_t *bottom);

/*
 * Relevé : savoir si une partie de l'écran a changé sans la dessiner. Chaque primitive qui touche la « zone » (des
 * lignes de l'écran) note ses arguments dans une signature. hd_survey ne dessine rien et relève une zone ;
 * hd_begin_in dessine une bande et relève en même temps la zone qui la contient, ce qui permet de vérifier que la
 * scène n'a pas changé d'une bande à l'autre. Après hd_begin, la zone est la bande elle-même.
 * hd_visible répond pour la zone : ce qu'il écarte n'entre ni dans le dessin ni dans la signature.
 */
void hd_survey(int16_t top, int16_t height);
void hd_begin_in(uint8_t band, int16_t top, int16_t height);
void hd_signature(uint16_t signature[2]);
void hd_note(uint16_t value); /* ajoute une valeur à la signature, pour une primitive composée (voir hd_stroke) */
void hd_note_text(const char *string, uint8_t limit); /* les octets d'une chaîne, `limit` au plus */
bool hd_drawing(void);        /* faux pendant un relevé */
bool hd_visible(int16_t y, int16_t height); /* les lignes y à y + height - 1 touchent la zone en cours */
bool hd_drawn(int16_t y, int16_t height);   /* elles touchent la bande en cours de dessin (jamais pendant un relevé) */

void hd_area(int16_t x, int16_t y, int16_t width, int16_t height, uint8_t operation);
/* La même sans note dans la signature, pour une primitive composée que l'appelant a notée en une fois */
void hd_area_quiet(int16_t x, int16_t y, int16_t width, int16_t height, uint8_t operation);
void hd_frame(int16_t x, int16_t y, int16_t width, int16_t height, uint8_t thickness); /* contour, vers l'intérieur */

/* Un glyphe d'une police de font_hd.h, coin haut gauche de sa cellule en (x, y). `scale` : 1, ou 2 pour un glyphe
 * doublé dont les diagonales sont lissées. */
void hd_glyph(const uint16_t *index, uint8_t glyph, int16_t x, int16_t y, uint8_t scale);
/* Le même sans note dans la signature : pour un texte que l'appelant a noté en une fois (place et octets), ce qui
 * rend son relevé bien moins cher que le parcours de ses glyphes */
void hd_glyph_quiet(const uint16_t *index, uint8_t glyph, int16_t x, int16_t y, uint8_t scale);

/* Disque de centre (x, y) et de rayon donné, en points */
void hd_disc(int16_t x, int16_t y, uint8_t radius, uint8_t operation);

/* Trait de courbe : colonne de 2 points de large en x, de la ligne y0 à la ligne y1 comprises (dans un sens ou
 * l'autre). N'entre pas dans la signature : l'appelant note ce qui définit sa courbe (hd_note). */
void hd_stroke(int16_t x, int16_t y0, int16_t y1);

/* Image en plages (format de tools/gen_pictures_hd.py), coin haut gauche en (x, y) */
void hd_picture(const uint8_t *picture, int16_t x, int16_t y);

#endif
