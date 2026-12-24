/*
 * Aperçu sur PC de l'écran de diagnostic graphique : rend la scène tranche par tranche, comme sur la radio, et écrit
 * une image PBM par scénario. `make preview` les convertit en PNG agrandis (tools/pbm2png.py).
 */
#include <stdio.h>
#include <string.h>
#include "diagview.h"
#include "gfx.h"

/* 132 x 64 pour l'écran d'origine, 400 x 240 pour l'écran Sharp (LCD_LS027=1) */
#if LCD_LS027
#define FRAME_W 400U
#define FRAME_H 240U
#else
#define FRAME_W GFX_WIDTH
#define FRAME_H GFX_HEIGHT
#endif

static void render(const char *path, const diag_inputs_s *inputs)
{
	static unsigned char frame[FRAME_H][FRAME_W];
	diag_track(inputs);
	for (unsigned step = 0; step < GFX_STEPS; ++step) {
		gfx_begin((uint8_t)step);
		diag_draw(inputs);
#if LCD_LS027
		for (unsigned line = 0; line < HD_BAND_LINES; ++line)
			for (unsigned x = 0; x < FRAME_W; ++x)
				frame[step * HD_BAND_LINES + line][x] = !(hd_band[line * HD_LINE_PITCH + x / 8U] >> (7U - x % 8U) & 1U);
#else
		for (unsigned x = 0; x < GFX_WIDTH; ++x)
			for (unsigned bit = 0; bit < 8; ++bit)
				frame[step * 8 + bit][x] = (gfx_page_buffer[x] >> bit) & 1;
#endif
	}
	FILE *file = fopen(path, "w");
	if (!file) {
		perror(path);
		return;
	}
	fprintf(file, "P1\n%u %u\n", FRAME_W, FRAME_H);
	for (unsigned y = 0; y < FRAME_H; ++y) {
		for (unsigned x = 0; x < FRAME_W; ++x)
			fputc(frame[y][x] ? '1' : '0', file);
		fputc('\n', file);
	}
	fclose(file);
	printf("%s\n", path);
}

/* Mesure brute au milieu du niveau `code` : touches (voies 4 à 6), puis interrupteurs (voies 0 à 3) */
static uint16_t ladder(unsigned code)
{
	return (uint16_t)(code * 256 + 100);
}

static uint16_t ladder_switch(unsigned code)
{
	uint16_t raw = 0;
	while (raw < 4095 && diag_mux_code(0, raw) != code)
		++raw;
	return (uint16_t)(raw + 60);
}

int main(int argc, char **argv)
{
	const char *directory = argc > 1 ? argv[1] : ".";
	char path[512];
	diag_inputs_s inputs;

	/* 1. tout au repos : interrupteurs 3 positions au milieu, touches relâchées */
	memset(&inputs, 0, sizeof inputs);
	for (int axis = 0; axis < 4; ++axis)
		inputs.stick[axis] = 2047;
	inputs.slider[0] = inputs.slider[1] = 2047;
	inputs.mux_raw[0] = ladder_switch(0xf);
	inputs.mux_raw[1] = ladder_switch(0xa);
	inputs.mux_raw[2] = ladder_switch(0xf);
	inputs.mux_raw[3] = ladder_switch(0xa);
	inputs.centivolts = 742;
	snprintf(path, sizeof path, "%s/diag_repos.pbm", directory);
	render(path, &inputs);

	/* 2. tout actionné : manches en butée, touches enfoncées, une touche de trim et une touche du clavier */
	inputs.stick[0] = 0;
	inputs.stick[1] = 4095;
	inputs.stick[2] = 4095;
	inputs.stick[3] = 0;
	inputs.slider[0] = 4095;
	inputs.slider[1] = 0;
	inputs.mux_raw[0] = ladder_switch(0x6); /* G en haut, J à droite */
	inputs.mux_raw[1] = ladder_switch(0x5); /* I et K basculés, H et digi-adjusteur droit enfoncés */
	inputs.mux_raw[2] = ladder_switch(0x9); /* L en bas, O à gauche */
	inputs.mux_raw[3] = ladder_switch(0x0); /* M et digi-adjusteur gauche enfoncés */
	inputs.mux_raw[4] = ladder(3);   /* trim gauche : touche de gauche */
	inputs.mux_raw[5] = ladder(10);  /* trim droit : haut et bas ensemble */
	inputs.mux_raw[6] = ladder(4);   /* clavier : touche large */
	inputs.encoder[0] = 3;
	inputs.encoder[1] = -2;
	snprintf(path, sizeof path, "%s/diag_actif.pbm", directory);
	render(path, &inputs);
	return 0;
}
