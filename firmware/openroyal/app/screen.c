/*
 * OpenRoyal - rafraîchissement de l'écran : voir screen.h.
 */
#include "screen.h"
#include "draw.h"
#include "platform.h"
#include "store.h"
#include "ui.h"

#if LCD_LS027

#define PAGES          8U
#define BANDS_PER_PAGE (DRAW_STEPS / PAGES) /* 5 bandes de 6 lignes, ou 1 bande de 30 lignes (../src/hd.h) */
#define SAMPLE_MS      50U   /* les mesures figées pour une image (courbes, test des organes) : 20 fois par seconde */
#define REFRESH_MS     1000U /* une page renvoyée d'office par seconde : une ligne altérée est corrigée en 8 s */
#define REFRESH_LATE   4000U /* ... quand l'écran est au repos ; sinon elle attend, mais pas plus que cela */
#define RESTART_MS     150U  /* après une touche, reprise par la ligne sélectionnée, mais pas plus souvent */

static uint16_t shown[PAGES][2]; /* signature de ce que l'écran montre, par page */
static uint8_t known;            /* bit p : shown[p] est valable */
#if DRAW_DOUBLE
/* Envoi par le DMA, une bande de 30 lignes par ligne de texte : le haut et le bas d'une bande sont le plus souvent
 * blancs. Marges blanches de ce que l'écran montre de chaque bande, en lignes ; 0 et 0 : inconnu, tout est à
 * envoyer ; HD_BAND_LINES des deux côtés : bande blanche. Voir lines_due. */
static uint8_t white_top[PAGES], white_bottom[PAGES];
#if DRAW_STEPS != PAGES
#error "les marges blanches sont tenues par ligne de texte : une bande par ligne de texte"
#endif
#else
static uint8_t blank[PAGES];     /* bit b : la bande b de la page est blanche à l'écran */
#endif
static uint8_t page;             /* page en cours */
static uint8_t band;             /* 0 : relevé à faire ; 1 à 5 : bande à dessiner */
static uint8_t first_step;       /* numéro de la première bande de la page en cours */
static uint16_t target[2];       /* signature de la page en cours de dessin */
static bool steady;              /* toutes ses bandes ont été dessinées avec cette signature */
static bool sample;              /* figer les mesures au prochain relevé */
static bool jump;                /* une touche a agi : aller d'abord à la ligne sélectionnée */
static bool focused;             /* la page en cours est cette ligne : ensuite, reprise en haut de l'écran */
static uint8_t clean;            /* relevés successifs sans rien à redessiner */
static uint16_t sample_timer, refresh_timer, restart_timer;
static uint8_t refresh_page;
#if DRAW_DOUBLE
/* Deux tampons de dessin : une bande se dessine pendant que la précédente part à l'écran. Si elle est prête avant la
 * fin de cet envoi, elle attend ici que la liaison soit libre. */
static bool held;          /* une bande dessinée attend son envoi */
static uint8_t held_step;  /* son numéro */
static uint8_t held_top, held_bottom; /* ses marges blanches */
#endif

static const uint8_t page_bit[PAGES] = {0x01U, 0x02U, 0x04U, 0x08U, 0x10U, 0x20U, 0x40U, 0x80U};

static void go_to(uint8_t target_page)
{
	band = 0;
	page = target_page;
	for (first_step = 0; target_page; --target_page)
		first_step = (uint8_t)(first_step + BANDS_PER_PAGE);
}

static void next_page(void)
{
	if (focused) {
		/* Le tour complet commence ici : la ligne sélectionnée, vue hors de son tour, n'y compte pas, sans quoi huit
		 * relevés sans changement ne voudraient pas dire que les huit lignes ont été vues (screen_settled) */
		focused = false;
		clean = 0;
		go_to(0);
	} else
		go_to(page + 1U < PAGES ? (uint8_t)(page + 1U) : 0);
}

