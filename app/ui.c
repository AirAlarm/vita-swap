#include <math.h>
#include <string.h>
#include "ui.h"
#include "art.h"
#include "font.h"

#define RGB(c) (0xFF000000u | ((c) & 0xFFu) << 16 | ((c) & 0xFF00u) | ((c) >> 16 & 0xFFu))
#define INK   RGB(0x092D45u)
#define WHITE RGB(0xFFFFFFu)
#define MINT  RGB(0x62E8CFu)
#define GOLD  RGB(0xFFD266u)

#define HEADER_H 94
#define FOOTER_Y 480
#define LEFT     48
#define TEXT_W   (UI_W - 2 * LEFT)

typedef struct {
    uint32_t page, footer, row, divider;
    uint32_t body, dim, key;
    uint32_t focus, edge, chevron;      /* the selected row */
    uint32_t icon;
    uint32_t good, bad, bad_disc;
    uint32_t notice, notice_text;
} Theme;

static const Theme s_themes[] = {
    [UI_DARK] = {
        .page = RGB(0x081927u), .footer = RGB(0x10293Bu), .row = RGB(0x10293Bu), .divider = RGB(0x254155u),
        .body = RGB(0xEFF7FCu), .dim = RGB(0xB0C7D8u), .key = RGB(0xEFF7FCu),
        .focus = RGB(0x104953u), .edge = MINT, .chevron = MINT, .icon = MINT,
        .good = MINT, .bad = RGB(0xFF958Cu), .bad_disc = RGB(0xFF958Cu),
        .notice = RGB(0x392F20u), .notice_text = GOLD,
    },
    [UI_LIGHT] = {
        .page = RGB(0xF2F9F9u), .footer = RGB(0xDDEEEEu), .row = WHITE, .divider = RGB(0xC6DCDDu),
        .body = INK, .dim = RGB(0x405E70u), .key = INK,
        .focus = MINT, .edge = MINT, .chevron = INK, .icon = RGB(0x086373u),
        .good = RGB(0x086373u), .bad = RGB(0xA32638u), .bad_disc = RGB(0xB62C3Du),
        .notice = RGB(0xFFF0C8u), .notice_text = INK,
    },
};
static const Theme *s_t = &s_themes[UI_DARK];

void ui_set_theme(int theme)
{
    s_t = &s_themes[theme];
}

/* ---- shapes ---- */

static uint32_t mix(uint32_t under, uint32_t over, unsigned alpha)
{
    unsigned a = alpha + (alpha >> 7), b = 256 - a;     /* 0-255 to 0-256 */

    return 0xFF000000u |
           ((((over & 0xFF00FF) * a + (under & 0xFF00FF) * b) >> 8) & 0xFF00FF) |
           ((((over & 0x00FF00) * a + (under & 0x00FF00) * b) >> 8) & 0x00FF00);
}

static void plot(uint32_t *out, int x, int y, uint32_t color, unsigned alpha)
{
    if (alpha && x >= 0 && x < UI_W && y >= 0 && y < UI_H)
        out[y * UI_W + x] = mix(out[y * UI_W + x], color, alpha);
}

/* distance from the edge of a shape, positive outside, to the pixel's coverage */
static unsigned cover(float distance)
{
    float c = 0.5f - distance;

    return c <= 0 ? 0 : c >= 1 ? 255 : (unsigned)(c * 255);
}

