#pragma once
/* Draws the app's screens into a picture in memory. No console calls here, so
 * the same screens can be looked at on a PC (preview.c). The look comes from
 * design/NOTES.md (dark) and design/light/NOTES.md. */
#include <stdint.h>

#define UI_W 960
#define UI_H 544

/* button pictures and the space between two hints, for hints only */
#define UI_CROSS    "\1"
#define UI_CIRCLE   "\2"
#define UI_START    "\3"
#define UI_SELECT   "\4"
#define UI_TRIANGLE "\5"
#define UI_SQUARE   "\6"
#define UI_GAP      "\7"

/* the only text sizes: 20, 24 and 36 */
enum { UI_SMALL, UI_SMALL_BOLD, UI_BODY, UI_BODY_BOLD, UI_TITLE };
enum { UI_PLAIN, UI_GOOD, UI_BAD };
enum { UI_DARK, UI_LIGHT };

typedef struct { const char *name, *detail; } UiItem;

void ui_set_theme(int theme);

/* out: UI_W * UI_H pixels, red in the lowest byte. */

/* the four jobs, with their icons, and the hint for switching the theme */
void ui_menu(uint32_t *out, const char *title, const char *note, int tone,
             const UiItem items[4], int selected, const char *hints);

void ui_consoles(uint32_t *out, const char *title, const char *question,
                 const UiItem items[2], int selected, const char *hints);

/* Text is wrapped; when there is too much, the end of it is shown. notice: up
 * to two lines in a coloured box, or NULL. */
void ui_page(uint32_t *out, const char *title, const char *text, const char *notice, const char *hints);

/* the end of a job: a large sign, a heading and up to four lines */
void ui_result(uint32_t *out, const char *title, int good, const char *heading, const char *text, const char *hints);

int ui_text_width(int face, const char *text);
