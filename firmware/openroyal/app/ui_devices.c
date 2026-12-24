/*
 * OpenRoyal - page « Appareils » : le module HF, le récepteur et les autres appareils de la liaison, avec leurs
 * paramètres tels qu'ils les décrivent eux-mêmes (devices.h). Même présentation et mêmes touches que les menus :
 * une barre de titre, puis sept lignes dont la première est « Retour » ; flèches ou digi-adjusteur pour se
 * déplacer ou changer la valeur en cours de réglage ; ENTER pour entrer, régler, valider ; REV/CLR pour remonter ou
 * abandonner.
 *
 * Une commande de l'appareil (appairage, WiFi...) occupe tout l'écran tant qu'elle dure : son texte, et ce qu'elle
 * attend.
 */
#include <string.h>
#include "ui.h"
#include "app.h"
#include "devices.h"
#include "draw.h"
#include "font_ui.h"
#include "../src/gfx.h"

#if UI_DEVICES

#define VISIBLE_ROWS 7U

static struct {
	bool tree;            /* false : liste des appareils ; true : paramètres de l'appareil ouvert */
	uint8_t folder;       /* dossier montré, 0 = racine */
	uint8_t cursor, top;  /* ligne sélectionnée (0 = Retour), première ligne de la fenêtre */
	bool moved;           /* le curseur a été déplacé à la main depuis l'ouverture de la liste ou de l'appareil */
} page;

/* Curseur et fenêtre tels que le dessin les montre : relevés à la passe de relevé (voir ui.c, shown_cursor) */
static uint8_t shown_cursor, shown_top;

void devices_page_enter(void)
{
	memset(&page, 0, sizeof page);
	devices_close();
	devices_scan(true);
}

void devices_page_leave(void)
{
	devices_scan(false);
	devices_close();
}

static uint8_t row_count(void)
{
	return (uint8_t)(1U + (page.tree ? devices_rows(page.folder) : devices_count()));
}

static void open_device(const uint8_t index)
{
	devices_scan(false);
	devices_open(index);
	page.tree = true;
	page.folder = 0;
	page.cursor = page.top = 0;
	page.moved = false;
}

static void back_to_list(void)
{
	devices_close();
	devices_scan(true);
	page.tree = false;
	page.moved = false;
	page.cursor = page.top = 0;
}

/* Remonte d'un dossier : le curseur revient sur la ligne du dossier quitté. false : on était à la racine. */
static bool folder_up(void)
{
	const dev_field_s *const folder = devices_field(page.folder);
	if (!page.folder || !folder)
		return false;
	const uint8_t left = page.folder;
	page.folder = folder->parent;
	page.cursor = 0;
	for (uint8_t row = 0; row < devices_rows(page.folder); ++row)
		if (devices_row(page.folder, row) == left)
			page.cursor = (uint8_t)(row + 1U);
	return true;
}