/* a box around a middle point, with round corners */
static void box(uint32_t *out, float cx, float cy, float w, float h, float r, uint32_t color)
{
    for (int y = (int)floorf(cy - h / 2); y < cy + h / 2; y++)
        for (int x = (int)floorf(cx - w / 2); x < cx + w / 2; x++) {
            float dx = fabsf(x + 0.5f - cx) - (w / 2 - r), dy = fabsf(y + 0.5f - cy) - (h / 2 - r);

            plot(out, x, y, color, cover((dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - r));
        }
}

static void dot(uint32_t *out, float x, float y, float r, uint32_t color)
{
    box(out, x, y, 2 * r, 2 * r, r, color);
}

/* a line with round ends */
static void stroke(uint32_t *out, float x0, float y0, float x1, float y1, float w, uint32_t color)
{
    float r = w / 2, dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy;

    for (int y = (int)floorf(fminf(y0, y1) - r); y < fmaxf(y0, y1) + r; y++)
        for (int x = (int)floorf(fminf(x0, x1) - r); x < fmaxf(x0, x1) + r; x++) {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float along = fmaxf(0, fminf(1, (px * dx + py * dy) / length));

            px -= along * dx;
            py -= along * dy;
            plot(out, x, y, color, cover(sqrtf(px * px + py * py) - r));
        }
}

/* ---- text ---- */

static const Glyph *glyph(int face, char c)
{
    unsigned char u = (unsigned char)c;

    if (u >= 1 && u <= 7)
        return &s_glyphs[face][u - 1];
    return &s_glyphs[face][7 + (u >= 32 && u < 127 ? u : '?') - 32];
}

/* y: the middle of the line */
static void draw_text(uint32_t *out, int face, int x, int y, uint32_t color, const char *text, int length)
{
    y += s_middle[face];
    for (int i = 0; i < length; i++) {
        const Glyph *g = glyph(face, text[i]);

        for (int row = 0; row < g->h; row++)
            for (int col = 0; col < g->w; col++)
                plot(out, x + g->x + col, y + g->y + row, color, s_pixels[g->at + row * g->w + col]);
        x += g->advance;
    }
}

static int width_of(int face, const char *text, int length)
{
    int width = 0;

    for (int i = 0; i < length; i++)
        width += glyph(face, text[i])->advance;
    return width;
}

int ui_text_width(int face, const char *text)
{
    return width_of(face, text, (int)strlen(text));
}

static void line(uint32_t *out, int face, int x, int y, uint32_t color, const char *text)
{
    draw_text(out, face, x, y, color, text, (int)strlen(text));
}

typedef struct { int y, step, centred, bold_first; uint32_t color; } Block;

/* Draws the lines after the first skip; with no picture it only counts them. */
static int wrap(uint32_t *out, const Block *b, const char *s, int skip)
{
    int lines = 0;

    while (*s) {
        int face = b->bold_first && lines == 0 ? UI_BODY_BOLD : UI_BODY;
        int n = 0, space = 0, width = 0, cut, next;

        while (s[n] && s[n] != '\n') {
            if (s[n] == ' ')
                space = n;
            width += glyph(face, s[n])->advance;
            if (width > TEXT_W)
                break;
            n++;
        }
        cut = next = n;
        if (s[n] == '\n')
            next++;
        else if (s[n] && space) {
            cut = space;
            next = space + 1;
        }
        if (out && lines >= skip)
            draw_text(out, face, b->centred ? (UI_W - width_of(face, s, cut)) / 2 : LEFT,
                      b->y + (lines - skip) * b->step, b->color, s, cut);
        lines++;
        s += next;
    }
    return lines;
}

/* ---- parts of the screens ---- */

static void frame(uint32_t *out, const char *title, const char *hints)
{
    for (int y = 0; y < UI_H; y++) {
        uint32_t color = y < HEADER_H ? INK : y < FOOTER_Y ? s_t->page : s_t->footer;

        for (int x = 0; x < UI_W; x++)
            out[y * UI_W + x] = color;
    }
    for (int y = 0; y < 80; y++)
        memcpy(out + (7 + y) * UI_W + 833, s_emblem + y * 80, 80 * sizeof(*out));
    line(out, UI_TITLE, 46, 44, WHITE, title);
    line(out, UI_SMALL_BOLD, 46, 510, s_t->key, hints);
}

/* a tick or an exclamation mark; k = 1 is the small one */
static void sign(uint32_t *out, float x, float y, float k, int good, uint32_t disc, uint32_t mark)
{
    dot(out, x, y, 13 * k, disc);
    if (good) {
        stroke(out, x - 6 * k, y, x - 2 * k, y + 4 * k, 2.6f * k, mark);
        stroke(out, x - 2 * k, y + 4 * k, x + 6 * k, y - 4.5f * k, 2.6f * k, mark);
    } else {
        stroke(out, x, y - 7 * k, x, y + k, 3 * k, mark);
        dot(out, x, y + 6 * k, 1.6f * k, mark);
    }
}

static void selection(uint32_t *out, int y, int h)
{
    box(out, 480, y, 904, h, 18, s_t->edge);
    box(out, 480, y, 898, h - 6, 15, s_t->focus);
    stroke(out, 882, y - 10, 892, y, 4, s_t->chevron);
    stroke(out, 892, y, 882, y + 10, 4, s_t->chevron);
}

/* ---- screens ---- */

void ui_menu(uint32_t *out, const char *title, const char *note, int tone,
             const UiItem items[4], int selected, const char *hints)
{
    frame(out, title, hints);
    line(out, UI_SMALL_BOLD, 734, 510, s_t->key, UI_SELECT "Theme");
    if (tone == UI_PLAIN) {
        line(out, UI_BODY, LEFT, 123, s_t->dim, note);
    } else {
        int good = tone == UI_GOOD;

        sign(out, 60, 125, 1, good, good ? s_t->good : s_t->bad_disc, s_t->page);
        line(out, UI_BODY_BOLD, 86, 123, good ? s_t->good : s_t->bad, note);
    }
    for (int i = 0; i < 4; i++) {
        int y = 193 + 78 * i;

        if (i == selected)
            selection(out, y, 76);
        else if (i && i - 1 != selected)
            box(out, 507, y - 39.5f, 790, 1, 0, s_t->divider);
        for (int p = 0; p < 40 * 40; p++)
            plot(out, 50 + p % 40, y - 20 + p / 40, s_t->icon, s_icons[i][p]);
        line(out, UI_BODY_BOLD, 112, y - 17, s_t->body, items[i].name);
        line(out, UI_SMALL, 112, y + 13, i == selected ? s_t->body : s_t->dim, items[i].detail);
    }
}

void ui_consoles(uint32_t *out, const char *title, const char *question,
                 const UiItem items[2], int selected, const char *hints)
{
    frame(out, title, hints);
    line(out, UI_BODY, LEFT, 143, s_t->body, question);
    for (int i = 0; i < 2; i++) {
        int y = 240 + 136 * i;

        if (i == selected)
            selection(out, y, 124);
        else
            box(out, 480, y, 904, 124, 18, s_t->row);
        for (int p = 0; p < 208 * 104; p++)
            plot(out, 50 + p % 208, y - 52 + p / 208, s_handhelds[i][p], s_handhelds[i][p] >> 24);
        line(out, UI_BODY_BOLD, 288, y - 18, s_t->body, items[i].name);
        line(out, UI_SMALL, 288, y + 16, i == selected ? s_t->body : s_t->dim, items[i].detail);
    }
}

void ui_page(uint32_t *out, const char *title, const char *text, const char *notice, const char *hints)
{
    Block b = { .y = 144, .step = 46, .bold_first = 1, .color = s_t->body };
    int lines = wrap(NULL, &b, text, 0), room = notice ? 4 : 7;

    frame(out, title, hints);
    wrap(out, &b, text, lines > room ? lines - room : 0);
    if (notice) {
        Block n = { .y = 370, .step = 40, .color = s_t->notice_text };

        box(out, 480, 390, 904, 114, 18, s_t->notice);
        wrap(out, &n, notice, 0);
    }
}

void ui_result(uint32_t *out, const char *title, int good, const char *heading, const char *text, const char *hints)
{
    Block b = { .y = 375, .step = 32, .centred = 1, .color = s_t->body };
    int lines = wrap(NULL, &b, text, 0);

    if (lines > 3)
        b.y -= 17;
    frame(out, title, hints);
    sign(out, 480, 208, 60 / 13.0f, good, good ? MINT : s_t->bad_disc, good ? INK : s_t->page);
    line(out, UI_TITLE, (UI_W - ui_text_width(UI_TITLE, heading)) / 2, 308, good ? s_t->good : s_t->bad, heading);
    wrap(out, &b, text, lines > 4 ? lines - 4 : 0);
}
