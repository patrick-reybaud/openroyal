/*
 * OpenRoyal - dessin des écrans du firmware complet.
 *
 * Les écrans placent leurs éléments sur une grille de 132 x 64 unités, celle de l'écran d'origine. Deux réalisations :
 *   draw.c     écran d'origine : une unité = un point, police 5x7 du projet (font_ui.c), au-dessus de ../src/gfx.c ;
 *   draw_hd.c  écran Sharp LS027B7DH01 (LCD_LS027=1) : chaque élément est dessiné aux points de l'écran (400 x 240),
 *              avec une police de 14 x 28, de grands caractères lissés, des traits de 2 points et des pictogrammes
 *              à cette résolution, au-dessus de ../src/hd.c.
 * Les chaînes sont en UTF-8 limité au Latin-1 ; une lettre accentuée sans dessin est rendue sans son accent.
 */
#ifndef DRAW_H
#define DRAW_H

#include <stdbool.h>
#include <stdint.h>
#include "../src/gfx.h"
#include "../src/mcu.h"

/* Dessin fin de l'écran Sharp : pictogrammes des touches de menu en images de 22 points, pictogrammes de modèles
 * rognés et centrés dans leur case, barres de trim au point près, gris (HD_SHADES). Absent du MSP430F149, dont la
 * flash est pleine, et de l'écran d'origine. */
#ifndef UI_FINE
#define UI_FINE (MCU_F2618 && LCD_LS027)
#endif

#define CELL_W 6U
#define ROW_H  8U

/*
 * Une image est dessinée par tranches : draw_begin(tranche), puis la scène, dont le rendu ne garde que ce qui tombe
 * dans la tranche. DRAW_PAGE donne la ligne de texte (0 à 7) à laquelle la tranche appartient, et DRAW_BUFFER le
 * tampon à envoyer à l'écran.
 */
#define DRAW_STEPS  GFX_STEPS
#define DRAW_BUFFER GFX_BUFFER
#if LCD_LS027
/* Ligne de texte d'une bande : 5 bandes de 6 lignes par ligne de texte, ou une seule bande de 30 lignes (hd.h) */
#define DRAW_BANDS_PER_PAGE (30U / HD_BAND_LINES)
#define DRAW_PAGE(step) ((uint8_t)((step) / DRAW_BANDS_PER_PAGE))
/* Passe au tampon de dessin suivant, quand il y en a deux : après avoir confié DRAW_BUFFER à lcd_send_page */
#define draw_flip() hd_flip()
#define DRAW_DOUBLE (HD_BUFFERS > 1U)
#else
#define DRAW_PAGE(step) (step)                   /* une page par ligne de texte */
#define draw_flip()     ((void)0)
#define DRAW_DOUBLE     0
#endif
void draw_begin(uint8_t step);

/* Vrai quand l'interface doit figer ce qui doit rester le même pour toute une image (courbe calculée, mesures du
 * test des organes). Écran d'origine : à la première tranche. Écran Sharp : quand draw_survey le demande. */
bool draw_first_step(void);

/* Vrai quand l'interface peut relever ce qu'elle doit montrer à l'identique dans toutes les tranches d'une même
 * ligne de texte (curseur) : toujours sur l'écran d'origine, où une ligne de texte tient dans une tranche ; pendant
 * le relevé qui précède le dessin sur l'écran Sharp. */
#if LCD_LS027
#define draw_surveying() (!hd_drawing())
#else
#define draw_surveying() true
#endif

/* Une ligne de texte ou une jauge placée en y (unités) touche ce qui est en cours de dessin ou de relevé : sinon,
 * inutile de préparer ce qu'elle montre */
bool draw_row_visible(uint8_t y);

#if LCD_LS027
/*
 * Écran Sharp : relevé d'une ligne de texte (`page`, 0 à 7) sans la dessiner. La scène est passée comme pour un
 * dessin ; draw_signature rend ensuite une signature de tout ce qu'elle a placé dans cette ligne. Même signature :
 * mêmes points. draw_begin relève aussi la ligne de texte de sa tranche : la signature lue après le dessin dit si la
 * scène était encore celle du relevé. `sample` : draw_first_step() sera vrai pendant ce relevé.
 */
