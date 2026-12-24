/* OpenRoyal - protocole CRSF, voir crsf.h */
#include "crsf.h"

#include "bits.h"

/* CRC-8 de polynôme 0xD5, par table de 16 valeurs, un quartet à la fois : calculé bit à bit, celui d'une trame de
 * voies prenait 0,4 ms à 8 MHz, à chaque trame. (Une table de 256 valeurs irait encore deux fois plus vite, pour
 * 0,05 ms de moins par trame ; la flash n'a pas ces 240 octets.) */
#define CRC_STEP(c)   (uint8_t)(((c) & 0x80U) ? (((c) << 1) ^ 0xd5U) : ((c) << 1))
#define CRC_NIBBLE(n) CRC_STEP(CRC_STEP(CRC_STEP(CRC_STEP((uint8_t)((n) << 4)))))
#define CRC_4(n)      CRC_NIBBLE(n), CRC_NIBBLE((n) + 1U), CRC_NIBBLE((n) + 2U), CRC_NIBBLE((n) + 3U)
static const uint8_t crc_table[16] = {CRC_4(0U), CRC_4(4U), CRC_4(8U), CRC_4(12U)};

uint8_t crsf_crc8(const uint8_t *data, uint8_t length)
{
	uint8_t crc = 0;
	while (length--) {
		crc ^= *data++;
		crc = nibble_up(crc) ^ crc_table[high_nibble(crc)];
		crc = nibble_up(crc) ^ crc_table[high_nibble(crc)];
	}
	return crc;
}

uint16_t crsf_from_command(const int16_t command)
{
	/* 1024 -> 820 pas : 992 +/- 820 = 172..1812. La division par 256 se fait par octets (bits.h) : elle arrondit par
	 * défaut, et se corrige d'un pas pour un produit négatif non multiple de 256, la division du C arrondissant vers
	 * zéro. */
	const int32_t product = (int32_t)command * 205;
	int16_t steps = (int16_t)shift_8((uint32_t)product);
	if (product < 0 && (uint8_t)product)
		++steps;
	int16_t value = (int16_t)(CRSF_VALUE_CENTER + steps);
	if (value < 0)
		value = 0;
	if (value > 1984)
		value = 1984;
	return (uint16_t)value;
}

void crsf_build_channels(uint8_t *const frame, const uint16_t *const channels)
{
	frame[0] = CRSF_ADDRESS_MODULE;
	frame[1] = CRSF_CHANNELS_FRAME - 2U; /* type + charge utile + CRC */
	frame[2] = CRSF_TYPE_CHANNELS;
	/* 16 valeurs de 11 bits, rangées bit de poids faible en tête. `pending` garde les `bits` bits (moins de 8) qui
	 * n'ont pas encore rempli un octet ; la valeur suivante est placée au-dessus d'eux par une multiplication. */
	static const uint16_t power[8] = {1U, 2U, 4U, 8U, 16U, 32U, 64U, 128U};
	uint8_t pending = 0, bits = 0;
	uint8_t *out = &frame[3];
	for (uint8_t channel = 0; channel < CRSF_CHANNELS; ++channel) {
		const uint32_t wide = (uint32_t)(channels[channel] & 0x7ffU) * power[bits];
		const uint16_t low = (uint16_t)wide | pending;
		*out++ = (uint8_t)low;
		bits = (uint8_t)(bits + 3U); /* 11 bits de plus, 8 de moins */
		if (bits >= 8U) {
			*out++ = high_byte(low);
			pending = (uint8_t)(wide >> 16);
			bits = (uint8_t)(bits - 8U);
		} else
			pending = high_byte(low);
	}
	*out = crsf_crc8(&frame[2], CRSF_CHANNELS_FRAME - 3U);
}

bool crsf_parse_byte(crsf_parser_s *const parser, const uint8_t byte)
{
	if (parser->length == 0U) {
		/* Une trame commence par une adresse connue */
		if (byte != CRSF_ADDRESS_RADIO && byte != CRSF_SYNC && byte != CRSF_ADDRESS_MODULE)
			return false;
	} else if (parser->length == 1U) {
		/* Longueur : type + charge utile + CRC */
		if (byte < 2U || byte > CRSF_MAX_FRAME - 2U) {
			parser->length = 0;
			return false;
		}
	}
	parser->frame[parser->length++] = byte;
	if (parser->length < 2U || parser->length < (uint8_t)(parser->frame[1] + 2U))
		return false;

	const uint8_t total = parser->length;
	parser->length = 0;
	if (crsf_crc8(&parser->frame[2], total - 3U) != parser->frame[total - 1U]) {
		++parser->crc_errors;
		return false;
	}
	return true;
}

bool crsf_decode_link_stats(const uint8_t *const frame, crsf_link_stats_s *const stats)
{
	if (frame[2] != CRSF_TYPE_LINK_STATS || frame[1] < 12U)
		return false;
	const uint8_t *const payload = &frame[3];
	stats->uplink_rssi_1 = payload[0];
	stats->uplink_rssi_2 = payload[1];
	stats->uplink_quality = payload[2];
	stats->uplink_snr = (int8_t)payload[3];
	stats->active_antenna = payload[4];
	stats->rf_mode = payload[5];
	stats->uplink_power = payload[6];
	stats->downlink_rssi = payload[7];
	stats->downlink_quality = payload[8];
	stats->downlink_snr = (int8_t)payload[9];
	return true;
}

bool crsf_decode_battery(const uint8_t *const frame, crsf_battery_s *const battery)
{
	if (frame[2] != CRSF_TYPE_BATTERY || frame[1] < 10U)
		return false;
	const uint8_t *const payload = &frame[3];
	/* champs en gros-boutiste */
	battery->decivolts = (uint16_t)((payload[0] << 8U) | payload[1]);
	battery->deciamps = (uint16_t)((payload[2] << 8U) | payload[3]);
	battery->consumed_mah = ((uint32_t)payload[4] << 16U) | ((uint32_t)payload[5] << 8U) | payload[6];
	battery->remaining_percent = payload[7];
	return true;
}
