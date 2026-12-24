/*
 * OpenRoyal - rafraîchissement de l'écran, un pas par tour de boucle principale.
 *
 * Écran d'origine : une page de 8 lignes dessinée et envoyée par pas, les 8 pages à tour de rôle.
 *
 * Écran Sharp LS027B7DH01 : il garde son image, et l'envoyer coûte plus que la dessiner. L'écran est donc parcouru
 * ligne de texte par ligne de texte (8 « pages » de 30 lignes de points). Pour chacune, un relevé fait passer
 * l'interface sans rien dessiner et en tire une signature (draw.h) ; si elle est celle de ce que l'écran montre
 * déjà, on passe à la page suivante. Sinon la page est dessinée et envoyée. Un écran qui ne change pas coûte ainsi
 * 8 relevés par tour, et un changement est à l'écran en quelques dizaines de millisecondes.
 *
 *   MSP430F149 : la page est dessinée en 5 bandes de 6 lignes, une par pas ; chacune part au pas suivant, octet par
 *   octet, pendant 2 ms où rien d'autre ne tourne.
 *   MSP430F2618 : la page est une seule bande de 30 lignes, que le contrôleur DMA envoie sans le processeur (9 ms à
 *   1,33 MHz). La page suivante est dessinée pendant ce temps, dans le second tampon ; prête avant la fin de l'envoi,
 *   elle attend. Rien ne part à l'écran pendant un enregistrement en flash (voir flash_begin, target.c).
 */
#ifndef SCREEN_TASK_H
#define SCREEN_TASK_H

#include <stdbool.h>

void screen_task(void);    /* un pas : un envoi en attente, un relevé, ou une bande dessinée */
void screen_changed(void); /* une touche vient d'agir : l'interface a pu changer d'écran */
bool screen_settled(void); /* l'écran montre l'état courant : un tour complet sans rien à redessiner (pour les tests) */

#endif