bool devices_page_input(const uint8_t key, const int8_t turn, const bool locked)
{
	const int8_t steps = (int8_t)(turn + (key == KEY_DOWN) - (key == KEY_UP));
	if (!app.hf_on) { /* sans émission, le module est hors tension : rien à montrer */
		if (key == KEY_ENTER || key == KEY_CLEAR) {
			devices_page_leave();
			return false;
		}
		return true;
	}

	if (page.tree) {
		switch (devices_state()) {
		case DEV_ST_LOST:
		case DEV_ST_IDLE:
			if (key == KEY_ENTER || key == KEY_CLEAR)
				back_to_list();
			return true;
		case DEV_ST_COMMAND:
			if (key == KEY_ENTER)
				devices_command_answer(true);
			else if (key == KEY_CLEAR)
				devices_command_answer(false);
			return true;
		case DEV_ST_FETCHING:
			if (key == KEY_CLEAR)
				devices_edit_cancel();
			return true;
		case DEV_ST_EDITING:
			/* comme dans les menus : flèche haute ou digi-adjusteur vers la droite, valeur suivante */
			if (turn || key == KEY_UP || key == KEY_DOWN)
				devices_edit_step((int16_t)(turn + (key == KEY_UP) - (key == KEY_DOWN)));
			if (key == KEY_ENTER)
				devices_edit_commit();
			else if (key == KEY_CLEAR)
				devices_edit_cancel();
			return true;
		default:
			break;
		}
	}

	/* Les lignes arrivent après l'ouverture (appareils qui répondent, paramètres lus) : le curseur se pose sur la
	 * première dès qu'elle existe, tant qu'on ne l'a pas déplacé */
	const uint8_t rows = row_count();
	if (steps)
		page.moved = true;
	if (!page.moved && !page.cursor && rows > 1U)
		page.cursor = 1U;
	/* Déplacement du curseur, borné au nombre de lignes du moment (il change pendant une lecture) */
	int16_t cursor = (int16_t)(page.cursor + steps);
	if (cursor < 0)
		cursor = 0;
	if (cursor >= rows)
		cursor = (int16_t)(rows - 1U);
	page.cursor = (uint8_t)cursor;
	if (page.cursor < page.top)
		page.top = page.cursor;
	if (page.cursor >= page.top + VISIBLE_ROWS)
		page.top = (uint8_t)(page.cursor - VISIBLE_ROWS + 1U);

	if (key == KEY_CLEAR || (key == KEY_ENTER && !page.cursor)) {
		if (page.tree) {
			if (!folder_up())
				back_to_list();
			return true;
		}
		devices_page_leave();
		return false;
	}
	if (key != KEY_ENTER)
		return true;
	if (!page.tree) {
		open_device((uint8_t)(page.cursor - 1U));
		return true;
	}
	const uint8_t id = devices_row(page.folder, (uint8_t)(page.cursor - 1U));
	const dev_field_s *const field = devices_field(id);
	if (!field)
		return true;
	const uint8_t type = field->type & (uint8_t)~DEV_HIDDEN;
	if (type == DEV_FOLDER) {
		page.folder = id;
		page.cursor = devices_rows(id) ? 1U : 0U;
		page.top = 0;
	} else if (type == DEV_COMMAND || devices_editable(id)) {
		if (locked)
			ui_message("Verrouillé : code PIN");
		else if (type == DEV_COMMAND)
			devices_command(id);
		else
			devices_edit(id);
	}
	return true;
}

/* ------------------------------------------------------------------ dessin */

static void right_text(const uint8_t y, const char *const text)
{
	draw_text((uint8_t)(GFX_WIDTH - 1U - text_cells(text) * CELL_W), y, text);
}

/* État du module ExpressLRS, à droite de la ligne « Retour » : trames reçues de la radio (bonnes/rejetées), puis C si
 * un récepteur est lié. Pendant la lecture : paramètres lus sur le total. */
static void corner_text(char *out)
{
	const dev_device_s *const device = devices_current();
	const dev_status_s *const status = devices_status();
	out[0] = '\0';
	if (!device)
		return;
	const uint8_t total = device->fields > DEV_FIELDS ? DEV_FIELDS : device->fields;
	const uint8_t loaded = devices_loaded();
	if (loaded < total) {
		out += format_number(out, loaded, 0);
		*out++ = '/';
		format_number(out, total, 0);
	} else if (status->valid) {
		out += format_number(out, (int16_t)status->good, 0);
		*out++ = '/';
		out += format_number(out, status->bad, 0);
		if (status->flags & DEV_FLAG_CONNECTED) {
			*out++ = ' ';
			*out++ = 'C';
		}
		*out = '\0';
	}
}

