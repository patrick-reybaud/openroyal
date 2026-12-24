/*
 * OpenRoyal - mise en marche : écran de démarrage, contrôles et somme de contrôle du programme.
 *
 * L'écran de démarrage (nom du firmware, version, modèle en service) dure une seconde. Il n'y a pas d'autotest à
 * attendre : seuls sont faits, au bout de 0,3 s, les contrôles qui ne prennent pas de temps. Tout va bien : rien
 * n'est dit. Sinon chaque défaut a son écran d'attention, qui nomme ce qui est en cause et attend ENTER :
 *   - la mémoire en service ne s'est pas relue ;
 *   - la mesure d'un manche est collée à une butée du convertisseur (fil coupé, court-circuit) ;
 *   - une touche autre que Setup est tenue depuis la mise en marche ;
 *   - l'étalonnage des manches et curseurs n'a pas été fait, ou un axe y est inutilisable.
 * Réglages d'usine et accu faible sont seulement dits, sur l'écran de démarrage. Rien n'est émis avant la fin.
 * Touche Setup tenue pendant la mise en marche : la radio démarre sans émettre et n'émettra pas avant d'avoir été
 * éteinte (même geste que sur le firmware d'origine, notice Royal evo § 9.2.3).
 *
 * La somme de contrôle du programme, seul contrôle qui dure (plusieurs secondes), se calcule en tâche de fond à
 * partir de la mise en marche, sans rien retarder. Fausse, elle est annoncée par un écran d'attention et reste en
 * alerte sur l'écran d'état. La page Mesures la montre et la refait à la demande.
 */
#ifndef BOOT_H
#define BOOT_H

#include "inputs.h"

void boot_start(void);      /* à la mise en marche, avant la boucle principale */
void boot_skip(void);       /* redémarrage par le chien de garde : ni écran ni contrôles, émission immédiate */
bool boot_active(void);     /* écran de démarrage, ou défaut en attente de confirmation */
void boot_run(void);        /* toutes les 10 ms, toujours : avance la somme de contrôle du programme */
void boot_input(key_e key); /* toutes les 10 ms tant que boot_active() */
void boot_draw(void);

enum { PROGRAM_UNCHECKED, PROGRAM_CHECKING, PROGRAM_GOOD, PROGRAM_ALTERED };
uint8_t boot_program(uint8_t *percent); /* PROGRAM_* ; `percent` (ou NULL) : avancement du calcul */
void boot_program_check(void);          /* (re)lance le calcul */
bool boot_program_alarm(void);          /* programme altéré, pas encore confirmé par ENTER */
void boot_program_confirm(void);

#endif
