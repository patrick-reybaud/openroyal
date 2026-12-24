/*
 * OpenRoyal - protocole CRSF (ExpressLRS / Crossfire), côté radio.
 * Module sans dépendance matérielle : il se compile aussi sur PC pour les tests.
 */
#ifndef CRSF_H
#define CRSF_H

#include <stdbool.h>
#include <stdint.h>

#define CRSF_ADDRESS_MODULE 0xeeU /* trames radio -> module */
#define CRSF_ADDRESS_RADIO  0xeaU /* trames module -> radio */
#define CRSF_SYNC           0xc8U

#define CRSF_TYPE_GPS         0x02U
#define CRSF_TYPE_GPS_TIME    0x03U
#define CRSF_TYPE_VARIO       0x07U
#define CRSF_TYPE_BATTERY     0x08U
#define CRSF_TYPE_BARO_ALT    0x09U
#define CRSF_TYPE_AIRSPEED    0x0aU
#define CRSF_TYPE_RPM         0x0cU
#define CRSF_TYPE_TEMP        0x0dU
#define CRSF_TYPE_CELLS       0x0eU
#define CRSF_TYPE_LINK_STATS  0x14U
#define CRSF_TYPE_CHANNELS    0x16U
#define CRSF_TYPE_ATTITUDE    0x1eU
#define CRSF_TYPE_FLIGHT_MODE 0x21U

#define CRSF_CHANNELS        16U
#define CRSF_CHANNELS_FRAME  26U /* adresse + longueur + type + 22 octets + CRC */
#define CRSF_MAX_FRAME       64U

#define CRSF_VALUE_MIN    172U
#define CRSF_VALUE_CENTER 992U
#define CRSF_VALUE_MAX    1811U

typedef struct crsf_link_stats {
	uint8_t uplink_rssi_1;    /* -dBm */
	uint8_t uplink_rssi_2;    /* -dBm */
	uint8_t uplink_quality;   /* % */
	int8_t uplink_snr;        /* dB */
	uint8_t active_antenna;
	uint8_t rf_mode;
	uint8_t uplink_power;     /* index */
	uint8_t downlink_rssi;    /* -dBm */
	uint8_t downlink_quality; /* % */
	int8_t downlink_snr;      /* dB */
} crsf_link_stats_s;

typedef struct crsf_battery {
	uint16_t decivolts;
	uint16_t deciamps;
	uint32_t consumed_mah;
	uint8_t remaining_percent;
} crsf_battery_s;

typedef struct crsf_parser {
	uint8_t frame[CRSF_MAX_FRAME];
	uint8_t length; /* octets reçus */
	uint16_t crc_errors;
} crsf_parser_s;

uint8_t crsf_crc8(const uint8_t *data, uint8_t length);

/* Commande interne -1024..+1024 (= -100 %..+100 %) vers valeur CRSF, bornée à 0..1984 */
uint16_t crsf_from_command(int16_t command);

/* Construit la trame des 16 voies dans `frame` (CRSF_CHANNELS_FRAME octets) */
void crsf_build_channels(uint8_t *frame, const uint16_t *channels);

/* Pousse un octet reçu ; renvoie true quand `parser->frame` contient une trame complète et valide */
bool crsf_parse_byte(crsf_parser_s *parser, uint8_t byte);

/* Décodage de la charge utile d'une trame validée (type en frame[2]) */
bool crsf_decode_link_stats(const uint8_t *frame, crsf_link_stats_s *stats);
bool crsf_decode_battery(const uint8_t *frame, crsf_battery_s *battery);

#endif