static void draw_row(const uint8_t row, const uint8_t y)
{
	char text[DEV_LINE + 3U];
	if (!draw_row_visible(y))
		return;
	const uint8_t right = GFX_WIDTH - 1U;
	bool editing = false;
	uint8_t value_x = right;
	if (!row) {
		draw_text(2U, y, ICON_BACK " Retour");
		if (page.tree && !page.folder) {
			corner_text(text);
			right_text(y, text);
		}
	} else if (!page.tree) {
		const dev_device_s *const device = devices_get((uint8_t)(row - 1U));
		if (!device)
			return;
		draw_text(8U, y, device->name);
		draw_leader((uint8_t)(14U + text_cells(device->name) * CELL_W), right, (uint8_t)(y + 5U));
	} else {
		const uint8_t id = devices_row(page.folder, (uint8_t)(row - 1U));
		const dev_field_s *const field = devices_field(id);
		if (!field)
			return;
		const char *const label = devices_label(field);
		const uint8_t type = field->type & (uint8_t)~DEV_HIDDEN;
		const char *value = devices_value(field);
		if (devices_edited() == id) {
			if (devices_state() == DEV_ST_EDITING) {
				devices_edit_text(text);
				value = text;
				editing = true;
			} else
				value = "...";
		}
		/* Libellé, un blanc, valeur : 20 caractères en tout. En réglage, un choix au texte long prend la place du
		 * libellé. Hors réglage, la valeur est abrégée : à sa parenthèse d'abord (« 250Hz(-108dBm) » devient
		 * « 250Hz »), puis à la place qui reste. */
		const uint8_t label_cells = text_cells(label);
		const uint8_t room = label_cells + 2U < DEV_LINE ? (uint8_t)(DEV_LINE - 2U - label_cells) : 1U;
		bool with_label = true;
		if (text_cells(value) > room) {
			if (editing)
				with_label = false;
			else {
				uint8_t keep = 0;
				while (value[keep] && value[keep] != '(' && keep < room)
					++keep;
				while (keep && value[keep - 1U] == ' ')
					--keep;
				memcpy(text, value, keep);
				text[keep] = '\0';
				value = text;
			}
		}
		const uint8_t cells = text_cells(value);
		value_x = (uint8_t)(right - cells * CELL_W);
		if (with_label)
			draw_text(8U, y, label);
		draw_text(value_x, y, value);
		if (type == DEV_FOLDER)
			draw_leader((uint8_t)(14U + text_cells(label) * CELL_W), right, (uint8_t)(y + 5U));
	}
	if (row != shown_cursor)
		return;
	if (editing)
		draw_invert((uint8_t)(value_x - 2U), SELECT_TOP(y), (uint8_t)(right - value_x + 2U), SELECT_H);
	else
		draw_invert(0, SELECT_TOP(y), (uint8_t)(right + 1U), SELECT_H);
}

void devices_page_draw(void)
{
	if (draw_surveying()) {
		shown_cursor = page.cursor;
		shown_top = page.top;
	}
	const dev_device_s *const device = devices_current();
	if (!app.hf_on) {
		draw_heading(0, "Appareils");
		draw_text_centered(24U, "HF coupée");
		draw_text_centered(40U, "Le module est éteint");
		return;
	}
	if (page.tree && devices_state() == DEV_ST_COMMAND) {
		/* Commande en cours : son nom, ce qu'en dit l'appareil, ce qu'il attend */
		const dev_field_s *const field = devices_field(devices_edited());
		const uint8_t step = devices_command_step();
		const char *const info = devices_command_info();
		draw_heading(0, field ? devices_label(field) : "Commande");
		draw_text_centered(22U, *info ? info : "...");
		if (step == DEV_STEP_ASK) {
			draw_text_centered(40U, "ENTER : oui");
			draw_text_centered(50U, "REV/CLR : non");
		} else if (step != DEV_STEP_CLICK)
			draw_text_centered(50U, "REV/CLR : arrêter");
		return;
	}
	if (page.tree && (devices_state() == DEV_ST_LOST || !device)) {
		draw_heading(0, "Appareils");
		draw_text_centered(24U, "Pas de réponse");
		draw_text_centered(50U, "ENTER : retour");
		return;
	}

	/* Titre : un message bref, l'avertissement du module, sinon l'appareil ou le dossier */
	const dev_status_s *const status = devices_status();
	const dev_field_s *const folder = page.tree ? devices_field(page.folder) : NULL;
	if (ui_current_message())
		draw_heading(0, ui_current_message());
	else if (page.tree && status->valid && status->message[0])
		draw_heading(0, status->message);
	else
		draw_heading(0, !page.tree ? "Appareils" : folder ? devices_label(folder) : device->name);

	const uint8_t rows = row_count();
	for (uint8_t line = 1U; line <= VISIBLE_ROWS; ++line) {
		const uint8_t row = (uint8_t)(shown_top + line - 1U);
		if (row < rows)
			draw_row(row, (uint8_t)(line * 8U));
	}
	if (!page.tree && !devices_count())
		draw_text_centered(24U, "Recherche...");
}

#endif