void screen_changed(void)
{
	/* La page en cours de dessin mêlerait l'ancien écran et le nouveau : elle est reprise. Les mesures figées sont
	 * celles de l'ancien écran : elles sont refaites avant tout dessin. */
	if (band) {
		known &= (uint8_t)~page_bit[page];
		band = 0;
	}
#if DRAW_DOUBLE
	held = false; /* la bande en attente est de l'ancien écran : elle ne part pas */
#endif
	sample = true;
	clean = 0;
	const uint16_t now = tick_ms();
	if ((uint16_t)(now - restart_timer) >= RESTART_MS) {
		/* La ligne sélectionnée d'abord : c'est elle que l'œil suit. Puis l'écran de haut en bas. Pas à chaque
		 * appui : sous une touche tenue, toutes les lignes doivent rester servies à tour de rôle. */
		restart_timer = now;
		jump = true;
	}
}

bool screen_settled(void)
{
#if DRAW_DOUBLE
	if (held)
		return false;
#endif
	return clean >= PAGES && !band && !lcd_busy();
}

/* Relevé de la page en cours : rien à faire si l'écran la montre déjà, sinon ses bandes sont à dessiner */
__attribute__((noinline)) /* fonction à part entière : le banc de mesure la chronomètre */
static void survey_pass(void)
{
	uint16_t signature[2];
	const uint16_t now = tick_ms();
	if (jump) {
		/* Ici et non dans screen_changed : la touche a maintenant agi, le curseur est à sa nouvelle place */
		jump = false;
		go_to(ui_focus_page());
		focused = page != 0;
	}
	if ((uint16_t)(now - sample_timer) >= SAMPLE_MS)
		sample = true;
	const uint16_t since_refresh = (uint16_t)(now - refresh_timer);
	if (since_refresh >= REFRESH_LATE || (since_refresh >= REFRESH_MS && clean >= PAGES)) {
		/* Une page est renvoyée d'office, bandes blanches comprises. Pas pendant qu'un écran s'affiche : ces cinq
		 * envois le retarderaient d'autant. */
		refresh_timer = now;
		known &= (uint8_t)~page_bit[refresh_page];
#if DRAW_DOUBLE
		white_top[refresh_page] = white_bottom[refresh_page] = 0;
#else
		blank[refresh_page] = 0;
#endif
		refresh_page = (uint8_t)((refresh_page + 1U) & (PAGES - 1U));
	}
	if (sample)
		sample_timer = now;
	draw_survey(page, sample);
	sample = false;
	ui_draw(page);
	draw_signature(signature);
	if ((known & page_bit[page]) && signature[0] == shown[page][0] && signature[1] == shown[page][1]) {
		if (clean < 0xffU)
			++clean;
		next_page();
		return;
	}
	clean = 0;
	band = 1U;
}

#if DRAW_DOUBLE
/*
 * Lignes que l'écran doit recevoir pour montrer, à la place de la bande de la page en cours, une bande dont les
 * marges blanches sont `top` et `bottom` : toutes sauf celles qui sont blanches à la fois dans cette bande et à
 * l'écran. Rend leur nombre, 0 s'il n'y a rien à envoyer, et la première dans `first`.
 * Une ligne de texte ordinaire laisse blanches 8 à 12 de ses 30 lignes : c'est autant de temps d'envoi en moins,
 * et l'envoi est ce qui cadence l'affichage (9,4 ms pour 30 lignes à 1,33 MHz).
 */
static uint8_t lines_due(const uint8_t top, const uint8_t bottom, uint8_t *const first)
{
	const uint8_t start = top < white_top[page] ? top : white_top[page];
	const uint8_t tail = bottom < white_bottom[page] ? bottom : white_bottom[page];
	*first = start;
	return (uint8_t)(start + tail) < HD_BAND_LINES ? (uint8_t)(HD_BAND_LINES - start - tail) : 0;
}

/* La bande `step` de la page en cours part à l'écran, depuis le tampon de dessin, réduite aux lignes dues. Ce que
 * l'écran montrera est noté ici, à l'envoi, et pas avant (une bande dessinée puis abandonnée n'y a rien changé). */
