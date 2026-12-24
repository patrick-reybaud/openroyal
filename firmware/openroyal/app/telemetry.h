/*
 * OpenRoyal - compléments CRSF du firmware complet : télémétrie au-delà de la liaison et de l'accu (GPS et son heure,
 * variomètre, altitude, vitesse air, assiette, régime, températures, éléments d'accu, mode de vol) et commandes vers
 * le module (numéro de modèle, appairage).
 * Sans dépendance matérielle. Formats repris de la description publique du protocole CRSF.
 */
#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdbool.h>
#include <stdint.h>
#include "../src/mcu.h"

/* Télémétrie complète (heure du GPS, vitesse air, assiette, régimes, températures, éléments d'accu, et leur écran) :
 * sur le MSP430F2618 seulement, la flash du MSP430F149 est pleine à 1,4 Ko près */
#ifndef TELEMETRY_FULL
#define TELEMETRY_FULL MCU_F2618
#endif

/* Ce qui a été reçu depuis la mise en marche (telemetry_s.valid) */
#define TELEMETRY_GPS      0x0001U
#define TELEMETRY_VARIO    0x0002U
#define TELEMETRY_ALTITUDE 0x0004U
#define TELEMETRY_MODE     0x0008U
#define TELEMETRY_AIRSPEED 0x0010U
#define TELEMETRY_ATTITUDE 0x0020U
#define TELEMETRY_RPM      0x0040U
#define TELEMETRY_TEMP     0x0080U
#define TELEMETRY_CELLS    0x0100U
#define TELEMETRY_TIME     0x0200U

#define TELEMETRY_RPMS  4U /* valeurs gardées d'une trame de régimes, de températures */
#define TELEMETRY_TEMPS 4U

typedef struct telemetry {
	uint16_t valid;         /* TELEMETRY_* */
	int32_t latitude;       /* degrés x 10 000 000 */
	int32_t longitude;
	uint16_t speed;         /* dixièmes de km/h (GPS) */
	uint16_t speed_max;
	uint16_t heading;       /* centièmes de degré */
	int16_t gps_altitude;   /* m */
	uint8_t satellites;
	int16_t vario;          /* cm/s */
	int16_t altitude;       /* dm, altitude barométrique */
	int16_t altitude_max;   /* dm */
	char flight_mode[16];   /* texte du contrôleur de vol, terminé par 0 */
	uint8_t lq_min;         /* pire qualité de liaison montante depuis la remise à zéro, en % ; 0xff : aucune */
	uint8_t rssi_worst;     /* pire niveau reçu par le modèle, en dBm changés de signe */
#if TELEMETRY_FULL
	uint8_t hour, minute, second; /* heure du GPS (UTC) */
	uint16_t airspeed;      /* dixièmes de km/h */
	int16_t pitch, roll, yaw; /* dixièmes de degré */
	uint8_t rpm_count, temperature_count, cell_count;
	int32_t rpm[TELEMETRY_RPMS];          /* tours par minute */
	int16_t temperature[TELEMETRY_TEMPS]; /* dixièmes de degré Celsius */
	uint16_t cell_min, cell_max;          /* mV : élément le plus bas, le plus haut */
	uint16_t cells_total;                 /* centièmes de volt : somme des éléments */
#endif
} telemetry_s;

/* Décode une trame validée (crsf_parse_byte) ; true si elle a été reconnue */
bool telemetry_decode(const uint8_t *frame, telemetry_s *telemetry);
void telemetry_reset(telemetry_s *telemetry); /* « Reset Sensor » : oublie les extrêmes */
/* Statistiques de liaison reçues : tient les pires valeurs à jour */
void telemetry_link(telemetry_s *telemetry, uint8_t quality, uint8_t rssi);
/* Niveau reçu d'une trame de statistiques, en dBm (négatif). L'octet est soit le niveau changé de signe (description
 * du protocole), soit le niveau lui-même, signé (ExpressLRS) : les deux se lisent ici. */
int16_t link_rssi_dbm(uint8_t raw);

/* Octets « puissance » et « mode » des statistiques de liaison, en clair */
uint16_t link_power_mw(uint8_t index);
const char *link_mode_name(uint8_t rf_mode);

/* Coordonnée en degrés décimaux, 5 décimales : « -12.34567 ». Renvoie la longueur. */
uint8_t format_coordinate(char *out, int32_t value);

#define CRSF_COMMAND_MAX 10U
/* Trames de commande vers le module ; renvoient la longueur écrite dans `frame` (CRSF_COMMAND_MAX au plus) */
uint8_t crsf_build_model_id(uint8_t *frame, uint8_t model_id);
uint8_t crsf_build_bind(uint8_t *frame);
uint8_t crc8_poly(const uint8_t *data, uint8_t length, uint8_t polynomial);

#endif
