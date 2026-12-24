/* Tests sur PC du module CRSF : make test */
#include <stdio.h>
#include <string.h>
#include "crsf.h"

static int failures;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			printf("ECHEC ligne %d : %s\n", __LINE__, #condition); \
			++failures; \
		} \
	} while (0)

int main(void)
{
	/* Valeur de contrôle standard du CRC-8 de polynôme 0xD5 */
	CHECK(crsf_crc8((const uint8_t *)"123456789", 9) == 0xbc);

	/* La table du CRC contre le calcul bit à bit, sur des suites quelconques de 0 à 40 octets */
	{
		uint32_t state = 0x1234567u;
		for (unsigned round = 0; round < 200000u; ++round) {
			uint8_t data[40];
			const unsigned length = round < 256u ? 1u : round % 41u;
			uint8_t expected = 0;
			for (unsigned i = 0; i < length; ++i) {
				state = state * 1664525u + 1013904223u;
				data[i] = round < 256u ? (uint8_t)round : (uint8_t)(state >> 24);
				expected ^= data[i];
				for (unsigned bit = 0; bit < 8u; ++bit)
					expected = (uint8_t)(expected & 0x80u ? (expected << 1) ^ 0xd5u : expected << 1);
			}
			if (crsf_crc8(data, (uint8_t)length) != expected) {
				CHECK(!"CRC par table different du CRC bit a bit");
				break;
			}
		}
	}

	/* Conversion des commandes */
	CHECK(crsf_from_command(0) == 992);
	CHECK(crsf_from_command(-1024) == 172);
	CHECK(crsf_from_command(1024) == 1812);
	CHECK(crsf_from_command(-32000) == 0);
	CHECK(crsf_from_command(32000) == 1984);

	/* Trame des voies : structure, puis décodage indépendant du rangement sur 11 bits */
	uint16_t channels[CRSF_CHANNELS];
	for (unsigned i = 0; i < CRSF_CHANNELS; ++i)
		channels[i] = (uint16_t)(172 + i * 100);
	uint8_t frame[CRSF_CHANNELS_FRAME];
	crsf_build_channels(frame, channels);
	CHECK(frame[0] == 0xee && frame[1] == 24 && frame[2] == 0x16);
	CHECK(frame[25] == crsf_crc8(&frame[2], 23));
	for (unsigned i = 0; i < CRSF_CHANNELS; ++i) {
		unsigned value = 0;
		for (unsigned bit = 0; bit < 11; ++bit) {
			const unsigned position = i * 11 + bit;
			if (frame[3 + position / 8] & (1u << (position % 8)))
				value |= 1u << bit;
		}
		CHECK(value == channels[i]);
	}

	/* Toutes les voies au neutre : les 22 octets suivent un motif connu */
	for (unsigned i = 0; i < CRSF_CHANNELS; ++i)
		channels[i] = 992;
	crsf_build_channels(frame, channels);
	static const uint8_t neutral[11] = {0xe0, 0x03, 0x1f, 0xf8, 0xc0, 0x07, 0x3e, 0xf0, 0x81, 0x0f, 0x7c};
	CHECK(memcmp(&frame[3], neutral, 11) == 0 && memcmp(&frame[14], neutral, 11) == 0);

	/* Analyseur : une trame de statistiques de liaison précédée de bruit, puis la même avec un CRC faux */
	uint8_t stats_frame[14] = {0xea, 12, 0x14, 70, 72, 98, 0xf8, 1, 4, 3, 65, 100, 7};
	stats_frame[13] = crsf_crc8(&stats_frame[2], 11);
	crsf_parser_s parser;
	memset(&parser, 0, sizeof(parser));
	const uint8_t noise[3] = {0x00, 0x55, 0x13};
	for (unsigned i = 0; i < 3; ++i)
		CHECK(!crsf_parse_byte(&parser, noise[i]));
	bool complete = false;
	for (unsigned i = 0; i < 14; ++i)
		complete = crsf_parse_byte(&parser, stats_frame[i]);
	CHECK(complete);
	crsf_link_stats_s stats;
	CHECK(crsf_decode_link_stats(parser.frame, &stats));
	CHECK(stats.uplink_rssi_1 == 70 && stats.uplink_quality == 98 && stats.uplink_snr == -8);
	CHECK(stats.downlink_rssi == 65 && stats.downlink_quality == 100 && stats.downlink_snr == 7);

	stats_frame[13] ^= 0x01;
	complete = false;
	for (unsigned i = 0; i < 14; ++i)
		complete = crsf_parse_byte(&parser, stats_frame[i]);
	CHECK(!complete && parser.crc_errors == 1);

	/* Batterie : 11,7 V, 3,2 A, 1234 mAh, 56 % */
	uint8_t battery_frame[12] = {0xea, 10, 0x08, 0x00, 117, 0x00, 32, 0x00, 0x04, 0xd2, 56};
	battery_frame[11] = crsf_crc8(&battery_frame[2], 9);
	complete = false;
	for (unsigned i = 0; i < 12; ++i)
		complete = crsf_parse_byte(&parser, battery_frame[i]);
	crsf_battery_s battery;
	CHECK(complete && crsf_decode_battery(parser.frame, &battery));
	CHECK(battery.decivolts == 117 && battery.deciamps == 32 && battery.consumed_mah == 1234);
	CHECK(battery.remaining_percent == 56);

	printf(failures ? "%d test(s) en echec\n" : "tests CRSF : tous passent\n", failures);
	return failures != 0;
}
