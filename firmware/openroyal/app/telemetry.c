/*
 * OpenRoyal - compléments CRSF : voir telemetry.h.
 */
#include <string.h>
#include "telemetry.h"
#include "../src/crsf.h"

#define TYPE_COMMAND     0x32U
#define SUBCOMMAND_CRSF  0x10U
#define COMMAND_BIND     0x01U
#define COMMAND_MODEL_ID 0x05U

static uint16_t be16(const uint8_t *bytes)
{
	return (uint16_t)((uint16_t)bytes[0] << 8 | bytes[1]);
}

static int32_t be32(const uint8_t *bytes)
{
	return (int32_t)((uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | bytes[3]);
}

#if TELEMETRY_FULL
/*
 * Vitesse verticale sur un octet, telle que la range la trame d'altitude : v = (e^(0,026 |n|) - 1) m/s, du signe de
 * n. L'exponentielle se fait par les puissances de deux de l'exposant, en virgule fixe (4096 = 1) : sept
 * multiplications au plus, sans virgule flottante. Résultat en cm/s, de -2617 à +2617.
 */
static int16_t vario_unpack(const int8_t packed)
{
	static const uint16_t power[7] = {4204U, 4315U, 4545U, 5043U, 6209U, 9412U, 21628U}; /* 4096 e^(0,026 x 2^k) */
	uint8_t magnitude = (uint8_t)(packed < 0 ? -packed : packed);
	uint32_t factor = 4096UL;
	for (uint8_t bit = 0; magnitude; ++bit, magnitude >>= 1)
		if (magnitude & 1U)
			factor = (factor * power[bit]) >> 12;
	const int16_t speed = (int16_t)(((factor - 4096UL) * 100UL) >> 12);
	return packed < 0 ? (int16_t)-speed : speed;
}
#endif

bool telemetry_decode(const uint8_t *const frame, telemetry_s *const telemetry)
{
	const uint8_t payload = (uint8_t)(frame[1] - 2U); /* longueur annoncée, moins le type et le CRC */
	const uint8_t *const data = frame + 3;
	switch (frame[2]) {
	case CRSF_TYPE_GPS:
		if (payload < 15U)
			return false;
		telemetry->latitude = be32(data);
		telemetry->longitude = be32(data + 4);
		telemetry->speed = be16(data + 8);
		telemetry->heading = be16(data + 10);
		telemetry->gps_altitude = (int16_t)(be16(data + 12) - 1000U);
		telemetry->satellites = data[14];
		if (telemetry->speed > telemetry->speed_max)
			telemetry->speed_max = telemetry->speed;
		telemetry->valid |= TELEMETRY_GPS;
		return true;
#if TELEMETRY_FULL
	case CRSF_TYPE_GPS_TIME:
		/* année (2 octets), mois, jour, heure, minute, seconde, millisecondes (2 octets) */
		if (payload < 7U)
			return false;
		telemetry->hour = data[4];
		telemetry->minute = data[5];
		telemetry->second = data[6];
		telemetry->valid |= TELEMETRY_TIME;
		return true;
#endif
	case CRSF_TYPE_VARIO:
		if (payload < 2U)
			return false;
		telemetry->vario = (int16_t)be16(data);
		telemetry->valid |= TELEMETRY_VARIO;
		return true;
	case CRSF_TYPE_BARO_ALT: {
		if (payload < 2U)
			return false;
		/* Bit de poids fort à 0 : décimètres décalés de 1 000 m ; à 1 : mètres */
		const uint16_t raw = be16(data);
		const int32_t decimetres = raw & 0x8000U ? (int32_t)(raw & 0x7fffU) * 10 : (int32_t)raw - 10000;
		telemetry->altitude = (int16_t)(decimetres > 32767 ? 32767 : decimetres);
		if (!(telemetry->valid & TELEMETRY_ALTITUDE) || telemetry->altitude > telemetry->altitude_max)
			telemetry->altitude_max = telemetry->altitude;
		telemetry->valid |= TELEMETRY_ALTITUDE;
		/* La vitesse verticale suit, selon l'émetteur de la trame : sur deux octets, en cm/s (ExpressLRS), ou sur un
		 * seul, comprimée (description du protocole) */
		if (payload >= 4U) {
			telemetry->vario = (int16_t)be16(data + 2);
			telemetry->valid |= TELEMETRY_VARIO;
		}
#if TELEMETRY_FULL
		else if (payload == 3U) {
			telemetry->vario = vario_unpack((int8_t)data[2]);
			telemetry->valid |= TELEMETRY_VARIO;
		}
#endif
		return true;
	}
#if TELEMETRY_FULL
	case CRSF_TYPE_AIRSPEED:
		if (payload < 2U)
			return false;
		telemetry->airspeed = be16(data);
		telemetry->valid |= TELEMETRY_AIRSPEED;
		return true;
	case CRSF_TYPE_RPM: {
		/* Numéro de la source, puis une valeur de 24 bits signée par moteur */
		if (payload < 4U)
			return false;
		uint8_t count = (uint8_t)((payload - 1U) / 3U);
		if (count > TELEMETRY_RPMS)
			count = TELEMETRY_RPMS;
		for (uint8_t index = 0; index < count; ++index) {
			const uint8_t *const value = data + 1U + index * 3U;
			telemetry->rpm[index] = (int32_t)((uint32_t)(value[0] & 0x80U ? 0xffU : 0U) << 24 | (uint32_t)value[0] << 16
			                                  | (uint32_t)value[1] << 8 | value[2]);
		}
		telemetry->rpm_count = count;
		telemetry->valid |= TELEMETRY_RPM;
		return true;
	}
	case CRSF_TYPE_TEMP: {
		/* Numéro de la source, puis une température de 16 bits signée, en dixièmes de degré, par sonde */
		if (payload < 3U)
			return false;
		uint8_t count = (uint8_t)((payload - 1U) / 2U);
		if (count > TELEMETRY_TEMPS)
			count = TELEMETRY_TEMPS;
		for (uint8_t index = 0; index < count; ++index)
			telemetry->temperature[index] = (int16_t)be16(data + 1U + index * 2U);
		telemetry->temperature_count = count;
		telemetry->valid |= TELEMETRY_TEMP;
		return true;
	}
	case CRSF_TYPE_CELLS: {
		/* Numéro de la source, puis la tension de chaque élément en millivolts : on en garde le nombre, les extrêmes
		 * et la somme */
		if (payload < 3U)
			return false;
		const uint8_t count = (uint8_t)((payload - 1U) / 2U);
		uint16_t lowest = 0xffffU, highest = 0;
		uint32_t total = 0;
		for (uint8_t index = 0; index < count; ++index) {
			const uint16_t cell = be16(data + 1U + index * 2U);
			if (cell < lowest)
				lowest = cell;
			if (cell > highest)
				highest = cell;
			total += cell;
		}
		telemetry->cell_count = count;
		telemetry->cell_min = lowest;
		telemetry->cell_max = highest;
		telemetry->cells_total = (uint16_t)((total + 5U) / 10U);
		telemetry->valid |= TELEMETRY_CELLS;
		return true;
	}
	case CRSF_TYPE_ATTITUDE:
		/* Tangage, roulis, lacet en dix-millièmes de radian : x 0,0573 pour des dixièmes de degré (3755 / 65536) */
		if (payload < 6U)
			return false;
		telemetry->pitch = (int16_t)(((int32_t)(int16_t)be16(data) * 3755L) / 65536L);
		telemetry->roll = (int16_t)(((int32_t)(int16_t)be16(data + 2) * 3755L) / 65536L);
		telemetry->yaw = (int16_t)(((int32_t)(int16_t)be16(data + 4) * 3755L) / 65536L);
		telemetry->valid |= TELEMETRY_ATTITUDE;
		return true;
#endif
	case CRSF_TYPE_FLIGHT_MODE: {
		uint8_t length = 0;
		while (length < payload && length < sizeof telemetry->flight_mode - 1U && data[length] >= 0x20U
		       && data[length] < 0x7fU) {
			telemetry->flight_mode[length] = (char)data[length];
			++length;
		}
		telemetry->flight_mode[length] = '\0';
		telemetry->valid |= TELEMETRY_MODE;
		return true;
	}
	default:
		return false;
	}
}

void telemetry_reset(telemetry_s *const telemetry)
{
	telemetry->altitude_max = telemetry->altitude;
	telemetry->speed_max = telemetry->speed;
	telemetry->lq_min = 0xffU;
	telemetry->rssi_worst = 0;
}

int16_t link_rssi_dbm(const uint8_t raw)
{
	return raw >= 0x80U ? (int16_t)(int8_t)raw : (int16_t)-(int16_t)raw;
}

void telemetry_link(telemetry_s *const telemetry, const uint8_t quality, const uint8_t rssi)
{
	const uint8_t level = (uint8_t)-link_rssi_dbm(rssi);
	if (quality < telemetry->lq_min)
		telemetry->lq_min = quality;
	if (level > telemetry->rssi_worst)
		telemetry->rssi_worst = level;
}

/* Indice de puissance des statistiques de liaison, en milliwatts (description du protocole) */
uint16_t link_power_mw(const uint8_t index)
{
	static const uint16_t milliwatts[9] = {0U, 10U, 25U, 100U, 500U, 1000U, 2000U, 250U, 50U};
	return index < 9U ? milliwatts[index] : 0U;
}

/* Mode radio des statistiques de liaison : cadences d'un module ExpressLRS 2,4 GHz (numéros relevés dans
 * ExpressLRS 4.1.0). Les modes « Full » portent toutes les voies en pleine résolution. Autre module, autre bande :
 * le numéro seul. */
const char *link_mode_name(const uint8_t rf_mode)
{
	static const char *const names[13] = {"50Hz", NULL, "100Full", "150Hz", NULL, NULL, "250Hz", "333Full", "500Hz",
	                                      "D250", "D500", "F500", "F1000"};
	static char number[5];
	if (rf_mode >= 21U && rf_mode <= 33U && names[rf_mode - 21U])
		return names[rf_mode - 21U];
	number[0] = '#';
	number[1] = (char)('0' + rf_mode / 100U);
	number[2] = (char)('0' + rf_mode / 10U % 10U);
	number[3] = (char)('0' + rf_mode % 10U);
	number[4] = '\0';
	return number;
}

uint8_t format_coordinate(char *out, int32_t value)
{
	char *const start = out;
	uint32_t magnitude = (uint32_t)(value < 0 ? -value : value);
	if (value < 0)
		*out++ = '-';
	const uint16_t degrees = (uint16_t)(magnitude / 10000000UL);
	uint32_t fraction = (magnitude % 10000000UL) / 100UL; /* 5 décimales */
	if (degrees >= 100U)
		*out++ = (char)('0' + degrees / 100U);
	if (degrees >= 10U)
		*out++ = (char)('0' + degrees / 10U % 10U);
	*out++ = (char)('0' + degrees % 10U);
	*out++ = '.';
	for (uint32_t divisor = 10000UL; divisor; divisor /= 10UL) {
		*out++ = (char)('0' + fraction / divisor);
		fraction %= divisor;
	}
	*out = '\0';
	return (uint8_t)(out - start);
}

uint8_t crc8_poly(const uint8_t *data, uint8_t length, const uint8_t polynomial)
{
	uint8_t crc = 0;
	while (length--) {
		crc ^= *data++;
		for (uint8_t bit = 0; bit < 8U; ++bit)
			crc = crc & 0x80U ? (uint8_t)((crc << 1) ^ polynomial) : (uint8_t)(crc << 1);
	}
	return crc;
}

/* Trame de commande : type, destinataire, émetteur, sous-commande, commande, paramètres, CRC de commande
 * (polynôme 0xBA), CRC de trame (0xD5) */
static uint8_t build_command(uint8_t *const frame, const uint8_t command, const uint8_t *const parameter,
                             const uint8_t parameters)
{
	uint8_t length = 0;
	frame[length++] = CRSF_SYNC;
	frame[length++] = (uint8_t)(7U + parameters); /* du type au CRC de trame inclus */
	frame[length++] = TYPE_COMMAND;
	frame[length++] = CRSF_ADDRESS_MODULE;
	frame[length++] = CRSF_ADDRESS_RADIO;
	frame[length++] = SUBCOMMAND_CRSF;
	frame[length++] = command;
	for (uint8_t index = 0; index < parameters; ++index)
		frame[length++] = parameter[index];
	frame[length] = crc8_poly(frame + 2, (uint8_t)(length - 2U), 0xbaU);
	++length;
	frame[length] = crc8_poly(frame + 2, (uint8_t)(length - 2U), 0xd5U);
	return (uint8_t)(length + 1U);
}

uint8_t crsf_build_model_id(uint8_t *const frame, const uint8_t model_id)
{
	return build_command(frame, COMMAND_MODEL_ID, &model_id, 1U);
}

uint8_t crsf_build_bind(uint8_t *const frame)
{
	return build_command(frame, COMMAND_BIND, NULL, 0U);
}
