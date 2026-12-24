#ifndef FONT_UI_H
#define FONT_UI_H
#include <stdint.h>

/* Police 5 x 7 de l'interface, bit 0 = ligne du haut : ASCII 0x20..0x7E, puis lettres accentuées, puis pictogrammes */
#define FONT_UI_ACCENTS 11U
#define FONT_UI_ICONS   13U
#define FONT_UI_GLYPHS  (95U + FONT_UI_ACCENTS + FONT_UI_ICONS)
extern const uint8_t font_ui[FONT_UI_GLYPHS][5];
extern const uint8_t font_ui_latin1[FONT_UI_ACCENTS];

/* Pictogrammes : à écrire dans une chaîne par leur code */
#define ICON_LINK "\x01"
#define ICON_BACK "\x02"
#define ICON_BOTH "\x03"
#define ICON_DONE "\x04"
#define ICON_LOCKED   "\x05"
#define ICON_UNLOCKED "\x06"
#define ICON_MEMORY   "\x07"
#define ICON_TIMER    "\x08"
#define ICON_SETUP    "\x09"
#define ICON_CONTROL  "\x0a"
#define ICON_MIXER    "\x0b"
#define ICON_SERVO    "\x0c"
#define ICON_LINK_RF  "\x0d"

#endif