void draw_survey(uint8_t page, bool sample);
void draw_signature(uint16_t signature[2]);
#define draw_blank hd_blank /* la tranche dessinée est restée blanche */
#define draw_margins hd_margins /* lignes blanches en haut et en bas de la tranche dessinée (toutes : blanche) */
#endif

/*
 * Lignes de texte. Écran d'origine : le glyphe (7 points) occupe le haut de sa ligne de 8 points, la 8e est
 * l'interligne ; une ligne sélectionnée est inversée sur 9 points, de y - 1 à y + 7, pour que le texte y soit centré.
 * Écran Sharp : le glyphe a ses marges dans sa cellule de 28 points, la surbrillance est la ligne de 30 points.
 */
#if LCD_LS027
#define SELECT_TOP(y) (y)
#define SELECT_H      8U
#else
#define SELECT_TOP(y) ((uint8_t)((y) - 1U))
#define SELECT_H      9U
#endif

/* Titre d'écran, en haut, sans inversion : texte centré sur l'écran entre deux filets à mi-hauteur.
 * `left` : première unité libre à gauche (après un pictogramme éventuel), le filet de gauche commence là. */
#define TITLE_Y 0U
void draw_heading(uint8_t left, const char *string);

void draw_text(uint8_t x, uint8_t y, const char *string);
uint8_t text_cells(const char *string);                                    /* nombre de caractères affichés */
void draw_text_n(uint8_t x, uint8_t y, const char *string, uint8_t length); /* texte de longueur fixe */
void draw_big(uint8_t x, uint8_t y, const char *string);                    /* double taille : 10x14 unités, pas de 12 */
void draw_invert(uint8_t x, uint8_t y, uint8_t width, uint8_t height);
void draw_point(uint8_t x, uint8_t y);
/* Points de conduite sur la ligne y : un point toutes les 4 unités à partir de `from`, tant qu'il reste à 4 unités
 * au moins de `to` */
void draw_leader(uint8_t from, uint8_t to, uint8_t y);
void draw_picture(uint8_t x, uint8_t y, uint8_t picture);                   /* pictogramme d'un type de modèle (icons.h) */
#if UI_FINE
void draw_menu_icon(uint8_t menu); /* pictogramme d'une touche de menu (0 Setup ... 5 Mémoire), à gauche du titre */
#endif
void draw_text_centered(uint8_t y, const char *string);
void draw_big_centered(uint8_t y, const char *string);
/* Nombre signé cadré à droite sur `width` caractères ; `decimals` chiffres après la virgule (0..2) */
void draw_number(uint8_t x, uint8_t y, int16_t value, uint8_t width, uint8_t decimals);
uint8_t format_number(char *buffer, int16_t value, uint8_t decimals);       /* renvoie la longueur */
/* Jauge horizontale centrée : value de -1024 à +1024 */
void draw_gauge(uint8_t x, uint8_t y, uint8_t width, int16_t value);
/* Course d'un organe dans un cadre : un pavé à sa place du moment, entre deux bornes posées aux extrémités qu'il a
 * atteintes ; places de 0 (bord gauche) à 1024 (bord droit), low <= at <= high. Les bornes dépassent le cadre d'une
 * unité en haut et en bas : y est le haut du cadre, pas celui de la ligne de texte. */
void draw_travel(uint8_t x, uint8_t y, uint8_t width, uint16_t low, uint16_t at, uint16_t high);
/* Courbe dans un carré de `size` unités de côté dont (x, y) est le coin haut gauche : `count` hauteurs, de -64 (bas)
 * à +64 (haut), réparties sur la largeur et reliées entre elles */
void draw_curve(uint8_t x, uint8_t y, uint8_t size, const int8_t *heights, uint8_t count);

/* Commun aux deux réalisations (draw.c) : caractère suivant d'une chaîne, rendu en numéro de glyphe */
uint8_t draw_next_glyph(const char **string);
#define DRAW_GLYPH_UNKNOWN ('?' - 0x20U)

#endif
