/*
 * OpenRoyal - journal de diagnostic des redémarrages (TRACE=1 à la compilation, sinon rien n'est compilé).
 *
 * Sert à savoir pourquoi la radio redémarre quand on ne peut pas le voir à l'écran. Le firmware pose des repères
 * au fil de sa marche ; à chaque démarrage, la cause matérielle du reset (IFG1) et le dernier repère de la vie
 * précédente sont rangés dans un journal en RAM non initialisée, qui survit aux resets. Il se relit par la sonde :
 * tools/openroyal_journal.py (la structure ci-dessous y est recopiée : les tenir d'accord).
 * Avec HF_CHECK_OFF=1 en plus, l'émission part sans attendre ENTER : de quoi reproduire un défaut de mise en route
 * sans personne devant la radio. Le journal a trouvé, le 24/12/2026, le conflit des broches P2.3 et P3.6 et la
 * remise en marche prise pour une reprise après chien de garde.
 */
#ifndef TRACE_H
#define TRACE_H

#include <stdint.h>

/* Repères */
#define TRACE_NEW        0xffU /* pas de vie précédente : journal vierge (mise sous tension, RAM perdue) */
#define TRACE_MAIN       1U    /* entrée dans main */
#define TRACE_SLEEP      2U    /* interrupteur sur arrêt au démarrage : veille */
#define TRACE_RUNNING    3U    /* boucle principale atteinte */
#define TRACE_BOARD      4U    /* initialisation de main : ports et horloges faits, interrupteur lu sur marche */
#define TRACE_LCD        5U    /* écran démarré */
#define TRACE_UI         6U    /* interface initialisée */
#define TRACE_INPUTS     7U    /* entrées initialisées */
#define TRACE_MELODY     8U    /* mélodie lancée (mise en marche normale) */
#define TRACE_STORE      9U    /* mémoires parcourues */
#define TRACE_APP        13U   /* app_init fait */
#define TRACE_HF_INIT    10U   /* émission demandée : avant l'ouverture de la liaison série */
#define TRACE_HF_POWER   11U   /* module mis sous tension */
#define TRACE_HF_SENT    12U   /* première trame confiée à la liaison */
#define TRACE_OFF_SWITCH 20U   /* arrêt décidé : interrupteur lu sur arrêt */
#define TRACE_OFF_ACCU   21U   /* arrêt décidé : accu sous le seuil */
#define TRACE_WAKE       0x40U /* ajouté au repère en cours : fin de veille, reset demandé par power_shutdown */
#define TRACE_VECTOR     0x80U /* + numéro du vecteur : interruption sans routine */

/* Routines d'interruption */
#define TRACE_ISR_TX 1U
#define TRACE_ISR_RX 2U

#if defined(TRACE) && TRACE
#define TRACE_BOOTS 8U

typedef struct {
	uint8_t stage;    /* dernier repère */
	uint8_t isr;      /* routine d'interruption en cours (TRACE_ISR_*), 0 hors interruption */
	uint16_t ticks;   /* tick_ms() au dernier signe de vie */
	uint16_t extra;   /* valeur gardée par trace_alive */
	uint16_t tx, rx;  /* octets émis vers le module et reçus de lui */
	uint8_t last_rx;  /* dernier octet reçu */
	uint8_t ifg1;     /* dans boot[] : IFG1 à l'entrée de main, pour le démarrage qui a suivi cette vie */
	uint16_t fctl3;   /* dans boot[] : FCTL3 au même moment (KEYV : écriture en flash sans mot de passe) */
} trace_life_s;

typedef struct {
	uint16_t magic;
	uint16_t count;              /* démarrages notés depuis que le journal existe */
	trace_life_s now;            /* vie en cours */
	trace_life_s boot[TRACE_BOOTS]; /* vies précédentes, avec la cause du reset qui les a terminées */
	uint8_t deaths[32];          /* nombre de vies terminées à chaque repère (5 bits de poids faible), plafonné à 255 */
	uint16_t by_reset_pin;       /* démarrages dus à la broche de reset (RSTIFG) */
	uint16_t wake_at, sleep_at, off_at; /* valeur de count à la dernière remise en marche, mise en veille, décision d'arrêt */
} trace_journal_s;

extern trace_journal_s trace_journal;

void trace_boot(void);                    /* à l'entrée de main, avant toute écriture dans IFG1 */
#define trace(code)        (trace_journal.now.stage = (code))
#define trace_add(flag)    (trace_journal.now.stage |= (flag))
void trace_alive(uint16_t extra);         /* à chaque tour : heure du dernier signe de vie, et une valeur à garder */
#define trace_isr(code)    (trace_journal.now.isr = (code))
#define trace_at(field)     (trace_journal.field = trace_journal.count) /* wake_at, sleep_at ou off_at */
#define trace_tx()         (++trace_journal.now.tx)
#define trace_rx(byte)     (++trace_journal.now.rx, trace_journal.now.last_rx = (byte))
#else
#define trace_boot()       ((void)0)
#define trace(stage)       ((void)0)
#define trace_add(flag)    ((void)0)
#define trace_alive(extra) ((void)0)
#define trace_isr(code)    ((void)0)
#define trace_at(field)    ((void)0)
#define trace_tx()         ((void)0)
#define trace_rx(byte)     ((void)0)
#endif

#endif