static void send_band(const uint8_t step, const uint8_t top, const uint8_t bottom)
{
	uint8_t first;
	const uint8_t count = lines_due(top, bottom, &first);
	white_top[page] = top;
	white_bottom[page] = bottom;
	lcd_send_lines(step, DRAW_BUFFER, first, count);
	draw_flip(); /* la bande suivante se dessine dans l'autre tampon */
}
#else
/* La bande `step` de la page en cours part à l'écran, depuis le tampon de dessin. L'écran la montrera blanche ou
 * non : c'est noté ici, à l'envoi, et pas avant (une bande dessinée puis abandonnée n'a rien changé à l'écran). */
static void send_band(const uint8_t step, const bool is_blank)
{
	const uint8_t bit = page_bit[step - first_step];
	if (is_blank)
		blank[page] |= bit;
	else
		blank[page] &= (uint8_t)~bit;
	lcd_send_page(step, DRAW_BUFFER);
}
#endif

/* Bande suivante de la page, ou page suivante après la dernière */
static void band_done(void)
{
	if (++band > BANDS_PER_PAGE) {
		shown[page][0] = target[0];
		shown[page][1] = target[1];
		if (steady)
			known |= page_bit[page];
		else
			known &= (uint8_t)~page_bit[page];
		next_page();
	}
}

/* Une bande de la page en cours : dessinée, puis envoyée. Ce qui est blanc et que l'écran montre déjà blanc n'est
 * pas renvoyé. Bandes de 6 lignes : une bande blanche ne part pas, c'est le cas du haut et du bas de la plupart des
 * lignes de texte, soit un envoi sur trois en moins quand un menu en remplace un autre. Bandes de 30 lignes : ce
 * sont les lignes blanches du haut et du bas de la bande qui ne partent pas (lines_due). (Une empreinte par ligne
 * éviterait aussi les autres envois inutiles, plus rares.) */
__attribute__((noinline))
static void draw_pass(void)
{
	const uint8_t step = (uint8_t)(first_step + band - 1U);
	uint16_t signature[2];
	draw_begin(step);
	ui_draw(page);
	draw_signature(signature);
	if (band == 1U) {
		/* Première bande : sa signature est celle de ce que l'écran va montrer */
		target[0] = signature[0];
		target[1] = signature[1];
		steady = true;
	} else if (signature[0] != target[0] || signature[1] != target[1])
		steady = false; /* l'interface a changé entre deux bandes : la page sera reprise au tour suivant */
	watchdog_kick();
#if DRAW_DOUBLE
	uint8_t top, bottom, first;
	draw_margins(&top, &bottom);
	if (lines_due(top, bottom, &first)) {
		if (lcd_busy()) {
			/* La bande précédente part encore : celle-ci attend dans son tampon (screen_task) */
			held = true;
			held_step = step;
			held_top = top;
			held_bottom = bottom;
			return;
		}
		send_band(step, top, bottom);
	}
#else
	const bool is_blank = draw_blank();
	if (!is_blank || !(blank[page] & page_bit[band - 1U]))
		send_band(step, is_blank);
#endif
	band_done();
}

void screen_task(void)
{
#if DRAW_DOUBLE
	lcd_step(); /* entretien de l'écran : inversion COM, fin de l'envoi en cours */
	/* Pas d'envoi à l'écran pendant un enregistrement en flash (voir flash_begin, target.c) : l'écran attend la
	 * fin de l'enregistrement, quelques dizaines de tours de boucle */
	if (store_busy())
		return;
	if (held) {
		if (lcd_busy())
			return;
		held = false;
		send_band(held_step, held_top, held_bottom);
		band_done();
		return;
	}
#else
	if (lcd_busy()) {
		lcd_step();
		return;
	}
#endif
	watchdog_kick();
	if (band)
		draw_pass();
	else
		survey_pass();
}

#else /* écran d'origine */

void screen_changed(void)
{
}

bool screen_settled(void)
{
	return true;
}

void screen_task(void)
{
	static uint8_t step;
	watchdog_kick();
	draw_begin(step);
	ui_draw(DRAW_PAGE(step));
	watchdog_kick();
	lcd_send_page(step, DRAW_BUFFER);
	if (++step >= DRAW_STEPS)
		step = 0;
}

#endif
