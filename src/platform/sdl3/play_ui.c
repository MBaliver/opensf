#include "play.h"
#include "play_net.h"
#include <stddef.h>

/* ---- Tiny 5x7 bitmap font for HUD and Volume Menu ---- */

static const uint8_t *glyph5x7(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    static const uint8_t sp[7] = {0};
    static const uint8_t digits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 0 */
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 1 */
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* 2 */
        {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, /* 3 */
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 4 */
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 5 */
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 6 */
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 8 */
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 9 */
    };
    static const uint8_t alpha[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* A */
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* B */
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* C */
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* D */
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* E */
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* F */
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* G */
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* H */
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* I */
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* J */
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* K */
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* L */
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* M */
        {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, /* N */
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* O */
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* P */
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* Q */
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* R */
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* S */
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* T */
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* U */
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* V */
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* W */
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* X */
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* Y */
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* Z */
    };
    static const uint8_t sym[10][7] = {
        {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* - */
        {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, /* : */
        {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* % */
        {0x01,0x02,0x02,0x04,0x08,0x08,0x10}, /* / */
        {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* [ */
        {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* ] */
        {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, /* . */
        {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, /* ' */
        {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* + */
        {0x00,0x00,0x11,0x0A,0x04,0x00,0x00}, /* _ -> v */
    };
    static const uint8_t punct[7][7] = {
        {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}, /* , */
        {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* ! */
        {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* ? */
        {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* ( */
        {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* ) */
        {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, /* " */
        {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, /* ; */
    };
    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return alpha[ch - 'A'];
    switch (ch) {
    case '-': return sym[0];
    case ':': return sym[1];
    case '%': return sym[2];
    case '/': return sym[3];
    case '[': return sym[4];
    case ']': return sym[5];
    case '.': return sym[6];
    case '\'': return sym[7];
    case '+': return sym[8];
    case ',': return punct[0];
    case '!': return punct[1];
    case '?': return punct[2];
    case '(': return punct[3];
    case ')': return punct[4];
    case '"': return punct[5];
    case ';': return punct[6];
    default: return sp;
    }
}

/* Text is handled as Latin-1, one byte per glyph: UTF-8 input (config, lang
 * files) is decoded to it, and the font draws accented letters as the base
 * glyph plus a diacritic in the rows above (or below, for the cedilla). */
unsigned char next_latin1(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (s[0] < 0x80) { *p += 1; return s[0]; }
    if ((s[0] == 0xC2 || s[0] == 0xC3) && s[1] >= 0x80 && s[1] < 0xC0) {
        *p += 2;
        return (unsigned char)(s[0] == 0xC2 ? s[1] : s[1] + 0x40);
    }
    if (s[0] == 0xE2 && s[1] == 0x80 && s[2] >= 0x80 && s[2] < 0xC0) {
        *p += 3;
        switch (s[2]) {
        case 0x98: case 0x99: return '\'';
        case 0x9C: case 0x9D: return '"';
        case 0x93: case 0x94: return '-';
        case 0xA6: return '.';
        default: return '?';
        }
    }
    (*p)++;
    while (((unsigned char)**p & 0xC0) == 0x80) (*p)++;
    return '?';
}

/* Splits a Latin-1 code into the glyph to draw and its diacritic:
 * '`' grave, '\'' acute, '^' circumflex, '~' tilde, ':' diaeresis, 'o' ring,
 * ',' cedilla, 0 none. */
static char latin1_base(unsigned char c, char *accent) {
    static const char base[33]  = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYPS";
    static const char marks[33] = "`'^~:o.,`'^:`'^:.~`'^~:..`'^:'..";
    *accent = 0;
    if (c < 0x80) return (char)c;
    if (c >= 0xC0) {
        int i = c & 0x1F;
        if (c == 0xF7) return '/';
        if (c == 0xFF) { *accent = ':'; return 'Y'; }
        if (marks[i] != '.') *accent = marks[i];
        return base[i];
    }
    switch (c) {
    case 0xA0: return ' ';
    case 0xA1: return '!';
    case 0xBF: return '?';
    case 0xAA: return 'A';
    case 0xBA: return 'O';
    case 0xAB: case 0xBB: return '"';
    default: return '?';
    }
}

static const uint8_t LOWER[26][7] = {
    {0,0,0x0E,0x01,0x0F,0x11,0x0F}, {0x10,0x10,0x1E,0x11,0x11,0x11,0x1E},
    {0,0,0x0E,0x10,0x10,0x11,0x0E}, {0x01,0x01,0x0F,0x11,0x11,0x11,0x0F},
    {0,0,0x0E,0x11,0x1F,0x10,0x0E}, {0x06,0x08,0x1E,0x08,0x08,0x08,0x08},
    {0x0F,0x11,0x11,0x11,0x0F,0x01,0x0E}, {0x10,0x10,0x1E,0x11,0x11,0x11,0x11},
    {0x04,0,0x0C,0x04,0x04,0x04,0x0E}, {0x02,0,0x06,0x02,0x02,0x12,0x0C},
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12}, {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0,0,0x1A,0x15,0x15,0x15,0x15}, {0,0,0x1E,0x11,0x11,0x11,0x11},
    {0,0,0x0E,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x1E,0x10,0x10},
    {0x0F,0x11,0x11,0x11,0x0F,0x01,0x01}, {0,0,0x16,0x19,0x10,0x10,0x10},
    {0,0,0x0F,0x10,0x0E,0x01,0x1E}, {0x08,0x08,0x1E,0x08,0x08,0x09,0x06},
    {0,0,0x11,0x11,0x11,0x13,0x0D}, {0,0,0x11,0x11,0x11,0x0A,0x04},
    {0,0,0x11,0x11,0x15,0x15,0x0A}, {0,0,0x11,0x0A,0x04,0x0A,0x11},
    {0x11,0x11,0x11,0x11,0x0F,0x01,0x0E}, {0,0,0x1F,0x02,0x04,0x08,0x1F},
};

const sf_upd *g_font;

/* One cell of the engine's font: 6x12, its top 2 rows above the caps (which
 * fill rows 2..9, small letters 4..9, descenders to 11). */
/* Opacity of the glyphs being drawn, per mille (draw_text_alpha). */
static int g_text_alpha = 1000;

static void glyph_px(sf_surface *s, long idx, uint32_t col) {
    if (g_text_alpha >= 1000) { s->px[idx] = col; return; }
    uint32_t d = s->px[idx], o = 0xFF000000u, a = (uint32_t)(g_text_alpha < 0 ? 0 : g_text_alpha);
    for (int sh = 0; sh < 24; sh += 8)
        o |= (uint32_t)sf_blend_ch((int)((d >> sh) & 255u), (int)((col >> sh) & 255u), (int)(a > 1000u ? 1000u : a)) << sh;
    s->px[idx] = o;
}

/* The face in use: Font01 (MS Gothic, `g_font`) or Font00 (MS Mincho, `g_font0`: lower case drawn as
 * small capitals). The engine picks the file per string; a missing Font00 falls back to Font01. */
const sf_upd *g_font0;
static int g_face = 1;

int text_face(int face) {
    int prev = g_face;
    g_face = face;
    return prev;
}

/* One 6 x 12 cell of the sheet at (x, y) = the cell's top left, copied the way the engine's transfer
 * does it (RKC_DIB 7.1): a cell that starts left of the surface moves the source start instead of
 * shortening the copy, so the columns after the cell's own are drawn at its far side: the neighbouring
 * glyph smears in, as in the original. The other edges clip exactly (top: difftest c02210002). */
static void font_blit(sf_surface *s, int x, int y, const sf_part *pt, int sx, int sy, int cw, uint32_t col) {
    int dx = x, dy = y, w = cw, h = 12;
    if (dx < 0) { sx -= dx; dx = 0; }
    if (dy < 0) { sy -= dy; h += dy; dy = 0; }
    if (dx >= s->w || sx >= pt->w) return;
    if (w > s->w - dx) w = s->w - dx;
    if (w > pt->w - sx) w = pt->w - sx;
    if (h > s->h - dy) h = s->h - dy;
    if (h > pt->h - sy) h = pt->h - sy;
    if (w < 1 || h < 1) return;
    for (int r = 0; r < h; r++) {
        const uint8_t *src = pt->pixels + (long)(pt->h - 1 - (sy + r)) * pt->stride + sx;
        for (int k = 0; k < w; k++)
            if (src[k]) glyph_px(s, (long)(dy + r) * s->pitch + dx + k, col);
    }
}

static void font_cell(sf_surface *s, int x, int y, unsigned char c, uint32_t col) {
    const sf_upd *face = g_face == 0 && g_font0 ? g_font0 : g_font;
    const sf_part *pt = &face->parts[face->patterns[0].entries[0].part];
    font_blit(s, x, y, pt, (c % 16) * 6, (c / 16) * 12, 6, col);
}

/* RK_CheckSJIS (0x10004ce0): a Shift-JIS lead byte is 0x80..0x9f or >= 0xe0 (the engine's
 * test, looser than the valid lead range: 0x80 and 0xfd..0xff count). */
int sjis_lead(unsigned char c) { return (c >= 0x80 && c <= 0x9f) || c >= 0xe0; }

/* A Shift-JIS pair (RKC_UPDIB::SetStringsPacket 0x10001c00): pattern lead - 0x7f (lead < 0xa0) or
 * lead - 0xbf, a 192 x 192 page of 12 x 12 cells, cell (trail & 15, trail >> 4) on the pen. */
static void font_cell2(sf_surface *s, int x, int y, unsigned char lead, unsigned char trail, uint32_t col) {
    const sf_upd *face = g_face == 0 && g_font0 ? g_font0 : g_font;
    int pat = lead < 0xa0 ? lead - 0x7f : lead - 0xbf;
    if (pat < 1 || pat >= face->npatterns || face->patterns[pat].nentries < 1) return;
    int pi = face->patterns[pat].entries[0].part;
    if (pi < 0 || pi >= face->nparts) return;
    const sf_part *pt = &face->parts[pi];
    if (pt->bpp != 8 || !pt->pixels) return;
    font_blit(s, x, y, pt, (trail & 15) * 12, (trail >> 4) * 12, 12, col);
}

void draw_glyph(sf_surface *s, int x, int y, unsigned char code, uint32_t col) {
    char accent;
    const int ytop = y; /* the cell's top, as the engine's text packet; the geometry below is relative to the capitals' top */
    y += 2;
    if (g_font && !g_opt.latin1_accents) { /* the engine's own: the byte's cell of the sheet */
        if (code >= 0x20) font_cell(s, x, ytop, code, col);
        return;
    }
    if (g_font) { /* the engine's letter, with OpenSF's marks for Latin-1 */
        unsigned char b = code < 0x80 ? code : (unsigned char)latin1_base(code, &accent);
        if (code < 0x80) accent = 0;
        if (code >= 0xE0 && code != 0xF7 && b >= 'A' && b <= 'Z') b = (unsigned char)(b + 32); /* small letter */
        if (code < 0x20) return; /* control bytes leave a blank cell */
        font_cell(s, x, ytop, b >= 0x20 && b < 0x7f ? b : '?', col);
        if (!accent) return;
        uint8_t m[2] = { 0, 0 };
        switch (accent) {
        case '`':  m[0] = 0x08; m[1] = 0x04; break;
        case '\'': m[0] = 0x02; m[1] = 0x04; break;
        case '^':  m[0] = 0x04; m[1] = 0x0A; break;
        case '~':  m[0] = 0x0D; m[1] = 0x16; break;
        case ':':  m[1] = 0x0A; break;
        case 'o':  m[0] = 0x0E; m[1] = 0x0A; break;
        case ',':  m[0] = 0x04; m[1] = 0x08; break;
        default: break;
        }
        int lower = code >= 0xE0 && code != 0xF7;
        /* marks: two rows over the caps with a clear row between (y-3, y-2),
         * right over the small letters (y, y+1); the cedilla under the
         * baseline (y+8, y+9) */
        int top = accent == ',' ? y + 8 : lower ? y : y - 3;
        for (int r = 0; r < 2; r++) {
            int yy = top + r;
            if (yy < 0 || yy >= s->h || !m[r]) continue;
            for (int c = 0; c < 5; c++)
                if ((m[r] & (0x10 >> c)) && x + c >= 0 && x + c < s->w) glyph_px(s, (long)yy * s->pitch + x + c, col);
        }
        return;
    }
    const uint8_t *g = glyph5x7(latin1_base(code, &accent));
    uint8_t rows[11] = {0}; /* rows[0..1] above the glyph, [2..8] glyph, [9..10] below */
    int lower = (code >= 'a' && code <= 'z') || (code >= 0xE0 && code != 0xF7);
    int base = latin1_base(code, &accent) | 32;
    if (lower && base >= 'a' && base <= 'z') g = LOWER[base - 'a'];
    int drop = lower && (base == 'g' || base == 'p' || base == 'q' || base == 'y') ? 2 : 0;
    for (int r = 0; r < 7; r++) rows[2 + drop + r] = g[r];
    switch (accent) {
    case '`':  rows[0] = 0x08; rows[1] = 0x04; break;
    case '\'': rows[0] = 0x02; rows[1] = 0x04; break;
    case '^':  rows[0] = 0x04; rows[1] = 0x0A; break;
    case '~':  rows[0] = 0x0D; rows[1] = 0x16; break;
    case ':':  rows[1] = 0x0A; break;
    case 'o':  rows[0] = 0x0E; rows[1] = 0x0A; break;
    case ',':  rows[9] = 0x04; rows[10] = 0x08; break;
    default: break;
    }
    /* small letters leave two rows free at the top: bring the mark down */
    if (lower && accent && accent != ',') {
        rows[2] = rows[0]; rows[3] = rows[1];
        rows[0] = rows[1] = 0;
    }
    for (int r = 0; r < 11; r++) {
        /* accent rows sit at y-3, y-2 (one clear row above the caps); the
         * cedilla hangs directly under the baseline at y+7, y+8 */
        int yy = r < 2 ? y - 3 + r : y - 2 + r;
        if (yy < 0 || yy >= s->h || !rows[r]) continue;
        for (int c = 0; c < 5; c++) {
            if (!(rows[r] & (0x10 >> c))) continue;
            int xx = x + c;
            if (xx >= 0 && xx < s->w) glyph_px(s, (long)yy * s->pitch + xx, col);
        }
    }
}

/* Without "Latin-1 Accents" the text is the engine's: raw bytes, a Shift-JIS lead byte takes the next
 * byte as its trail and is one 12 x 12 glyph (12 px), every other byte a 6 px cell. */
static int raw_text(void) { return g_font && !g_opt.latin1_accents; }

int text_px_width(const char *txt) {
    int w = 0;
    if (raw_text()) {
        for (const unsigned char *p = (const unsigned char *)txt; *p; p++) {
            if (sjis_lead(*p)) { w += 12; if (p[1]) p++; }
            else w += 6;
        }
        return w;
    }
    int count = 0;
    const char *p = txt;
    while (*p) {
        (void)next_latin1(&p);
        count++;
    }
    return count * 6; /* the engine's advance is the 6 px cell, no trimming (6 n, not 6 n - 1) */
}

/* Draws UTF-8 text. */
void draw_text(sf_surface *s, int x, int y, const char *txt, uint32_t col) {
    if (raw_text()) {
        for (const unsigned char *p = (const unsigned char *)txt; *p; p++) {
            if (sjis_lead(*p)) {
                font_cell2(s, x, y, p[0], p[1], col);
                x += 12;
                if (p[1]) p++;
            } else {
                if (*p >= 0x20) font_cell(s, x, y, *p, col);
                x += 6;
            }
        }
        return;
    }
    const char *p = txt;
    while (*p) {
        draw_glyph(s, x, y, next_latin1(&p), col);
        x += 6;
    }
}

void draw_text_alpha(sf_surface *s, int x, int y, const char *txt, uint32_t col, int alpha) {
    g_text_alpha = alpha;
    draw_text(s, x, y, txt, col);
    g_text_alpha = 1000;
}


/* ---- Drawing & navigation helpers ---- */

int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == *b;
}

int ci_starts_with(const char *s, const char *prefix) {
    while (*prefix) {
        char cs = (*s >= 'A' && *s <= 'Z') ? (char)(*s + 32) : *s;
        char cp = (*prefix >= 'A' && *prefix <= 'Z') ? (char)(*prefix + 32) : *prefix;
        if (cs != cp) return 0;
        s++; prefix++;
    }
    return 1;
}

void fill_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col) {
    for (int yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= s->h) continue;
        uint32_t *row = s->px + (long)yy * s->pitch;
        for (int xx = x; xx < x + w; xx++) {
            if (xx < 0 || xx >= s->w) continue;
            row[xx] = col;
        }
    }
}

void stroke_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col) {
    fill_rect(s, x, y, w, 1, col);
    fill_rect(s, x, y + h - 1, w, 1, col);
    fill_rect(s, x, y, 1, h, col);
    fill_rect(s, x + w - 1, y, 1, h, col);
}

static void draw_nav_overlay(sf_surface *s, const sf_map *m, const sf_nav *nav,
                             int cam_x, int cam_y) {
    const sf_gnd *g = &m->gnd;
    if (!g->judge) return;
    static const uint32_t tint[4] = { 0, 0xFF3030FF, 0xFFFF3030, 0xFFFFFF00 };
    for (int y = 0; y < s->h; y++)
        for (int x = 0; x < s->w; x++) {
            int jx, jy;
            sf_gnd_pixel_to_judge(g, cam_x + x, cam_y + y, &jx, &jy);
            int lx = jx - g->judge_x0, ly = jy - g->judge_y0;
            if (lx < 0 || ly < 0 || lx >= g->judge_w || ly >= g->judge_h) continue;
            uint16_t v = g->judge[ly * g->judge_w + lx];
            uint8_t blk = nav->blocked[ly * nav->w + lx];
            if (!v && !blk) continue;
            uint32_t *p = &s->px[y * s->pitch + x];
            uint32_t t = v == 0 ? 0xFF8020C0u : (v < 4 ? tint[v] : 0xFFFFFFFFu);
            *p = 0xFF000000u | (((*p & 0xFEFEFE) >> 1) + ((t & 0xFEFEFE) >> 1));
        }
}


/* ---- Volume Menu UI (driven by sf_ui_layout + sf_i18n) ---- */

int pt_in(int x, int y, int rx, int ry, int rw, int rh) {
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

void vol_panel_geom(const sf_ui_rect *pan, int *sld_x, int *sld_w,
                           int *bgm_y, int *sfx_y, int *mute_y) {
    *sld_x = pan->x + 56;
    *sld_w = pan->w > 110 ? pan->w - 94 : 60;
    *bgm_y = pan->y + 24;
    *sfx_y = pan->y + 44;
    *mute_y = pan->y + 64;
}

/* The game's own interface art is in use: its bar's MENU and ITEM replace the
 * text buttons. */
int g_game_ui;

static void draw_volume_ui(sf_surface *s, const sf_audio *au, const sf_ui_layout *ui,
                           const sf_i18n *i18n) {
    const char *btn_lbl = sf_tr(i18n, "ui.vol_btn", "[VOL]");
    int bw = text_px_width(btn_lbl) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "vol_button", s->w, s->h, bw, 14);
    if (btn.w < bw) btn.w = bw;

    if (!g_game_ui) {
        uint32_t btn_bg = au->vol_open ? 0xFF3A4458u : 0xFF1C2028u;
        fill_rect(s, btn.x, btn.y, btn.w, btn.h, btn_bg);
        stroke_rect(s, btn.x, btn.y, btn.w, btn.h, 0xFF8894A8u);
        draw_text(s, btn.x + 4, btn.y + 2, btn_lbl, au->muted ? 0xFFE05050u : 0xFFE8EEF8u);
    }

    if (!au->vol_open) return;

    sf_ui_rect pan = sf_ui_resolve(ui, "vol_panel", s->w, s->h, 188, 88);
    int sld_x, sld_w, bgm_y, sfx_y, mute_y;
    vol_panel_geom(&pan, &sld_x, &sld_w, &bgm_y, &sfx_y, &mute_y);

    fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF181C24u);
    stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF8894A8u);
    draw_text(s, pan.x + 8, pan.y + 5, sf_tr(i18n, "ui.volume", "VOLUME"), 0xFFF0D880u);

    char buf[16];
    uint32_t c0 = au->vol_sel == 0 ? 0xFFFFE070u : 0xFFD0D8E4u;
    draw_text(s, pan.x + 8, bgm_y, sf_tr(i18n, "ui.bgm", "BGM"), c0);
    fill_rect(s, sld_x, bgm_y, sld_w, 10, 0xFF0E1016u);
    fill_rect(s, sld_x + 1, bgm_y + 1, (int)((sld_w - 2) * au->bgm_vol), 8,
              au->muted ? 0xFF555560u : 0xFF3A96DDu);
    stroke_rect(s, sld_x, bgm_y, sld_w, 10, c0);
    snprintf(buf, sizeof buf, "%3d%%", (int)(au->bgm_vol * 100.0f + 0.5f));
    draw_text(s, sld_x + sld_w + 6, bgm_y, buf, c0);

    uint32_t c1 = au->vol_sel == 1 ? 0xFFFFE070u : 0xFFD0D8E4u;
    draw_text(s, pan.x + 8, sfx_y, sf_tr(i18n, "ui.sfx", "SFX"), c1);
    fill_rect(s, sld_x, sfx_y, sld_w, 10, 0xFF0E1016u);
    fill_rect(s, sld_x + 1, sfx_y + 1, (int)((sld_w - 2) * au->sfx_vol), 8,
              au->muted ? 0xFF555560u : 0xFF40B870u);
    stroke_rect(s, sld_x, sfx_y, sld_w, 10, c1);
    snprintf(buf, sizeof buf, "%3d%%", (int)(au->sfx_vol * 100.0f + 0.5f));
    draw_text(s, sld_x + sld_w + 6, sfx_y, buf, c1);

    uint32_t c2 = au->vol_sel == 2 ? 0xFFFFE070u : 0xFFD0D8E4u;
    const char *m_lbl = au->muted ? sf_tr(i18n, "ui.on", "ON") : sf_tr(i18n, "ui.off", "OFF");
    draw_text(s, pan.x + 8, mute_y + 1, sf_tr(i18n, "ui.mute", "MUTE"), c2);
    fill_rect(s, sld_x, mute_y, 44, 13, au->muted ? 0xFFB03030u : 0xFF28303Cu);
    stroke_rect(s, sld_x, mute_y, 44, 13, c2);
    draw_text(s, sld_x + (44 - text_px_width(m_lbl)) / 2, mute_y + 1, m_lbl, 0xFFFFFFFFu);
}

int handle_volume_click(sf_audio *au, const sf_ui_layout *ui, const sf_i18n *i18n,
                               int mx, int my) {
    int bw = text_px_width(sf_tr(i18n, "ui.vol_btn", "[VOL]")) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "vol_button", SCREEN_W, SCREEN_H, bw, 14);
    if (btn.w < bw) btn.w = bw;
    if (g_game_ui) btn = (sf_ui_rect){ 0, 0, 0, 0 }; /* the bar's MENU opens the ESC menu */
    if (pt_in(mx, my, btn.x, btn.y, btn.w, btn.h)) {
        au->vol_open ^= 1;
        au->vol_drag = 0;
        return 1;
    }
    sf_ui_rect pan = sf_ui_resolve(ui, "vol_panel", SCREEN_W, SCREEN_H, 188, 88);
    if (!au->vol_open || !pt_in(mx, my, pan.x, pan.y, pan.w, pan.h))
        return 0;

    int sld_x, sld_w, bgm_y, sfx_y, mute_y;
    vol_panel_geom(&pan, &sld_x, &sld_w, &bgm_y, &sfx_y, &mute_y);

    if (pt_in(mx, my, sld_x - 4, bgm_y - 2, sld_w + 8, 14)) {
        au->vol_sel = 0;
        au->vol_drag = 1;
        audio_set_bgm_vol(au, (float)(mx - sld_x) / (float)sld_w);
    } else if (pt_in(mx, my, sld_x - 4, sfx_y - 2, sld_w + 8, 14)) {
        au->vol_sel = 1;
        au->vol_drag = 2;
        audio_set_sfx_vol(au, (float)(mx - sld_x) / (float)sld_w);
        audio_play_sfx(au, 0x37, 0.6f);
    } else if (pt_in(mx, my, sld_x, mute_y, 44, 13)) {
        au->vol_sel = 2;
        audio_toggle_mute(au);
    }
    return 1;
}

const char *localized_area(const sf_world *w, const sf_i18n *i18n) {
    char key[160];
    if (w->has_mct) {
        snprintf(key, sizeof key, "area.%s", w->scenario_id);
        const char *by_id = sf_tr(i18n, key, NULL);
        if (by_id != key) return by_id;
    }
    snprintf(key, sizeof key, "area.%s", w->area_name);
    return sf_tr(i18n, key, w->area_name);
}

/* ---- Inventory & Equipment HUD (driven by sf_ui_layout + sf_i18n) ---- */

static void format_item_stat(const sf_item *it, char *buf, size_t sz, const sf_i18n *i18n) {
    if (!it) { buf[0] = 0; return; }
    if (it->cat == SF_ITEM_WEAPON)
        snprintf(buf, sz, "%s %d", sf_tr(i18n, "ui.atk", "ATK"), it->attack);
    else if (it->cat == SF_ITEM_ARMOR)
        snprintf(buf, sz, "%s %d", sf_tr(i18n, "ui.def", "DEF"), it->defense);
    else if (it->cat == SF_ITEM_CONSUMABLE && it->drug[2] > 0)
        snprintf(buf, sz, "%s +%d", sf_tr(i18n, "ui.hp", "HP"), it->drug[2]);
    else if (it->cat == SF_ITEM_CONSUMABLE && it->drug[3] > 0)
        snprintf(buf, sz, "%s +%d", sf_tr(i18n, "ui.mp", "MP"), it->drug[3]);
    else
        buf[0] = 0;
}

static uint32_t item_cat_color(const sf_item *it) {
    if (!it) return 0xFF707888u;
    if (it->cat == SF_ITEM_WEAPON) return 0xFFE88848u;
    if (it->cat == SF_ITEM_ARMOR)  return 0xFF58A8E8u;
    if (it->cat == SF_ITEM_CONSUMABLE) return 0xFF50D070u;
    return 0xFFE0D060u;
}

/* ---- Shop window ---- */

/* ---- the game's trade window ----
 * Left half: Status.njp 7 and 8 are a 9x10 shelf of 32 px cells at (16,72), 9 is the
 * ITEM TRADE sign. Every item keeps the cell INITTRADE fitted it in (one page). */
static void draw_icon_ex(sf_surface *s, const sf_item_bank *b, const sf_item *it,
                         const sf_econ_state *st, int x, int y, int w, int h,
                         int alpha, int tick);
static void osf_tint_cell(sf_surface *s, const sf_inv *inv, const sf_item *it, const sf_econ_state *st,
                          int x, int y, int w, int h);

enum { TRADE_X = 16, TRADE_Y = 72, TRADE_N = 9, TRADE_ROWS = 10, TRADE_CELL = 32 };

static int trade_window(const sf_inv *inv) { return inv->bank && inv->bank->has_status; }

static int shop_iw(const sf_item *it) { return it->inv_w > 0 ? it->inv_w : 1; }
static int shop_ih(const sf_item *it) { return it->inv_h > 0 ? it->inv_h : 1; }

/* Shelf items overlapping the cell rectangle; *first = the one found first (-1 = none). */
static int shop_overlap(const sf_shop *sh, int x0, int y0, int x1, int y1, int *first) {
    int n = 0;
    *first = -1;
    for (int i = 0; i < sh->n; i++) {
        if (x0 <= sh->cx[i] + shop_iw(sh->stock[i]) - 1 && sh->cx[i] <= x1 &&
            y0 <= sh->cy[i] + shop_ih(sh->stock[i]) - 1 && sh->cy[i] <= y1) {
            if (*first < 0) *first = i;
            n++;
        }
    }
    return n;
}

static void shop_remove(sf_shop *sh, int row) {
    for (int k = row; k + 1 < sh->n; k++) {
        sh->stock[k] = sh->stock[k + 1];
        sh->st[k] = sh->st[k + 1];
        sh->cx[k] = sh->cx[k + 1];
        sh->cy[k] = sh->cy[k + 1];
    }
    sh->n--;
}

static void shop_put(sf_shop *sh, const sf_item *it, const sf_econ_state *st, int x, int y) {
    if (sh->n >= MAX_STOCK) return;
    sh->stock[sh->n] = it;
    sh->st[sh->n] = *st;
    sh->cx[sh->n] = x;
    sh->cy[sh->n] = y;
    sh->n++;
}

/* First free spot, rows then columns, as 0x466f80 scans the shelf. */
static int shop_fit(const sf_shop *sh, int w, int h, int *ox, int *oy) {
    int f;
    for (int y = 0; y + h <= TRADE_ROWS; y++)
        for (int x = 0; x + w <= TRADE_N; x++)
            if (!shop_overlap(sh, x, y, x + w - 1, y + h - 1, &f)) { *ox = x; *oy = y; return 1; }
    return 0;
}

static sf_ui_rect shop_panel(const sf_ui_layout *ui, int *rows) {
    sf_ui_rect pan = sf_ui_resolve(ui, "shop_panel", SCREEN_W, SCREEN_H, 250, 236);
    *rows = (pan.h - 36) / 13;
    if (*rows < 1) *rows = 1;
    return pan;
}

void shop_scroll_by(sf_inv *inv, const sf_ui_layout *ui, int delta) {
    int rows;
    if (!inv->shop) return;
    shop_panel(ui, &rows);
    int max = inv->shop->n - rows;
    if (trade_window(inv)) max = 0; /* the shelf has one page */
    inv->shop_scroll += delta;
    if (inv->shop_scroll > max) inv->shop_scroll = max;
    if (inv->shop_scroll < 0) inv->shop_scroll = 0;
}

/* Buys stock entry `row` if the gold and the backpack allow it. 0x44b020: a consumable with a level goes to
 * the first free belt spot (row by row) and only then to the backpack. */
int shop_buy(sf_inv *inv, const sf_ui_layout *ui, int32_t *gold, int row) {
    sf_shop *sh = inv->shop;
    if (!sh || row < 0 || row >= sh->n) return 0;
    const sf_item *it = sh->stock[row];
    int32_t price = item_buy_price(it, &sh->st[row], inv->price_w);
    if (price > inv_gold_total(inv)) return 0;
    int bx, by;
    if (inv_stack(inv, 0, it, &sh->st[row]) || inv_stack(inv, 1, it, &sh->st[row])) {
        ; /* onto one it already has */
    } else if (it->cat == SF_ITEM_CONSUMABLE && it->drug[0] != 0 && grid_find(inv, 1, item_w(it), item_h(it), &bx, &by)) {
        if (!inv_put(inv, it, &sh->st[row], (sf_cell){ 1, bx, by, 0 })) return 0;
    } else if (!inv_add(inv, it, &sh->st[row])) {
        return 0;
    }
    inv_spend_gold(inv, gold, price);
    shop_remove(sh, row); /* sold: off the shelf */
    shop_scroll_by(inv, ui, 0);
    return 1;
}

/* Returns the stock index under the mouse, or -1. */
static int shop_row_at(const sf_inv *inv, const sf_ui_layout *ui, int mx, int my) {
    int rows;
    if (!inv->shop) return -1;
    if (trade_window(inv)) {
        const sf_shop *sh = inv->shop;
        for (int i = 0; i < sh->n; i++)
            if (pt_in(mx, my, TRADE_X + sh->cx[i] * TRADE_CELL, TRADE_Y + sh->cy[i] * TRADE_CELL,
                      shop_iw(sh->stock[i]) * TRADE_CELL, shop_ih(sh->stock[i]) * TRADE_CELL))
                return i;
        return -1;
    }
    sf_ui_rect pan = shop_panel(ui, &rows);
    for (int r = 0; r < rows; r++) {
        int i = inv->shop_scroll + r;
        if (i >= inv->shop->n) break;
        if (pt_in(mx, my, pan.x + 6, pan.y + 21 + r * 13, pan.w - 12, 12)) return i;
    }
    return -1;
}

static void draw_shop_ui(sf_surface *s, const sf_inv *inv, const sf_ui_layout *ui,
                         const sf_i18n *i18n, int mx, int my) {
    if (!inv->shop) return;
    if (trade_window(inv)) {
        const sf_item_bank *b = inv->bank;
        hud_pattern_nokey(s, &b->status, 7, 0, 0);
        hud_pattern_nokey(s, &b->status, 8, 0, 200);
        hud_pattern_nokey(s, &b->status, 9, 88, 0);
        for (int i = 0; i < inv->shop->n; i++) {
            osf_tint_cell(s, inv, inv->shop->stock[i], &inv->shop->st[i],
                          TRADE_X + inv->shop->cx[i] * TRADE_CELL, TRADE_Y + inv->shop->cy[i] * TRADE_CELL,
                          shop_iw(inv->shop->stock[i]) * TRADE_CELL, shop_ih(inv->shop->stock[i]) * TRADE_CELL);
            draw_icon_ex(s, b, inv->shop->stock[i], &inv->shop->st[i],
                         TRADE_X + inv->shop->cx[i] * TRADE_CELL, TRADE_Y + inv->shop->cy[i] * TRADE_CELL,
                         shop_iw(inv->shop->stock[i]) * TRADE_CELL, shop_ih(inv->shop->stock[i]) * TRADE_CELL,
                         1000, inv->tick);
        }
        return;
    }
    int rows;
    sf_ui_rect pan = shop_panel(ui, &rows);
    fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xEC161A22u);
    stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF8894A8u);
    draw_text(s, pan.x + 8, pan.y + 5, sf_tr(i18n, "ui.shop", "SHOP"), 0xFFF0D880u);
    char pos[24];
    int last = inv->shop_scroll + rows < inv->shop->n ? inv->shop_scroll + rows : inv->shop->n;
    snprintf(pos, sizeof pos, "%d-%d/%d", inv->shop->n ? inv->shop_scroll + 1 : 0, last,
             inv->shop->n);
    draw_text(s, pan.x + pan.w - text_px_width(pos) - 8, pan.y + 5, pos, 0xFF90A0B8u);
    int hot = shop_row_at(inv, ui, mx, my);
    for (int r = 0; r < rows; r++) {
        int i = inv->shop_scroll + r, ry = pan.y + 21 + r * 13;
        fill_rect(s, pan.x + 6, ry, pan.w - 12, 12, i == hot ? 0xFF344058u : 0xFF1A1F28u);
        if (i >= inv->shop->n) continue;
        const sf_item *it = inv->shop->stock[i];
        fill_rect(s, pan.x + 9, ry + 3, 5, 6, item_cat_color(it));
        const sf_econ_state *st = &inv->shop->st[i];
        int32_t price = item_buy_price(it, st, inv->price_w);
        char nm[28], pr[16];
        snprintf(nm, sizeof nm, "%.25s", item_label(it, st));
        draw_text(s, pan.x + 18, ry, nm, st->identified ? 0xFFE8EEF6u : 0xFFB8A0E0u);
        snprintf(pr, sizeof pr, "%d", (int)price);
        draw_text(s, pan.x + pan.w - text_px_width(pr) - 10, ry, pr,
                  price <= inv->gold ? 0xFFF0D880u : 0xFFD06060u);
    }
    draw_text(s, pan.x + 8, pan.y + pan.h - 13, sf_tr(i18n, "ui.shop_hint", "CLICK: BUY - BAG: SELL"),
              0xFF90A0B8u);
}

/* The panel's fixed rows: the equipment (the five body slots, then any
 * accessory worn). Below them the bag scrolls. */
static int inv_eq_rows(const sf_inv *inv, int slots[9]) {
    static const int body[5] = { SF_EQUIP_WEAPON, SF_EQUIP_SHIELD, SF_EQUIP_BODY, SF_EQUIP_HEAD,
                                 SF_EQUIP_FEET };
    int n = 0;
    for (int i = 0; i < 5; i++) slots[n++] = body[i];
    for (int i = SF_EQUIP_ACCESSORY; i < SF_EQUIP_ACCESSORY + 4; i++)
        if (inv->eq[i]) slots[n++] = i;
    return n;
}

static void inv_panel_geom(const sf_inv *inv, const sf_ui_rect *pan, int *bag_y, int *row_h,
                           int *rows) {
    int slots[9];
    *row_h = 13;
    *bag_y = pan->y + 21 + inv_eq_rows(inv, slots) * 13 + 5;
    *rows = (pan->y + pan->h - 4 - *bag_y) / 13;
    if (*rows < 1) *rows = 1;
}

static sf_ui_rect inv_panel(const sf_ui_layout *ui) {
    return sf_ui_resolve(ui, "inv_panel", SCREEN_W, SCREEN_H, 224, 320);
}

void inv_scroll_by(sf_inv *inv, const sf_ui_layout *ui, int delta) {
    sf_ui_rect pan = inv_panel(ui);
    int bag_y, row_h, rows;
    inv_panel_geom(inv, &pan, &bag_y, &row_h, &rows);
    inv->scroll += delta;
    if (inv->scroll > inv->bag_count - rows) inv->scroll = inv->bag_count - rows;
    if (inv->scroll < 0) inv->scroll = 0;
}

void hud_pattern(sf_surface *s, const sf_upd *u, int index, int x, int y) {
    if (index < 0 || index >= u->npatterns) return;
    sf_draw_pattern(s, u, index, x - u->patterns[index].rect[0], y - u->patterns[index].rect[1], -1);
}

void hud_pattern_nokey(sf_surface *s, const sf_upd *u, int index, int x, int y) {
    if (index < 0 || index >= u->npatterns) return;
    sf_draw_pattern_nokey(s, u, index, x - u->patterns[index].rect[0], y - u->patterns[index].rect[1],
                          -1, 1000, NULL);
}

static void draw_icon_ex(sf_surface *s, const sf_item_bank *b, const sf_item *it,
                         const sf_econ_state *st, int x, int y, int w, int h,
                         int alpha, int tick) {
    if (!b || !it) return;
    int f = it->icon_file;
    if (f < 0 || f >= ICON_FILES || !b->has_icons[f] || it->icon_pat < 0 ||
        it->icon_pat >= b->icons[f].npatterns)
        return;
    const int32_t *r = b->icons[f].patterns[it->icon_pat].rect;
    /* 0x465cb0 gives the pattern the item's CELL box (item w * 32 by h * 32, centred in the slot) as its origin, and
     * the pattern keeps its own trim offset inside it (rect[0], rect[1]); it is not centred by its own size */
    int dx = x + (w - item_w(it) * CELL) / 2 + r[0], dy = y + (h - item_h(it) * CELL) / 2 + r[1];
    /* common[14] is the palette the icon is drawn with (item_icon_draw 0x465cb0); -1 = the pattern's own */
    sf_draw_pattern_alpha(s, &b->icons[f], it->icon_pat, dx - r[0], dy - r[1], it->icon_palette, alpha);
    if (!st || !b->has_status) return;
    int bx = x + w - 16, by = y + h - 16;
    if (!st->identified && (it->rarity == 1 || it->rarity == 2)) {
        hud_pattern(s, &b->status, 17, bx, by);
        by -= 15;
    }
    if ((it->cat == SF_ITEM_WEAPON || it->cat == SF_ITEM_ARMOR) && it->durability > 0) {
        int low = st->durability == 0 ||
                  (st->durability * 100 / it->durability <= 9 && (tick & 15) < 8);
        if (low) hud_pattern(s, &b->status, 16, bx, by);
    }
}

/* The belt's pressed pocket: the icon one pixel down and right, darkened by 35 %. */
static void draw_icon_pressed(sf_surface *s, const sf_item_bank *b, const sf_item *it,
                              const sf_econ_state *st, int x, int y, int w, int h) {
    (void)st;
    if (!b || !it) return;
    int f = it->icon_file;
    if (f < 0 || f >= ICON_FILES || !b->has_icons[f] || it->icon_pat < 0 ||
        it->icon_pat >= b->icons[f].npatterns)
        return;
    const int32_t *r = b->icons[f].patterns[it->icon_pat].rect;
    static const int16_t DARK[3] = { 650, 650, 650 };
    sf_draw_pattern_tinted(s, &b->icons[f], it->icon_pat, x + 1 + (w - r[2]) / 2 - r[0],
                           y + 1 + (h - r[3]) / 2 - r[1], it->icon_palette, 1000, DARK);
}

static int list_item_at(const sf_inv *inv, int list, int gx, int gy);
/* The list the storage window shows. */
static int store_list(const sf_inv *inv) {
    return inv->store_wh == PET_WINDOW ? PET_LIST : inv->store_wh ? WH_LIST : STORE_LIST0 + inv->store_tab;
}
/* The companion is off with its bag. */
static int pet_bag_shut(const sf_inv *inv) {
    return inv->store_wh == PET_WINDOW && inv->game && pet_state(inv->game) == PET_AWAY;
}

/* ---- the game's item window ----
 * Right half of the screen. The boxes are the engine's own hit tests. */


static const struct { int slot, x, y, w, h; } EQ_BOX[] = {
    { 0, 160, 16, 64, 128 },  /* weapon: 2x4 cells */
    { 3, 160, 160, 64, 96 },  /* shield: 2x3 */
    { 1, 240, 16, 64, 64 },   /* helmet, body, boots: the right column */
    { 2, 240, 88, 64, 96 },
    { 4, 240, 192, 64, 64 },
    { 5, 80, 143, 32, 32 },   /* accessories: the four small squares, column by column */
    { 6, 80, 183, 32, 32 },
    { 7, 120, 143, 32, 32 },
    { 8, 120, 183, 32, 32 },
};
enum { NEQ_BOX = (int)(sizeof EQ_BOX / sizeof EQ_BOX[0]) };

static int has_window(const sf_inv *inv) { return inv->bank && inv->bank->has_status; }

/* Where the item and SPECIAL ITEM windows trade places (the engine's click box). */
enum { SPEC_BTN_X = 55, SPEC_BTN_Y = 393, SPEC_BTN_W = 68, SPEC_BTN_H = 10 };

/* Index of the bag item covering backpack cell (gx, gy), -1 = none. */
static int pack_item_at(const sf_inv *inv, int gx, int gy) {
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list == 0 && gx >= c->gx && gx < c->gx + item_w(inv->bag[i]) &&
            gy >= c->gy && gy < c->gy + item_h(inv->bag[i]))
            return i;
    }
    return -1;
}


enum { DBL_NONE = 0, DBL_PACK, DBL_EQUIP, DBL_BELT, DBL_STORE, DBL_SHOP };

static int player_two_handed(const sf_inv *inv) {
    if (!inv || !inv->eq[SF_EQUIP_WEAPON]) return 0;
    sf_pstat_item w;
    pstat_item(&w, inv->eq[SF_EQUIP_WEAPON], &inv->eq_st[SF_EQUIP_WEAPON]);
    return sf_pstat_two_handed(&w);
}

int item_move_sfx(const sf_item *it, int mode) {
    if (!it) return 0x37;
    if (it->cat == SF_ITEM_ACCESSORY) return 0x5d;
    if (mode == 3) return 0x31;
    if (it->cat == SF_ITEM_MISC && it->id == 0) return 0x55;
    if (mode == 2) return 0x0f;
    return it->weight < 60 ? 0x30 : 0x2f;
}

static void blend_rect_alpha(sf_surface *s, int x, int y, int w, int h, uint32_t col, int alpha) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > s->w ? s->w : x + w, y1 = y + h > s->h ? s->h : y + h;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &s->px[yy * s->pitch];
        for (int xx = x0; xx < x1; xx++) {
            uint32_t d = row[xx], o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8)
                o |= (uint32_t)sf_blend_ch((int)((d >> sh) & 255u), (int)((col >> sh) & 255u), alpha) << sh;
            row[xx] = o;
        }
    }
}

/* The engine's box outline (RKC_DIB::DrawBox): four lines over the full sides, each blended on its
 * own, so the four corner pixels get blended twice (visible on a translucent frame). */
static void blend_frame(sf_surface *s, int x, int y, int w, int h, uint32_t col, int alpha) {
    blend_rect_alpha(s, x, y, w, 1, col, alpha);
    blend_rect_alpha(s, x, y + h - 1, w, 1, col, alpha);
    blend_rect_alpha(s, x, y, 1, h, col, alpha);
    blend_rect_alpha(s, x + w - 1, y, 1, h, col, alpha);
}

/* A sheet of text and frame samples (sfplay --crop-text): both faces, strings that start left of or
 * above the surface (the engine's smear), a translucent box with its doubled corners. */
int play_text_demo(const char *out_png) {
    enum { W = 300, H = 150 };
    static uint32_t fb[W * H];
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) fb[y * W + x] = 0xFF000000u | (uint32_t)(40 + x / 4) << 16 | (uint32_t)(40 + y) << 8 | 90u;
    sf_surface s = { fb, W, H, W };
    draw_text(&s, -3, 8, "ABCDEFG hello", 0xFFFFFFFFu);
    draw_text(&s, -5, 24, "ABCDEFG hello", 0xFFFFFFFFu);
    draw_text(&s, 80, -4, "TOP CLIPPED abc", 0xFFFFFFFFu);
    draw_text(&s, 200, -9, "TOP CLIPPED abc", 0xFFFFFFFFu);
    draw_text(&s, 270, 40, "RIGHT EDGE", 0xFFFFFFFFu);
    draw_text(&s, 8, 60, "Font01 The quick brown fox", 0xFFE0E0E0u);
    int pf = text_face(0);
    draw_text(&s, 8, 76, "Font00 The quick brown fox", 0xFFE0E0E0u);
    text_face(pf);
    char w[40];
    snprintf(w, sizeof w, "6n = %d", text_px_width("abcdef"));
    draw_text(&s, 8, 92, w, 0xFFE0E0E0u);
    /* "Latin-1 Accents" off: the engine's reading, Shift-JIS pairs from the font's pages 1..64 (12 px each) */
    int la = g_opt.latin1_accents;
    g_opt.latin1_accents = 0;
    draw_text(&s, 8, 108, "A\x82\xa0\x82\xa2\x83\x41 \xb1\xb2\xb3 w=", 0xFFE0E0E0u);
    snprintf(w, sizeof w, "%d", text_px_width("A\x82\xa0\x82\xa2\x83\x41 \xb1\xb2\xb3"));
    draw_text(&s, 150, 108, w, 0xFFE0E0E0u);
    g_opt.latin1_accents = la;
    blend_frame(&s, 200, 70, 40, 24, 0xFFFFFFFFu, 500);
    blend_frame(&s, 250, 70, 40, 24, 0xFF000000u, 500);
    SDL_Surface *surf = SDL_CreateSurfaceFrom(W, H, SDL_PIXELFORMAT_ARGB8888, fb, W * 4);
    int ok = surf && SDL_SavePNG(surf, out_png);
    SDL_DestroySurface(surf);
    return ok ? 0 : -1;
}

static void draw_shadow_text(sf_surface *s, int x, int y, const char *txt, uint32_t col) {
    draw_text(s, x + 1, y + 1, txt, 0xFF000000u);
    draw_text(s, x, y, txt, col);
}

/* ---- OpenSF Items extras (OSF_EXTRAS; all off by default) ---- */

/* "Tint Items You Cannot Wear": under a worn kind of item, red when its required level is above the player's, blue
 * while it is unidentified (it cannot be worn either). */
static void osf_tint_cell(sf_surface *s, const sf_inv *inv, const sf_item *it, const sf_econ_state *st,
                          int x, int y, int w, int h) {
    if (!OSF_X(tint_unusable) || !it || !st || it->cat > SF_ITEM_ACCESSORY || it->key_slot >= 0 ||
        (it->cat == SF_ITEM_ACCESSORY && item_w(it) != 1))
        return;
    if (!st->identified) blend_rect_alpha(s, x, y, w, h, 0xFF3050C0u, 350);
    else if (it->req_level > inv->level) blend_rect_alpha(s, x, y, w, h, 0xFFC02020u, 420);
}

/* "Sort Button": a small labelled plate; the bag's under its grid, right of the SPECIAL ITEM button, the storage's
 * over its tabs on the right. */
enum { SORT_W = 52, SORT_H = 12 };

/* On a wide screen the bar's MENU / CLOSE plate (bar x 580..640) stands before the item window at another place than at
 * 640, where it covers no button: a button spanning a..b of the window under it moves to its right. */
static int win_btn_dx(int a, int b) {
    int l = (SCREEN_W - 640) / 2 + 580 - WIN_X, r = l + 60;
    return SCREEN_W > 640 && a < r && b > l ? r + 4 - a : 0;
}
static int spec_btn_dx(void) { return win_btn_dx(41, 132); }

static void sort_btn_rect(int bag, int *x, int *y) {
    int a = 134 + spec_btn_dx();
    *x = bag ? WIN_X + a + win_btn_dx(a, a + SORT_W) : 304 - SORT_W; /* the bag's stays left of the bar's EXP tab */
    *y = bag ? 393 : 24;
}

static int sort_btn_hit(int bag, int mx, int my) {
    int x, y;
    sort_btn_rect(bag, &x, &y);
    return OSF_X(sort_btn) && pt_in(mx, my, x, y, SORT_W, SORT_H);
}

static void sort_btn_draw(sf_surface *s, const sf_i18n *i18n, int bag, int mx, int my) {
    if (!OSF_X(sort_btn)) return;
    int x, y;
    sort_btn_rect(bag, &x, &y);
    const char *l = sf_tr(i18n, "ui.x_sort", "SORT");
    /* the look of the SPECIAL ITEM plate beside it: worn brass, raised */
    int hot = sort_btn_hit(bag, mx, my);
    fill_rect(s, x, y, SORT_W, SORT_H, hot ? 0xFF6A5A38u : 0xFF4A3F28u);
    fill_rect(s, x, y, SORT_W, 1, 0xFF8A7850u);
    fill_rect(s, x, y, 1, SORT_H, 0xFF8A7850u);
    fill_rect(s, x, y + SORT_H - 1, SORT_W, 1, 0xFF17120Bu);
    fill_rect(s, x + SORT_W - 1, y, 1, SORT_H, 0xFF17120Bu);
    win_text(s, x + (SORT_W - text_px_width(l)) / 2, y, l, hot ? 0xFFF0E0B0u : 0xFFC0AE80u);
}

/* The engine's number drawer (0x405590): the digits of v from the right, one every 8 px (the font's
 * cell is 6 px wide), the last digit at px - 8; each is drawn twice, in black at (+1, +1) and in
 * the colour at (px - 8 - 8 i, py + 2). A digit is '0' + v % 10 with C's truncating %, so a negative
 * value draws the characters below '0' ('-' for -3). pal: 0 white, 1 red (E0,40,40), 2 gold (E0,C0,80). */
static void draw_num8(sf_surface *s, int px, int py, int32_t v, int pal) {
    static const uint32_t COL[3] = { 0xFFE0E0E0u, 0xFFE04040u, 0xFFE0C080u };
    uint32_t col = COL[pal < 0 || pal > 2 ? 0 : pal];
    int x = px;
    do {
        x -= 8;
        char d[2] = { (char)('0' + v % 10), 0 };
        draw_text(s, x + 1, py + 3, d, 0xFF000000u);
        draw_text(s, x, py + 2, d, col);
        v /= 10;
    } while (v != 0);
}

/* The palette index of a stat: 0 when it equals its base, 2 above it, 1 below it (0x405750). */
static int stat_pal(int32_t eff, int32_t base) { return eff == base ? 0 : (base <= eff) + 1; }

static uint32_t item_rarity_color(int rarity) {
    switch (rarity) {
    case 1: return 0xFF8080C0u;
    case 2: return 0xFFE0C080u;
    case 3: return 0xFFE0805Cu;
    default: return 0xFFE0E0E0u;
    }
}

/* ---- The item tooltip (0x409160 builds it, 0x409a60 the base lines, 0x40aed0 the option lines) ----
 * The engine's text box (0x456550, flags 0x21: filled at opacity 600, no shadow, font 1, 6 x 12 cells) holding
 * a fixed-pitch text: "[name]", then lines "label : value" with the label padded to column 26 (base lines,
 * values %9d) or 30 (option lines, %+9d, %+8d%% or %8d%%), a blank line between the sections, and the two
 * element rows ("Fire   :%3d Water  :%3d ..."). The whole text is one colour, the item's rarity (1 blue-grey, 2 gold,
 * 3 orange, else 0xE0 grey). A second text box of the same size and place with the same lines but
 * only the red values (flags 0x20: text only, 0xE00000) lies over it: a negative stat, a durability at 10 % or
 * below, a required level above the player's, a negative element. Box: 6 * the longest line + 8 wide, 12 *
 * lines + 8 high, its top left at (mouse x - width / 2, mouse y + 8) kept inside 640 x 480 (x, y >= 1), framed
 * by white lines at opacity 500 one pixel outside. */
enum { TT_BUF = 3072 };

typedef struct { char a[TT_BUF], b[TT_BUF]; } tt_text;

static void tt_cat(char *dst, const char *src) {
    size_t n = strlen(dst);
    snprintf(dst + n, TT_BUF - n, "%s", src);
}

/* `label` cut or padded to `w` cells (the engine's columns), then the colon. */
static void tt_label(char *out, size_t sz, const char *label, int w) {
    char cut[96];
    snprintf(cut, sizeof cut, "%s", label);
    size_t len = strlen(cut);
    while (len > 0 && text_px_width(cut) > w * 6) {
        len--;
        while (len > 0 && (cut[len] & 0xC0) == 0x80) len--; /* not inside a UTF-8 sequence */
        cut[len] = 0;
    }
    int pad = w - text_px_width(cut) / 6;
    snprintf(out, sz, "%s%*s:", cut, pad < 0 ? 0 : pad, "");
}

/* One "label : value" line; `red` is the text the red box shows from column w + 1, NULL for none. */
static void tt_kv(tt_text *t, const char *label, int w, const char *val, const char *red) {
    char lbl[128], line[320];
    tt_label(lbl, sizeof lbl, label, w);
    snprintf(line, sizeof line, "%s%s\n", lbl, val);
    tt_cat(t->a, line);
    if (red) {
        snprintf(line, sizeof line, "%*s%s\n", w + 1, "", red);
        tt_cat(t->b, line);
    } else {
        tt_cat(t->b, "\n");
    }
}

/* A value line of the numbers `fmt` makes (0x409a60 base lines use %9d, 0x40aed0 %+9d / %+8d%% / %8d%%). */
static void tt_num(tt_text *t, const char *label, int w, const char *fmt, int32_t v, int red) {
    char val[48];
    snprintf(val, sizeof val, fmt, (int)v);
    tt_kv(t, label, w, val, red ? val : NULL);
}

static int g_tt_box[4]; /* the last item tooltip's box: x, y, w, h (for "Compare with the Equipped Item") */

static void draw_item_tooltip(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n,
                              const sf_item *it, const sf_econ_state *st, int is_shop,
                              int mx, int my) {
    if (!it || !st) return;
    static tt_text t;
    t.a[0] = t.b[0] = 0;
    int mode = is_shop ? 0 : 1; /* 0x409160's third argument: 0 in the store, 1 for what the player carries */
    char buf[TT_BUF];
    snprintf(buf, sizeof buf, "[%s]\n", item_label(it, st));
    tt_cat(t.a, buf);
    tt_cat(t.b, "\n");
#define TR(key, def) sf_tr(i18n, key, def)
    /* 0x409160: an accessory wider than one cell (a special item) shows its name only */
    if (!(it->cat == SF_ITEM_ACCESSORY && it->inv_w != 1)) {
        /* 0x409160 appends "\n" (0x47d884) to both columns before the base lines: the one blank row under the title
         * (dropped again below when no base line follows; confirmed 2026-12-14, shop and pack tooltips: base lines on row 2) */
        tt_cat(t.a, "\n");
        tt_cat(t.b, "\n");
        size_t la = strlen(t.a), lb = strlen(t.b);
        /* ---- 0x409a60: the base lines ---- */
        if (it->cat == SF_ITEM_WEAPON || it->cat == SF_ITEM_ARMOR) {
            static const struct { const char *key, *def; } BASE_LBL[10] = {
                { "ui.tt_atk",  "Attack" },
                { "ui.tt_hit",  "Hit Rate" },
                { "ui.tt_def",  "Defense" },
                { "ui.tt_eva",  "Evasion Rate" },
                { "ui.tt_matk", "Magical Attack" },
                { "ui.tt_mhit", "Magical Hit Rate" },
                { "ui.tt_mdef", "Magical Defense" },
                { "ui.tt_meva", "Magical Evasion Rate" },
                { "ui.tt_aspd", "Speed of Attack" },
                { "ui.tt_wspd", "Walking Speed" },
            };
            for (int k = 0; k < 10; k++)
                if (it->base[k] != 0)
                    tt_num(&t, TR(BASE_LBL[k].key, BASE_LBL[k].def), 26, "%9d", it->base[k], it->base[k] < 0);
            /* the current durability, red at a tenth of the maximum or less (0x467720 against 0x467710 / 10) */
            tt_num(&t, TR("ui.tt_dur", "Durability"), 26, "%9d", st->durability, st->durability <= it->durability / 10);
            /* A bowgun's bolts: the pattern's name (the even ones are followed by two Shift-JIS characters, "homing"
             * in the engine; the switch "Latin-1 Accents" off keeps them) and "Pierce" joined with no space. */
            if (it->cat == SF_ITEM_WEAPON && it->bolt_kind >= 0 &&
                ((it->bolt_pattern > 0 && it->bolt_pattern <= 8) || it->bolt_pierce == 1)) {
                static const struct { const char *key, *def, *raw; } PAT[8] = {
                    { "ui.tt_way2", "2WAY", "2WAY" }, { "ui.tt_way2h", "2WAY Homing", "2WAY\x92\xc7\x94\xf6" },
                    { "ui.tt_way3", "3WAY", "3WAY" }, { "ui.tt_way3h", "3WAY Homing", "3WAY\x92\xc7\x94\xf6" },
                    { "ui.tt_way5", "5WAY", "5WAY" }, { "ui.tt_way5h", "5WAY Homing", "5WAY\x92\xc7\x94\xf6" },
                    { "ui.tt_way7", "7WAY", "7WAY" }, { "ui.tt_way7h", "7WAY Homing", "7WAY\x92\xc7\x94\xf6" },
                };
                char orbit[64] = "", val[96];
                int p = it->bolt_pattern;
                if (p > 0 && p <= 8)
                    snprintf(orbit, sizeof orbit, "%s", g_opt.latin1_accents ? TR(PAT[p - 1].key, PAT[p - 1].def) : PAT[p - 1].raw);
                if (it->bolt_pierce == 1) {
                    size_t n = strlen(orbit);
                    snprintf(orbit + n, sizeof orbit - n, "%s", TR("ui.tt_pierce", "Pierce"));
                }
                snprintf(val, sizeof val, "%9s", orbit);
                tt_kv(&t, TR("ui.tt_orbit", "Orbit Efficiency"), 26, val, NULL);
            }
        }
        if (it->cat <= SF_ITEM_ACCESSORY) {
            tt_num(&t, TR("ui.tt_weight", "Weight"), 26, "%9d", it->weight, 0);
            tt_num(&t, TR("ui.tt_req_lv", "Required Level"), 26, "%9d", it->req_level, it->req_level > inv->level);
        }
        /* the price: gold is a "Price"; the rest "Sale Price" (in the store the price to pay, in the pack what
         * it fetches, and no line for a special item there); nothing in red */
        if (it->cat == SF_ITEM_MISC && it->id == 0) {
            tt_num(&t, TR("ui.tt_price", "Price"), 26, "%9d", item_buy_price(it, st, inv->price_w), 0);
        } else if (mode == 0 || it->key_slot == -1) {
            tt_num(&t, TR("ui.tt_sale_price", "Sale Price"), 26, "%9d",
                   mode == 0 ? item_buy_price(it, st, inv->price_w) : item_tip_sell_price(it, st, inv->price_w), 0);
        }
        if (strlen(t.a) == la) t.a[la - 1] = 0;
        if (strlen(t.b) == lb) t.b[lb - 1] = 0;
        tt_cat(t.a, "\n");
        tt_cat(t.b, "\n");
        la = strlen(t.a);
        lb = strlen(t.b);

        /* ---- 0x40aed0: the option lines of an identified item ---- */
        if (st->identified && it->cat <= SF_ITEM_ACCESSORY) {
            static const struct { int idx; const char *key, *def; int mode; } OPT_LBL[] = {
                { SF_OPT_ATTACK,       "ui.tt_atk",       "Attack",                     0 },
                { SF_OPT_DEFENSE,      "ui.tt_def",       "Defense",                    0 },
                { SF_OPT_HIT,          "ui.tt_hit",       "Hit Rate",                   0 },
                { SF_OPT_EVASION,      "ui.tt_eva",       "Evasion Rate",               0 },
                { SF_OPT_M_ATTACK,     "ui.tt_matk",      "Magical Attack",             0 },
                { SF_OPT_M_DEFENSE,    "ui.tt_mdef",      "Magical Defense",            0 },
                { SF_OPT_M_HIT,        "ui.tt_mhit",      "Magical Hit Rate",           0 },
                { SF_OPT_M_EVASION,    "ui.tt_meva",      "Magical Evasion Rate",       0 },
                { SF_OPT_ATTACK_SPEED, "ui.tt_aspd",      "Speed of Attack",            0 },
                { SF_OPT_WALK_SPEED,   "ui.tt_wspd",      "Walking Speed",              0 },
                { SF_OPT_HP_MAX,       "ui.tt_hp",        "Maximum HP",                 0 },
                { SF_OPT_MP_MAX,       "ui.tt_mp",        "Maximum MP",                 0 },
                { SF_OPT_STRENGTH,     "ui.tt_str",       "Strength",                   0 },
                { SF_OPT_SPELL_LEVEL,  "ui.tt_mlv",       "Magic Level",                0 },
                { 14,                  "ui.tt_stiff_p",   "Probability of Stiffness",   5 },
                { 15,                  "ui.tt_stiff_d",   "Duration of Stiffness",      6 },
                { SF_OPT_HP_REGEN,     "ui.tt_hp_rec",    "Life Recovery",              2 },
                { SF_OPT_MP_REGEN,     "ui.tt_mp_rec",    "Mental Recovery",            3 },
                { SF_OPT_MP_COST,      "ui.tt_mp_use",    "Mental Consumption",         4 },
                { 20,                  "ui.tt_ref_gen",   "Generation of Reflection",   7 },
                { 21,                  "ui.tt_ref_rate",  "Reflection Rate",            7 },
                { 22,                  "ui.tt_hp_med",    "Effect of Stamina Medicine", 1 },
                { 23,                  "ui.tt_mp_med",    "Effect of Mental Medicine",  1 },
                { 24,                  "ui.tt_abs_cnt",   "Incidents of Absorption",    7 },
                { 25,                  "ui.tt_abs_rate",  "Absorption Rate",            7 },
                { 26,                  "ui.tt_gold_pct",  "Amount of Gold",             1 },
                { SF_OPT_MINE_POWER,   "ui.tt_mine_eff",  "Effect of Mine",             0 },
                { SF_OPT_MINE_MAX,     "ui.tt_mine_num",  "Number of Mines",            0 },
                { SF_OPT_CAST_SPEED,   "ui.tt_chant_spd", "Speed of Chant",             0 },
                { 30,                  "ui.tt_comp_hp",   "Companion HP",               0 },
                { 31,                  "ui.tt_comp_atk",  "Companion Attack",           0 },
                { 32,                  "ui.tt_comp_hit",  "Companion Hit Rate",         0 },
                { 33,                  "ui.tt_comp_def",  "Companion Defense",          0 },
                { 34,                  "ui.tt_comp_eva",  "Companion Evasion Rate",     0 },
                { 35,                  "ui.tt_comp_matk", "Companion Magical Attack",   0 },
                { 36,                  "ui.tt_comp_mhit", "Companion Magical Hit Rate", 0 },
                { 37,                  "ui.tt_comp_mdef", "Companion Magical Defense",  0 },
                { 38,                  "ui.tt_comp_meva", "Companion Magical Evasion Rate", 0 },
            };
            for (size_t k = 0; k < sizeof OPT_LBL / sizeof OPT_LBL[0]; k++) {
                int idx = OPT_LBL[k].idx, m = OPT_LBL[k].mode;
                int32_t v = st->attr[idx];
                const char *lbl = TR(OPT_LBL[k].key, OPT_LBL[k].def);
                if (v == 0) continue;
                if (idx == 21 && st->attr[20] == 0) continue; /* the rates follow a non-zero chance line */
                if (idx == 25 && st->attr[24] == 0) continue;
                if (idx == 15 && st->attr[14] == 0) continue; /* the duration of stiffness needs its probability */
                if (m == 0) {
                    tt_num(&t, lbl, 30, "%+9d", v, v < 0);
                } else if (m == 1) {
                    char val[48];
                    snprintf(val, sizeof val, "%+8d%%", (int)v);
                    tt_kv(&t, lbl, 30, val, v < 0 ? val : NULL);
                } else if (m == 7) {
                    char val[48];
                    snprintf(val, sizeof val, "%8d%%", (int)v);
                    tt_kv(&t, lbl, 30, val, v < 0 ? val : NULL);
                } else if (m == 5 || m == 6) { /* stiffness: a weapon shows it as it is, armour and accessories negated */
                    int32_t sv = it->cat == SF_ITEM_WEAPON ? v : -v;
                    char val[48];
                    snprintf(val, sizeof val, m == 5 ? "%+8d%%" : "%+9d", (int)sv);
                    tt_kv(&t, lbl, 30, val, v < 0 ? val : NULL); /* red: the stored value is negative */
                } else if (m == 2 || m == 3) { /* life / mental recovery in tenths of a percent a second */
                    char a[48], bv[48];
                    int32_t q = v / 10 < 0 ? -(v / 10) : v / 10, r = v % 10 < 0 ? -(v % 10) : v % 10;
                    if (v < 0) {
                        snprintf(a, sizeof a, "-%3d.%1d%%/s", (int)q, (int)r);
                        snprintf(bv, sizeof bv, "-%3d.%1d%%", (int)q, (int)r);
                        tt_kv(&t, m == 2 ? lbl : TR("ui.tt_mp_use", "Mental Consumption"), 30, a, bv);
                    } else {
                        snprintf(a, sizeof a, "%4d.%1d%%/s", (int)q, (int)r);
                        tt_kv(&t, lbl, 30, a, NULL);
                    }
                } else { /* 4: Mental Consumption, stored as a reduction: printed negated, red when it is an increase */
                    tt_num(&t, lbl, 30, "%+9d", -v, v < 0);
                }
            }
            /* after option 38: option 16's word is 0 on a weapon -> "High damage attack"; non-zero on
             * armour or an accessory -> "Avoidance of counter attacks" */
            if (it->cat == SF_ITEM_WEAPON ? st->attr[16] == 0 : st->attr[16] != 0) {
                tt_cat(t.a, it->cat == SF_ITEM_WEAPON ? TR("ui.tt_high_damage", "High damage attack")
                                                      : TR("ui.tt_no_counter", "Avoidance of counter attacks"));
                tt_cat(t.a, "\n");
                tt_cat(t.b, "\n");
            }
        }
        if (strlen(t.a) == la) t.a[la - 1] = 0;
        if (strlen(t.b) == lb) t.b[lb - 1] = 0;

        /* ---- the element rows of an identified weapon, armour or accessory ---- */
        if (st->identified && it->cat <= SF_ITEM_ACCESSORY) {
            static const struct { const char *key, *def; } EL_LBL[8] = {
                { "ui.tt_elem_fire",    "Fire" },
                { "ui.tt_elem_water",   "Water" },
                { "ui.tt_elem_earth",   "Earth" },
                { "ui.tt_elem_thunder", "Thunder" },
                { "ui.tt_elem_holy",    "Holy" },
                { "ui.tt_elem_dark",    "Dark" },
                { "ui.tt_elem_gel",     "Gel" },
                { "ui.tt_elem_metal",   "Metal" },
            };
            tt_cat(t.a, "\n");
            tt_cat(t.b, "\n");
            for (int row = 0; row < 2; row++) {
                for (int c = 0; c < 4; c++) {
                    int idx = row * 4 + c;
                    int32_t ev = (it->cat < SF_ITEM_ACCESSORY ? it->elem_base[idx] : 0) + st->elem[idx];
                    char lbl[48], cell[96];
                    tt_label(lbl, sizeof lbl, TR(EL_LBL[idx].key, EL_LBL[idx].def), 7);
                    snprintf(cell, sizeof cell, "%s%3d%s", lbl, (int)ev, c < 3 ? " " : "");
                    tt_cat(t.a, cell);
                    if (ev < 0) snprintf(cell, sizeof cell, "        %3d ", (int)ev);
                    else snprintf(cell, sizeof cell, "            ");
                    tt_cat(t.b, cell);
                }
                tt_cat(t.a, "\n");
                tt_cat(t.b, "\n");
            }
        }
    }
#undef TR

    /* ---- the box: 6 * the longest line + 8 by 12 * the lines + 8 ---- */
    int nlines = 0, maxw = 0;
    for (const char *p = t.a; *p;) {
        const char *e = strchr(p, '\n');
        char line[TT_BUF];
        size_t len = e ? (size_t)(e - p) : strlen(p);
        snprintf(line, sizeof line, "%.*s", (int)len, p);
        int w = text_px_width(line) / 6;
        if (w > maxw) maxw = w;
        nlines++;
        if (!e) break;
        p = e + 1;
    }
    int bw = 6 * maxw + 8, bh = 12 * nlines + 8;
    int ox = (s->w - 640) / 2, oy = s->h - 480;
    int bx = mx - ox - bw / 2, by = my - oy + 8;
    if (bx < 1) bx = 1;
    if (by < 1) by = 1;
    if (bx + bw >= 640) bx = 640 - bw;
    if (by + bh >= 480) by = 480 - bh;
    bx += ox;
    by += oy;
    g_tt_box[0] = bx; g_tt_box[1] = by; g_tt_box[2] = bw; g_tt_box[3] = bh;

    /* the white lines run from (x - 1, y - 1) to (x - 1 + w, y - 1 + h), so the right and bottom ones lie on the box's last
     * column and row, and the box's fill is drawn over them (checked against the original: 0.75 / 0.4 of the line) */
    blend_frame(s, bx - 1, by - 1, bw + 1, bh + 1, 0xFFFFFFFFu, 500);
    blend_rect_alpha(s, bx, by, bw, bh, 0xFF000000u, 600);
    uint32_t main_col = item_rarity_color(it->rarity);
    for (int pass = 0; pass < 2; pass++) {
        const char *txt = pass ? t.b : t.a;
        int i = 0;
        for (const char *p = txt; *p; i++) {
            const char *e = strchr(p, '\n');
            char line[TT_BUF];
            size_t len = e ? (size_t)(e - p) : strlen(p);
            snprintf(line, sizeof line, "%.*s", (int)len, p);
            if (line[0]) draw_text(s, bx + 4, by + 4 + 12 * i, line, pass ? 0xFFE00000u : main_col);
            if (!e) break;
            p = e + 1;
        }
    }
}

/* "Compare with the Equipped Item": beside the tooltip of a worn kind of item that is not worn, the item worn in its
 * slot, with every value of the two that differs: the worn one's value, then what the hovered one adds (green) or
 * takes away (red). Higher counts as better for every row. */
static void draw_compare_tip(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, const sf_item *it,
                             const sf_econ_state *st) {
    if (!OSF_X(compare_tip) || !it || !st || it->cat > SF_ITEM_ACCESSORY || it->key_slot >= 0 ||
        (st >= inv->eq_st && st < inv->eq_st + SF_PSTAT_NEQUIP))
        return;
    int slot = equip_slot_of(inv, it);
    if (it->cat == SF_ITEM_ACCESSORY) slot = SF_EQUIP_ACCESSORY; /* the first ring box, not the first empty one */
    if (slot < 0 || !inv->eq[slot]) return;
    const sf_item *e = inv->eq[slot];
    const sf_econ_state *es = &inv->eq_st[slot];
    static const struct { int base, opt; const char *key, *def; } ROW[] = {
        { 0, SF_OPT_ATTACK, "ui.tt_atk", "Attack" }, { 1, SF_OPT_HIT, "ui.tt_hit", "Hit Rate" },
        { 2, SF_OPT_DEFENSE, "ui.tt_def", "Defense" }, { 3, SF_OPT_EVASION, "ui.tt_eva", "Evasion Rate" },
        { 4, SF_OPT_M_ATTACK, "ui.tt_matk", "Magical Attack" }, { 5, SF_OPT_M_HIT, "ui.tt_mhit", "Magical Hit Rate" },
        { 6, SF_OPT_M_DEFENSE, "ui.tt_mdef", "Magical Defense" }, { 7, SF_OPT_M_EVASION, "ui.tt_meva", "Magical Evasion Rate" },
        { 8, SF_OPT_ATTACK_SPEED, "ui.tt_aspd", "Speed of Attack" }, { 9, SF_OPT_WALK_SPEED, "ui.tt_wspd", "Walking Speed" },
        { -1, SF_OPT_HP_MAX, "ui.tt_hp", "Maximum HP" }, { -1, SF_OPT_MP_MAX, "ui.tt_mp", "Maximum MP" },
        { -1, SF_OPT_STRENGTH, "ui.tt_str", "Strength" }, { -1, SF_OPT_SPELL_LEVEL, "ui.tt_mlv", "Magic Level" },
        { -1, SF_OPT_HP_REGEN, "ui.tt_hp_rec", "Life Recovery" }, { -1, SF_OPT_MP_REGEN, "ui.tt_mp_rec", "Mental Recovery" },
        { -1, SF_OPT_MP_COST, "ui.tt_mp_use", "Mental Consumption" }, { -1, SF_OPT_CAST_SPEED, "ui.tt_chant_spd", "Speed of Chant" },
    };
    static const struct { const char *key, *def; } EL[SF_ITEM_NELEM] = {
        { "ui.tt_elem_fire", "Fire" }, { "ui.tt_elem_water", "Water" }, { "ui.tt_elem_earth", "Earth" },
        { "ui.tt_elem_thunder", "Thunder" }, { "ui.tt_elem_holy", "Holy" }, { "ui.tt_elem_dark", "Dark" },
        { "ui.tt_elem_gel", "Gel" }, { "ui.tt_elem_metal", "Metal" },
    };
    enum { NR = (int)(sizeof ROW / sizeof ROW[0]), MAXL = NR + SF_ITEM_NELEM + 2 };
    char line[MAXL][96], diff[MAXL][16];
    int n = 0, sign[MAXL];
    snprintf(line[n], sizeof line[n], "%s", sf_tr(i18n, "ui.x_equipped", "Equipped:"));
    diff[n][0] = 0; sign[n++] = 0;
    snprintf(line[n], sizeof line[n], "[%s]", item_label(e, es));
    diff[n][0] = 0; sign[n++] = 0;
    for (int k = 0; k < NR + SF_ITEM_NELEM; k++) {
        int32_t a, b; /* the worn item's, the hovered one's */
        const char *lbl;
        if (k < NR) {
            int bi = ROW[k].base, o = ROW[k].opt;
            int wa = e->cat <= SF_ITEM_ARMOR && bi >= 0, wb = it->cat <= SF_ITEM_ARMOR && bi >= 0;
            a = (wa ? e->base[bi] : 0) + (es->identified ? es->attr[o] : 0);
            b = (wb ? it->base[bi] : 0) + (st->identified ? st->attr[o] : 0);
            lbl = sf_tr(i18n, ROW[k].key, ROW[k].def);
        } else {
            int el = k - NR;
            a = (e->cat < SF_ITEM_ACCESSORY ? e->elem_base[el] : 0) + (es->identified ? es->elem[el] : 0);
            b = (it->cat < SF_ITEM_ACCESSORY ? it->elem_base[el] : 0) + (st->identified ? st->elem[el] : 0);
            lbl = sf_tr(i18n, EL[el].key, EL[el].def);
        }
        if (a == b) continue;
        char lab[64];
        tt_label(lab, sizeof lab, lbl, 22);
        snprintf(line[n], sizeof line[n], "%s%6d", lab, (int)a);
        snprintf(diff[n], sizeof diff[n], " %+d", (int)(b - a));
        sign[n++] = b > a ? 1 : -1;
    }
    if (n == 2) {
        snprintf(line[n], sizeof line[n], "%s", sf_tr(i18n, "ui.x_same", "Same values"));
        diff[n][0] = 0; sign[n++] = 0;
    }
    int maxw = 0;
    for (int i = 0; i < n; i++) {
        int w = text_px_width(line[i]) + text_px_width(diff[i]);
        if (w > maxw) maxw = w;
    }
    int bw = maxw + 8, bh = 12 * n + 8;
    int bx = g_tt_box[0] - bw - 4, by = g_tt_box[1];
    if (bx < 1) bx = g_tt_box[0] + g_tt_box[2] + 4; /* no room on the left: on the right */
    if (bx + bw > s->w) bx = s->w - bw;
    if (by + bh > s->h) by = s->h - bh;
    if (by < 1) by = 1;
    blend_frame(s, bx - 1, by - 1, bw + 1, bh + 1, 0xFFFFFFFFu, 500);
    blend_rect_alpha(s, bx, by, bw, bh, 0xFF000000u, 600);
    for (int i = 0; i < n; i++) {
        uint32_t col = i == 1 ? item_rarity_color(e->rarity) : 0xFFC0C0C0u;
        draw_text(s, bx + 4, by + 4 + 12 * i, line[i], col);
        if (diff[i][0])
            draw_text(s, bx + 4 + text_px_width(line[i]), by + 4 + 12 * i, diff[i],
                      sign[i] > 0 ? 0xFF60E060u : 0xFFE06060u);
    }
}

/* The carry gauge of the item window (0x407170): the worn weight against the strength, 33 cells of
 * 4 px from (0x152, 0xef) in Status.njp 0x12 (left of 0x1b6), 0x13 (to 0x1c9) and 0x14 beyond; while it
 * moves, the cells between the shown count and the target fade by 1000 / distance each (0x15 for a
 * cell of a settled gauge whose target changed). */
static int item_gauge_target(const sf_inv *inv) {
    int32_t limit = inv->eff ? inv->eff[SF_PS_STRENGTH] : 0;
    int pct = limit < 1 ? 100 : (int)((int64_t)inv->weight * 100 / limit);
    int cells = pct * 0x21 / 100;
    return cells > 0x21 ? 0x21 : cells;
}

static void item_gauge_draw(sf_surface *s, const sf_inv *inv) {
    const sf_item_bank *b = inv->bank;
    if (!inv->eff || b->status.npatterns <= 0x15) return;
    int target = item_gauge_target(inv);
    if (g_win.wg_shown == -1) g_win.wg_shown = target;
    int shown = g_win.wg_shown, tint = 1000, x = 0x152;
    for (int i = 0; i < shown || i < target; i++, x += 4) {
        int pat = x < 0x1b6 ? 0x12 : (x > 0x1c9) + 0x13;
        if (target < shown && target < i) tint += -1000 / (shown - target);
        else if (shown < target && shown < i) tint += -1000 / (target - shown);
        if (!(g_win.wg_settled != 1 || target == shown || tint != 1000)) pat = 0x15;
        sf_draw_pattern_nokey(s, &b->status, pat, WIN_X - 320 + x, 0xef, -1, tint, NULL);
    }
}

/* What 0x407170 moves each time it draws, once per tick while the item window is open: the glow
 * toward 10 while an item is carried over (336..391, 140..211) and back to 0 otherwise, the
 * gauge one cell toward its target. */
void inv_window_tick(const sf_inv *inv) {
    if (!inv->open || !has_window(inv)) return;
    int over = inv->held && g_win.mx >= WIN_X + 16 && g_win.mx <= WIN_X + 71 && g_win.my >= 140 && g_win.my <= 211;
    if (over) {
        if (g_win.hl_fade < 10) g_win.hl_fade++;
    } else if (g_win.hl_fade > 0) {
        g_win.hl_fade--;
    }
    if (!inv->eff) return;
    int target = item_gauge_target(inv);
    if (g_win.wg_shown == -1) g_win.wg_shown = target;
    g_win.wg_settled = g_win.wg_shown == target;
    if (target < g_win.wg_shown) g_win.wg_shown--;
    else if (g_win.wg_shown < target) g_win.wg_shown++;
}

/* OpenSF "Stack Potions and Food": how many are on the cell, in the belt counts' gold. */
static void stack_count_draw(sf_surface *s, const sf_econ_state *st, int x, int y) {
    if (st->extra <= 0) return;
    char t[12];
    snprintf(t, sizeof t, "%d", (int)st->extra + 1);
    draw_shadow_text(s, x, y, t, 0xFFE0C080u);
}

static void draw_window(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n,
                        int mx, int my) {
    const sf_item_bank *b = inv->bank;
    hud_pattern_nokey(s, &b->status, 2, WIN_X, 0);
    hud_pattern_nokey(s, &b->status, 3, WIN_X, 0);
    hud_pattern_nokey(s, &b->status, inv->ps && !inv->ps->stats[SF_PS_SEX] ? 1 : 0, WIN_X + 195, 42);
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != 0) continue;
        int x = WIN_X + GRID_X + c->gx * CELL, y = GRID_Y + c->gy * CELL;
        osf_tint_cell(s, inv, inv->bag[i], &inv->bag_st[i], x, y, item_w(inv->bag[i]) * CELL, item_h(inv->bag[i]) * CELL);
        draw_icon_ex(s, b, inv->bag[i], &inv->bag_st[i], x, y,
                     item_w(inv->bag[i]) * CELL, item_h(inv->bag[i]) * CELL, 1000, inv->tick);
        stack_count_draw(s, &inv->bag_st[i], x + 3, y + 2);
    }
    int two_hands = player_two_handed(inv);
    for (int i = 0; i < NEQ_BOX; i++) {
        const sf_item *it = inv->eq[EQ_BOX[i].slot];
        if (!it) continue;
        int alpha = (EQ_BOX[i].slot == SF_EQUIP_SHIELD && two_hands) ? 300 : 1000;
        draw_icon_ex(s, b, it, &inv->eq_st[EQ_BOX[i].slot],
                     WIN_X + EQ_BOX[i].x, EQ_BOX[i].y, EQ_BOX[i].w, EQ_BOX[i].h,
                     alpha, inv->tick);
    }
    if (g_win.hl_fade > 0 && b->status.npatterns > 4) /* 0x407170: the drop zone's glow, Status.njp 4 at 100 per step */
        sf_draw_pattern_nokey(s, &b->status, 4, WIN_X - 320, 0, -1, g_win.hl_fade * 100, NULL);
    item_gauge_draw(s, inv);
    /* Alternate weapon/shield set I / II buttons (Status.njp 95..100, 21x7). */
    if (b->status.npatterns > 100) {
        int wi = (inv->alt_set == 0 ? 95 : 98) + (inv->alt_lock[0] ? 2 : 0);
        int wii = (inv->alt_set == 1 ? 96 : 99) + (inv->alt_lock[1] ? 1 : 0);
        int si = (inv->alt_set == 0 ? 95 : 98) + (inv->alt_lock[2] ? 2 : 0);
        int sii = (inv->alt_set == 1 ? 96 : 99) + (inv->alt_lock[3] ? 1 : 0);
        hud_pattern_nokey(s, &b->status, wi, WIN_X + 170, 145);
        hud_pattern_nokey(s, &b->status, wii, WIN_X + 193, 145);
        hud_pattern_nokey(s, &b->status, si, WIN_X + 170, 257);
        hud_pattern_nokey(s, &b->status, sii, WIN_X + 193, 257);
    }
    draw_shadow_text(s, WIN_X + 22, 30, sf_tr(i18n, "ui.total_gold", "Total Gold"), 0xFFE0C080u);
    /* The numbers are the engine's (0x408a80 -> 0x405590): right edges at WIN_X + 151, a digit every
     * 8 px, y 28 / 80 / 116 / 224 (the glyph's top is 2 below). */
    {
        /* the window's total is the piles lying in the backpack: a pile in the hand is not counted (confirmed against the
         * original's trade window); what a purchase may spend (inv_gold_total) does count it */
        int32_t shown = inv->gold;
        if (inv->held && !inv->held_shop && inv->held->cat == SF_ITEM_MISC && inv->held->id == 0) shown -= inv->held_st.amount;
        draw_num8(s, WIN_X + 151, 28, shown, 0);
    }
    if (inv->ps && inv->eff) { /* the LANDMINE box: icon, power, and stock / max */
        if (inv->ps->mines > 0 && b->status.npatterns > 67)
            sf_draw_pattern(s, &b->status, 67, WIN_X - 320, 0, -1);
        int32_t mpow = sf_pstat_mine_power(inv->eff, b->has_tbd ? &b->tbd : NULL);
        int32_t mpow_base = mpow;
        if (b->has_tbd) {
            const sf_tbd_table *mt = sf_tbd_find(&b->tbd, 23);
            int lv = inv->eff[SF_PS_LEVEL];
            if (mt && lv >= 1 && lv <= mt->rows) mpow_base = sf_tbd_get_int(mt, lv - 1, 0, 0);
        }
        draw_num8(s, WIN_X + 151, 80, mpow, mpow > mpow_base ? 2 : mpow < mpow_base ? 1 : 0);
        int32_t cur_m = inv->ps->mines, max_m = inv->eff[SF_PS_MINE_MAX];
        /* 0x408a80: both numbers take the palette of the effective maximum against the saved base stat 78 */
        int mpal = max_m < inv->ps->stats[SF_PS_MINE_MAX] ? 1 : max_m > inv->ps->stats[SF_PS_MINE_MAX] ? 2 : 0;
        draw_num8(s, WIN_X + 126, 116, cur_m, mpal);
        draw_text(s, WIN_X + 126, 118, "/", 0xFF000000u);
        draw_text(s, WIN_X + 125, 117, "/", 0xFFE0E0E0u);
        draw_num8(s, WIN_X + 151, 116, max_m, mpal);
    }
    if (inv->eff)
        draw_num8(s, WIN_X + 151, 224, inv->weight, inv->eff[SF_PS_STRENGTH] < inv->weight ? 1 : 0);
    /* to the SPECIAL ITEM window; lit under the cursor, never while trading (0x404760 draws 0x74 then) */
    hud_pattern(s, &b->status,
                !inv->shop && pt_in(mx, my, WIN_X + SPEC_BTN_X + spec_btn_dx(), SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H) ? 117 : 116,
                WIN_X + 41 + spec_btn_dx(), 393);
    sort_btn_draw(s, i18n, 1, mx, my);
}

static void draw_inv_ui(sf_surface *s, const sf_inv *inv, const sf_ui_layout *ui,
                        const sf_i18n *i18n, int mx, int my) {
    const char *btn_lbl = sf_tr(i18n, "ui.inv_btn", "[INV]");
    int bw = text_px_width(btn_lbl) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "inv_button", s->w, s->h, bw, 14);
    if (btn.w < bw) btn.w = bw;

    if (inv->open && has_window(inv)) draw_window(s, inv, i18n, mx, my);

    if (!g_game_ui) {
        uint32_t btn_bg = inv->open ? 0xFF3A4458u : 0xFF1C2028u;
        fill_rect(s, btn.x, btn.y, btn.w, btn.h, btn_bg);
        stroke_rect(s, btn.x, btn.y, btn.w, btn.h, 0xFF8894A8u);
        draw_text(s, btn.x + 4, btn.y + 2, btn_lbl, 0xFFE8EEF8u);
    }

    if (!inv->open || has_window(inv)) return; /* else: the plain list */

    sf_ui_rect pan = inv_panel(ui);
    fill_rect(s, pan.x, pan.y, pan.w, pan.h, 0xEC161A22u);
    stroke_rect(s, pan.x, pan.y, pan.w, pan.h, 0xFF8894A8u);

    draw_text(s, pan.x + 8, pan.y + 5, sf_tr(i18n, "ui.inventory", "INVENTORY"), 0xFFF0D880u);
    char hdr[64];
    snprintf(hdr, sizeof hdr, "%s:%d %s:%d %s:%d",
             sf_tr(i18n, "ui.gold", "G"), (int)inv->gold,
             sf_tr(i18n, "ui.atk", "ATK"), (int)inv->atk,
             sf_tr(i18n, "ui.def", "DEF"), (int)inv->def);
    draw_text(s, pan.x + pan.w - text_px_width(hdr) - 8, pan.y + 5, hdr, 0xFF98E0A0u);

    int slots[9];
    int neq = inv_eq_rows(inv, slots);
    for (int r = 0; r < neq; r++) {
        int i = slots[r], ry = pan.y + 21 + r * 13;
        const sf_item *it = inv->eq[i];
        const char *lbl = i == SF_EQUIP_WEAPON ? sf_tr(i18n, "ui.weapon", "WEAPON")
                        : i == SF_EQUIP_SHIELD ? sf_tr(i18n, "ui.shield", "SHIELD")
                        : i == SF_EQUIP_BODY ? sf_tr(i18n, "ui.armor", "ARMOR")
                        : i == SF_EQUIP_HEAD ? sf_tr(i18n, "ui.helmet", "HELMET")
                        : i == SF_EQUIP_FEET ? sf_tr(i18n, "ui.boots", "BOOTS")
                        : sf_tr(i18n, "ui.accessory", "CHARM");
        int hov = it && !inv->shop && pt_in(mx, my, pan.x + 6, ry, pan.w - 12, 12);
        fill_rect(s, pan.x + 6, ry, pan.w - 12, 11, hov ? 0xFF344058u : 0xFF202632u);
        draw_text(s, pan.x + 10, ry, lbl, 0xFF90A0B8u);
        char row[26];
        snprintf(row, sizeof row, "%.24s", item_label(it, &inv->eq_st[i]));
        draw_text(s, pan.x + 64, ry, row, item_cat_color(it));
        if (it && it->durability > 0) { /* wear, red when nearly gone */
            char du[16];
            int cur = inv->eq_st[i].durability, max = it->durability;
            snprintf(du, sizeof du, "%d%%", cur * 100 / max);
            draw_text(s, pan.x + pan.w - text_px_width(du) - 10, ry, du,
                      cur * 4 < max ? 0xFFE06060u : 0xFF90A0B8u);
        }
    }

    int bag_y, row_h, rows;
    inv_panel_geom(inv, &pan, &bag_y, &row_h, &rows);
    fill_rect(s, pan.x + 6, bag_y - 3, pan.w - 12, 1, 0xFF485266u);
    for (int r = 0; r < rows; r++) {
        int i = inv->scroll + r, ry = bag_y + r * row_h;
        int hov = i < inv->bag_count && pt_in(mx, my, pan.x + 6, ry, pan.w - 12, row_h - 1);
        fill_rect(s, pan.x + 6, ry, pan.w - 12, row_h - 1,
                  hov ? 0xFF344058u : 0xFF1A1F28u);
        if (i >= inv->bag_count) continue;
        const sf_item *it = inv->bag[i];
        if (inv->bag_at[i].list == 1) /* on the belt: hollow marker */
            stroke_rect(s, pan.x + 9, ry + 3, 5, 6, item_cat_color(it));
        else
            fill_rect(s, pan.x + 9, ry + 3, 5, 6, item_cat_color(it));
        char nm[24];
        snprintf(nm, sizeof nm, "%.21s", item_label(it, &inv->bag_st[i]));
        draw_text(s, pan.x + 18, ry, nm,
                  inv->bag_st[i].identified ? 0xFFE8EEF6u : 0xFFB8A0E0u);
        char st[24];
        if (inv->shop) { /* trading: what the shop pays */
            int32_t sp = item_sell_price(it, &inv->bag_st[i], inv->price_w);
            if (sp > 0) snprintf(st, sizeof st, "%d", (int)sp);
            else st[0] = 0;
        } else if (!inv->bag_st[i].identified) {
            snprintf(st, sizeof st, "?");
        } else {
            format_item_stat(it, st, sizeof st, i18n);
        }
        if (st[0])
            draw_text(s, pan.x + pan.w - text_px_width(st) - 10, ry, st, 0xFF98D8FFu);
    }
}

/* Returns an unpaid item lifted from a shop back to its shelf. */
void shop_return_held(sf_inv *inv) {
    if (!inv || !inv->held || !inv->held_shop) return;
    sf_shop *sh = inv->held_shop;
    int x, y;
    if (shop_fit(sh, shop_iw(inv->held), shop_ih(inv->held), &x, &y))
        shop_put(sh, inv->held, &inv->held_st, x, y);
    inv->held = NULL;
    inv->held_shop = NULL;
}

/* Charges gold for inv->held if it came from a shop shelf. Returns 1 if free or paid. */
static int shop_pay_held(sf_inv *inv, int32_t *gold) {
    if (!inv->held_shop) return 1;
    int32_t price = item_buy_price(inv->held, &inv->held_st, inv->price_w);
    if (!inv_spend_gold(inv, gold, price)) return 0;
    inv->held_shop = NULL;
    return 1;
}

static int equip_slot_accepts(const sf_inv *inv, int slot, const sf_item *it,
                              const sf_econ_state *st) {
    if (!it || !st || !st->identified || it->req_level > inv->level) return 0;
    if (slot == SF_EQUIP_WEAPON) return it->cat == SF_ITEM_WEAPON;
    if (slot == SF_EQUIP_HEAD)   return it->cat == SF_ITEM_ARMOR && it->subtype == 0;
    if (slot == SF_EQUIP_BODY)   return it->cat == SF_ITEM_ARMOR && it->subtype == 1;
    if (slot == SF_EQUIP_SHIELD) return it->cat == SF_ITEM_ARMOR && it->subtype == 2 && !player_two_handed(inv);
    if (slot == SF_EQUIP_FEET)   return it->cat == SF_ITEM_ARMOR && it->subtype == 3;
    if (slot >= SF_EQUIP_ACCESSORY && slot < SF_EQUIP_ACCESSORY + 4)
        return it->cat == SF_ITEM_ACCESSORY && item_w(it) == 1;
    return 0;
}

static void record_dbl(sf_inv *inv, uint64_t now_ms, int mx, int my, int src, int a, int b) {
    inv->dbl_ms = now_ms;
    inv->dbl_x = mx;
    inv->dbl_y = my;
    inv->dbl_src = src;
    inv->dbl_a = a;
    inv->dbl_b = b;
}

static int is_dbl_click(const sf_inv *inv, uint64_t now_ms, int mx, int my, int src) {
    if (!g_opt.dbl_click) return 0; /* OpenSF's "Double Click on Items" */
    if (!inv->dbl_ms || inv->dbl_src != src) return 0;
    int dx = mx - inv->dbl_x, dy = my - inv->dbl_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return now_ms - inv->dbl_ms <= 350 && dx <= 6 && dy <= 6;
}

/* Uses consumable item (it, st) if applicable. Returns 1 if spent. As in the engine
 * (0x44a240) the item restores what its table row says (HP, MP, flat and as a percentage
 * of the maximum, plus the worn medicine-effect bonus; the companion's HP), is spent only
 * when a gauge moved, and otherwise falls through to an attribute medicine's shift. All
 * of them play sound 0x10. */
static int use_consumable(sf_inv *inv, sf_audio *au, int *php, int pmax_hp,
                          const sf_item *it, const sf_econ_state *st) {
    (void)st;
    if (!it || it->cat != SF_ITEM_CONSUMABLE) return 0;
    sf_game *g = inv->game;
    sf_drug_state ds;
    memset(&ds, 0, sizeof ds);
    ds.hp = *php;
    ds.hp_max = pmax_hp;
    if (g) {
        sf_pstat_drug_pct(g->eq, &ds.hp_med, &ds.mp_med);
        ds.mp = g->eff[SF_PS_MP];
        ds.mp_max = g->eff[SF_PS_MP_MAX];
        if (g->partner.active) {
            ds.comp_hp = g->partner.hp;
            ds.comp_max = g->partner.st.hp_max;
        }
    } else {
        ds.mp = ds.mp_max = 0; /* nothing to fill */
    }
    if (sf_drug_apply(it->drug, &ds)) {
        *php = ds.hp;
        if (g) {
            g->eff[SF_PS_MP] = ds.mp;
            if (g->partner.active) g->partner.hp = ds.comp_hp;
            if (g->php == php) g->eff[SF_PS_HP] = ds.hp;
        }
        audio_play_sfx(au, 0x10, 0.7f);
        return 1;
    }
    if (it->align_pole != -1 && inv->ps) {
        if (sf_pstat_align_shift(inv->ps->stats, it->align_pole, it->align_step)) {
            audio_play_sfx(au, 0x10, 0.7f);
            return 1;
        }
    }
    return 0;
}

/* A click on bag row i: sells it while trading, else wears or drinks it.
 * Returns 2 when it was sold. */
int inv_use(sf_inv *inv, sf_audio *au, int *php, int pmax_hp, int i) {
    if (i < 0 || i >= inv->bag_count) return 1;
    const sf_item *it = inv->bag[i];
    if (inv->shop) {
        int32_t sp = item_sell_price(it, &inv->bag_st[i], inv->price_w);
        if (sp <= 0) return 1;
        sf_econ_state st = inv->bag_st[i];
        sf_cell at = inv->bag_at[i];
        inv_remove(inv, i);
        if (!inv_add_gold(inv, NULL, sp)) { inv_put(inv, it, &st, at); return 1; }
        audio_play_sfx(au, 0x55, 0.7f);
        return 2;
    }
    if (it->cat <= SF_ITEM_ACCESSORY) {
        if (inv_equip(inv, i)) audio_play_sfx(au, item_move_sfx(it, 3), 0.7f);
    } else if (use_consumable(inv, au, php, pmax_hp, it, &inv->bag_st[i])) {
        inv_spend(inv, i);
    }
    return 1;
}

/* Places inv->held at cell (gx, gy) of `list`, or swaps if it hits a single item
 * (merging gold piles up to 10000). Returns 1 if handled, 0 if blocked. */
static int list_place_or_swap(sf_inv *inv, sf_audio *au, int32_t *gold,
                              int list, int gx, int gy) {
    if (!inv->held) return 0;
    const sf_item *h = inv->held;
    int gw, gh;
    grid_dims(list, &gw, &gh);
    int w = item_w(h), h_cells = item_h(h);

    /* Landmine into backpack adds to the player's mine stock if below cap. */
    if (list == 0 && h->cat == SF_ITEM_MISC && h->id == 1 && inv->ps && inv->eff) {
        if (inv->ps->mines >= inv->eff[SF_PS_MINE_MAX]) return 0;
        if (!shop_pay_held(inv, gold)) return 0;
        inv->ps->mines++;
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        return 1;
    }
    /* Special items clicked onto backpack land in their dedicated special list. */
    if (list == 0 && h->key_slot >= 0 && h->key_slot < NSPEC) {
        int sl = SPEC_LIST0 + h->key_slot;
        if (list_item_at(inv, sl, h->key_x, h->key_y) >= 0) return 0;
        if (!shop_pay_held(inv, gold)) return 0;
        inv_put(inv, h, &inv->held_st, (sf_cell){ sl, h->key_x, h->key_y, 0 });
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        return 1;
    }
    if (list == 1 && h->cat != SF_ITEM_CONSUMABLE) return 0;
    if (list == PET_LIST && !pet_takes(h)) return 0;
    if (gx < 0 || gy < 0 || gx + w > gw || gy + h_cells > gh) return 0;

    int first = -1, hits = 0;
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != list) continue;
        int iw = item_w(inv->bag[i]), ih = item_h(inv->bag[i]);
        if (gx < c->gx + iw && gx + w > c->gx && gy < c->gy + ih && gy + h_cells > c->gy) {
            hits++;
            if (first < 0) first = i;
        }
    }
    if (hits >= 2) return 0;

    if (!shop_pay_held(inv, gold)) return 0;
    if (hits == 0) {
        inv_put(inv, h, &inv->held_st, (sf_cell){ list, gx, gy, list == PET_LIST && inv->held_keep });
        inv->held_keep = 0;
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        inv->held = NULL;
        inv->gold = inv_gold_total(inv);
        if (gold) *gold = inv->gold;
        return 1;
    }
    /* Single overlap: merge gold piles or swap onto cursor. */
    if (h->cat == SF_ITEM_MISC && h->id == 0 &&
        inv->bag[first]->cat == SF_ITEM_MISC && inv->bag[first]->id == 0) {
        int32_t room = SF_ECON_GOLD_PILE - inv->bag_st[first].amount;
        if (inv->held_st.amount <= room) {
            inv->bag_st[first].amount += inv->held_st.amount;
            inv->held = NULL;
        } else {
            inv->bag_st[first].amount = SF_ECON_GOLD_PILE;
            inv->held_st.amount -= room;
        }
        audio_play_sfx(au, 0x55, 0.7f);
        inv->gold = inv_gold_total(inv);
        if (gold) *gold = inv->gold;
        return 1;
    }
    if (inv_stack_pour(inv, first, h, &inv->held_st)) { /* OpenSF: onto a stack; what does not fit stays in the hand */
        audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
        if (inv->held_st.extra < 0) inv->held = NULL;
        return 1;
    }
    const sf_item *old = inv->bag[first];
    sf_econ_state old_st = inv->bag_st[first];
    sf_econ_state h_st = inv->held_st;
    int old_keep = inv->bag_at[first].keep;
    inv_remove(inv, first);
    inv_put(inv, h, &h_st, (sf_cell){ list, gx, gy, list == PET_LIST && inv->held_keep });
    inv->held_keep = old_keep;
    inv->held = old;
    inv->held_st = old_st;
    inv->held_shop = NULL;
    audio_play_sfx(au, item_move_sfx(h, 0), 0.7f); /* the clip of the item put down (0x447970) */
    inv->gold = inv_gold_total(inv);
    if (gold) *gold = inv->gold;
    return 1;
}

static int list_click_cell(sf_inv *inv, sf_audio *au, int32_t *gold,
                           int list, int gx0, int gy0, int mx, int my,
                           int src_tag, uint64_t now_ms) {
    if (!inv->held) {
        int gx = (mx - gx0) / CELL, gy = (my - gy0) / CELL;
        int gw, gh;
        grid_dims(list, &gw, &gh);
        if (gx < 0 || gy < 0 || gx >= gw || gy >= gh) return 0;
        int idx = list_item_at(inv, list, gx, gy);
        if (idx < 0) return 0;
        inv->held = inv->bag[idx];
        inv->held_st = inv->bag_st[idx];
        inv->held_shop = NULL;
        inv->held_keep = inv->bag_at[idx].keep;
        record_dbl(inv, now_ms, mx, my, src_tag, inv->bag_at[idx].gx, inv->bag_at[idx].gy);
        if (inv->held_st.extra > 0 && (SDL_GetModState() & SDL_KMOD_SHIFT)) { /* OpenSF: one off the stack */
            inv->held_st.extra = 0;
            inv->bag_st[idx].extra--;
        } else {
            inv_remove(inv, idx);
        }
        audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
        return 1;
    }
    int w = item_w(inv->held), h = item_h(inv->held);
    int gw, gh;
    grid_dims(list, &gw, &gh);
    int hx = mx - (w - 1) * (CELL / 2) - gx0;
    int hy = my - (h - 1) * (CELL / 2) - gy0;
    /* 0x446320, 0x447970, 0x447ca0: the cell of the held box's top-left, truncated; a box that
     * does not lie wholly inside the grid does nothing (it is not pushed back in). */
    int gx = hx / CELL;
    int gy = hy / CELL;
    if (gx < 0 || gy < 0 || gx + w > gw || gy + h > gh) return 1;
    return list_place_or_swap(inv, au, gold, list, gx, gy);
}

/* Drops/places a single item held from double-click back into its source if action refused. */
static void dbl_restore_cell(sf_inv *inv, int list, int gx, int gy) {
    if (!inv->held) return;
    inv_load_put(inv, inv->held, &inv->held_st, (sf_cell){ list, gx, gy, list == PET_LIST && inv->held_keep });
    inv->held = NULL;
    inv->held_shop = NULL;
}

/* The held item was used by a double click: the rest of a stack goes back to its cell. */
static void dbl_spent(sf_inv *inv, int list) {
    if (--inv->held_st.extra >= 0) dbl_restore_cell(inv, list, inv->dbl_a, inv->dbl_b);
    else inv->held = NULL;
}

/* A weapon or shield slot whose lock for the set in use is on: the item window
 * puts nothing into it and takes nothing out (0x446320, the flags at 0x48d7c0 /
 * 0x48d7c8 indexed by the set). Only a save can switch the flags on. */
int slot_locked(const sf_inv *inv, int slot) {
    if (slot == SF_EQUIP_WEAPON) return inv->alt_lock[inv->alt_set ? 1 : 0] != 0;
    if (slot == SF_EQUIP_SHIELD) return inv->alt_lock[inv->alt_set ? 3 : 2] != 0;
    return 0;
}

int inv_swap_weapon_set(sf_inv *inv, sf_audio *au, int target_set) {
    if (!inv) return 0;
    int next = target_set < 0 ? (inv->alt_set ^ 1) : (target_set ? 1 : 0);
    if (next == inv->alt_set) return 0;
    if (!inv->alt_lock[0] && !inv->alt_lock[1]) {
        const sf_item *tw = inv->eq[SF_EQUIP_WEAPON];
        sf_econ_state tws = inv->eq_st[SF_EQUIP_WEAPON];
        inv->eq[SF_EQUIP_WEAPON] = inv->eq[SF_EQUIP_ALT_WEAPON];
        inv->eq_st[SF_EQUIP_WEAPON] = inv->eq_st[SF_EQUIP_ALT_WEAPON];
        inv->eq[SF_EQUIP_ALT_WEAPON] = tw;
        inv->eq_st[SF_EQUIP_ALT_WEAPON] = tws;
    }
    if (!inv->alt_lock[2] && !inv->alt_lock[3]) {
        const sf_item *ts = inv->eq[SF_EQUIP_SHIELD];
        sf_econ_state tss = inv->eq_st[SF_EQUIP_SHIELD];
        inv->eq[SF_EQUIP_SHIELD] = inv->eq[SF_EQUIP_ALT_SHIELD];
        inv->eq_st[SF_EQUIP_SHIELD] = inv->eq_st[SF_EQUIP_ALT_SHIELD];
        inv->eq[SF_EQUIP_ALT_SHIELD] = ts;
        inv->eq_st[SF_EQUIP_ALT_SHIELD] = tss;
    }
    inv->alt_set = next;
    if (au) audio_play_sfx(au, 0x3a, 0.7f);
    return 1;
}

static int handle_alt_set_click(sf_inv *inv, sf_audio *au, int mx, int my, int button) {
    static const struct { int x, y, set, is_shield, lock_idx; } BTNS[4] = {
        { 170, 145, 0, 0, 0 },
        { 193, 145, 1, 0, 1 },
        { 170, 257, 0, 1, 2 },
        { 193, 257, 1, 1, 3 },
    };
    for (int i = 0; i < 4; i++) {
        if (!pt_in(mx, my, WIN_X + BTNS[i].x, BTNS[i].y, 21, 7)) continue;
        if (button == SDL_BUTTON_LEFT) {
            inv_swap_weapon_set(inv, au, BTNS[i].set);
        } else if (button == SDL_BUTTON_RIGHT && inv->alt_set == BTNS[i].set) {
            int base = BTNS[i].is_shield ? 2 : 0;
            int main_slot = BTNS[i].is_shield ? SF_EQUIP_SHIELD : SF_EQUIP_WEAPON;
            int alt_slot = BTNS[i].is_shield ? SF_EQUIP_ALT_SHIELD : SF_EQUIP_ALT_WEAPON;
            if (!inv->alt_lock[base] && !inv->alt_lock[base + 1]) {
                if (!inv->eq[main_slot]) {
                    inv->alt_lock[BTNS[i].lock_idx] = 1;
                    if (inv->eq[alt_slot]) {
                        inv->eq[main_slot] = inv->eq[alt_slot];
                        inv->eq_st[main_slot] = inv->eq_st[alt_slot];
                        inv->eq[alt_slot] = NULL;
                    }
                }
            } else if (inv->alt_lock[BTNS[i].lock_idx]) {
                inv->alt_lock[BTNS[i].lock_idx] = 0;
                if (inv->eq[main_slot]) {
                    inv->eq[alt_slot] = inv->eq[main_slot];
                    inv->eq_st[alt_slot] = inv->eq_st[main_slot];
                    inv->eq[main_slot] = NULL;
                }
            }
        }
        return 1;
    }
    return 0;
}

static int handle_inv_click(sf_inv *inv, const sf_ui_layout *ui, const sf_i18n *i18n,
                            sf_audio *au, int32_t *gold, int *php, int pmax_hp,
                            int mx, int my, int button, uint64_t now_ms) {
    int bw = text_px_width(sf_tr(i18n, "ui.inv_btn", "[INV]")) + 8;
    sf_ui_rect btn = sf_ui_resolve(ui, "inv_button", SCREEN_W, SCREEN_H, bw, 14);
    if (btn.w < bw) btn.w = bw;
    if (!g_game_ui && button == SDL_BUTTON_LEFT && pt_in(mx, my, btn.x, btn.y, btn.w, btn.h)) {
        inv->open ^= 1;
        return 1;
    }
    if (inv->open && has_window(inv)) {
        if (!pt_in(mx, my, WIN_X, 0, WIN_W, WIN_H)) return 0;
        if (button == SDL_BUTTON_LEFT && !inv->shop && !inv->held &&
            pt_in(mx, my, WIN_X + SPEC_BTN_X + spec_btn_dx(), SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H)) {
            inv->open = 0;
            inv->special_open = 1;
            audio_play_sfx(au, 0x3a, 0.7f);
            return 1;
        }
        if (button == SDL_BUTTON_LEFT && !inv->held && sort_btn_hit(1, mx, my)) { /* OpenSF "Sort Button" */
            if (inv_sort_list(inv, 0)) audio_play_sfx(au, 0x3a, 0.7f);
            return 1;
        }
        /* Landmine box: WIN_X + 16..61, y 88..133 */
        if (button == SDL_BUTTON_LEFT && pt_in(mx, my, WIN_X + 16, 88, 46, 46)) {
            if (!inv->held && inv->ps && inv->ps->mines > 0 && inv->bank && inv->bank->has_ibn) {
                const sf_item *mine = sf_ibn_find(&inv->bank->ibn, SF_ITEM_MISC, 1);
                if (mine) {
                    state_plain(mine, &inv->held_st);
                    inv->held = mine;
                    inv->held_shop = NULL;
                    inv->ps->mines--;
                    audio_play_sfx(au, item_move_sfx(mine, 0), 0.7f);
                }
            } else if (inv->held && inv->held->cat == SF_ITEM_MISC && inv->held->id == 1 &&
                       inv->ps && inv->eff && inv->ps->mines < inv->eff[SF_PS_MINE_MAX] &&
                       shop_pay_held(inv, gold)) {
                audio_play_sfx(au, item_move_sfx(inv->held, 1), 0.7f);
                inv->ps->mines++;
                inv->held = NULL;
            }
            return 1;
        }
        /* Transfer box: WIN_X + 16..71, y 140..211 -> moves held to WH_LIST (or special list) */
        if (button == SDL_BUTTON_LEFT && inv->held && pt_in(mx, my, WIN_X + 16, 140, 56, 72)) {
            const sf_item *h = inv->held;
            if (h->key_slot >= 0 && h->key_slot < NSPEC) {
                int sl = SPEC_LIST0 + h->key_slot;
                if (list_item_at(inv, sl, h->key_x, h->key_y) < 0 && shop_pay_held(inv, gold)) {
                    inv_put(inv, h, &inv->held_st, (sf_cell){ sl, h->key_x, h->key_y, 0 });
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                }
            } else if (h->cat == SF_ITEM_MISC && h->id == 0) {
                if (shop_pay_held(inv, gold)) {
                    int32_t left = inv->held_st.amount;
                    for (int i = 0; i < inv->bag_count && left > 0; i++) {
                        if (inv->bag_at[i].list == WH_LIST &&
                            inv->bag[i]->cat == SF_ITEM_MISC && inv->bag[i]->id == 0 &&
                            inv->bag_st[i].amount < SF_ECON_GOLD_PILE) {
                            int32_t add = SF_ECON_GOLD_PILE - inv->bag_st[i].amount;
                            if (left < add) add = left;
                            inv->bag_st[i].amount += add;
                            left -= add;
                        }
                    }
                    int gx, gy;
                    while (left > 0 && grid_find(inv, WH_LIST, 1, 1, &gx, &gy)) {
                        sf_econ_state gst = inv->held_st;
                        gst.amount = left > SF_ECON_GOLD_PILE ? SF_ECON_GOLD_PILE : left;
                        inv_put(inv, h, &gst, (sf_cell){ WH_LIST, gx, gy, 0 });
                        left -= gst.amount;
                    }
                    audio_play_sfx(au, 0x55, 0.7f);
                    if (left <= 0) inv->held = NULL;
                    else inv->held_st.amount = left;
                }
            } else {
                int gx, gy;
                if (!inv->held_shop && inv_stack(inv, WH_LIST, h, &inv->held_st)) {
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                } else if (grid_find(inv, WH_LIST, item_w(h), item_h(h), &gx, &gy) &&
                    shop_pay_held(inv, gold)) {
                    inv_put(inv, h, &inv->held_st, (sf_cell){ WH_LIST, gx, gy, 0 });
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                }
            }
            return 1;
        }
        /* Alternate weapon/shield set I / II buttons */
        if (handle_alt_set_click(inv, au, mx, my, button)) return 1;
        /* Equipment boxes 0..8 */
        for (int i = 0; i < NEQ_BOX; i++) {
            if (!pt_in(mx, my, WIN_X + EQ_BOX[i].x, EQ_BOX[i].y, EQ_BOX[i].w, EQ_BOX[i].h))
                continue;
            int slot = EQ_BOX[i].slot;
            if (slot_locked(inv, slot)) return 1;
            if (button != SDL_BUTTON_LEFT) return 1; /* 0x44a6f0: a right click on a worn item does nothing */
            if (!inv->held) {
                if (!inv->eq[slot]) return 1;
                inv->held = inv->eq[slot];
                inv->held_st = inv->eq_st[slot];
                inv->held_shop = NULL;
                inv->eq[slot] = NULL;
                record_dbl(inv, now_ms, mx, my, DBL_EQUIP, slot, 0);
                audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
                return 1;
            }
            if (is_dbl_click(inv, now_ms, mx, my, DBL_EQUIP) && inv->dbl_a == slot && !inv->held_shop) {
                inv->dbl_ms = 0;
                const sf_item *h = inv->held;
                if (inv_add(inv, h, &inv->held_st)) {
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                } else {
                    inv->eq[slot] = h;
                    inv->eq_st[slot] = inv->held_st;
                    inv->held = NULL;
                }
                return 1;
            }
            if (!equip_slot_accepts(inv, slot, inv->held, &inv->held_st)) return 1;
            if (!shop_pay_held(inv, gold)) return 1;
            const sf_item *old = inv->eq[slot];
            sf_econ_state old_st = inv->eq_st[slot];
            inv->eq[slot] = inv->held;
            inv->eq_st[slot] = inv->held_st;
            audio_play_sfx(au, item_move_sfx(inv->held, 3), 0.7f);
            if (old) {
                inv->held = old;
                inv->held_st = old_st;
                inv->held_shop = NULL;
            } else {
                inv->held = NULL;
            }
            return 1;
        }
        /* Backpack 9x4 grid */
        if (mx >= WIN_X + GRID_X && my >= GRID_Y &&
            mx < WIN_X + GRID_X + PACK_W * CELL && my < GRID_Y + PACK_H * CELL) {
            int gx = (mx - WIN_X - GRID_X) / CELL, gy = (my - GRID_Y) / CELL;
            if (button == SDL_BUTTON_RIGHT && !inv->held) {
                int n = pack_item_at(inv, gx, gy);
                if (n >= 0 && gold_prompt_open(inv, n, mx, my)) {
                    audio_play_sfx(au, 0x3a, 0.7f); /* 0x441ab0 ends with clip 0x3a */
                    return 1;
                }
                /* 0x44a6f0: only a consumable reacts (its row, spent when a gauge moved); wearing an
                 * item is a drag and selling one a click with it in the hand. */
                if (n >= 0 && inv->bag[n]->cat == SF_ITEM_CONSUMABLE &&
                    use_consumable(inv, au, php, pmax_hp, inv->bag[n], &inv->bag_st[n]))
                    inv_spend(inv, n);
                return 1;
            }
            if (button == SDL_BUTTON_LEFT) {
                if (inv->held && is_dbl_click(inv, now_ms, mx, my, DBL_PACK) && !inv->held_shop) {
                    inv->dbl_ms = 0;
                    const sf_item *h = inv->held;
                    sf_econ_state h_st = inv->held_st;
                    if (inv->shop) {
                        int32_t sp = item_sell_price(h, &h_st, inv->price_w);
                        if (sp > 0 && inv_add_gold(inv, gold, sp)) {
                            audio_play_sfx(au, 0x55, 0.7f);
                            inv->held = NULL;
                            return 2;
                        }
                        dbl_restore_cell(inv, 0, inv->dbl_a, inv->dbl_b);
                        return 1;
                    }
                    if (h->cat <= SF_ITEM_ACCESSORY) {
                        int slot = equip_slot_of(inv, h);
                        if (slot >= 0 && !slot_locked(inv, slot) && equip_slot_accepts(inv, slot, h, &h_st)) {
                            const sf_item *old = inv->eq[slot];
                            sf_econ_state old_st = inv->eq_st[slot];
                            inv->eq[slot] = h;
                            inv->eq_st[slot] = h_st;
                            inv->held = NULL;
                            if (old) {
                                int ok = inv_put(inv, old, &old_st, (sf_cell){ 0, inv->dbl_a, inv->dbl_b, 0 });
                                if (!ok && !inv_add(inv, old, &old_st)) {
                                    inv->eq[slot] = old;
                                    inv->eq_st[slot] = old_st;
                                    inv_put(inv, h, &h_st, (sf_cell){ 0, inv->dbl_a, inv->dbl_b, 0 });
                                    return 1;
                                }
                            }
                            audio_play_sfx(au, item_move_sfx(h, 3), 0.7f);
                            return 1;
                        }
                    } else if (use_consumable(inv, au, php, pmax_hp, h, &h_st)) {
                        dbl_spent(inv, 0);
                        return 1;
                    }
                    dbl_restore_cell(inv, 0, inv->dbl_a, inv->dbl_b);
                    return 1;
                }
                list_click_cell(inv, au, gold, 0, WIN_X + GRID_X, GRID_Y, mx, my, DBL_PACK, now_ms);
            }
            return 1;
        }
        /* 0x44a6f0: a right click on the transfer box does nothing; anywhere else that is no slot or
         * cell (the mines box included) it closes the window, outside a trade, the hand full or not. */
        if (button == SDL_BUTTON_RIGHT && pt_in(mx, my, WIN_X + 16, 140, 56, 72)) return 1;
        if (button == SDL_BUTTON_RIGHT && !inv->shop) {
            inv->open = 0;
            return 1;
        }
        return 1;
    }
    if (button != SDL_BUTTON_LEFT) return 0;
    sf_ui_rect pan = inv_panel(ui);
    if (!inv->open || !pt_in(mx, my, pan.x, pan.y, pan.w, pan.h))
        return 0;

    int slots[9];
    int neq = inv_eq_rows(inv, slots);
    for (int r = 0; r < neq; r++) {
        if (!pt_in(mx, my, pan.x + 6, pan.y + 21 + r * 13, pan.w - 12, 12)) continue;
        if (!inv->shop && inv_unequip(inv, slots[r])) audio_play_sfx(au, 0x37, 0.7f);
        return 1;
    }
    int bag_y, row_h, rows;
    inv_panel_geom(inv, &pan, &bag_y, &row_h, &rows);
    for (int r = 0; r < rows; r++)
        if (pt_in(mx, my, pan.x + 6, bag_y + r * row_h, pan.w - 12, row_h - 1))
            return inv_use(inv, au, php, pmax_hp, inv->scroll + r);
    return 1;
}

/* ---- The storage & warehouse windows (Status.njp 14 and 15, left half) ----
 * Storage: ten tabs 24 wide from x 24 at y 41..64, CLOSE at 272..295 x 40..55.
 * Warehouse (store_wh == 1): single 9x10 grid without tabs (lists[2] / WH_LIST). */
enum { STORE_GX = 16, STORE_GY = 72, STORE_TAB_X = 24, STORE_TAB_Y = 41, STORE_TAB_W = 24 };

static int store_tab_ok(const sf_inv *inv, int t) {
    return t >= 0 && t < NSTORES && (inv->store_ok ? inv->store_ok[t] == 1 : t == 0) /* 0x447ca0, 0x404760: Pl+0x55c + 4 t == 1 */;
}

/* Index of the bag entry covering cell (gx, gy) of a list, -1 = none. */
static int list_item_at(const sf_inv *inv, int list, int gx, int gy) {
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list == list && gx >= c->gx && gx < c->gx + item_w(inv->bag[i]) &&
            gy >= c->gy && gy < c->gy + item_h(inv->bag[i]))
            return i;
    }
    return -1;
}

/* The companion's bag: the window's first four rows are its grid, the rest a panel with the sale. */
enum { PET_PY = STORE_GY + PACK_H * CELL + 2, PET_PH = 392 - PET_PY, PET_BTN_W = 120, PET_BTN_H = 18, PET_BTN_X = 160 - PET_BTN_W / 2,
       PET_BTN_Y = PET_PY + 84 };

static void draw_pet_panel(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my) {
    const sf_game *g = inv->game;
    char name[64], t[96];
    if (!g) return;
    for (int i = 0; i < inv->bag_count; i++) { /* the kept ones, framed */
        const sf_cell *c = &inv->bag_at[i];
        if (c->list == PET_LIST && c->keep)
            for (int k = 1; k < 3; k++)
                stroke_rect(s, STORE_GX + c->gx * CELL + k, STORE_GY + c->gy * CELL + k, item_w(inv->bag[i]) * CELL - 2 * k,
                            item_h(inv->bag[i]) * CELL - 2 * k, k == 1 ? 0xFFE0C000u : 0xFF665000u);
    }
    int st = pet_state(g), n, left = g->pet.leaving > 0 ? PET_TRIP_TICKS : g->pet.away;
    int32_t value = pet_sale(inv, &n);
    if (st == PET_AWAY) blend_rect_alpha(s, STORE_GX, STORE_GY, PACK_W * CELL, PACK_H * CELL, 0xFF000000u, 600);
    fill_rect(s, STORE_GX, PET_PY, PACK_W * CELL, PET_PH, 0xFF190508u);
    stroke_rect(s, STORE_GX, PET_PY, PACK_W * CELL, PET_PH, 0xFF665938u);
    stroke_rect(s, STORE_GX + 1, PET_PY + 1, PACK_W * CELL - 2, PET_PH - 2, 0xFF040100u);
    scs_text_to_ascii(name, sizeof name, g->partner.look.name ? g->partner.look.name : "");
    snprintf(t, sizeof t, sf_tr(i18n, "ui.p_title", "%s's Bag"), name);
    win_text(s, 160 - text_px_width(t) / 2, PET_PY + 10, t, UI_HEAD);
    win_text(s, 40, PET_PY + 34, sf_tr(i18n, "ui.p_items", "Items to Sell"), UI_LABEL);
    draw_num8(s, 282, PET_PY + 32, n, 0);
    win_text(s, 40, PET_PY + 50, sf_tr(i18n, "ui.p_value", "Gold for Them"), UI_LABEL);
    draw_num8(s, 282, PET_PY + 48, value, 2);
    const char *l = sf_tr(i18n, "ui.p_sell", "Sell in Town"), *why = NULL;
    int hot = st == PET_READY && pt_in(mx, my, PET_BTN_X, PET_BTN_Y, PET_BTN_W, PET_BTN_H);
    ui_plate(s, PET_BTN_X, PET_BTN_Y, PET_BTN_W, PET_BTN_H);
    win_text(s, 160 - text_px_width(l) / 2, PET_BTN_Y + 3, l, st != PET_READY ? UI_GREY : hot ? UI_HOVER : UI_WHITE);
    switch (st) {
    case PET_AWAY:
        snprintf(t, sizeof t, sf_tr(i18n, "ui.p_away", "In Town, Back in %d:%02d"), (left + 29) / 30 / 60, (left + 29) / 30 % 60);
        why = t;
        break;
    case PET_DOWN: why = sf_tr(i18n, "ui.p_down", "Knocked Out"); break;
    case PET_NO_GOODS: why = sf_tr(i18n, "ui.p_none", "Nothing to Sell"); break;
    case PET_READY: why = sf_tr(i18n, "ui.p_trip", "It Will Be Gone for a Minute"); break;
    default: break;
    }
    if (st != PET_AWAY && g->pet.gold > 0) {
        snprintf(t, sizeof t, sf_tr(i18n, "ui.p_wait", "No Room in Your Bag for %d Gold"), (int)g->pet.gold);
        why = t;
    }
    if (why) win_text(s, 160 - text_px_width(why) / 2, PET_BTN_Y + 28, why, 0xFFE0C080u);
    l = sf_tr(i18n, "ui.p_hint1", "Right Click: Keep an Item, It Is Not Sold");
    win_text(s, 160 - text_px_width(l) / 2, PET_PY + PET_PH - 34, l, 0xFFA0A0A0u);
    l = sf_tr(i18n, "ui.p_hint2", "Ctrl + Click: Move Between the Bags");
    win_text(s, 160 - text_px_width(l) / 2, PET_PY + PET_PH - 20, l, 0xFFA0A0A0u);
}

static void draw_store_ui(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    if (!inv->store_open || !b || !b->has_status) return;
    /* 0x404760: patterns 14 and 15, then (tabbed storage only, +0xa058) the strip 73 and ten key-less 20 x 23
     * icons at x 24 + 24 i, y 41: 0x4a without the tab, 0x55 + i on the open tab, 0x4b + i on the others. */
    hud_pattern_nokey(s, &b->status, 14, 0, 0);
    hud_pattern_nokey(s, &b->status, 15, 0, 200);
    if (!inv->store_wh) {
        /* 0x404760 (the tab window): the strip 0x49, then per tab 0x4a when it is locked, 0x55 + t when
         * selected, 0x4b + t otherwise, at x 0x18 * (t + 1), y 0x29. */
        hud_pattern_nokey(s, &b->status, 0x49, 0, 0);
        for (int t = 0; t < NSTORES; t++)
            hud_pattern_nokey(s, &b->status, !store_tab_ok(inv, t) ? 0x4a : t == inv->store_tab ? 0x55 + t : 0x4b + t,
                              STORE_TAB_X + t * STORE_TAB_W, STORE_TAB_Y);
    }
    int list = store_list(inv);
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list != list) continue;
        int x = STORE_GX + c->gx * CELL, y = STORE_GY + c->gy * CELL;
        int w = item_w(inv->bag[i]) * CELL, h = item_h(inv->bag[i]) * CELL;
        osf_tint_cell(s, inv, inv->bag[i], &inv->bag_st[i], x, y, w, h);
        draw_icon_ex(s, b, inv->bag[i], &inv->bag_st[i], x, y, w, h, 1000, inv->tick);
        stack_count_draw(s, &inv->bag_st[i], x + 3, y + 2);
    }
    if (list == PET_LIST) draw_pet_panel(s, inv, i18n, mx, my);
    sort_btn_draw(s, i18n, 0, mx, my);
}

/* Clicks while storage/warehouse is open. Returns 1 if handled. */
static int handle_store_click(sf_inv *inv, sf_audio *au, int32_t *gold, int *php, int pmax_hp,
                              int mx, int my, int button, uint64_t now_ms) {
    if (!inv->store_open) return 0;
    if (!pt_in(mx, my, 0, 0, 320, 412)) return 0;
    int list = store_list(inv);
    if (button == SDL_BUTTON_LEFT && !inv->store_wh) {
        for (int t = 0; t < NSTORES; t++)
            if (pt_in(mx, my, STORE_TAB_X + t * STORE_TAB_W, STORE_TAB_Y, STORE_TAB_W, 24) &&
                store_tab_ok(inv, t)) {
                if (inv->store_tab != t) { /* 0x447ca0: the click sounds only on a change */
                    inv->store_tab = t;
                    audio_play_sfx(au, 0x3a, 0.6f);
                }
                return 1;
            }
    }
    int gw, gh;
    grid_dims(list, &gw, &gh);
    if (button == SDL_BUTTON_LEFT && list == PET_LIST && !inv->held && inv->game &&
        pt_in(mx, my, PET_BTN_X, PET_BTN_Y, PET_BTN_W, PET_BTN_H)) {
        pet_send(inv->game, au);
        return 1;
    }
    if (button == SDL_BUTTON_LEFT && !inv->held && !pet_bag_shut(inv) && sort_btn_hit(0, mx, my)) { /* OpenSF "Sort Button" */
        if (inv_sort_list(inv, list)) audio_play_sfx(au, 0x3a, 0.6f);
        return 1;
    }
    if (button == SDL_BUTTON_LEFT && pt_in(mx, my, 272, 40, 24, 16)) {
        inv->store_open = 0;
        audio_play_sfx(au, 0x3a, 0.6f);
        return 1;
    }
    if (pt_in(mx, my, STORE_GX, STORE_GY, gw * CELL, gh * CELL)) {
        if (pet_bag_shut(inv)) return 1;
        int gx = (mx - STORE_GX) / CELL, gy = (my - STORE_GY) / CELL;
        if (button == SDL_BUTTON_RIGHT && !inv->held) {
            int n = list_item_at(inv, list, gx, gy);
            /* 0x44a9f0, 0x44ab60: a gold pile opens the amount box, anything else is used when it
             * is a consumable that takes effect (and is then spent); nothing else reacts. */
            if (n >= 0) {
                if (inv->bag[n]->cat == SF_ITEM_MISC && inv->bag[n]->id == 0) {
                    if (gold_prompt_open(inv, n, mx, my)) audio_play_sfx(au, 0x3a, 0.7f); /* 0x441ab0 */
                } else if (list == PET_LIST) {
                    inv->bag_at[n].keep ^= 1;
                    audio_play_sfx(au, 0x3a, 0.6f);
                } else if (inv->bag[n]->cat == SF_ITEM_CONSUMABLE &&
                           use_consumable(inv, au, php, pmax_hp, inv->bag[n], &inv->bag_st[n])) {
                    inv_spend(inv, n);
                }
            }
            return 1;
        }
        if (button == SDL_BUTTON_LEFT) {
            if (inv->held && is_dbl_click(inv, now_ms, mx, my, DBL_STORE) && !inv->held_shop) {
                inv->dbl_ms = 0;
                const sf_item *h = inv->held;
                if (h->cat == SF_ITEM_MISC && h->id == 0) {
                    if (inv_add_gold(inv, gold, inv->held_st.amount)) {
                        audio_play_sfx(au, 0x55, 0.7f);
                        inv->held = NULL;
                        return 1;
                    }
                } else if (inv_add(inv, h, &inv->held_st)) {
                    audio_play_sfx(au, item_move_sfx(h, 1), 0.7f);
                    inv->held = NULL;
                    return 1;
                }
                dbl_restore_cell(inv, list, inv->dbl_a, inv->dbl_b);
                return 1;
            }
            list_click_cell(inv, au, gold, list, STORE_GX, STORE_GY, mx, my, DBL_STORE, now_ms);
        }
        return 1;
    }
    if (button == SDL_BUTTON_RIGHT && list != PET_LIST) { /* 0x44a9f0, 0x44ab60: off the cells it shuts the window, hand full or not */
        inv->store_open = 0;
        return 1;
    }
    return 1;
}

/* ---- The gold amount box (confirmed: 0x441ab0 opens it, 0x456550 / 0x456bb0 /
 * 0x4581c0 are the text box, 0x4429b0 takes the answer) ----
 * A right click on a gold pile of the backpack (0x44a6f0), the warehouse
 * (0x44a9f0) or a storage tab (0x44ab60), with the hand empty, opens a small
 * text box 48 wide and font height + 8 (20) high at the cursor - 24 px both
 * ways, holding the pile's amount with the caret at its end. The box is a
 * black fill at opacity 800; the text, font 1 (6 x 12), is (224, 224, 128) at
 * the box + 4, with no shadow; the caret is a 6 x 12 cell of (128, 128, 128) at
 * opacity 500. It takes any character from 0x20 up while it holds fewer than
 * (48 - 8) / 6 - 1 = 5, Backspace, Delete, Left, Right, Home and End. While it
 * is open every click is ignored. Enter, with text, answers: all digits and a
 * value above 0 splits that many off the pile into the hand (the whole pile
 * when it is equal; nothing when it is more) and plays sound 0x55. Esc, or
 * anything else typed, takes nothing. */
enum { GP_W = 48, GP_H = 20, GP_MAX = 5 };

int gold_prompt_open(sf_inv *inv, int i, int mx, int my) {
    if (inv->held || i < 0 || i >= inv->bag_count || !inv->bag[i] ||
        inv->bag[i]->cat != SF_ITEM_MISC || inv->bag[i]->id != 0)
        return 0;
    inv->gprompt.open = 1;
    inv->gprompt.x = mx - 24;
    inv->gprompt.y = my - 24;
    inv->gprompt.idx = i;
    inv->gprompt.list = inv->bag_at[i].list;
    snprintf(inv->gprompt.text, sizeof inv->gprompt.text, "%d", (int)inv->bag_st[i].amount);
    inv->gprompt.len = inv->gprompt.cur = (int)strlen(inv->gprompt.text);
    return 1;
}

void gold_prompt_text(sf_inv *inv, const char *txt) {
    if (!inv->gprompt.open || !txt) return;
    for (const unsigned char *p = (const unsigned char *)txt; *p; p++) {
        if (*p < 0x20 || *p > 0x7e || inv->gprompt.len >= GP_MAX) continue;
        char *t = inv->gprompt.text;
        memmove(t + inv->gprompt.cur + 1, t + inv->gprompt.cur,
                (size_t)(inv->gprompt.len - inv->gprompt.cur + 1));
        t[inv->gprompt.cur++] = (char)*p;
        inv->gprompt.len++;
    }
}

/* Enter: the answer. Returns 1 when the hand took gold. */
static int gold_prompt_answer(sf_inv *inv, sf_audio *au) {
    int i = inv->gprompt.idx, got = 0;
    int ok = i >= 0 && i < inv->bag_count && !inv->held && inv->bag[i]->cat == SF_ITEM_MISC &&
             inv->bag[i]->id == 0 && inv->bag_at[i].list == inv->gprompt.list;
    int digits = inv->gprompt.len > 0;
    for (int k = 0; k < inv->gprompt.len; k++)
        digits &= inv->gprompt.text[k] >= '0' && inv->gprompt.text[k] <= '9';
    int n = digits ? atoi(inv->gprompt.text) : 0;
    if (ok && n > 0) {
        if (n < inv->bag_st[i].amount) {
            inv->held = inv->bag[i];
            inv->held_st = inv->bag_st[i];
            inv->held_st.amount = n;
            inv->held_shop = NULL;
            inv->bag_st[i].amount -= n;
            got = 1;
        } else if (n == inv->bag_st[i].amount) {
            inv->held = inv->bag[i];
            inv->held_st = inv->bag_st[i];
            inv->held_shop = NULL;
            inv_remove(inv, i);
            got = 1;
        }
    }
    if (got) audio_play_sfx(au, 0x55, 0.7f);
    inv->gprompt.open = 0;
    return got;
}

void gold_prompt_key(sf_inv *inv, sf_audio *au, SDL_Keycode key) {
    sf_inv *p = inv;
    char *t = p->gprompt.text;
    if (!p->gprompt.open) return;
    switch (key) {
    case SDLK_ESCAPE:
        p->gprompt.open = 0;
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (p->gprompt.len > 0) gold_prompt_answer(inv, au);
        break;
    case SDLK_BACKSPACE:
        if (p->gprompt.cur > 0) {
            int w = sf_text_width_before(t, p->gprompt.cur);
            memmove(t + p->gprompt.cur - w, t + p->gprompt.cur, (size_t)(p->gprompt.len - p->gprompt.cur + 1));
            p->gprompt.cur -= w;
            p->gprompt.len -= w;
        }
        break;
    case SDLK_DELETE:
        if (p->gprompt.cur < p->gprompt.len) {
            int w = sf_text_width_at(t, p->gprompt.cur);
            if (w > p->gprompt.len - p->gprompt.cur) w = p->gprompt.len - p->gprompt.cur;
            memmove(t + p->gprompt.cur, t + p->gprompt.cur + w, (size_t)(p->gprompt.len - p->gprompt.cur - w + 1));
            p->gprompt.len -= w;
        }
        break;
    case SDLK_LEFT:  if (p->gprompt.cur > 0) p->gprompt.cur -= sf_text_width_before(t, p->gprompt.cur); break;
    case SDLK_RIGHT: if (p->gprompt.cur < p->gprompt.len) { p->gprompt.cur += sf_text_width_at(t, p->gprompt.cur); if (p->gprompt.cur > p->gprompt.len) p->gprompt.cur = p->gprompt.len; } break;
    case SDLK_HOME:  p->gprompt.cur = 0; break;
    case SDLK_END:   p->gprompt.cur = p->gprompt.len; break;
    default: break;
    }
}

static void draw_gold_prompt(sf_surface *s, const sf_inv *inv) {
    if (!inv->gprompt.open) return;
    int x = inv->gprompt.x, y = inv->gprompt.y;
    blend_rect_alpha(s, x, y, GP_W, GP_H, 0xFF000000u, 800);
    /* 0x456bb0 draws the caret cell whenever the box has one: no blink */
    blend_rect_alpha(s, x + 4 + inv->gprompt.cur * 6, y + 4, 6, 12, 0xFF808080u, 500);
    draw_text(s, x + 4, y + 4, inv->gprompt.text, 0xFFE0E080u);
}

/* Handles mouse clicks on the shop window (left half / fallback panel). */
static int handle_shop_click(sf_inv *inv, const sf_ui_layout *ui, sf_audio *au, int32_t *gold,
                             int mx, int my, int button, uint64_t now_ms) {
    if (!inv->shop) return 0;
    int in_shop = trade_window(inv) ? pt_in(mx, my, 0, 0, 320, 412) : (shop_row_at(inv, ui, mx, my) >= 0);
    if (!in_shop) return 0;
    inv->gold = *gold;
    int row = shop_row_at(inv, ui, mx, my);
    if (button == SDL_BUTTON_RIGHT && !inv->held && row >= 0) {
        /* 0x44b020: a mine goes to the carried mines (nothing at the maximum); anything else to the belt or the
         * backpack; both play the item's own clip (0x466110, k = 0), not a fixed one */
        const sf_item *it = inv->shop->stock[row];
        if (it->cat == SF_ITEM_MISC && it->id == 1 && inv->ps && inv->eff) {
            if (inv->ps->mines < inv->eff[SF_PS_MINE_MAX]) {
                int32_t pr = item_buy_price(it, &inv->shop->st[row], inv->price_w);
                if (inv_spend_gold(inv, gold, pr)) {
                    inv->ps->mines++;
                    shop_remove(inv->shop, row);
                    shop_scroll_by(inv, ui, 0);
                    audio_play_sfx(au, item_move_sfx(it, 0), 0.7f);
                }
            }
        } else if (shop_buy(inv, ui, gold, row)) {
            audio_play_sfx(au, item_move_sfx(it, 0), 0.7f);
        }
        return 1;
    }
    if (button != SDL_BUTTON_LEFT) return 1;
    if (!inv->held) {
        if (row < 0) return 1;
        if (!trade_window(inv)) {
            if (shop_buy(inv, ui, gold, row)) audio_play_sfx(au, 0x37, 0.7f);
            return 1;
        }
        int32_t price = item_buy_price(inv->shop->stock[row], &inv->shop->st[row], inv->price_w);
        if (price > inv_gold_total(inv)) return 1; /* 0x4480c0: the gold carried in the backpack */
        inv->held = inv->shop->stock[row];
        inv->held_st = inv->shop->st[row];
        inv->held_shop = inv->shop;
        shop_remove(inv->shop, row);
        shop_scroll_by(inv, ui, 0);
        record_dbl(inv, now_ms, mx, my, DBL_SHOP, row, 0);
        audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
        return 1;
    }
    if (inv->held_shop) {
        if (is_dbl_click(inv, now_ms, mx, my, DBL_SHOP)) {
            inv->dbl_ms = 0;
            const sf_item *h = inv->held;
            sf_econ_state st = inv->held_st;
            int32_t price = item_buy_price(h, &st, inv->price_w);
            int bought = 0;
            if (price <= *gold) {
                if (h->cat == SF_ITEM_MISC && h->id == 1 && inv->ps && inv->eff &&
                    inv->ps->mines < inv->eff[SF_PS_MINE_MAX]) {
                    inv->ps->mines++;
                    bought = 1;
                } else if (h->cat == SF_ITEM_CONSUMABLE) {
                    int bx, by;
                    if (inv_stack(inv, 0, h, &st) || inv_stack(inv, 1, h, &st)) {
                        bought = 1;
                    } else if (grid_find(inv, 1, 1, 1, &bx, &by)) {
                        inv_put(inv, h, &st, (sf_cell){ 1, bx, by, 0 });
                        bought = 1;
                    } else if (inv_add(inv, h, &st)) {
                        bought = 1;
                    }
                } else if (inv_add(inv, h, &st)) {
                    bought = 1;
                }
            }
            if (bought) {
                inv_spend_gold(inv, gold, price);
                inv->held = NULL;
                inv->held_shop = NULL;
                audio_play_sfx(au, 0x37, 0.7f);
            } else {
                shop_return_held(inv);
            }
            return 1;
        }
        /* 0x4480c0: the held item's centre picks the cell (y 56 px up); one shelf item under
         * it is swapped if it can be paid for, none puts it down, more does nothing. */
        int w = shop_iw(inv->held), h = shop_ih(inv->held);
        int x0 = (mx - w * TRADE_CELL / 2) / TRADE_CELL;
        int y0 = (my - h * TRADE_CELL / 2 - 56) / TRADE_CELL;
        int x1 = x0 + w - 1, y1 = y0 + h - 1, first;
        if (x0 < 0 || y0 < 0 || x1 >= TRADE_N || y1 >= TRADE_ROWS) return 1;
        int cnt = shop_overlap(inv->shop, x0, y0, x1, y1, &first);
        if (cnt == 0) {
            audio_play_sfx(au, item_move_sfx(inv->held, 1), 0.7f);
            shop_put(inv->shop, inv->held, &inv->held_st, x0, y0);
            inv->held = NULL;
            inv->held_shop = NULL;
        } else if (cnt == 1) {
            const sf_item *pick = inv->shop->stock[first];
            sf_econ_state pick_st = inv->shop->st[first];
            if (item_buy_price(pick, &pick_st, inv->price_w) <= inv_gold_total(inv)) {
                audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
                shop_remove(inv->shop, first);
                shop_put(inv->shop, inv->held, &inv->held_st, x0, y0);
                inv->held = pick;
                inv->held_st = pick_st;
            }
        }
        return 1;
    }
    /* Player is holding their own item -> sell it, with the item's box inside the shelf. */
    {
        int w = shop_iw(inv->held), h = shop_ih(inv->held);
        int x0 = (mx - w * TRADE_CELL / 2) / TRADE_CELL;
        int y0 = (my - h * TRADE_CELL / 2 - 56) / TRADE_CELL;
        if (x0 < 0 || y0 < 0 || x0 + w - 1 >= TRADE_N || y0 + h - 1 >= TRADE_ROWS) return 1;
    }
    int32_t sp = item_sell_price(inv->held, &inv->held_st, inv->price_w);
    if (sp > 0 && inv_add_gold(inv, gold, sp)) {
        audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f); /* 0x4480c0: the item's own clip, not the gold's */
        inv->held = NULL;
    }
    return 1;
}


/* ---- Hover picking & scene rendering ---- */

int g_alt_tags;
static struct atag { int x, y, w, h, drop; } g_atag[MAX_DROPS];
static int g_atag_n;

int g_atag_count(void) { return g_atag_n; }

int alt_tag_at(int mx, int my) {
    for (int k = g_atag_n - 1; k >= 0; k--) /* the last drawn is on top */
        if (pt_in(mx, my, g_atag[k].x, g_atag[k].y, g_atag[k].w, g_atag[k].h)) return g_atag[k].drop;
    return -1;
}

play_opt g_opt = { 1, 1, 1, 2, { 4, 2, 3, 1, 0 }, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 0 };

/* The original's options. prio[kind] is the engine's rank of ENEMY, OBJ.,
 * ITEM, PEOPLE and COMPANION under the cursor (4 = first); range picks the
 * half-size of the engine's pick box around the cursor: 0, 12, 16, 24, 48. */


int opt_prio_ok(const int *p) {
    int seen = 0;
    for (int i = 0; i < 5; i++) {
        if (p[i] < 0 || p[i] > 4) return 0;
        seen |= 1 << p[i];
    }
    return seen == 31;
}

/* A click on the label in place `pos` (0 = first) sends that kind to the back. */
void opt_prio_click(play_opt *o, int pos) {
    int k = 0;
    while (k < 5 && o->prio[k] != 4 - pos) k++;
    if (k == 5) return;
    for (int i = 0; i < 5; i++)
        if (o->prio[i] < o->prio[k]) o->prio[i]++;
    o->prio[k] = 0;
}

/* The pick: of what the cursor's box touches, the kind ranked first wins and,
 * within a kind, the nearest. OpenSF's own boxes stand for NORMAL; the other
 * ranges grow or shrink them by the difference of the engine's pick boxes. */
enum { HV_MAX = MAX_DROPS + MAX_ENEMIES + MAX_NPCS + MAX_SOBJS };
static struct { int rank, d2, seq, kind, idx, under; } g_hv[HV_MAX];
static sf_actor g_hv_act[HV_MAX]; /* what each of them draws */
static int g_hv_n;

/* Everything the box touches is kept (the engine's list holds it all); the order is made in find_hover_list. */
static void hover_try(int kind_rank, int d2, int kind, int idx, const sf_actor *a, int under) {
    if (g_hv_n >= HV_MAX) return;
    g_hv_act[g_hv_n] = *a;
    g_hv[g_hv_n].under = under;
    g_hv[g_hv_n].rank = kind_rank;
    g_hv[g_hv_n].d2 = d2;
    g_hv[g_hv_n].seq = g_hv_n;
    g_hv[g_hv_n].kind = kind;
    g_hv[g_hv_n].idx = idx;
    g_hv_n++;
}

/* The pick's order (0x4165d0): the highest rank wins; within a rank first the things with a pixel under
 * the cursor's very point (CheckDisplayObject), the frontmost of them, then the nearest of those only the
 * box touches, a tie again the frontmost. The winner is the list's last (the walk, and the consumers
 * 0x40ee70 / 0x4165d0, start from the end). */
static int hv_cmp(const void *pa, const void *pb) {
    const int *a = pa, *b = pb; /* rank, d2, seq (the draw order), kind, idx, under */
    if (a[0] != b[0]) return a[0] < b[0] ? -1 : 1;
    if (a[5] != b[5]) return a[5] < b[5] ? -1 : 1;
    if (!a[5] && a[1] != b[1]) return a[1] > b[1] ? -1 : 1;
    return a[2] < b[2] ? -1 : a[2] > b[2] ? 1 : 0;
}

int g_world_shot_want, g_world_shot_ok;
uint32_t g_world_shot[SAVE_SHOT_W * SAVE_SHOT_H];

/* A 24-bit Windows BMP (BITMAPINFOHEADER, bottom-up, rows padded to 4
 * bytes), the format RKC_DIB::WriteFile gives both kinds of shot. */
int write_bmp24(const char *path, const uint32_t *px, int w, int h, int pitch) {
    if (w <= 0 || h <= 0) return -1;
    uint32_t row = ((uint32_t)w * 3 + 3) & ~3u, img = row * (uint32_t)h;
    uint8_t hdr[54] = { 'B', 'M' };
    uint32_t v[] = { 54 + img, 0, 54, 40, (uint32_t)w, (uint32_t)h };
    for (int i = 0; i < 6; i++)
        for (int b = 0; b < 4; b++) hdr[2 + 4 * i + b] = (uint8_t)(v[i] >> (8 * b));
    hdr[26] = 1;  /* planes */
    hdr[28] = 24; /* bits per pixel; no compression */
    for (int b = 0; b < 4; b++) hdr[34 + b] = (uint8_t)(img >> (8 * b));
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    uint8_t *line = calloc(1, row);
    int ok = line && fwrite(hdr, 1, sizeof hdr, f) == sizeof hdr;
    for (int y = h - 1; ok && y >= 0; y--) {
        const uint32_t *p = px + (long)y * pitch;
        for (int x = 0; x < w; x++) {
            line[3 * x] = (uint8_t)p[x];
            line[3 * x + 1] = (uint8_t)(p[x] >> 8);
            line[3 * x + 2] = (uint8_t)(p[x] >> 16);
        }
        ok = fwrite(line, 1, row, f) == row;
    }
    free(line);
    if (fclose(f) != 0) ok = 0;
    return ok ? 0 : -1;
}

/* PrintScreen: the first free ScreenShot\%08d.Bmp under `dir` (the engine's
 * format string; the folder ships with the game, made here if missing). */
int screenshot_write(const char *dir, const sf_surface *s, char *out, size_t outsz) {
    snprintf(out, outsz, "%s/ScreenShot", dir);
    SDL_CreateDirectory(out);
    for (long n = 0; n < 100000000L; n++) {
        snprintf(out, outsz, "%s/ScreenShot/%08ld.Bmp", dir, n);
        FILE *f = fopen(out, "rb");
        if (f) { fclose(f); continue; }
        return write_bmp24(out, s->px, s->w, s->h, s->pitch);
    }
    return -1;
}

/* The captured world picture beside a save: NAME.Ssv -> NAME.Bmp. */
int save_shot_write(const char *save_name) {
    if (!g_world_shot_ok || !save_name || !save_name[0]) return -1;
    char path[1024];
    snprintf(path, sizeof path, "%s", save_name);
    char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    if (!dot || (slash && dot < slash)) dot = path + strlen(path);
    if ((size_t)(dot - path) + 5 > sizeof path) return -1;
    strcpy(dot, ".Bmp");
    return write_bmp24(path, g_world_shot, SAVE_SHOT_W, SAVE_SHOT_H, SAVE_SHOT_W);
}

/* "Check Targets" (the help's "L-click Near Object"): the pick's box drawn
 * around the cursor, as the engine's routine at 0x416bb0 does on layer 1 (over
 * everything but the arrow). Half-size from Click Range (none at MINI); four
 * one-pixel lines at opacity 300/1000 when something is inside, else 100; red
 * over an enemy or over scenery that stands in for one (+0xec, hover kind 5 when
 * that enemy is gone), yellow (224, 224, 0) over an item on the ground, white
 * otherwise. The caller leaves it out over the windows, the bar and a
 * full-screen picture, as the engine does. */
/* The screen shake inside the camera given to render_frame. 0x417b10 places every text of the world (script labels, name
 * tags, balloons) from the player's spot, which stands at the middle of the screen: they do not shake. */
int g_shake_x, g_shake_y;

/* Some object's pixel is inside the pick box: _now of the frame just drawn (render_frame), g_box_any of the tick's pick list. The
 * engine takes the brightness and the colour from the one list, so an enemy that steps out of the box never leaves it bright and
 * white for a tick. */
int g_box_any, g_box_now;
void draw_target_box(sf_surface *s, int mx, int my, int hover_kind) {
    static const int PICK[5] = { 0, 12, 16, 24, 48 };
    int h = PICK[g_opt.range < 0 || g_opt.range > 4 ? 2 : g_opt.range];
    if (h < 1) return;
    uint32_t col = hover_kind == 1 || hover_kind == 5 ? 0xFFFF0000u : hover_kind == 4 ? 0xFFE0E000u : 0xFFFFFFFFu;
    int a = hover_kind || g_box_any ? 300 : 100;
    int hx = zoom_sx(h), hy = zoom_sy(h); /* the box is the view's: as large as what it picks */
    blend_frame(s, mx - hx, my - hy, 2 * hx + 1, 2 * hy + 1, col, a); /* four line packets: the corners twice */
}

/* The Click Range's half-size (0, 12, 16, 24, 48; the engine's table at 0x4165d0): the pick box is
 * [mx - h, mx + h] x [my - h, my + h], both edges in (SetDisplayObject takes a rect and counts +1). */
int pick_half(void) {
    static const int PICK[5] = { 0, 12, 16, 24, 48 };
    return PICK[g_opt.range < 0 || g_opt.range > 4 ? 2 : g_opt.range];
}

/* The mouse pick (0x4165d0 over RKC_RPGSCRN 0x10006350): an object is in the list when one of its
 * sprite's non-transparent pixels is inside the Click Range box around the cursor (no hand-made
 * boxes). The list is ordered by the kinds' priority, and within a kind by the distance from the
 * object's world position to the world point under the cursor (nearest last = picked, as the
 * consumers 0x40ee70 and 0x4165d0 take the end of the list). */
static int pick_actor_remote(const sf_world *w, int i, sf_actor *a) {
    const char_assets *rc = w->remote[i].ca;
    if (!w->remote[i].active || !rc) return 0;
    int16_t tint[PLAYER_NLAYERS][3];
    *a = (sf_actor){ .x = w->remote[i].x, .y = w->remote[i].y, .dx = w->remote[i].dx, .dy = -w->remote[i].dx, .rect = { -80, -80, 79, 79 },
                     .caf = &rc->caf, .sprites = &rc->sprites, .anim = w->remote[i].anim, .dir = w->remote[i].dir,
                     .frame = w->remote[i].frame, .layer_mask = player_layers(w->remote[i].inv, w->remote[i].anim, 0, tint) };
    return 1;
}

static void hover_collect(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my) {
    int h = pick_half();
    int x0 = mx - h, y0 = my - h, x1 = mx + h, y1 = my + h;
    int32_t gx, gy; /* CalcWorldPos of the cursor's map pixel */
    sf_obl_pixel_to_world(cam_x + mx, cam_y + my, &gx, &gy);
    sf_actor a;
#define PICK_D2(ox, oy) ((int)hypot((double)((ox) - gx), (double)((oy) - gy)))
#define PICK_BOX() (hit = sf_actor_pick_at(&a, cam_x, cam_y, x0, y0, x1, y1, mx, my))
    int hit; /* 2 = under the cursor's point too */

    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &w->drops[i];
        /* 0x458da0: a dropped item can be picked only once it has settled (+0xc8 = 1, after its second landing) */
        if (!d->active || d->fall.phase != 2 || !pick_actor_drop(ib, d, &a) ||
            !PICK_BOX())
            continue;
        hover_try(g_opt.prio[PK_ITEM], PICK_D2(d->x, d->y), 4, i, &a, hit == 2);
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (!e->active || e->state == ST_DEAD || e->hole || e->mean_off) continue; /* a hole is picked through its scenery */
        if (!pick_actor_enemy(w, e, &a) || !PICK_BOX()) continue;
        hover_try(g_opt.prio[PK_ENEMY], PICK_D2(e->x, e->y), 1, i, &a, hit == 2);
    }
    for (int i = 0; i < MAX_NPCS; i++) {
        const npc_t *n = &w->npcs[i];
        if (!n->active || !n->shown || !n->mean || !n->name[0]) continue;
        if (!pick_actor_npc(w, n, &a) || !PICK_BOX()) continue;
        hover_try(g_opt.prio[PK_PEOPLE], PICK_D2(n->x, n->y), 2, i, &a, hit == 2);
    }
    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &w->sobjs[i];
        /* A piece of scenery with Mct +0xec stands in for that enemy: the pick is on the
         * scenery (a mean one), the click goes to the enemy (0x448aa0). */
        int linked = so->link >= 0 && so->mean;
        int stand_in = linked ? world_enemy_slot(w, so->link) : -1;
        if (!so->active || !so->shown || !so->mean) continue; /* one with no name and no script is picked too: it only lights up */
        if (!pick_actor_sobj(w, so, &a) || !PICK_BOX()) continue;
        int d2 = PICK_D2(so->x, so->y);
        if (linked) /* kind 5: its enemy is gone, nothing to act on, still drawn red */
            hover_try(g_opt.prio[PK_OBJ], d2, stand_in >= 0 ? 1 : 5, stand_in, &a, hit == 2);
        else
            hover_try(g_opt.prio[PK_OBJ], d2, 3, i, &a, hit == 2);
    }
    for (int i = 0; i < 3; i++) /* the other players of a network game: the bottom of the list */
        if (pick_actor_remote(w, i, &a) && PICK_BOX())
            hover_try(-1, PICK_D2(w->remote[i].x, w->remote[i].y), 6, i, &a, 0);
#undef PICK_D2
#undef PICK_BOX
}

int find_hover_list(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my,
                    in_hover *out, int max) {
    static int order[HV_MAX];
    g_hv_n = 0;
    hover_collect(w, ib, cam_x, cam_y, mx, my);
    sf_actor_order(g_hv_act, g_hv_n, order);
    for (int j = 0; j < g_hv_n; j++) g_hv[order[j]].seq = j;
    qsort(g_hv, (size_t)g_hv_n, sizeof g_hv[0], hv_cmp);
    int n = g_hv_n < max ? g_hv_n : max;
    for (int j = 0; j < n; j++) { /* keep the top n: the list's end */
        out[j].kind = g_hv[g_hv_n - n + j].kind;
        out[j].idx = g_hv[g_hv_n - n + j].idx;
    }
    return n;
}

void find_hover(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my,
                int *out_kind, int *out_idx) {
    in_hover top;
    *out_kind = 0;
    *out_idx = -1;
    if (find_hover_list(w, ib, cam_x, cam_y, mx, my, &top, 1) == 1) {
        *out_kind = top.kind;
        *out_idx = top.idx;
    }
}

/* The tick's own list: the engine makes it at the start of a tick (0x40ede0, before the player, the enemies and the
 * scroll) and names and lights its top at the end (0x40ee70), so the tag is of the picture shown before this one. */
static in_hover g_tick_hv[HV_MAX];
static int g_tick_nhv;

void hover_tick(const sf_world *w, const sf_item_bank *ib, int cam_x, int cam_y, int mx, int my) {
    g_tick_nhv = find_hover_list(w, ib, cam_x, cam_y, mx, my, g_tick_hv, HV_MAX);
    g_box_any = g_box_now;
}

void hover_tick_clear(void) { g_tick_nhv = 0; }

/* The last of the list that is still there. */
void hover_tick_top(const sf_world *w, int *out_kind, int *out_idx) {
    *out_kind = 0;
    *out_idx = -1;
    for (int j = g_tick_nhv - 1; j >= 0; j--) {
        int k = g_tick_hv[j].kind, i = g_tick_hv[j].idx;
        if (k == 1 && (i < 0 || !w->enemies[i].active || w->enemies[i].state == ST_DEAD || w->enemies[i].mean_off)) continue;
        if (k == 2 && !(w->npcs[i].active && w->npcs[i].mean)) continue;
        if (k == 3 && !(w->sobjs[i].active && w->sobjs[i].mean)) continue;
        if (k == 4 && !w->drops[i].active) continue;
        if (k == 6 && !w->remote[i].active) continue;
        *out_kind = k;
        *out_idx = i;
        return;
    }
}

/* ---- bottom bar ---- */

/* Quick-use slot i (0..7) inside the bar's 640x68 art: four over four. */
/* OpenSF's belt press: the icon sits 1 px down and right, 35 % darker, for 5 ticks (33 ms each, ~150 ms) */
enum { BELT_PRESS_TICKS = 5 };

static void hud_belt_slot(int i, int *x, int *y) {
    *x = (i < 4 ? 361 : 409) + (i % 4) * 32;
    *y = i < 4 ? 6 : 38;
}

/* Index in the bag of the item on belt slot `slot`, -1 = empty. */
int belt_item(const sf_inv *inv, int slot) {
    for (int i = 0; i < inv->bag_count; i++)
        if (inv->bag_at[i].list == 1 && inv->bag_at[i].gy * BELT_W + inv->bag_at[i].gx == slot)
            return i;
    return -1;
}

static int hud_belt_at(const sf_surface *s, int mx, int my) {
    for (int i = 0; i < BELT_W * BELT_H; i++) {
        int x, y;
        hud_belt_slot(i, &x, &y);
        /* 0x445bd0, 0x44a5f0: the pocket is the whole 32 x 32 cell, 357 / 405 and 413 / 445 in 640 x 480 */
        if (pt_in(mx, my, (s->w - 640) / 2 + x - 4, s->h - HUD_H + y - 5, 32, 32)) return i;
    }
    return -1;
}

/* ---- the bar's animation (0x4039f0, 0x403950) ----
 * The engine keeps these between draws: the HP and MP widths shown (both start full, 206), the
 * level counter (-1 until the first draw) and 2 x fps spark slots per bar. They move once per
 * tick (inv->tick, 30 a second); read from the engine, and equal in the pictures. */
enum { BAR_FULL = 206, BAR_SLOTS = 60 };
typedef struct {
    int init;
    int tick;
    int hp_d, mp_d;        /* the widths on show */
    int lvl_ctr;           /* the level counter: -1, the level, or 10000..10008 while the digits pop */
    struct { int n, s, off, x, y; } sp[2][BAR_SLOTS];
} bar_anim;
static bar_anim g_bar = { .hp_d = BAR_FULL, .mp_d = BAR_FULL, .lvl_ctr = -1 };

static int bar_rand(void) {
    return sf_rng_next(&sf_crt); /* 0x4039f0 draws the sparks from the game's rand() */
}

static int bar_target(int cur, int max) {
    if (max <= 0) return 0;
    int w = (int)((int64_t)cur * BAR_FULL / max);
    if (cur > 0 && w == 0) w = 1;
    return w > BAR_FULL ? BAR_FULL : w; /* below 0 for a fallen player, as in the engine */
}

/* One tick of a bar's sparks (HP: any non-zero draw starts one, MP: exactly 1; both 1 in 16). */
static void bar_sparks(int bar, int w) {
    for (int i = 0; i < BAR_SLOTS; i++) {
        int *n = &g_bar.sp[bar][i].n;
        if (*n == 0) {
            *n = (bar_rand() & 0x7f) / 0x78;
            if (*n != 0 && (bar == 0 || *n == 1)) {
                g_bar.sp[bar][i].s = (bar_rand() & 7) + 5;
                g_bar.sp[bar][i].off = bar_rand() & 7;
                g_bar.sp[bar][i].x = -1; /* first drawn on the next tick */
            } else {
                *n = 0;
            }
        } else {
            int x = *n * *n * g_bar.sp[bar][i].s / 200;
            if (x < w - 3) {
                g_bar.sp[bar][i].x = x;
                g_bar.sp[bar][i].y = (bar_rand() & 1) + g_bar.sp[bar][i].off;
                (*n)++;
            } else {
                *n = 0;
            }
        }
    }
}

static void bar_step(const sf_inv *inv, int php, int pmax_hp) {
    /* the level counter: -1 takes the level; a different level pops over 8 ticks, then snaps */
    int lv = inv->level > 0 ? inv->level : 1;
    if (g_bar.lvl_ctr == -1) g_bar.lvl_ctr = lv;
    if (g_bar.lvl_ctr != lv) {
        if (g_bar.lvl_ctr >= 10008) g_bar.lvl_ctr = lv;
        else if (g_bar.lvl_ctr < 10000) g_bar.lvl_ctr = 10000;
        else g_bar.lvl_ctr++;
    }
    int w = bar_target(php, pmax_hp);
    if (g_bar.hp_d > w) { g_bar.hp_d -= 2; if (g_bar.hp_d < w) g_bar.hp_d = w; }
    else if (g_bar.hp_d < w) { g_bar.hp_d += 2; if (g_bar.hp_d > w) g_bar.hp_d = w; }
    bar_sparks(0, w);
    int mw = inv->eff ? bar_target(inv->eff[SF_PS_MP], inv->eff[SF_PS_MP_MAX]) : 0;
    if (g_bar.mp_d > mw) { g_bar.mp_d -= 4; if (g_bar.mp_d < mw) g_bar.mp_d = mw; }
    else if (g_bar.mp_d < mw) { g_bar.mp_d += 4; if (g_bar.mp_d > mw) g_bar.mp_d = mw; }
    bar_sparks(1, mw);
}

/* Runs the ticks since the last draw (a test hook may run them ahead of the first). */
static void bar_advance(const sf_inv *inv, int php, int pmax_hp) {
    /* the original's sparks step on every logic tick from the first one (0x4039f0 draws 144 of rand() in frame 1) */
    if (!g_bar.init) { g_bar.init = 1; g_bar.tick = inv->tick > 0 ? inv->tick - 1 : 0; }
    int dt = inv->tick - g_bar.tick;
    g_bar.tick = inv->tick;
    if (dt < 0) dt = 0;
    if (dt > 90) dt = 90;
    for (int i = 0; i < dt; i++) bar_step(inv, php, pmax_hp);
}

/* The bars' logic tick of the frame (the engine runs it after the script, before the rain objects). */
void hud_bar_advance(const sf_inv *inv, int php, int pmax_hp) { bar_advance(inv, php, pmax_hp); }

void hud_bar_simulate(const sf_inv *inv, int php, int pmax_hp, int ticks, int pop_at) {
    bar_advance(inv, php, pmax_hp);
    for (int i = 0; i < ticks; i++) bar_step(inv, php, pmax_hp);
    if (pop_at >= 0) g_bar.lvl_ctr = 10000 + pop_at;
}

/* The pattern's columns a..b-1 only, its top-left at (x0, y0). */
static void bar_range(sf_surface *s, const sf_upd *u, int pat, int x0, int y0, int a, int b, int16_t tint, int nokey, int ybot) {
    if (b > s->w - x0) b = s->w - x0;
    if (a < 0) a = 0;
    if (b <= a || x0 + a >= s->w || y0 >= s->h || pat >= u->npatterns) return;
    sf_surface c = *s;
    c.px = s->px + x0 + a;
    c.w = b - a;
    if (ybot > 0 && ybot < c.h) c.h = ybot; /* the packet's clip rect: its bottom row is inclusive */
    int16_t t3[3] = { tint, tint, tint };
    if (nokey) /* packet flags 0x25 (HP and MP bars): palette index 0 is painted, black, not skipped */
        sf_draw_pattern_ex(&c, u, pat, -a - u->patterns[pat].rect[0], y0 - u->patterns[pat].rect[1], -1, 1000, t3,
                           SF_PAT_NOKEY, 1000, 1000);
    else
        sf_draw_pattern_tinted(&c, u, pat, -a - u->patterns[pat].rect[0], y0 - u->patterns[pat].rect[1], -1, 1000, t3);
}

/* A digit of the level (Bar pattern 0x13 + d, 6 x 9) scaled by `scale` permille: drawn at
 * (x + 8 - scale * 8 / 1000, 477 - scale * 12 / 1000) of the 640 x 480 bar (0x403950). */
static void bar_digit(sf_surface *s, const sf_upd *u, int ox, int base_y, int x, int d, int scale) {
    int pat = 0x13 + d;
    if (pat >= u->npatterns) return;
    int dx = ox + x + 8 - scale * 8 / 1000, dy = base_y + 0x1dd - scale * 12 / 1000;
    sf_draw_pattern_ex(s, u, pat, dx, dy, -1, 1000, NULL, 0, scale, scale); /* flags 4: keyed */
}

/* The game's own bar: HP and MP tubes, level and the eight belt slots. The
 * positions were measured on the art, not read from the engine. */
/* OpenSF, wide screens only: the windows sit at the screen's edges and the bar stays in the middle, so its raised ends
 * (the companion's gauge, the EXP line) would lie over a window's frame where nothing does at 640. `put` 0 keeps the
 * windows' rows there, 1 (after the bar is drawn) puts them back, all but the MENU / CLOSE plate, which is needed. */
enum { KEEP_Y = 380, KEEP_H = 412 - KEEP_Y };
static void side_windows_keep(sf_surface *s, const sf_inv *inv, int put) {
    static uint32_t keep[2][KEEP_H][320];
    if (s->w <= 640 || inv->full_window) return;
    const int on[2] = { inv->sheet_open || inv->magic_open || inv->store_open || inv->shop != NULL,
                        inv->open || inv->special_open };
    int ox = (s->w - 640) / 2;
    for (int k = 0; k < 2; k++) {
        if (!on[k]) continue;
        int x0 = k ? s->w - 320 : 0;
        for (int y = 0; y < KEEP_H; y++)
            for (int x = 0; x < 320; x++) {
                uint32_t *p = &s->px[(long)(KEEP_Y + y) * s->pitch + x0 + x];
                int bx = x0 + x - ox, py = KEEP_Y + y, edge = 583 + (py > 408 ? py - 408 : 408 - py); /* the plate's point */
                if (!put) keep[k][y][x] = *p;
                else if (!(py >= 401 && bx >= edge && bx < 640)) *p = keep[k][y][x];
            }
    }
}

static void draw_bar_tab(sf_surface *s, const sf_item_bank *ib);
/* OpenSF HUD extras (OSF_X(hud_*), Interface): defined after the mission list */
static void hudx_belt_count(sf_surface *s, const sf_inv *inv, int pocket, int x, int y);
static int hudx_class_tip(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my);
static void hudx_enemy_info(sf_surface *s, const sf_i18n *i18n, int elem, int bx, int by, int tw);
static void hudx_draw(sf_surface *s, const sf_game *g, const sf_inv *inv, const sf_i18n *i18n, int php, int pmax_hp,
                      const partner_t *pt);

int g_bar_flash[3];

static void draw_hud(sf_surface *s, const sf_item_bank *ib, const sf_inv *inv,
                     int php, int pmax_hp, const partner_t *pt) {
    int ox = (s->w - 640) / 2, oy = s->h - HUD_H;
    int base_y = s->h - 480;
    if (pt && pt->present && ib->hud.npatterns > 32) {
        /* Companion mini HP gauge (pat 30 frame, pat 29 right-anchored fill,
         * pat 31 Active / pat 32 Inactive). */
        sf_draw_pattern(s, &ib->hud, 30, ox, base_y, -1);
        if (pt->active && pt->hp > 0 && pt->st.hp_max > 0) {
            int w = (int)((int64_t)pt->hp * 0x6d / pt->st.hp_max);
            if (pt->hp >= pt->st.hp_max) w = 0x6d;
            if (w > 0) {
                int16_t lit = ((w * 100) / 0x6d < 30 && (inv->tick & 3) < 2) ? 1500 : 1000;
                int16_t tint[3] = { lit, lit, lit };
                int cx0 = ox + (0x6e - w);
                int cy0 = base_y + 0x18c;
                int cx1 = ox + 0x6e;
                int cy1 = base_y + 0x197; /* SetRect bottom 0x196 is inclusive (0x4039f0) */
                if (cx0 < 0) cx0 = 0;
                if (cy0 < 0) cy0 = 0;
                if (cx1 > s->w) cx1 = s->w;
                if (cy1 > s->h) cy1 = s->h;
                if (cx1 > cx0 && cy1 > cy0) {
                    sf_surface clip = { s->px + cy0 * s->pitch + cx0, cx1 - cx0, cy1 - cy0, s->pitch };
                    sf_draw_pattern_tinted(&clip, &ib->hud, 29, ox - cx0, base_y - cy0, -1, 1000, tint);
                }
            }
        }
        sf_draw_pattern(s, &ib->hud, pt->passive ? 32 : 31, ox, base_y, -1);
    }
    hud_pattern(s, &ib->hud, 7, ox, oy - 12);
    hud_pattern_nokey(s, &ib->hud, 8, ox, oy);
    /* The plates' pressed look: Bar 17 MENU, 18 STATUS, 16 ITEM, white masks the shape of each stone, which 0x4039f0 draws
     * here at opacity 300 for one draw when +0xa07c / +0xa080 / +0xa084 is set. Nothing in the exe ever sets them;
     * OpenSF's "bar_flash" lights them on a click, fading over the last ticks. */
    for (int k = 0; k < 3 && ib->hud.npatterns > 18; k++) {
        static const int PAT[3] = { 17, 18, 16 };
        int n = OSF_X(bar_flash) ? g_bar_flash[k] : 0;
        if (n > 0) sf_draw_pattern_alpha(s, &ib->hud, PAT[k], ox, base_y, -1, n >= 4 ? 300 : 75 * n);
    }
    if (ib->hud.npatterns > 11) /* pat 8 has both lit; pat 11 covers RUN, pat 10 covers WALK */
        sf_draw_pattern_nokey(s, &ib->hud, inv->running ? 10 : 11, ox, s->h - 480, -1, 1000, NULL);
    if (inv->ps && inv->ps->mines > 0 && ib->hud.npatterns > 9) /* pat 9: lit MINE button */
        sf_draw_pattern_nokey(s, &ib->hud, 9, ox, s->h - 480, -1, 1000, NULL);
    bar_advance(inv, php, pmax_hp);
    {
        /* HP: pattern 0 up to the target width, the part between the width on show and the target
         * from pattern 2 while it falls (the trail) or pattern 1 while it rises; 2 px a tick */
        int w = bar_target(php, pmax_hp), d = g_bar.hp_d;
        int lo = w < d ? w : d, hi = w < d ? d : w;
        bar_range(s, &ib->hud, 0, ox + 81, oy + 14, 0, lo, 1000, 1, oy + 25);
        bar_range(s, &ib->hud, d > w ? 2 : 1, ox + 81, oy + 14, lo, hi, 1000, 1, oy + 25);
        /* MP: pattern 3 at the width on show, 4 px a tick, no trail */
        bar_range(s, &ib->hud, 3, ox + 106, oy + 41, 0, g_bar.mp_d, 1000, 1, oy + 52);
        /* sparks over the filled parts (Bar pattern 6, a dot; the look is the engine's, the motion is read) */
        for (int bar = 0; bar < 2 && ib->hud.npatterns > 6; bar++)
            for (int k = 0; k < BAR_SLOTS; k++) {
                if (g_bar.sp[bar][k].n == 0 || g_bar.sp[bar][k].x < 0) continue;
                /* 0x4039f0: Bar 6, flags 7 (no key, added, no clip), scale 1000 or 2000, opacity
                 * (22 - 7 * (s & 1)) * s */
                int sp = g_bar.sp[bar][k].s, big = sp & 1;
                int sx = ox + (bar ? 0x6c : 0x53) + g_bar.sp[bar][k].x, sy = base_y + (bar ? 0x1c6 : 0x1ab) + g_bar.sp[bar][k].y;
                sf_draw_pattern_ex(s, &ib->hud, 6, sx, sy, -1, (22 - 7 * big) * sp, NULL,
                                   SF_PAT_NOKEY | SF_PAT_ADD, big ? 2000 : 1000, big ? 2000 : 1000);
            }
    }
    hud_pattern(s, &ib->hud, 15, ox + 515, oy - 19); /* EXP, over the MENU tab */
    if (inv->level != 100 && inv->eff && ib->has_tbd && ib->hud.npatterns > 14) {
        /* exp * 109 / need (64-bit), 109 once it is enough, nothing at 0; blinks (tint 1500, ticks
         * 0 and 1 of 4) above 89 % */
        const sf_tbd_table *need = sf_tbd_find(&ib->tbd, 13);
        int lvl = inv->level > 0 ? inv->level : 1;
        if (need && lvl <= need->rows) {
            uint32_t nd = (uint32_t)sf_tbd_get_int(need, lvl - 1, 0, 0), ex = (uint32_t)inv->eff[SF_PS_EXP];
            int w = ex >= nd ? 109 : nd ? (int)((uint64_t)ex * 109 / nd) : 0;
            if (w > 0)
                bar_range(s, &ib->hud, 14, ox + 530, oy - 17, 0, w, w * 100 / 109 > 89 && (inv->tick & 3) < 2 ? 1500 : 1000, 0, 0);
        }
    } else if (inv->level != 100) {
        sf_surface cut = *s;
        cut.w = ox + 530 + 109 * (inv->exp_pm < 0 ? 0 : inv->exp_pm > 1000 ? 1000 : inv->exp_pm) / 1000;
        if (cut.w > s->w) cut.w = s->w;
        hud_pattern(&cut, &ib->hud, 14, ox + 530, oy - 17);
    }
    if (inv->power_ready && ib->hud.npatterns > 13) { /* the power button, blinking */
        int16_t lit = (inv->tick & 3) > 1 ? 800 : 1000, tint[3] = { lit, lit, lit };
        sf_draw_pattern_tinted(s, &ib->hud, 12, ox, s->h - 480, -1, 1000, tint);
    } else if (inv->power_flash) { /* just pressed */
        hud_pattern(s, &ib->hud, 13, ox + 25, s->h - 72);
    }
    {   /* the level as Bar digits, popping for 8 ticks after a level-up */
        int lv = inv->level > 0 ? inv->level : 1, c = g_bar.lvl_ctr;
        int ndig = lv > 99 ? 3 : lv > 9 ? 2 : 1;
        static const int X[3][3] = { { 0x3c, 0, 0 }, { 0x38, 0x41, 0 }, { 0x33, 0x3c, 0x45 } };
        int s1 = c == 10000 ? 1500 : c >= 10001 && c <= 10003 ? 0x195ae2 - 166 * c : 1000;
        int s10 = c == 10004 ? 1500 : c >= 10005 && c <= 10007 ? 0x195cd4 - 166 * c : 1000;
        int s100 = c == 10008 ? 1500 : c >= 10009 && c <= 10011 ? 0x195f6c - 166 * c : 1000;
        bar_digit(s, &ib->hud, ox, base_y, X[ndig - 1][ndig - 1], lv % 10, s1);
        if (lv > 9) bar_digit(s, &ib->hud, ox, base_y, X[ndig - 1][ndig - 2], (lv / 10) % 10, s10);
        if (lv > 99) bar_digit(s, &ib->hud, ox, base_y, X[2][0], (lv / 100) % 10, s100);
    }
    for (int i = 0; i < BELT_W * BELT_H; i++) {
        int n = belt_item(inv, i), x, y;
        hud_belt_slot(i, &x, &y);
        int b = g_opt.belt_press ? inv->belt_press[i] : 0;
        if (b > 0) {
            /* OpenSF: a button pushed in. What was used is drawn even when the pocket just ran out. */
            const sf_item *it = n >= 0 ? inv->bag[n] : inv->belt_press_it[i];
            const sf_econ_state *st = n >= 0 ? &inv->bag_st[n] : &inv->belt_press_st[i];
            draw_icon_pressed(s, ib, it, st, ox + x, oy + y, 24, 24);
        } else if (n >= 0) {
            /* 0x407400: the icon's 32 x 32 box starts at (357 + 32 i, 413) / (405 + 32 i, 445); the 24 px slot
             * centres it at -4, so the slot's y is one lower than the box's (-5) */
            draw_icon_ex(s, ib, inv->bag[n], &inv->bag_st[n], ox + x, oy + y - 1, 24, 24, 1000, inv->tick);
        }
        if (n >= 0 && OSF_X(hud_belt_count)) hudx_belt_count(s, inv, i, ox + x, oy + y - 1);
        else if (n >= 0) stack_count_draw(s, &inv->bag_st[n], ox + x, oy + y - 2);
    }
}

/* ---- the game's STATUS window ----
 * Status.njp pattern 5 carries the labels; the values go at the right end of
 * each box (positions measured on the art): values, class, the eight
 * elemental levels and the alignment point on the compass. */
static int inv_has_class_offer(const sf_inv *inv) {
    if (!inv || !inv->ps) return 0;
    int cur = inv->ps->stats[SF_PS_CLASS];
    int offer = inv->ps->stats[SF_PS_CLASS_OFFER];
    if (offer == cur) return 0;
    return offer == SF_CLASS_HUNTER || offer == SF_CLASS_WARRIOR || offer == SF_CLASS_WIZARD;
}

static int inv_low_durability(const sf_inv *inv, int pct) {
    static const int SLOTS[5] = {
        SF_EQUIP_HEAD, SF_EQUIP_BODY, SF_EQUIP_FEET, SF_EQUIP_WEAPON, SF_EQUIP_SHIELD
    };
    if (!inv) return 0;
    int two_hands = player_two_handed(inv);
    for (int i = 0; i < 5; i++) {
        int slot = SLOTS[i];
        if (slot == SF_EQUIP_SHIELD && two_hands) continue;
        const sf_item *it = inv->eq[slot];
        if (!it || (it->cat != SF_ITEM_WEAPON && it->cat != SF_ITEM_ARMOR)) continue;
        if (inv->eq_st[slot].durability <= (it->durability * pct) / 100) /* 0x44faa0: no max > 0 test */
            return 1;
    }
    return 0;
}

static int hud_has_active_quest(const sf_game *g) {
    if (!g) return 0;
    for (int i = 0; i < SF_SCR_NQUEST; i++)
        if (mission_state(g, i) == 1) return 1;
    return 0;
}

/* The mission name the bar shows for 600 ticks after DRAWQUESTNAME (table 41, row `quest_shown`);
 * 0 when there is none. */
static int quest_banner_name(const sf_game *g, const sf_item_bank *ib, const sf_i18n *i18n, char *name,
                             size_t n) {
    if (!g || g->quest_flash <= 0 || !ib->has_tbd) return 0;
    const sf_tbd_table *qt = sf_tbd_find(&ib->tbd, 41);
    const char *raw = qt ? sf_tbd_get_str(qt, g->quest_shown, 0) : NULL;
    if (!raw) return 0;
    char key[32];
    snprintf(key, sizeof key, "quest.%d", (int)g->quest_shown);
    const char *tr = sf_tr(i18n, key, raw);
    if (tr == raw) scs_text_to_ascii(name, n, raw);
    else snprintf(name, n, "%s", tr);
    return 1;
}

/* The engine's text box (0x456550): black at 600/1000 with a white frame at 500, centred on the
 * cursor and 8 px below it, kept on the 640x480 screen. Lines are (label, value) pairs; a line
 * without a value is one text. */
static void sheet_text_box_p(sf_surface *s, int mx, int my, const char *const *lbl, const char *const *val,
                             int n, uint32_t col) {
    enum { LINE_H = 12 };
    int lw = 0, vw = 0, w1 = 0;
    for (int i = 0; i < n; i++) {
        int a = text_px_width(lbl[i]), b = val[i][0] ? text_px_width(val[i]) : 0;
        if (b) { if (a > lw) lw = a; if (b > vw) vw = b; } else if (a > w1) w1 = a;
    }
    int w = lw + (vw ? 10 + vw : 0);
    if (w1 > w) w = w1;
    int bw = w + 8, bh = n * LINE_H + 3;
    int bx = mx - bw / 2, by = my + 8;
    if (bx < 1) bx = 1;
    if (by < 1) by = 1;
    if (bx + bw > s->w) bx = s->w - bw;
    if (by + bh > s->h) by = s->h - bh;
    blend_frame(s, bx - 1, by - 1, bw + 1, bh + 1, 0xFFFFFFFFu, 500); /* as the item tooltip's: fill over the last column and row */
    blend_rect_alpha(s, bx, by, bw, bh, 0xFF000000u, 600);
    for (int i = 0; i < n; i++) {
        int ty = by + 4 + i * LINE_H;
        draw_shadow_text(s, bx + 4, ty - 2, lbl[i], col);
        if (val[i][0]) draw_shadow_text(s, bx + bw - 4 - text_px_width(val[i]), ty - 2, val[i], col);
    }
}

static void sheet_text_box(sf_surface *s, int mx, int my, const char (*lbl)[48], const char (*val)[16],
                           int n, uint32_t col) {
    const char *l[8], *v[8];
    if (n > 8) n = 8;
    for (int i = 0; i < n; i++) { l[i] = lbl[i]; v[i] = val[i]; }
    sheet_text_box_p(s, mx, my, l, v, n, col);
}

/* The STATUS window's tooltips (0x405750): the bowgun's cut over the Attack box (x 102..201,
 * y 110..129, a bowgun in hand and a class other than Hunter), "Effect of <element>" over each of the
 * eight elemental rows (x 157..304, y 266 + 16 k, 15 px high), and "Next Level" under the experience
 * box (x 171..312, y 59..85, below level 100). */
static void draw_sheet_tooltip(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my) {
    if (OSF_X(hud_class_progress) && hudx_class_tip(s, inv, i18n, mx, my)) return;
    char lbl[4][48], val[4][16];
    memset(lbl, 0, sizeof lbl);
    memset(val, 0, sizeof val);
    if (mx >= 102 && mx <= 201 && my >= 110 && my <= 129) {
        const sf_item *w = inv->eq[SF_EQUIP_WEAPON];
        if (!w || w->subtype != 5 || inv->eq_st[SF_EQUIP_WEAPON].durability <= 0) return;
        int pct = sf_pstat_bowgun_pct(inv->eff);
        if (pct >= 100) return;
        snprintf(lbl[0], sizeof lbl[0], sf_tr(i18n, "ui.tt_bowgun_cut", "Revision of Attack (Not for Hunters):-%d%%"),
                 100 - pct);
        sheet_text_box(s, mx, my, (const char (*)[48])lbl, (const char (*)[16])val, 1, 0xFFE00000u);
        return;
    }
    if (inv->aff && mx >= 157 && mx <= 304 && my >= 266 && my < 266 + 16 * 8) {
        int k = (my - 266) / 16;
        if (my - 266 - 16 * k > 14) return; /* the code's rows are 15 px high with a 1 px gap */
        static const struct { const char *key, *def; } EL[8] = {
            { "ui.tt_elem_fire", "Fire" }, { "ui.tt_elem_water", "Water" }, { "ui.tt_elem_earth", "Earth" },
            { "ui.tt_elem_thunder", "Thunder" }, { "ui.tt_elem_holy", "Holy" }, { "ui.tt_elem_dark", "Dark" },
            { "ui.tt_elem_gel", "Gel" }, { "ui.tt_elem_metal", "Metal" },
        };
        static const struct { const char *key, *def; } EFF[8] = {
            { "ui.tt_atk", "Attack" }, { "ui.tt_def", "Defense" }, { "ui.tt_hit", "Hit Rate" },
            { "ui.tt_eva", "Evasion Rate" }, { "ui.tt_matk", "Magical Attack" }, { "ui.tt_mdef", "Magical Defense" },
            { "ui.tt_mhit", "Magical Hit Rate" }, { "ui.tt_meva", "Magical Evasion Rate" },
        };
        static const struct { const char *key, *def; } PAIR[4] = {
            { "ui.tt_hp", "Maximum HP" }, { "ui.tt_aspd", "Speed of Attack" },
            { "ui.tt_mp", "Maximum MP" }, { "ui.tt_chant_spd", "Speed of Chant" },
        };
        int lv = inv->aff[k], n = 2;
        snprintf(lbl[0], sizeof lbl[0], sf_tr(i18n, "ui.tt_effect_of", "Effect of %s"),
                 sf_tr(i18n, EL[k].key, EL[k].def));
        snprintf(lbl[1], sizeof lbl[1], "    %s", sf_tr(i18n, EFF[k].key, EFF[k].def));
        snprintf(val[1], sizeof val[1], "%+d%%", lv);
        if (lv == 10 && inv->aff[k ^ 1] == 10) { /* both poles of the pair at 10 */
            snprintf(lbl[2], sizeof lbl[2], "%s", sf_tr(i18n, PAIR[k / 2].key, PAIR[k / 2].def));
            snprintf(val[2], sizeof val[2], "+10%%");
            n = 3;
        }
        sheet_text_box(s, mx, my, (const char (*)[48])lbl, (const char (*)[16])val, n,
                       lv > 0 ? 0xFFE0C080u : lv == 0 ? 0xFFE0E0E0u : 0xFFE00000u);
        return;
    }
    if (inv->ps && inv->ps->stats[SF_PS_LEVEL] != 100 && mx >= 171 && mx <= 312 && my >= 59 && my <= 84) {
        const sf_item_bank *b = inv->bank;
        const sf_tbd_table *need = b && b->has_tbd ? sf_tbd_find(&b->tbd, 13) : NULL;
        int lvl = inv->ps->stats[SF_PS_LEVEL];
        if (!need || lvl < 1 || lvl > need->rows) return;
        /* A strip under the box at (160, 81), 24 characters of 6 px: the words, a shadow 2 px
         * right and 1 down, and the exp the next level asks for at its right end. */
        const char *name = sf_tr(i18n, "ui.tt_next_level", "Next Level");
        blend_rect_alpha(s, 160, 81, 144, 13, 0xFF000000u, 600);
        blend_frame(s, 159, 80, 146, 15, 0xFFFFFFFFu, 500);
        draw_text(s, 165, 80, name, 0xFF000000u);
        draw_text(s, 163, 79, name, 0xFFE0E0E0u);
        draw_num8(s, 0x9f + 6 * 24, 0x4f, (int32_t)sf_tbd_get_int(need, lvl - 1, 0, 0), 0);
    }
}

static void draw_sheet(sf_surface *s, const sf_inv *inv, int php, int pmax_hp) {
    const sf_item_bank *b = inv->bank;
    const int32_t *v = inv->eff;
    hud_pattern_nokey(s, &b->status, 5, 0, 0);
    /* Values sit in the art's boxes: 14 px inside, so the 7 px figures start
     * 3 px below the top, and end 4 px short of the box's right border. */
    draw_shadow_text(s, 92, 42, inv->hero, 0xFFE0E0E0u); /* 0x405750 (92, 42): black at +1,+1, then (E0,E0,E0) */
    /* Every number is the engine's 0x405590 (8 px a digit, a black shadow, the palette by effective
     * against base: equal white, above gold, below red; 0x405750). */
    const int32_t *bs = inv->ps ? inv->ps->stats : v;
    int lv = v[SF_PS_LEVEL];
    draw_num8(s, 0x12f, 0x29, lv, lv == 100 ? 2 : 0);
    if (lv == 100) { /* "Max", the shadow on the same spot as the text */
        draw_text(s, 0x11b, 0x43, "Max", 0xFF000000u);
        draw_text(s, 0x11b, 0x43, "Max", 0xFFE0C080u);
    } else {
        draw_num8(s, 0x12f, 0x41, v[SF_PS_EXP], 0);
    }
    int hpal = stat_pal(pmax_hp, bs[SF_PS_HP_MAX]);
    draw_num8(s, 0x7c, 0x59, pmax_hp, hpal);
    draw_text(s, 0x54, 0x5c, "/", 0xFF000000u);
    draw_text(s, 0x53, 0x5b, "/", 0xFFE0E0E0u);
    draw_num8(s, 0x51, 0x59, php, hpal);
    draw_num8(s, 0x5f, 0x71, v[SF_PS_STRENGTH], stat_pal(v[SF_PS_STRENGTH], bs[SF_PS_STRENGTH]));
    {
        int32_t disp_atk = v[SF_PS_ATTACK];
        int apal = stat_pal(disp_atk, bs[SF_PS_ATTACK]);
        if (inv->eq[SF_EQUIP_WEAPON] && inv->eq[SF_EQUIP_WEAPON]->subtype == 5 &&
            inv->eq_st[SF_EQUIP_WEAPON].durability > 0) {
            int pct = sf_pstat_bowgun_pct(v);
            disp_atk = (int32_t)((int64_t)disp_atk * pct / 100);
            if (pct != 100) apal = 2; /* the engine forces the gold palette here */
        }
        draw_num8(s, 0xc6, 0x71, disp_atk, apal);
    }
    draw_num8(s, 0x12f, 0x71, v[SF_PS_DEFENSE], stat_pal(v[SF_PS_DEFENSE], bs[SF_PS_DEFENSE]));
    draw_num8(s, 0x96, 0x89, v[SF_PS_HIT], stat_pal(v[SF_PS_HIT], bs[SF_PS_HIT]));
    draw_num8(s, 0x12f, 0x89, v[SF_PS_EVASION], stat_pal(v[SF_PS_EVASION], bs[SF_PS_EVASION]));
    draw_num8(s, 0x96, 0xa1, v[SF_PS_WALK_SPEED], stat_pal(v[SF_PS_WALK_SPEED], bs[SF_PS_WALK_SPEED]));
    draw_num8(s, 0x12f, 0xa1, v[SF_PS_ATTACK_SPEED],
              stat_pal(v[SF_PS_ATTACK_SPEED], bs[SF_PS_ATTACK_SPEED]));
    int mpal = stat_pal(v[SF_PS_MP_MAX], bs[SF_PS_MP_MAX]);
    draw_num8(s, 0x7c, 0xc0, v[SF_PS_MP_MAX], mpal);
    draw_text(s, 0x54, 0xc3, "/", 0xFF000000u);
    draw_text(s, 0x53, 0xc2, "/", 0xFFE0E0E0u);
    draw_num8(s, 0x51, 0xc0, v[SF_PS_MP], mpal);
    draw_num8(s, 0x96, 0xd9, v[SF_PS_M_ATTACK], stat_pal(v[SF_PS_M_ATTACK], bs[SF_PS_M_ATTACK]));
    draw_num8(s, 0x12f, 0xd9, v[SF_PS_M_DEFENSE], stat_pal(v[SF_PS_M_DEFENSE], bs[SF_PS_M_DEFENSE]));
    draw_num8(s, 0x96, 0xf1, v[SF_PS_M_HIT], stat_pal(v[SF_PS_M_HIT], bs[SF_PS_M_HIT]));
    draw_num8(s, 0x12f, 0xf1, v[SF_PS_M_EVASION], stat_pal(v[SF_PS_M_EVASION], bs[SF_PS_M_EVASION]));

    /* Class, by sex as the engine names them (its status text). */
    if (inv->ps) {
        int cls = inv->ps->stats[SF_PS_CLASS], female = inv->ps->stats[SF_PS_SEX] == 0;
        /* 0x405750: the engine's own strings, padded with spaces, drawn from x 22 (not centred) */
        const char *name = cls == SF_CLASS_HUNTER ? " Hunter " : cls == SF_CLASS_WARRIOR ? " Warrior"
                         : cls == SF_CLASS_WIZARD ? (female ? " Witch " : " Wizard ") : "Mercenary";
        draw_shadow_text(s, 22, 42, name, 0xFFE0E0E0u);
        if (inv_has_class_offer(inv) && b->status.npatterns > 64) {
            int offer = inv->ps->stats[SF_PS_CLASS_OFFER];
            int pat = offer == SF_CLASS_HUNTER ? 61
                    : offer == SF_CLASS_WIZARD ? (female ? 62 : 60)
                    : 64;
            sf_draw_pattern_nokey(s, &b->status, pat, 0, 0, -1, 1000, NULL);
        }
    }
    if (!inv->aff) return;
    /* The eight elements (0x405750): Status.njp pattern 0x24 + clamp(level + 10, 0, 20), a full-width bar in
     * the art's own colours, at (0, 16 i), no colour key; there is no number. */
    for (int i = 0; i < 8; i++) {
        int k = inv->aff[i] + 10;
        k = k < 0 ? 0 : k > 20 ? 20 : k;
        if (b->status.npatterns > 0x24 + k) sf_draw_pattern_nokey(s, &b->status, 0x24 + k, 0, 16 * i, -1, 1000, NULL);
    }
    if (inv->ps && b->status.npatterns > 0x39) { /* the alignment point on the compass: pattern 0x39 at
         * (x * 0x30 / 20000 + 0x50, 0x14a - y * 0x30 / 20000), its opacity pulsing over 50 ticks */
        int dx = (int)((int64_t)inv->ps->stats[SF_PS_ALIGN_X] * 0x30 / 20000);
        int dy = (int)((int64_t)inv->ps->stats[SF_PS_ALIGN_Y] * 0x30 / 20000);
        int ph = inv->tick % 50, op = ph < 25 ? ph * 1000 / 25 : (25 - ph) * 1000 / 25 + 1000;
        sf_draw_pattern_alpha(s, &b->status, 0x39, 0x50 + dx, 0x14a - dy, -1, op);
    }
}

/* ---- The darkness ----
 * Every frame the engine fills an 8-bit sheet the size of the view with
 * Dark.njp part 0 (640x420, a soft ellipse: 251 in the middle, 0 from the rim
 * out), adds part 3 around each player and part light + 1 around each shown
 * object that has a light (scenario objects and spell objects), the sums stopping at 255, and multiplies
 * the picture of the world by it (x * v / 255 per channel). It does so on
 * every map, the towns too, under the name tags and the windows. The sheet
 * is laid with the player at (320, 240), where the engine's scroll keeps him;
 * here it follows him when the camera lags or stops at the map's edge.
 * OpenSF: on a view wider than 640 part 0 is stretched sideways to span it
 * (the lights keep their size); past its edges the edge value goes on. */
enum { DARK_W = 640, DARK_H = 420, DARK_PX = 320, DARK_PY = 240, DARK_PLAYER = 3 };

/* The engine's level, 1000 when it starts and never set again: below 1000
 * the sheet is scaled down (darker), above it pulled towards white, and
 * 2000 skips the pass. OpenSF's "dark_maps" feeds it from the map's own value
 * (Scenario.Mct tail[2]: 2000 outdoors and in towns, 1000 in dungeons), which the exe loads and never reads. */
static int g_dark_level = 1000;

/* A light's sheet added with its middle at (cx, cy) of the view; n > 1: buf is the view reduced n times, and takes the
 * value at the middle of each block. */
static void dark_light(uint8_t *buf, int bw, int bh, const sf_part *p, int cx, int cy, int n) {
    if (p->bpp != 8 || !p->pixels) return;
    if (n > 1) {
        const int left = cx - p->w / 2, top = cy - p->h / 2;
        for (int y = top > 0 ? top / n : 0; y < bh && y * n + n / 2 < top + p->h; y++) {
            const int sy = y * n + n / 2 - top;
            if (sy < 0) continue;
            const uint8_t *src = p->pixels + (long)(p->h - 1 - sy) * p->stride;
            for (int x = left > 0 ? left / n : 0; x < bw && x * n + n / 2 < left + p->w; x++) {
                const int sx = x * n + n / 2 - left;
                if (sx < 0) continue;
                const int v = buf[(long)y * bw + x] + src[sx];
                buf[(long)y * bw + x] = (uint8_t)(v > 255 ? 255 : v);
            }
        }
        return;
    }
    int x0 = cx - p->w / 2, y0 = cy - p->h / 2;
    for (int y = y0 < 0 ? -y0 : 0; y < p->h && y0 + y < bh; y++) {
        const uint8_t *src = p->pixels + (long)(p->h - 1 - y) * p->stride;
        uint8_t *dst = buf + (long)(y0 + y) * bw + x0;
        for (int x = x0 < 0 ? -x0 : 0; x < p->w && x0 + x < bw; x++) {
            int v = dst[x] + src[x];
            dst[x] = (uint8_t)(v > 255 ? 255 : v);
        }
    }
}

typedef struct {
    sf_surface *s;
    const sf_part *amb;
    uint8_t *buf;
    const int *col;
    int psy, n;
    uint8_t lut[256];
} dark_job;
static void dark_ambient_rows(void *arg, int y0, int y1) {
    const dark_job *j = arg;
    for (int y = y0; y < y1; y++) {
        int by = y * j->n + j->n / 2 - j->psy + DARK_PY;
        if (by < 0) by = 0;
        if (by >= DARK_H) by = DARK_H - 1;
        const uint8_t *src = j->amb->pixels + (long)(DARK_H - 1 - by) * j->amb->stride;
        uint8_t *dst = j->buf + (long)y * j->s->w;
        for (int x = 0; x < j->s->w; x++) dst[x] = src[j->col[x]];
    }
}
static void dark_multiply_rows(void *arg, int y0, int y1) {
    const dark_job *j = arg;
    for (int y = y0; y < y1; y++) {
        uint32_t *row = j->s->px + (long)y * j->s->pitch;
        const uint8_t *b = j->buf + (long)y * j->s->w;
        for (int x = 0; x < j->s->w; x++) {
            uint32_t c = row[x], v = j->lut[b[x]];
            if (v == 255) continue;
            row[x] = (c & 0xFF000000u) | ((c >> 16 & 255) * v / 255) << 16 |
                     ((c >> 8 & 255) * v / 255) << 8 | (c & 255) * v / 255;
        }
    }
}

static void draw_darkness(sf_surface *s, const sf_upd *dk, const sf_world *w, const partner_t *pt,
                          int32_t px, int32_t py, int cam_x, int cam_y, int n) {
    static uint8_t *buf;
    static int *col;
    static size_t bcap, ccap;
    if (g_dark_level == 2000 || dk->nparts < 1) return;
    if ((size_t)s->w > ccap) {
        int *nc = realloc(col, (size_t)s->w * sizeof *nc);
        if (!nc) return;
        col = nc; ccap = (size_t)s->w;
    }
    if ((size_t)s->w * (size_t)s->h > bcap) {
        uint8_t *nb = realloc(buf, (size_t)s->w * (size_t)s->h);
        if (!nb) return;
        buf = nb; bcap = (size_t)s->w * (size_t)s->h;
    }
    const sf_part *amb = &dk->parts[0];
    if (amb->bpp != 8 || amb->w != DARK_W || amb->h != DARK_H || !amb->pixels) return;
    int psx, psy;
    sf_obl_world_to_pixel(px, py, &psx, &psy);
    psx -= cam_x;
    psy -= cam_y;
    int span = g_zv.sw > DARK_W ? g_zv.sw : DARK_W; /* the screen's, not a zoomed view's: zoom shows the same sheet */
    for (int x = 0; x < s->w; x++) {
        long at = (long)(x * n + n / 2 - psx) * DARK_W + (long)DARK_PX * span;
        col[x] = at < 0 ? 0 : at / span >= DARK_W ? DARK_W - 1 : (int)(at / span);
    }
    dark_job job = { s, amb, buf, col, psy, n, { 0 } };
    const int out = g_zv.vw > g_zv.sw;
    if (out) par_rows(s->h, dark_ambient_rows, &job);
    else dark_ambient_rows(&job, 0, s->h);
    if (dk->nparts > DARK_PLAYER) dark_light(buf, s->w, s->h, &dk->parts[DARK_PLAYER], psx, psy, n);
    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &w->sobjs[i];
        if (!so->active || !so->shown || so->light < 0 || so->light + 1 >= dk->nparts) continue;
        int lx, ly;
        sf_obl_world_to_pixel(so->x, so->y, &lx, &ly);
        dark_light(buf, s->w, s->h, &dk->parts[so->light + 1], lx - cam_x, ly - cam_y, n);
    }
    /* The companion's own light is 1 (0x45f4f0 sets +0xc0 = 1, its constructor and each reset): part 2
     * around it at its world spot while its HP (+0xfc) is above 0 (0x41e4f0 skips
     * kind 40000000 otherwise). An enemy (kind 20000000) keeps the base object's -1. */
    if (pt && pt->active && pt->hp > 0 && dk->nparts > 2) {
        int lx, ly;
        sf_obl_world_to_pixel(pt->x, pt->y, &lx, &ly);
        dark_light(buf, s->w, s->h, &dk->parts[2], lx - cam_x, ly - cam_y, n);
    }
    /* Spell objects light too (their +0xc0, set by the handlers 0x42ae40 .. 0x42eeb0): fire
     * and ice missiles, a bolt's third piece, Flame Strike and Dread Deathscythe's
     * shots, Elemental Strike's orbs and blasts, Sonic Blade. */
    for (int i = 0; i < MAX_MISSILES; i++) {
        const missile_t *b = &w->missiles[i];
        if (!missile_live(b) || b->light < 0 || b->asset < 0 || b->light + 1 >= dk->nparts) continue;
        int lx, ly;
        sf_obl_world_to_pixel(b->kind == MS_SHOT ? sf_missile_x(&b->m) : b->x,
                              b->kind == MS_SHOT ? sf_missile_y(&b->m) : b->y, &lx, &ly);
        dark_light(buf, s->w, s->h, &dk->parts[b->light + 1], lx - cam_x, ly - cam_y, n);
    }
    for (int i = 0; i < 256; i++) { /* the sheet's grey palette, bent by the level */
        int d = g_dark_level - 1000;
        job.lut[i] = (uint8_t)(i + (d > 0 ? (255 - i) * d : i * d) / 1000);
    }
    if (out) par_rows(s->h, dark_multiply_rows, &job);
    else dark_multiply_rows(&job, 0, s->h);
}

/* ---- the MAGIC window (Status.njp 6, the STATUS window's other tab) ----
 * From the engine's draw and click code: six spells a page from y 59, 48
 * apart, each a 32 px frame (pattern 32) at x 24 with the 26 px icon inside
 * and its name and numbers beside it; the page arrows (patterns 69 and 70)
 * below, then the eight quick slots, 32 px apart from x 29. A usable spell
 * (flag 3) is picked up with the left button, from the list or from a slot,
 * and dropped on a slot; another slot holding it is emptied. Flag 1 shows
 * the icon at 30 %. The engine prints in fixed 6 px columns from x 60. */
enum {
    MAGIC_PER = 6, MAGIC_PAGES = 4, MAGIC_Y0 = 59, MAGIC_ROW = 48, MAGIC_COL0 = 60,
    MAGIC_SLOT_X = 29, MAGIC_SLOT_Y = 356, MAGIC_ARROW_Y = 335,
};

void magic_icon(sf_surface *s, const sf_item_bank *b, int pat, int x, int y, int alpha) {
    if (b->has_magic && pat >= 0 && pat < b->magic_icon.npatterns)
        sf_draw_pattern_alpha(s, &b->magic_icon, pat, x, y, -1, alpha);
}

/* Text with the engine's black shadow; right > 0 ends it at that column. */
static void magic_text(sf_surface *s, int col, int y, const char *t, uint32_t rgb, int right) {
    int x = MAGIC_COL0 + col * 6 - (right ? text_px_width(t) : 0);
    draw_text(s, x + 1, y - 1, t, 0xFF000000u);
    draw_text(s, x, y - 2, t, rgb);
}

static void draw_magic(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    const sf_pstat *ps = inv->ps;
    const sf_tbd *tbd = b->has_tbd ? &b->tbd : NULL;
    const uint32_t gold = 0xFFE0C080u, olive = 0xFFA0A040u, white = 0xFFE0E0E0u, red = 0xFFE04040u;
    char t[32];
    int tip = -1;
    hud_pattern_nokey(s, &b->status, 6, 0, 0);
    for (int r = 0; r < MAGIC_PER; r++) {
        int sp = inv->magic_page * MAGIC_PER + r, y = MAGIC_Y0 + MAGIC_ROW * r;
        if (sp >= SF_PSTAT_NSPELLS) break;
        hud_pattern_nokey(s, &b->status, 32, 24, y - 3);
        int flag = ps->spell_flags[sp];
        if (!(flag & 1)) continue;
        magic_icon(s, b, sp + 2, 27, y, flag == 3 ? 1000 : 300);
        int base = ps->spell_level[sp];
        int lv = sf_pstat_spell_cast_level(inv->eff, base, inv->power_on);
        sf_spell_params par;
        sf_spell_params_get(tbd, sp, lv, &par);
        /* The name: the table's first line up to its " - <element>" tail
         * (the engine prints names of its own, which are just that). */
        const char *full = sf_spell_name(tbd, sp), *cut = full ? strstr(full, " - ") : NULL;
        char nm[40];
        snprintf(nm, sizeof nm, "%.*s", cut ? (int)(cut - full) : 39, full ? full : "?");
        draw_text(s, 59, y + 8, nm, 0xFF000000u); /* 0x407a60: (0x3a, y + 7) over its shadow */
        draw_text(s, 58, y + 7, nm, gold);
        /* line 1: the level (gold when raised, red when lowered) and its experience */
        magic_text(s, 22, y + 1, sf_tr(i18n, "ui.mg_lv", "Lv."), olive, 0);
        snprintf(t, sizeof t, "%d", lv);
        magic_text(s, 28, y + 1, t, base < lv ? gold : base > lv ? red : white, 1);
        magic_text(s, 29, y + 1, sf_tr(i18n, "ui.mg_exp", "Exp."), olive, 0);
        if (base >= SF_PSTAT_SPELL_LEVEL_MAX) {
            magic_text(s, 34, y + 1, sf_tr(i18n, "ui.mg_max", "Max"), gold, 0);
        } else {
            snprintf(t, sizeof t, "%d", (int)ps->spell_exp[sp]);
            magic_text(s, 36, y + 1, t, white, 1);
            magic_text(s, 36, y + 1, "/", olive, 0);
            snprintf(t, sizeof t, "%d", (int)sf_spell_exp_needed(tbd, sp, base));
            magic_text(s, 40, y + 1, t, white, 1);
        }
        /* line 2: the MP it costs and what it does at that level (the strings' second line: pitch 12 + linespace 1) */
        magic_text(s, 22, y + 14, sf_tr(i18n, "ui.mg_mp", "MP."), olive, 0);
        /* the cost after the worn items' MP reduction (0x44f610), over the table's own value */
        int mp_adj = game_mp_adjust(inv->game, (int)par.mp);
        snprintf(t, sizeof t, "%d", mp_adj);
        magic_text(s, 28, y + 14, t, white, 1);
        if (mp_adj != (int)par.mp) magic_text(s, 28, y + 14, t, mp_adj > (int)par.mp ? red : gold, 1);
        sf_spell_show show = sf_spell_show_of(sp);
        const char *lbl = show == SF_SPELL_SHOW_HEAL_PCT ? sf_tr(i18n, "ui.mg_heal", "Heal.")
                        : show == SF_SPELL_SHOW_DEF_PCT ? sf_tr(i18n, "ui.mg_def", "Def.")
                        : show == SF_SPELL_SHOW_SHIELD_PCT ? sf_tr(i18n, "ui.mg_shield", "Shield.")
                        : show == SF_SPELL_SHOW_REFLECT_PCT ? sf_tr(i18n, "ui.mg_refper", "RefPer.")
                        : sf_tr(i18n, "ui.mg_attack", "Attack.");
        if (show != SF_SPELL_SHOW_NONE) {
            magic_text(s, 29, y + 14, lbl, olive, 0);
            snprintf(t, sizeof t, "%d", (int)par.power);
            magic_text(s, show == SF_SPELL_SHOW_ATTACK ? 40 : 39, y + 14, t, white, 1);
            if (show != SF_SPELL_SHOW_ATTACK) magic_text(s, 39, y + 14, "%", olive, 0);
        }
        if (flag == 3 && mx > 59 && mx < 228 && my >= y + 7 && my < y + 19) tip = sp;
    }
    if (inv->magic_page > 0) hud_pattern(s, &b->status, 69, 17, 336);
    if (inv->magic_page < MAGIC_PAGES - 1) hud_pattern(s, &b->status, 70, 272, 336);
    for (int q = 0; q < SF_PSTAT_NQUICK; q++) {
        int sp = ps->quick[q];
        if (sp >= 0 && sp < SF_PSTAT_NSPELLS && ps->spell_flags[sp] == 3)
            magic_icon(s, b, sp + 2, MAGIC_SLOT_X + 3 + 32 * q, MAGIC_SLOT_Y + 3, 1000);
    }
    /* Over a spell's name: its description, the lines of table 600 + spell. */
    const sf_tbd_table *txt = tip >= 0 && tbd && inv->magic_drag < 0 ? sf_tbd_find(tbd, 600 + tip) : NULL;
    if (txt && txt->rows > 0) {
        /* the engine's text box (0x456550) round the table's rows, in 0xe0 grey */
        enum { TIP_MAX = 40 };
        const char *l[TIP_MAX], *v[TIP_MAX];
        int n = txt->rows < TIP_MAX ? txt->rows : TIP_MAX;
        for (int i = 0; i < n; i++) {
            const char *ln = sf_tbd_get_str(txt, i, 0);
            l[i] = ln ? ln : "";
            v[i] = "";
        }
        sheet_text_box_p(s, mx, my, l, v, n, white);
    }
}

/* A left press on the MAGIC window: the STATUS tab, a spell or a slot to
 * pick up, a page arrow. Returns 1 if the press was the window's. */
static int handle_magic_click(sf_inv *inv, sf_audio *au, int mx, int my) {
    const sf_pstat *ps = inv->ps;
    if (!inv->magic_open || inv->store_open || !has_window(inv) || !ps || mx >= 320 || my >= 412)
        return 0;
    if (!inv->held && my < 37 && mx < 160) { /* the other tab (0x447790: only with an empty hand) */
        inv->magic_open = 0;
        inv->sheet_open = 1;
        audio_play_sfx(au, 0x3a, 0.7f);
        return 1;
    }
    for (int r = 0; r < MAGIC_PER && !inv->held; r++) { /* the rows too need the empty hand */
        int sp = inv->magic_page * MAGIC_PER + r;
        if (sp >= SF_PSTAT_NSPELLS) break;
        if (ps->spell_flags[sp] == 3 && pt_in(mx, my, 24, MAGIC_Y0 - 3 + MAGIC_ROW * r, 32, 32)) {
            inv->magic_drag = sp;
            audio_play_sfx(au, 0x39, 0.7f);
        }
    }
    int turn = pt_in(mx, my, 16, MAGIC_ARROW_Y, 33, 16) ? -1 : pt_in(mx, my, 271, MAGIC_ARROW_Y, 33, 16) ? 1 : 0;
    if (turn && inv->magic_page + turn >= 0 && inv->magic_page + turn < MAGIC_PAGES) {
        inv->magic_page += turn;
        audio_play_sfx(au, 0x3a, 0.7f);
    }
    for (int q = 0; q < SF_PSTAT_NQUICK; q++)
        if (ps->quick[q] != -1 && pt_in(mx, my, MAGIC_SLOT_X + 32 * q, MAGIC_SLOT_Y, 32, 32)) {
            inv->magic_drag = ps->quick[q];
            audio_play_sfx(au, 0x39, 0.7f);
        }
    return 1;
}

/* 0x44b400, in the right-click chain between the SPECIAL ITEM window and the left-half windows: a strip at
 * the bottom left swallows the click (nothing closes, nothing attacks) unless the MAGIC window is up. The
 * engine's boxes are the old bar's: x 0..15 (the switch) and then the eight slots from x 16 with no gaps,
 * 16 px each (26 for the chosen spell), y 392..407 (382..407 for the chosen). The flag it reads (0x48d528)
 * is set once at start and never cleared. */
static int bar_strip_hit(const sf_inv *inv, int mx, int my) {
    if (inv->magic_open || !inv->ps) return 0;
    if (mx >= 0 && mx < 16 && my >= 392 && my < 408) return 1;
    int x = 16;
    for (int q = 0; q < SF_PSTAT_NQUICK; q++) {
        int sp = inv->ps->quick[q], w = 16, top = 392;
        if (sp != -1 && sp == inv->sel_spell) {
            w = 26;
            top = 382;
        }
        if (mx >= x && mx < x + w && my >= top && my < 408) return 1;
        x += w;
    }
    return 0;
}

/* A right press in the left half while the STATUS or MAGIC window is up (0x44a8c0, 0x44a8f0): STATUS
 * closes, silently. MAGIC empties the quick-slot cell under the cursor (clip 0x39 when it held a
 * spell) and stays; anywhere else it closes. Either swallows the press. */
static int handle_left_window_rclick(sf_inv *inv, sf_audio *au, int mx, int my) {
    if (!has_window(inv) || mx >= 320 || my >= 412) return 0;
    if (inv->sheet_open) {
        inv->sheet_open = 0;
        return 1;
    }
    if (!inv->magic_open || !inv->ps) return 0;
    int on_cell = 0;
    for (int q = 0; q < SF_PSTAT_NQUICK; q++)
        if (pt_in(mx, my, MAGIC_SLOT_X + 32 * q, MAGIC_SLOT_Y, 32, 32)) {
            if (inv->ps->quick[q] != -1) {
                inv->ps->quick[q] = -1;
                audio_play_sfx(au, 0x39, 0.7f);
            }
            on_cell = 1;
        }
    if (!on_cell) inv->magic_open = 0;
    return 1;
}

/* Spell `sp` into quick slot `q` (F1 + q); no spell sits in two slots. */
void magic_assign(sf_pstat *ps, int q, int sp) {
    if (q < 0 || q >= SF_PSTAT_NQUICK || sp < 0 || sp >= SF_PSTAT_NSPELLS) return;
    for (int k = 0; k < SF_PSTAT_NQUICK; k++)
        if (ps->quick[k] == sp) ps->quick[k] = -1;
    ps->quick[q] = sp;
}

/* The left button comes up: the spell on the cursor lands on the slot under it. */
void magic_drop(sf_inv *inv, sf_pstat *ps, sf_audio *au, int mx, int my) {
    int sp = inv->magic_drag;
    inv->magic_drag = -1;
    if (sp < 0 || !inv->magic_open) return;
    for (int q = 0; q < SF_PSTAT_NQUICK; q++)
        if (pt_in(mx, my, MAGIC_SLOT_X + 32 * q, MAGIC_SLOT_Y, 32, 32)) {
            magic_assign(ps, q, sp);
            audio_play_sfx(au, 0x3a, 0.7f);
        }
}

/* The STATUS window's MAGIC tab and Change Career button. */
static int handle_sheet_click(sf_inv *inv, sf_audio *au, int mx, int my) {
    if (!inv->sheet_open || inv->store_open || !has_window(inv)) return 0;
    if (my < 37 && mx >= 160 && mx < 320) {
        inv->sheet_open = 0;
        inv->magic_open = 1;
        audio_play_sfx(au, 0x3a, 0.7f);
        return 1;
    }
    if (inv_has_class_offer(inv) && pt_in(mx, my, 17, 64, 96, 16) &&
        sf_pstat_accept_class(inv->ps)) {
        audio_play_sfx(au, 0x40, 0.7f);
        return 1;
    }
    return 0;
}

/* ---- the SPECIAL ITEM window (Status.njp 101, in the item window's place) ----
 * Four lists of 32 px cells, 9 wide, from x 16 (the engine's hit tests):
 * scenario items (2 rows from y 72), collector's items (1 row, y 168),
 * extra items (1 row, y 232) and attribute medicines (2 rows, y 296). An
 * item always sits in the cell Item.Ibn gives it. Only the medicines can be
 * used. The button at the bottom goes back to the item window. */
static const int SPEC_Y[NSPEC] = { 72, 168, 232, 296 };

static int special_item_at(const sf_inv *inv, int mx, int my) {
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list < SPEC_LIST0 || c->list >= SPEC_LIST0 + NSPEC) continue;
        if (pt_in(mx, my, WIN_X + GRID_X + c->gx * CELL, SPEC_Y[c->list - SPEC_LIST0] + c->gy * CELL,
                  item_w(inv->bag[i]) * CELL, item_h(inv->bag[i]) * CELL))
            return i;
    }
    return -1;
}

static void draw_special(sf_surface *s, const sf_inv *inv, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    hud_pattern_nokey(s, &b->status, 101, WIN_X, 0);
    hud_pattern(s, &b->status, pt_in(mx, my, WIN_X + SPEC_BTN_X + spec_btn_dx(), SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H) ? 115 : 114,
                WIN_X + 41 + spec_btn_dx(), 393);
    for (int i = 0; i < inv->bag_count; i++) {
        const sf_cell *c = &inv->bag_at[i];
        if (c->list < SPEC_LIST0 || c->list >= SPEC_LIST0 + NSPEC) continue;
        draw_icon_ex(s, b, inv->bag[i], &inv->bag_st[i], WIN_X + GRID_X + c->gx * CELL,
                     SPEC_Y[c->list - SPEC_LIST0] + c->gy * CELL, item_w(inv->bag[i]) * CELL,
                     item_h(inv->bag[i]) * CELL, 1000, inv->tick);
    }
}

/* The window's own button: back to the item window. */
static int handle_special_click(sf_inv *inv, sf_audio *au, int mx, int my) {
    if (!inv->special_open || inv->open || !has_window(inv) ||
        !pt_in(mx, my, WIN_X + SPEC_BTN_X + spec_btn_dx(), SPEC_BTN_Y, SPEC_BTN_W, SPEC_BTN_H))
        return 0;
    inv->special_open = 0;
    inv->open = 1;
    audio_play_sfx(au, 0x3a, 0.7f);
    return 1;
}

/* An attribute medicine: the alignment point moves a step towards the
 * medicine's pole (the white one: back to the centre). As in the engine it
 * is used up only when the point moved. Returns 1 if it was. */
int game_use_drug(sf_game *g, int i) {
    sf_inv *inv = g->inv;
    if (i < 0 || i >= inv->bag_count || inv->bag[i]->cat != SF_ITEM_CONSUMABLE) return 0;
    if (!sf_pstat_align_shift(g->ps.stats, inv->bag[i]->align_pole, inv->bag[i]->align_step)) return 0;
    inv_remove(inv, i);
    game_player_stats(g, NULL);
    return 1;
}

/* ---- the bar's Magic/Attack menu ----
 * The engine's layout: the eight quick slots as 16 px icons at y 392, a
 * 4 px gap before each group of four; the slot picked for the right button
 * shows its 26 px icon from y 382 instead; then the attack icon the same
 * way. It starts at x 224, at 344 beside a window on the left and at 124
 * beside one on the right, and is hidden when both halves are covered
 * (OpenSF: kept between the two when a wide screen leaves room, and left
 * where it is when the windows do not reach it).
 * Draws the menu (s != NULL) and returns what (mx, my) is on: 0..7 a slot
 * with a usable spell, 8 the attack icon, -2 an empty slot, -1 nothing. */
int magic_bar_walk(sf_surface *s, const sf_inv *inv, int mx, int my) {
    const sf_item_bank *b = inv->bank;
    if (!b || !b->has_magic || !inv->ps || inv->shop || inv->full_window) return -1; /* 0x404ee0: view mode 0x11 draws no bar */
    /* OpenSF: it only slides for a window that would really cover it, so on a
     * wide screen, where the windows leave its place free, it stays put */
    int rest = (SCREEN_W - 640) / 2 + 224;
    int left = (inv->sheet_open || inv->magic_open || inv->store_open || inv->map_open) && rest < 320;
    int right = (inv->open || inv->special_open) && rest + MAGIC_BAR_W > WIN_X;
    int x = left && right ? (WIN_X - 320 >= 184 ? 324 : -1) : left ? 344 : right ? WIN_X - 196
          : rest;
    int hit = -1;
    if (x < 0) return -1;
    for (int q = 0; q < SF_PSTAT_NQUICK; q++) {
        int sp = inv->ps->quick[q], w = 16;
        if (q % 4 == 0) x += 4;
        if (sp < 0 || sp >= SF_PSTAT_NSPELLS || inv->ps->spell_flags[sp] != 3) {
            if (s) hud_pattern(s, &b->magic_bar, 3, x, 392);
            if (pt_in(mx, my, x, 392, 16, 16)) hit = -2;
        } else if (sp == inv->sel_spell) {
            w = 26;
            if (s) magic_icon(s, b, sp + 2, x, 382, 1000);
            if (pt_in(mx, my, x, 382, 26, 26)) hit = q;
        } else {
            if (s) hud_pattern(s, &b->magic_bar, sp + 4, x, 392);
            if (pt_in(mx, my, x, 392, 16, 16)) hit = q;
        }
        x += w;
    }
    /* 0x447570: with the plain attack chosen the big icon is drawn, but only its 16 x 16 corner at y 392
     * answers (a click drops to magic mode with no spell); with a spell chosen, or none, the small icon is
     * drawn and a 26 x 26 box at y 382 answers (a click chooses the attack) */
    if (inv->sel_spell < 0 && !inv->mag_none) {
        if (s) magic_icon(s, b, 0, x + 4, 382, 1000);
        if (pt_in(mx, my, x + 4, 392, 16, 16)) hit = 8;
    } else {
        if (s) hud_pattern(s, &b->magic_bar, 2, x + 4, 392);
        if (pt_in(mx, my, x + 4, 382, 26, 26)) hit = 8;
    }
    return hit;
}

/* ---- Increased-Power Mode ----
 * The engine counts the player's kills; at 50 (30 with the extra item
 * "Sprit Stone" carried) the bar's button blinks and P or a click on it
 * spends the count for 900 ticks of: walk and attack speed at their top
 * step, spells cast two levels higher, defense against blows 12/10, a hum
 * (clip 0x4c) every 15 ticks and animation 500 (Powerup.caf) on the
 * player. Berserker cannot be cast meanwhile. Not done here: a hunter's
 * one-in-three special attack. */
int game_power_ready(const sf_game *g) {
    const sf_inv *inv = g->inv;
    int stone = 0;
    for (int i = 0; i < inv->bag_count; i++)
        stone |= inv->bag_at[i].list == SPEC_LIST0 + 2 && inv->bag[i]->cat == SF_ITEM_MISC &&
                 inv->bag[i]->id == SF_POWER_STONE_ID;
    return sf_pstat_power_ready(g->power_charge, stone);
}

int game_power_on(sf_game *g) {
    if (!game_power_ready(g)) return 0;
    if (g->buff_berserk) { /* activating Power Mode ends Berserker (0x441c00 / 0x4451xx) */
        g->buff_berserk = 0;
        game_player_stats(g, NULL);
    }
    g->power_charge = 0;
    g->power_ticks = SF_POWER_TICKS;
    if (g->net_mode) pnet_power();
    g->power_flash = 5;
    return 1;
}

void game_power_tick(sf_game *g, sf_audio *au) {
    if (g->power_flash) g->power_flash--;
    /* The aura drawers run once per player tick, before the effects of that tick can switch one on or off, and
     * step their own counter after the draw. */
    const int on[5] = { g->power_ticks, g->buff_berserk, g->buff_eshield, g->buff_mshield, g->buff_counter };
    for (int i = 0; i < 5; i++) g->aura_show[i] = on[i] ? ++g->aura_t[i] : 0;
    if (!g->power_ticks) return;
    if (g->power_ticks % 15 == 0 && au) audio_play_sfx(au, 0x4c, 0.5f);
    g->power_ticks--;
}

/* What the bar and the windows show of the game's state. */
void game_show(sf_game *g, int sel_spell, int idle) {
    sf_inv *inv = g->inv;
    inv->sel_spell = sel_spell;
    inv->full_window = g_win.missions || g_win.help || g->card_on;
    inv->map_open = g->map_open || g_win.warp; /* what covers the left half */
    inv->power_ready = game_power_ready(g);
    inv->power_on = g->power_ticks > 0;
    inv->power_flash = g->power_flash;
    inv->unlock_on = g->unlock_sw != 0 && idle;
    for (int i = 0; i < 3; i++) {
        inv->aura_on[i] = g->aura_show[i] > 0;
        inv->aura_t[i] = g->aura_show[i] - 1;
    }
    for (int i = 0; i < 2; i++) {
        inv->shield_on[i] = g->aura_show[3 + i] > 0;
        inv->shield_t[i] = g->aura_show[3 + i] - 1;
        inv->shield_asset[i] = inv->shield_on[i] && g->w ? get_opt_asset(g->w, g->gamedir, 11000240 + 10 * i) : -1;
    }
}

/* Key 1..8 or a click on the bar: uses the item in that belt pocket. As in
 * the engine, one of the same kind in the backpack is spent first, so the
 * pocket stays filled. Returns 1 if the pocket held something. */
int belt_use(sf_inv *inv, sf_audio *au, int *php, int pmax_hp, int slot) {
    int n = belt_item(inv, slot);
    if (n < 0) return 0;
    const sf_item *used = inv->bag[n];
    sf_econ_state used_st = inv->bag_st[n];
    /* 0x44a5f0: the pocket's item is the one used; when it took effect a twin from the backpack
     * is spent in its place, else the pocket's own item. (Trading does not turn this into a sale.) */
    if (use_consumable(inv, au, php, pmax_hp, used, &used_st)) {
        int twin = n;
        for (int i = 0; i < inv->bag_count; i++)
            if (inv->bag_at[i].list == 0 && inv->bag[i] == used) { twin = i; break; }
        inv_spend(inv, twin);
    }
    if (g_opt.belt_press && slot >= 0 && slot < BELT_W * BELT_H) {
        inv->belt_press[slot] = BELT_PRESS_TICKS;
        inv->belt_press_it[slot] = used;
        inv->belt_press_st[slot] = used_st;
    }
    return 1;
}

void belt_press_tick(sf_inv *inv) {
    for (int i = 0; i < BELT_W * BELT_H; i++)
        if (inv->belt_press[i] > 0) inv->belt_press[i]--;
}

/* ---- The compass and the area's name ----
 * SETCOMPASSES names the area and starts a clock at 0; every scenario does it
 * on entry (and on its stairs). Each 33 ms tick the engine draws animation
 * 501 (compasses.Caf, chart 8, n = 8 frames) at (0, 0) on frame min(clock,
 * n - 1) and the name at (108, 32) in (224, 224, 224) over its shadow; the
 * cells are added to the screen at 400..1000 per mille of their own. Full
 * strength until tick n + 150, then gone over the next 30. Nothing after
 * that, except while the MENU is up: last frame and name at full strength.
 * Its layer is 16 and the windows' 14: drawn under them (a higher layer comes first). */
enum { COMPASS_HOLD = 150, COMPASS_FADE = 30 };

compass_state g_compass = { .t = -1, .shown = -1 };

/* RKC_UPDIB::SetStringsPacket: a line break goes back to x and down by the 12 px cell plus the call's own extra. */
static void draw_lines(sf_surface *s, int x, int y, int pitch, const char *txt, uint32_t col, int alpha) {
    for (; *txt; y += pitch) {
        char row[256];
        const size_t n = strcspn(txt, "\n");
        snprintf(row, sizeof row, "%.*s", (int)n, txt);
        draw_text_alpha(s, x, y, row, col, alpha);
        txt += n + (txt[n] == '\n');
    }
}

/* SETCOMPASSES: `name` may be NULL (the map's area name). */
void compass_show(const char *name) {
    /* as the script has it: a name can take two lines ("Remains of Reincarnation,\n Big Hall Entrance") */
    snprintf(g_compass.name, sizeof g_compass.name, "%s", name ? name : "");
    g_compass.t = 0;
}

/* 0x4121e0, after the tick's scripts: the clock's value is drawn, then it goes up. */
void compass_tick(const sf_item_bank *ib) {
    int n = ib->has_compass ? caf_len(&ib->compass_caf, 0, 8) : 8;
    g_compass.shown = g_compass.t;
    if (g_compass.t >= 0 && ++g_compass.t >= n + COMPASS_HOLD + COMPASS_FADE) g_compass.t = -1;
}

void draw_compass(sf_surface *s, const sf_item_bank *ib, const char *area) {
    int n = ib->has_compass ? caf_len(&ib->compass_caf, 0, 8) : 8;
    int t = g_compass.shown, frame = t < 0 || t >= n ? n - 1 : t, alpha = 1000;
    if (t < 0 && !g_compass.menu) return;
    if (t >= n + COMPASS_HOLD) alpha = (n - t + COMPASS_HOLD + COMPASS_FADE) * 1000 / COMPASS_FADE;
    if (alpha <= 0) return;
    if (ib->has_compass) {
        const sf_caf_chart *ch = &ib->compass_caf.anims[0].charts[8];
        for (int l = 0; l < ch->nlayers; l++) {
            if (frame >= ch->layers[l].ncells) continue;
            const sf_caf_cell *c = &ch->layers[l].cells[frame];
            int a = c->trans * alpha / 1000; /* the cell's own share of the packet's */
            if (c->status & SF_CELL_ADD) sf_draw_pattern_add(s, &ib->compass, c->object, 0, 0, -1, a, NULL);
            else sf_draw_pattern_alpha(s, &ib->compass, c->object, 0, 0, -1, a);
        }
    }
    const char *txt = g_compass.name[0] ? g_compass.name : area;
    draw_lines(s, 109, 33, 13, txt, 0xFF000000u, alpha);
    draw_lines(s, 108, 32, 13, txt, 0xFFE0E0E0u, alpha);
}

/* The title box of the map window (0x40d4d0, last packets): the area-name buffer (+0xa804, the
 * compass's text) in a black box of alpha 500 from (68, 46) to (6 n + 70, 66) and the text over its
 * shadow at (72, 50) / (73, 51), (224, 224, 224); n counts every byte, the line breaks too. An empty buffer still draws the empty box. */
void draw_map_title(sf_surface *s, const char *area) {
    const char *txt = g_compass.name[0] ? g_compass.name : area;
    int tw = text_px_width(txt);
    blend_rect_alpha(s, 0x44, 0x2e, tw + 0x46 - 0x44 + 1, 0x42 - 0x2e + 1, 0xFF000000u, 500);
    draw_lines(s, 0x49, 0x33, 13, txt, 0xFF000000u, 1000);
    draw_lines(s, 0x48, 0x32, 13, txt, 0xFFE0E0E0u, 1000);
}

const sf_game *g_hud;

static int handle_belt_click(sf_inv *inv, const sf_surface *s, sf_audio *au, int32_t *gold,
                             int *php, int pmax_hp, int mx, int my, int button, uint64_t now_ms) {
    int slot = hud_belt_at(s, mx, my);
    if (slot < 0) return 0;
    if (button == SDL_BUTTON_RIGHT) {
        if (!inv->held) belt_use(inv, au, php, pmax_hp, slot);
        return 1;
    }
    if (button != SDL_BUTTON_LEFT) return 1;
    if (!inv->held) {
        int n = belt_item(inv, slot);
        if (n >= 0) {
            inv->held = inv->bag[n];
            inv->held_st = inv->bag_st[n];
            inv->held_shop = NULL;
            record_dbl(inv, now_ms, mx, my, DBL_BELT, slot % BELT_W, slot / BELT_W);
            inv_remove(inv, n);
            audio_play_sfx(au, item_move_sfx(inv->held, 0), 0.7f);
        }
        return 1;
    }
    if (is_dbl_click(inv, now_ms, mx, my, DBL_BELT) && !inv->held_shop) {
        inv->dbl_ms = 0;
        if (use_consumable(inv, au, php, pmax_hp, inv->held, &inv->held_st))
            dbl_spent(inv, 1);
        else
            dbl_restore_cell(inv, 1, inv->dbl_a, inv->dbl_b);
        return 1;
    }
    list_place_or_swap(inv, au, gold, 1, slot % BELT_W, slot / BELT_W);
    return 1;
}

const sf_item *ui_hovered_item(int sw, int sh, const sf_inv *inv, const sf_ui_layout *ui,
                                      int mx, int my, const sf_econ_state **out_st, int *out_shop) {
    if (out_st) *out_st = NULL;
    if (out_shop) *out_shop = 0;
    if (!inv || mx < 0 || my < 0) return NULL;
    /* the item window's and the shop's tooltips are asked with an item in the hand too (0x408cf0, 0x408f50); the
     * storage lists' (0x409000, 0x4090b0) are not */
    if (inv->shop) {
        int r = shop_row_at(inv, ui, mx, my);
        if (r >= 0) {
            if (out_st) *out_st = &inv->shop->st[r];
            if (out_shop) *out_shop = 1;
            return inv->shop->stock[r];
        }
    }
    if (inv->store_open && !inv->held && pt_in(mx, my, STORE_GX, STORE_GY, STORE_W * CELL, STORE_H * CELL)) {
        int list = store_list(inv);
        int n = list_item_at(inv, list, (mx - STORE_GX) / CELL, (my - STORE_GY) / CELL);
        if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
    }
    if (inv->open && has_window(inv)) {
        int wx = sw - 320;
        for (int i = 0; i < NEQ_BOX; i++)
            if (inv->eq[EQ_BOX[i].slot] &&
                pt_in(mx, my, wx + EQ_BOX[i].x, EQ_BOX[i].y, EQ_BOX[i].w, EQ_BOX[i].h)) {
                if (out_st) *out_st = &inv->eq_st[EQ_BOX[i].slot];
                return inv->eq[EQ_BOX[i].slot];
            }
        if (mx >= wx + GRID_X && my >= GRID_Y &&
            mx < wx + GRID_X + PACK_W * CELL && my < GRID_Y + PACK_H * CELL) {
            int n = pack_item_at(inv, (mx - wx - GRID_X) / CELL, (my - GRID_Y) / CELL);
            if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
        }
    }
    if (inv->special_open && !inv->open && !inv->shop && has_window(inv)) {
        int n = special_item_at(inv, mx, my);
        if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
    }
    /* The original has no tooltip for the belt: 0x409160 is asked by the item window, the special items, the shop and
     * the two storage lists only (confirmed 2026-12-22, c03020002). */
    if (OSF_X(belt_tip) && inv->bank && inv->bank->has_hud && !inv->held) {
        for (int i = 0; i < BELT_W * BELT_H; i++) {
            int bx, by;
            hud_belt_slot(i, &bx, &by);
            if (pt_in(mx, my, (sw - 640) / 2 + bx, sh - HUD_H + by, 24, 24)) {
                int n = belt_item(inv, i);
                if (n >= 0) { if (out_st) *out_st = &inv->bag_st[n]; return inv->bag[n]; }
            }
        }
    }
    return NULL;
}

static int find_opt_asset(const sf_world *w, int32_t id) {
    for (int i = 0; i < w->n_opt_cache; i++)
        if (w->opt_cache[i].char_id == id) return i;
    return -1;
}

/* Magic Shield's or Counter Burst's option object on a player's spot, `t` ticks old. */
static int shield_actor(const sf_world *w, int asset, int t, int32_t x, int32_t y, sf_actor *out) {
    if (asset < 0 || asset >= w->n_opt_cache || w->opt_cache[asset].caf.nanims < 1) return 0;
    const char_assets *ca = &w->opt_cache[asset];
    const int len = caf_len(&ca->caf, 0, 8);
    *out = (sf_actor){
        .x = x, .y = y,
        .rect = { -81, -81, -81, -81 },
        .caf = &ca->caf, .sprites = &ca->sprites,
        .shadow = ca->has_shadow ? &ca->shadow : NULL,
        .anim = 0, .dir = 8,
        .frame = len > 0 ? ((ca->caf.anims[0].status & 1) ? t % len : t < len ? t : len - 1) : 0,
    };
    return 1;
}

/* The sf_actor each kind of thing the cursor can pick is drawn with: render_frame draws these and
 * find_hover tests the very same sprites (the engine's pick tests the pattern pixels the object is
 * drawn from, RKC_RPGSCRN 0x10006350). Each returns 0 when the thing has nothing to draw. */
int pick_actor_npc(const sf_world *w, const npc_t *n, sf_actor *out) {
    const char_assets *ca = &w->npc_cache[n->asset_idx];
    const sf_mct_char *mc = (n->mct_idx >= 0 && n->mct_idx < w->mct.nnpcs &&
                             w->mct.npcs[n->mct_idx].has_layers)
                            ? &w->mct.npcs[n->mct_idx] : NULL;
    int nanim, nframe;
    npc_pose(n, &ca->caf, &nanim, &nframe);
    *out = (sf_actor){
        .x = n->x, .y = n->y,
        .rect = { n->rect[0], n->rect[1], n->rect[2], n->rect[3] }, /* SetObject sorts by the object's box +0x20 (0x45d6b8) */
        .caf = &ca->caf, .sprites = &ca->sprites,
        .shadow = ca->has_shadow ? &ca->shadow : NULL,
        .anim = nanim, .dir = n->dir, .frame = nframe,
        .layer_mask = mc ? mc->layer_mask : 0, .is_player = 0,
        .layer_tint = mc ? mc->layer_tint : NULL,
        .nlayer_tint = mc ? SF_MCT_NLAYERS : 0,
    };
    return 1;
}

int pick_actor_enemy(const sf_world *w, const enemy_t *e, sf_actor *out) {
    if (e->asleep && e->state != ST_DEAD) return 0; /* its state function, which draws it, did not run */
    const char_assets *ca = &w->enemy_cache[e->asset_idx];
    int len = caf_len(&ca->caf, e->anim, e->dir);
    int fr = (int)e->anim_t;
    if (e->state == ST_DEAD) {
        if (fr >= len) fr = len - 1;
    } else {
        fr %= len;
    }
    const sf_mct_char *mc = (e->mct_idx >= 0 && e->mct_idx < w->mct.nenemies &&
                             w->mct.enemies[e->mct_idx].has_layers)
                            ? &w->mct.enemies[e->mct_idx] : NULL;
    *out = (sf_actor){
        .x = e->x, .y = e->y,
        .dx = (e->shake_draw & 1) ? 10 : -10, .dy = (e->shake_draw & 1) ? -10 : 10, /* every state draws so (0x45ab82..) */
        .rect = { e->rect[0], e->rect[1], e->rect[2], e->rect[3] }, /* sorted by its box +0x20 (SetObject 0x45abcc) */
        .caf = &ca->caf, .sprites = &ca->sprites,
        .shadow = ca->has_shadow ? &ca->shadow : NULL,
        .anim = e->anim, .dir = e->dir, .frame = fr,
        .layer_mask = mc ? mc->layer_mask : 0, .is_player = 0,
        .layer_tint = mc ? mc->layer_tint : NULL,
        .nlayer_tint = mc ? SF_MCT_NLAYERS : 0,
        .grey = (e->state == ST_HIT || e->anim == E_ANIM_HIT) && e->mark == SF_MARK_FREEZE, /* its last tick too */
        .alpha = e->state == ST_DEAD ? e->fade : 0,
    };
    return 1;
}

int pick_actor_partner(const partner_t *pt, sf_actor *out) {
    if (!pt->active || pt->asleep || pt->ca.caf.nanims <= 0) return 0;
    int32_t h = pt->ai.obj_half;
    int len = caf_len(&pt->ca.caf, pt->anim, pt->dir);
    *out = (sf_actor){
        .x = pt->x, .y = pt->y, .dx = pt->draw_dx, .dy = pt->draw_dy, /* (-10, +10), 0x45fff0.. */
        /* sorted by its object box +0x20 (SetObject 0x4603a5): the stat block's, or a leap's blow box */
        .rect = { h ? -h : SF_PT_RECT[0], h ? -h : SF_PT_RECT[1], h ? h : SF_PT_RECT[2], h ? h : SF_PT_RECT[3] },
        .caf = &pt->ca.caf, .sprites = &pt->ca.sprites,
        .shadow = pt->ca.has_shadow ? &pt->ca.shadow : NULL,
        .anim = pt->anim, .dir = pt->dir, .frame = len > 0 ? ((int)pt->anim_t) % len : 0,
        .layer_mask = pt->ai.streak ? 0x7u : 0x3u, .is_player = 0, .tint = pt->look.tint,
    };
    return 1;
}

int pick_actor_sobj(const sf_world *w, const sobj_t *so, sf_actor *out) {
    const char_assets *ca = &w->obj_cache[so->asset_idx];
    int fr = so->anim_or_pat;
    int anim = 0;
    if (so->is_anim) {
        anim = so->anim_or_pat;
        /* 0x45ddd0: drawn with the scenery's facing (+0x10), counted by chart 8's length; a chart that
         * does not loop (animation status bit 0) holds its last frame */
        int len = caf_len(&ca->caf, anim, 8);
        int m = anim >= 0 && anim < ca->caf.nanims && ca->caf.anims[anim].charts[8].frames > 0
                    ? ca->caf.anims[anim].charts[8].frames : len;
        fr = so->anim_t < 1.0f ? 0 : (int)so->anim_t - 1; /* drawn, then counted (0x45ddd0) */
        if (anim >= 0 && anim < ca->caf.nanims && !(ca->caf.anims[anim].status & 1))
            fr = fr >= m ? m - 1 : fr;
        else
            fr %= len;
    }
    *out = (sf_actor){
        .x = so->x, .y = so->y,
        .rect = { so->rect_empty ? 0 : so->rect[0], so->rect_empty ? 0 : so->rect[1], /* jet nozzles: the puff 20009 sorts after them */
                  so->rect_empty ? 0 : so->rect[2], so->rect_empty ? 0 : so->rect[3] },
        .caf = so->is_anim ? &ca->caf : NULL,
        .sprites = &ca->sprites,
        .shadow = ca->has_shadow ? &ca->shadow : NULL,
        .anim = anim, .dir = so->is_anim ? so->dir : 0, .frame = fr,
        .tint = so->tint[0] != 1000 || so->tint[1] != 1000 || so->tint[2] != 1000 ? so->tint : NULL,
        .layer_mask = 0, .is_player = 0, .floor = so->floor, .nopick = !so->mean,
        .alpha = so->trans > 1000 ? 1000 : so->trans, /* the object's opacity, 1..999 translucent (0 draws nothing) */
        .height = so->height, /* SetHeight(+0xe4) */
        .add = (so->blend & 0x10) != 0,    /* status 0x10: added to the screen (the glow sprites) */
        .fadeable = !so->floor && !(so->blend & 0x2000), /* 0x4032c0: class 0 with +0xe0 != 1 */
    };
    return 1;
}

int pick_actor_drop(const sf_item_bank *ib, const drop_t *d, sf_actor *out) {
    if (!d->item || d->model_idx < 0 || !ib) return 0;
    const char_assets *ca = &ib->models[d->model_idx];
    if (!ca->loaded) return 0;
    int anim = d->item->ground_pat;
    int dir = 0, fr = 0;
    if (d->is_anim) {
        if (anim < 0 || anim >= ca->caf.nanims) return 0;
        dir = 8; /* 0x458930: chart 8, frame 0, as render_frame draws it */
        fr = 0;
    } else {
        if (anim < 0 || anim >= ca->sprites.npatterns) return 0;
        fr = anim;
        anim = 0;
    }
    *out = (sf_actor){
        .x = d->x, .y = d->y,
        .rect = { -20, -20, 19, 19 },
        .caf = d->is_anim ? &ca->caf : NULL,
        .sprites = &ca->sprites,
        .shadow = ca->has_shadow ? &ca->shadow : NULL,
        .anim = anim, .dir = dir, .frame = fr,
        .layer_mask = 0, .is_player = 0,
    };
    return 1;
}

/* The colour a name is drawn in: the Mct's R, G, B after the name (0x40ee70). */
/* The four bytes land as one dword at the object's +0xbc (0x428296) and the tag passes +0xbe, +0xbd, +0xbc as
 * R, G, B (0x40f652): the file holds B, G, R (a shipped 80c0e0 is the Warehouse's gold, 224, 192, 128). */
static uint32_t mct_rgb(const uint8_t rgba[4]) {
    return 0xFF000000u | (uint32_t)rgba[2] << 16 | (uint32_t)rgba[1] << 8 | rgba[0];
}

static void (*g_prehud)(sf_surface *, void *);
static void *g_prehud_arg;
/* The item and STATUS tooltips (0x456550 text boxes) are drawn over the game's arrow in the original (2026-12-14:
 * the box's shade covers the arrow's tip): render_frame keeps the request and, with g_tip_defer set, the caller
 * draws it after the arrow with ui_draw_tooltip. */
static struct tip_req {
    const sf_inv *inv;
    const sf_i18n *i18n;
    const sf_item *hit;
    const sf_econ_state *hst;
    int hshop, sheet, mx, my;
} g_tip;
int g_tip_defer;

void ui_draw_tooltip(sf_surface *s) {
    if (g_tip.hit) {
        draw_item_tooltip(s, g_tip.inv, g_tip.i18n, g_tip.hit, g_tip.hst, g_tip.hshop, g_tip.mx, g_tip.my);
        draw_compare_tip(s, g_tip.inv, g_tip.i18n, g_tip.hit, g_tip.hst);
    } else if (g_tip.sheet) draw_sheet_tooltip(s, g_tip.inv, g_tip.i18n, g_tip.mx, g_tip.my);
}

/* ---- OpenSF extra: camera zoom (play.h) ---- */
zoom_view g_zv;
int g_zoom;

void zoom_step(int step) {
    g_zoom += step;
    if (g_zoom < ZOOM_MIN) g_zoom = ZOOM_MIN;
    if (g_zoom > 2) g_zoom = 2;
}

void zoom_size(int sw, int sh, int *vw, int *vh) {
    int z = OSF_X(zoom) ? g_zoom : 0;
    *vw = sw;
    *vh = sh;
    if (z == 1) { *vw = sw * 2 / 3; *vh = sh * 2 / 3; }
    if (z == 2) { *vw = sw / 2; *vh = sh / 2; }
    if (z < 0) { *vw = sw << -z; *vh = sh << -z; }
}

void zoom_mouse(int *cam_x, int *cam_y, int *mx, int *my) {
    if (g_zv.vw == g_zv.sw && g_zv.vh == g_zv.sh) return;
    *cam_x += g_zv.dx;
    *cam_y += g_zv.dy;
    *mx = *mx * g_zv.vw / g_zv.sw;
    *my = *my * g_zv.vh / g_zv.sh;
}

/* The frame's view: its size, and the camera shift that keeps the pivot (the player's screen point) in place. */
static void zoom_frame(int sw, int sh, int cam_x, int cam_y, int pvx, int pvy, int shot) {
    int vw, vh;
    zoom_size(sw, sh, &vw, &vh);
    if (shot) vw = sw, vh = sh; /* the save's picture is the 1:1 world */
    if (pvx < 0) pvx = 0;
    if (pvx > sw) pvx = sw;
    if (pvy < 0) pvy = 0;
    if (pvy > sh) pvy = sh;
    g_zv = (zoom_view){ sw, sh, vw, vh, pvx - pvx * vw / sw, pvy - pvy * vh / sh };
    if (vw >= 4 * sw) { /* a whole number of screen pixels: the world's reduced picture is kept between frames (sf_draw_zoomed) */
        const int n = vw / sw;
        g_zv.dx -= ((cam_x + g_zv.dx) % n + n) % n;
        g_zv.dy -= ((cam_y + g_zv.dy) % n + n) % n;
    }
}

typedef struct { sf_surface *s; const sf_surface *v; } zoom_job;
static void zoom_mean_rows(void *arg, int y0, int y1) {
    const zoom_job *j = arg;
    const sf_surface *s = j->s, *v = j->v;
    const int n = v->w / s->w, sh = n == 2 ? 2 : n == 4 ? 4 : 6; /* log2(n * n) */
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < s->w; x++) {
            uint32_t rb = 0, g = 0; /* 64 values of 8 bits fit the 16 bits each channel has */
            for (int k = 0; k < n; k++) {
                const uint32_t *p = v->px + (long)(y * n + k) * v->pitch + x * n;
                for (int i = 0; i < n; i++) { rb += p[i] & 0xFF00FFu; g += p[i] >> 8 & 0xFFu; }
            }
            s->px[(long)y * s->pitch + x] = 0xFF000000u | (rb >> sh & 0xFF00FFu) | (g >> sh) << 8;
        }
}
static void view_clear_rows(void *arg, int y0, int y1) {
    const sf_surface *v = arg;
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < v->w; x++) v->px[(long)y * v->pitch + x] = 0xFF000000u;
}

/* The view scaled onto the screen, nearest pixel: screen x shows view x * vw / sw (zoom_mouse's map). */
static void zoom_blit(sf_surface *s, const sf_surface *v) {
    static int col[1920];
    if (v->w > s->w) { /* zoomed out: the mean of each n x n block, or most pixels would be lost */
        zoom_job j = { s, v };
        par_rows(s->h, zoom_mean_rows, &j);
        return;
    }
    for (int x = 0; x < s->w && x < 1920; x++) col[x] = x * v->w / s->w;
    for (int y = 0; y < s->h; y++) {
        const uint32_t *src = v->px + (long)(y * v->h / s->h) * v->pitch;
        uint32_t *dst = s->px + (long)y * s->pitch;
        for (int x = 0; x < s->w && x < 1920; x++) dst[x] = src[col[x]];
    }
}

void render_set_prehud(void (*fn)(sf_surface *, void *), void *arg) {
    g_prehud = fn;
    g_prehud_arg = arg;
}

/* Does option object `a` have a higher number than `b`? (see render_frame) */
static int missile_after(const missile_t *a, const missile_t *b) {
    if (a->born != b->born) return a->born > b->born;
    if (a->kind == MS_FX && b->kind == MS_FX && !a->by_pass && !b->by_pass && a->record != b->record) return a->record < b->record;
    return a->serial > b->serial;
}

void render_frame(sf_surface *s, const sf_world *w, const sf_item_bank *ib,
                         const char_assets *pl, const sf_inv *inv,
                         int32_t px, int32_t py, int pdir, int panim, int pframe,
                         uint32_t weapon_layer, int php, int pmax_hp,
                         const sf_wp *path, int path_n, int path_i,
                         int cam_x, int cam_y, int show_objs, int show_judge,
                         float pulse, const sf_audio *au, const sf_ui_layout *ui,
                         const sf_i18n *i18n, const sf_dlg *dlg,
                         int hover_kind, int hover_idx, int mx, int my, const partner_t *pt) {
    g_sort_crowd = OSF_X(fix_crowd);
    g_sort_props = OSF_X(fix_props);
    sf_surface view = *s, *const ws = &view; /* the world's layer: the screen itself unless zoomed */
    int wcx = cam_x, wcy = cam_y, wmx = mx, wmy = my;
    int tiled = 0; /* far out: the world goes straight to the screen, reduced n times (sf_draw_zoomed); else 0 */
    {
        int ppx, ppy;
        sf_obl_world_to_pixel(px, py, &ppx, &ppy);
        zoom_frame(s->w, s->h, cam_x, cam_y, ppx - cam_x, ppy - cam_y, g_world_shot_want);
        if (g_zv.vw >= 4 * s->w && show_objs && !show_judge) tiled = g_zv.vw / s->w;
        if (!tiled && (g_zv.vw != s->w || g_zv.vh != s->h)) {
            static uint32_t *zbuf;
            static size_t zcap;
            size_t need = (size_t)g_zv.vw * (size_t)g_zv.vh;
            if (need > zcap) {
                uint32_t *nb = realloc(zbuf, need * sizeof *nb);
                if (nb) { zbuf = nb; zcap = need; }
            }
            if (need <= zcap) view = (sf_surface){ zbuf, g_zv.vw, g_zv.vh, g_zv.vw };
            else g_zv = (zoom_view){ s->w, s->h, s->w, s->h, 0, 0 };
        }
        zoom_mouse(&wcx, &wcy, &wmx, &wmy);
    }
    const sf_par_fn par = ws->w > s->w ? par_rows : NULL; /* threads only for a zoomed-out view */
    if (par) par(ws->h, view_clear_rows, ws);
    else if (!tiled) view_clear_rows(ws, 0, ws->h);

    sf_actor actors[2 + MAX_NPCS + MAX_ENEMIES + MAX_MISSILES + MAX_SOBJS + 2 * MAX_DROPS + 6 + 3 + 6 + 15 + 16 + 4];
    int nactors = 0;
    int hl = -1; /* the actor the pick names: 0x40ee70 brightens it (below) */
    int16_t portal_tint[4][3];

    int16_t ptint[PLAYER_NLAYERS][3];
    uint32_t pmask = player_layers(inv, panim, weapon_layer, ptint);
    actors[nactors++] = (sf_actor){
        .x = px, .y = py,
        .dx = w->player_dx, .dy = -w->player_dx, /* every state of 0x4351f0.. draws at (x + 10 i, y - 10 i) */
        .rect = { -80, -80, 79, 79 },
        .caf = &pl->caf,
        .sprites = &pl->sprites,
        .shadow = pl->has_shadow ? &pl->shadow : NULL,
        .anim = panim, .dir = pdir, .frame = pframe,
        .layer_mask = pmask,
        .is_player = 1,
        .grey = w->player_grey,
        .layer_tint = ptint,
        .nlayer_tint = PLAYER_NLAYERS,
    };

    for (int i = 0; i < 3; i++) { /* the other players of a network game */
        if (!w->remote[i].active || !w->remote[i].ca) continue;
        const char_assets *rc = w->remote[i].ca;
        int16_t rtint[PLAYER_NLAYERS][3];
        static int16_t rtint_keep[3][PLAYER_NLAYERS][3];
        uint32_t rmask = player_layers(w->remote[i].inv, w->remote[i].anim, 0, rtint); /* the worn items of info 0xd */
        memcpy(rtint_keep[i], rtint, sizeof rtint);
        if (hover_kind == 6 && hover_idx == i) hl = nactors;
        actors[nactors++] = (sf_actor){
            .x = w->remote[i].x, .y = w->remote[i].y,
            .dx = w->remote[i].dx, .dy = -w->remote[i].dx, .grey = w->remote[i].grey,
            .rect = { -80, -80, 79, 79 },
            .caf = &rc->caf, .sprites = &rc->sprites,
            .shadow = rc->has_shadow ? &rc->shadow : NULL,
            .anim = w->remote[i].anim, .dir = w->remote[i].dir, .frame = w->remote[i].frame,
            .layer_mask = rmask, .is_player = 1,
            .layer_tint = rtint_keep[i], .nlayer_tint = PLAYER_NLAYERS,
        };
    }

    for (int i = 0; i < MAX_NPCS; i++) {
        const npc_t *n = &w->npcs[i];
        if (!n->active || !n->shown) continue;
        if (hover_kind == 2 && hover_idx == i) hl = nactors;
        pick_actor_npc(w, n, &actors[nactors++]);
    }

    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &w->enemies[i];
        if (!e->active || e->hole) continue; /* a bodiless enemy has nothing to draw */
        if (pick_actor_enemy(w, e, &actors[nactors])) {
            if (hover_kind == 1 && hover_idx == i) hl = nactors;
            nactors++;
        }
    }

    for (int o = 0; o < 4; o++) { /* the companion, then those of the other players of a network game */
        const partner_t *pc = pt;
        if (o) {
            if (!w->rpartner[o - 1].active || !w->actor[w->rpartner[o - 1].slot]) continue;
            pc = &w->actor[w->rpartner[o - 1].slot]->partner;
        }
        if (pc && pick_actor_partner(pc, &actors[nactors])) nactors++;
        if (pc && pc->active && pc->bar_show && pc->bar_asset >= 0 && pc->bar_asset < w->n_opt_cache) {
            /* the companion's bar (0x45f550): option 11000040, animation 0, chart 8, on its spot, sorted by
             * the point just past its box's lower right corner */
            const char_assets *ca = &w->opt_cache[pc->bar_asset];
            if (ca->caf.nanims > 0) {
                int len = caf_len(&ca->caf, 0, 8);
                int frame = (ca->caf.anims[0].status & 1) ? (pc->bar_t - 1) % len
                                                          : (pc->bar_t - 1 < len ? pc->bar_t - 1 : len - 1);
                actors[nactors++] = (sf_actor){
                    .x = pc->x, .y = pc->y, .rect = { 80, 80, 80, 80 },
                    .caf = &ca->caf, .sprites = &ca->sprites,
                    .shadow = ca->has_shadow ? &ca->shadow : NULL,
                    .anim = 0, .dir = 8, .frame = frame, .is_player = 0,
                };
            }
        }
    }

    /* Magic Shield and Counter Burst: their option object stands on the player's spot, chart 8, a frame a tick,
     * while the state is on, sorted just behind the player and with the player's number (0x444a20, 0x444b00). */
    for (int k = 0; k < 2; k++) {
        int a = inv->shield_asset[k];
        if (!inv->shield_on[k] || a < 0 || a >= w->n_opt_cache) continue;
        if (shield_actor(w, a, inv->shield_t[k], px, py, &actors[nactors])) actors[nactors++].is_player = 2;
    }

    /* Engine animation 500 (the Powerup sheet, +0x358) on the player's spot, chart 0 facing 8, once
     * for Increased Power (0x4448b0), tinted (1000, 200, 200) for Berserker (0x444960) and
     * (1000, 1000, 300) for Energy Shield (0x444be0), each on its own frame counter; and the lock
     * animation 502 (SETUNLOCKSW). They carry the player's number and stand just before the player in the sort
     * (a box one past the player's right and bottom edge), so what covers the player's front covers them, and
     * they count for the pick box and as the player's last cell (0x4032c0). */
    static const int16_t AURA_TINT[4][3] = { { 1000, 1000, 1000 }, { 1000, 200, 200 }, { 1000, 1000, 300 }, { 1000, 1000, 1000 } };
    for (int k = 0; k < 4; k++) {
        const char_assets *fx = k == 3 ? &ib->unlock : &ib->powerup;
        if (!fx->loaded || !(k == 3 ? inv->unlock_on : inv->aura_on[k]) || fx->caf.nanims < 1) continue;
        int len = caf_len(&fx->caf, 0, 8);
        actors[nactors++] = (sf_actor){
            .x = px, .y = py, .caf = &fx->caf, .sprites = &fx->sprites, .dir = 8,
            .rect = { 80, 80, 80, 80 }, .is_player = 2,
            .frame = k == 3 ? inv->tick % len : inv->aura_t[k] % len,
            .tint = k == 0 || k == 3 ? NULL : AURA_TINT[k],
        };
    }
    for (int i = 0; i < 3; i++) /* the same on the other players of a network game */
        for (int k = 0; k < 5 && w->remote[i].active; k++) {
            const int t = w->remote[i].aura[k] - 1;
            if (t < 0) continue;
            if (k >= 3) {
                nactors += shield_actor(w, find_opt_asset(w, 11000240 + 10 * (k - 3)), t, w->remote[i].x, w->remote[i].y, &actors[nactors]);
            } else if (ib->powerup.loaded && ib->powerup.caf.nanims > 0) {
                actors[nactors++] = (sf_actor){
                    .x = w->remote[i].x, .y = w->remote[i].y, .caf = &ib->powerup.caf, .sprites = &ib->powerup.sprites, .dir = 8,
                    .rect = { 80, 80, 80, 80 }, .frame = t % caf_len(&ib->powerup.caf, 0, 8), .tint = k ? AURA_TINT[k] : NULL,
                };
            }
        }

    /* In the order of their numbers, which decides who is over whom on one spot: the engine makes a tick's effects in the pass that
     * walks its list from the newest, so of two pictures asked for in one tick the later one has the lower number;
     * the parts of one effect keep their order. */
    int ms_order[MAX_MISSILES], nms = 0;
    for (int i = 0; i < MAX_MISSILES; i++) {
        const missile_t *b = &w->missiles[i];
        if (!missile_live(b) && !b->drawn) continue;
        int at = nms++;
        for (; at > 0 && missile_after(&w->missiles[ms_order[at - 1]], b); at--) ms_order[at] = ms_order[at - 1];
        ms_order[at] = i;
    }
    for (int m = 0; m < nms; m++) {
        const missile_t *b = &w->missiles[ms_order[m]];
        /* 0x45e1e0: an object puts itself on the screen in its own tick, with the count before the step */
        const int by_effect = b->miss || b->volley || b->chill || (b->mine && b->mine != 2); /* moved by their effect: as they stand; a mine's blast ticks itself */
        if (!(by_effect ? missile_live(b) : b->drawn) || b->asset < 0 || b->asset >= w->n_opt_cache) continue;
        const char_assets *ca = &w->opt_cache[b->asset];
        if (ca->caf.nanims < 1) continue;
        /* Bolts have a chart per facing; stones and balls one shared chart. */
        int manim = b->kind == MS_FX && b->anim > 0 && b->anim < ca->caf.nanims ? b->anim : 0;
        int mdir = b->kind == MS_SHOT ? b->m.dir : b->chart;
        int dir = ca->caf.anims[manim].charts[mdir].frames > 0 ? mdir : 8;
        int len = caf_len(&ca->caf, manim, dir);
        int raw = (int)(by_effect ? b->anim_t : b->draw_t);
        int frame = len > 0 ? ((ca->caf.anims[manim].status & 1) ? raw % len
                               : raw < len ? raw : len - 1) : 0;
        /* 0x42cba0: opacity 500, from the effect's tick 90 (120 - n) * 500 / 30 */
        const int alpha = !b->pool ? 0 : raw < 90 ? 500 : raw < 120 ? (120 - raw) * 500 / 30 : 1;
        actors[nactors++] = (sf_actor){
            .tint = b->tint[0] || b->tint[1] || b->tint[2] ? b->tint : NULL,
            .x = b->kind == MS_SHOT ? sf_missile_x(&b->m) : b->x,
            .y = b->kind == MS_SHOT ? sf_missile_y(&b->m) : b->y,
            .rect = { b->srect[0], b->srect[1], b->srect[2], b->srect[3] },
            .alpha = alpha, .floor = b->under,
            .caf = &ca->caf, .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = manim, .dir = dir, .frame = frame,
            .layer_mask = b->layer_mask, .height = b->height, .is_player = 0,
            .fadeable = !by_effect && !missile_live(b), /* its last tick: its record is gone when 0x4032c0 looks it up, which it takes for scenery */
            .nopick = 1, /* option objects (numbers 50000000 up, kind 4) never enter the pick list: -1 in 0x4165d0's order of kinds */
        };
        /* a kind-2 jet's option sorts by its strike strip (0x42a300 sets the option's box to it) */
        if (b->kind == MS_FX && b->trap && b->has_box) memcpy(actors[nactors - 1].rect, b->box, sizeof b->box);
    }

    for (int i = 0; i < MAX_SOBJS; i++) {
        const sobj_t *so = &w->sobjs[i];
        if (!so->active || !so->shown || so->trans <= 0) continue;
        /* a stand-in for an enemy (+0xec) is picked as that enemy, but the number brightened is the scenery's */
        if ((hover_kind == 3 && hover_idx == i) ||
            (hover_kind == 1 && so->link >= 0 && so->mean && world_enemy_slot(w, so->link) == hover_idx))
            hl = nactors;
        pick_actor_sobj(w, so, &actors[nactors++]);
    }

    /* Transport's portal (0x4201b0): piece i starts at tick 7i, 300 high and
     * unlit, then drops 50 and brightens 200 a tick; added to the ground layer
     * (status 0x90). */
    if (w->portal_shown && ib && ib->has_portal_pat) {
        for (int i = 0; i < 4; i++) {
            int n = w->portal_age - 7 * i;
            if (n <= 0) continue;
            int h = 300 - 50 * n, c = 200 * n;
            portal_tint[i][0] = portal_tint[i][1] = portal_tint[i][2] = (int16_t)(c > 1000 ? 1000 : c);
            actors[nactors++] = (sf_actor){
                .x = w->portal_x, .y = w->portal_y,
                .rect = { -50, -50, 50, 50 },
                .sprites = &ib->portal_pat, .frame = i,
                .floor = 2, .add = 1, .height = h < 0 ? 0 : h,
                .tint = portal_tint[i],
            };
        }
    }

    /* The other players' portals (the same pieces). */
    static int16_t rportal_tint[4][4][3];
    for (int k = 0; k < 4 && ib && ib->has_portal_pat; k++) {
        if (!w->rportal[k].active) continue;
        for (int i = 0; i < 4; i++) {
            int n = w->rportal[k].age - 7 * i;
            if (n <= 0) continue;
            int h = 300 - 50 * n, c = 200 * n;
            rportal_tint[k][i][0] = rportal_tint[k][i][1] = rportal_tint[k][i][2] = (int16_t)(c > 1000 ? 1000 : c);
            actors[nactors++] = (sf_actor){
                .x = w->rportal[k].x, .y = w->rportal[k].y,
                .rect = { -50, -50, 50, 50 },
                .sprites = &ib->portal_pat, .frame = i,
                .floor = 2, .add = 1, .height = h < 0 ? 0 : h,
                .tint = rportal_tint[k][i],
            };
        }
    }
    /* Laid mines (0x42bd40): the child object is a static pattern (status
     * 0x100: floor layer, opaque, no shadow) sorted by its -150..150 trigger
     * box; pattern 0 until the mine arms at tick 40, then pattern 1 (the
     * legs out). Pattern.Njp has nothing else: no frame is animated. */
    for (int i = 0; ib && ib->has_mine_pat && i < MAX_MISSILES; i++) {
        const missile_t *b = &w->missiles[i];
        if (b->kind != MS_FX || b->mine != 1 || b->life <= 0) continue;
        actors[nactors++] = (sf_actor){
            .x = b->x, .y = b->y, .rect = { -SF_MINE_TRIGGER, -SF_MINE_TRIGGER, SF_MINE_TRIGGER, SF_MINE_TRIGGER },
            .sprites = &ib->mine_pat, .frame = sf_mine_pattern(b->mine_age),
            .floor = 1,
        };
    }

    /* The miss text (effect 20012): pattern 0 of OPTION 11000011, raised by its height. */
    for (int i = 0; ib && ib->has_miss_pat && i < MAX_MISSILES; i++) {
        const missile_t *b = &w->missiles[i];
        if (b->kind != MS_FX || !b->miss || b->life <= 0) continue;
        actors[nactors++] = (sf_actor){
            .x = b->x, .y = b->y, .rect = { b->srect[0], b->srect[1], b->srect[2], b->srect[3] },
            .sprites = &ib->miss_pat, .frame = 0,
            .height = b->height, .alpha = b->miss_shown, .nopick = 1,
        };
    }

    static int16_t drop_tint[MAX_DROPS][2][3]; /* the ground items' layer tints, alive for the frame */
    int ndt = 0;
    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &w->drops[i];
        if (!d->active || !d->item || d->model_idx < 0 || !ib) continue;
        const char_assets *ca = &ib->models[d->model_idx];
        if (!ca->loaded) continue;
        /* The ground-item object (0x458930, which the old notes mixed up with the stateful scenery's
         * 0x45d620): the model is the item's ground file, the animation its ground pattern, always
         * chart 8, frame 0 (no shipped ITEM file has a second frame); a model without animations draws
         * the pattern with that number. Layer 0 takes the item's own tint, the height is the bounce. */
        int anim = d->item->ground_pat;
        int fr = 0;
        if (d->is_anim) {
            if (anim < 0 || anim >= ca->caf.nanims) continue;
        } else {
            if (anim < 0 || anim >= ca->sprites.npatterns) continue;
            fr = anim;
            anim = 0;
        }
        if (ndt >= MAX_DROPS) continue;
        if (hover_kind == 4 && hover_idx == i) hl = nactors;
        for (int c = 0; c < 3; c++) drop_tint[ndt][0][c] = drop_tint[ndt][1][c] = 1000;
        for (int c = 0; c < 3; c++) drop_tint[ndt][0][c] = (int16_t)d->item->tint[c];
        actors[nactors++] = (sf_actor){
            .x = d->x, .y = d->y,
            .rect = { -20, -20, 19, 19 },
            .caf = d->is_anim ? &ca->caf : NULL,
            .sprites = &ca->sprites,
            .shadow = ca->has_shadow ? &ca->shadow : NULL,
            .anim = anim, .dir = d->is_anim ? 8 : 0, .frame = fr,
            .layer_mask = 0, .is_player = 0,
            .tint = d->is_anim ? NULL : drop_tint[ndt][0],
            .layer_tint = d->is_anim ? drop_tint[ndt] : NULL, .nlayer_tint = d->is_anim ? 2 : 0,
            .height = d->fall.shown, .ground_item = 1,
        };
        ndt++;
        /* 0x458ba2: the light of a rarity 3 item, Status.njp 0x44 added over it, 0, 100 .. 1000 .. 100 per mille over 20 ticks */
        int hc = d->halo > 0 ? (d->halo - 1) % 20 : 0, ha = hc < 10 ? hc * 100 : (20 - hc) * 100;
        if (d->item->rarity == 3 && ha > 0 && ib->status.npatterns > 0x44)
            actors[nactors++] = (sf_actor){
                .x = d->x, .y = d->y, .rect = { 20, 20, 20, 20 }, .sprites = &ib->status, .frame = 0x44,
                .add = 1, .alpha = ha, .height = d->fall.shown, .nopick = 1,
            };
    }

    /* 0x40ee70's tail: every display cell of the object the hover tag settled on (an enemy, a person, scenery, a
     * ground item; not while the gold amount box is open) gets 300 more of each colour strength, so it is drawn
     * lighter: c + (255 - c) * 300 / 1000 at full strength. shortcut: kind 5 (a stand-in whose enemy is gone) is
     * not brightened, the scenery is not known here. */
    static int16_t hl_tint[3], hl_layers[SF_MCT_NLAYERS][3];
    if (hl >= 0 && !(inv && inv->gprompt.open)) {
        sf_actor *a = &actors[hl];
        for (int k = 0; k < 3; k++) hl_tint[k] = (int16_t)((a->tint ? a->tint[k] : 1000) + 300);
        if (a->layer_tint && a->nlayer_tint > 0) { /* the layer's strength times the whole's, then + 300 */
            for (int l = 0; l < SF_MCT_NLAYERS; l++)
                for (int k = 0; k < 3; k++)
                    hl_layers[l][k] = l < a->nlayer_tint
                                          ? (int16_t)(a->layer_tint[l][k] * (a->tint ? a->tint[k] : 1000) / 1000 + 300)
                                          : hl_tint[k];
            a->layer_tint = (const int16_t(*)[3])hl_layers;
            a->nlayer_tint = SF_MCT_NLAYERS;
            a->tint = NULL;
        } else {
            a->tint = hl_tint;
        }
    }

    {   /* 0x416bb0: the pick box is bright (300, else 100) when ANY object of the screen's pick list is in it, the
         * player and the companion included, not only what a click would act on; scenery whose MEAN is 0 is not
         * in it (seen: the jet nozzle 58000 of 00010002 under the cursor leaves the box at 100) */
        int h = pick_half();
        g_box_now = 0;
        for (int i = 0; h > 0 && i < nactors && !g_box_now; i++)
            if (!actors[i].floor && !actors[i].nopick && sf_actor_pick(&actors[i], wcx, wcy, wmx - h, wmy - h, wmx + h, wmy + h)) g_box_now = 1;
    }

    if (tiled) {
        const sf_map *land = OSF_X(zoom_region) ? region_land(g_game_dir, w->map_name) : NULL;
        if (sf_draw_zoomed(ws, tiled, &w->map, land, actors, nactors, wcx, wcy, par_tiles) != 0) view_clear_rows(ws, 0, ws->h);
    } else if (show_objs) {
        const sf_map *land = par && OSF_X(zoom_region) ? region_land(g_game_dir, w->map_name) : NULL;
        if (land) sf_draw_backdrop(ws, land, wcx, wcy, par);
        sf_draw_scene(ws, &w->map, actors, nactors, wcx, wcy, !land, par);
    } else {
        sf_draw_ground(ws, &w->map, wcx, wcy);
        for (int i = 0; i < nactors; i++) {
            const sf_actor *a = &actors[i];
            int ax, ay;
            sf_obl_world_to_pixel(a->x, a->y, &ax, &ay);
            if (a->caf) {
                sf_draw_caf_frame_layers(ws, a->caf, a->sprites, a->shadow, a->anim, a->dir,
                                         a->frame, ax - wcx, ay - wcy, a->layer_mask, -1,
                                         a->tint, a->layer_tint, a->nlayer_tint);
            } else {
                if (a->shadow) sf_draw_pattern(ws, a->shadow, a->frame, ax - wcx, ay - wcy, -1);
                sf_draw_pattern_tinted(ws, a->sprites, a->frame, ax - wcx, ay - wcy,
                                       -1, 1000, a->tint);
            }
        }
    }

    /* the rain is the screen's (SCREEN_W + 360 wide): a zoomed-out view gets it tiled */
    for (int ty = 0; g_hud && ty < ws->h; ty += s->h)
        for (int tx = 0; tx < ws->w; tx += s->w) {
            sf_surface t = { ws->px + (long)ty * ws->pitch + tx, ws->w - tx, ws->h - ty, ws->pitch };
            draw_rain(&t, g_hud);
        }
    g_dark_level = OSF_X(dark_maps) && w->has_mct ? w->mct.tail[2] : 1000;
    if (g_opt.darkness && ib->has_dark) draw_darkness(ws, &ib->dark, w, pt, px, py, wcx, wcy, tiled ? tiled : 1);

    /* The save's picture: the engine renders layers 20, 19, 18 (the world and
     * its darkness) into a 516x279 sheet from the screen's corner and keeps its
     * last 391x114, i.e. x 125..515, y 165..278 of the 640x480 view: the
     * player's spot (320, 240) lands at (195, 75). Wider views keep it there. */
    if (g_world_shot_want) {
        int x0 = ws->w / 2 - 195, y0 = 165;
        for (int y = 0; y < SAVE_SHOT_H; y++)
            for (int x = 0; x < SAVE_SHOT_W; x++) {
                int sx = x0 + x, sy = y0 + y;
                g_world_shot[y * SAVE_SHOT_W + x] = sx >= 0 && sy >= 0 && sx < ws->w && sy < ws->h
                                                  ? ws->px[sy * ws->pitch + sx] : 0xFF000000u;
            }
        g_world_shot_want = 0;
        g_world_shot_ok = 1;
    }

    if (show_judge) {
        draw_nav_overlay(ws, &w->map, &w->nav, wcx, wcy);
        for (int i = path_i; i < path_n; i++) {
            int wx, wy;
            sf_obl_world_to_pixel(path[i].x, path[i].y, &wx, &wy);
            fill_rect(ws, wx - wcx - 2, wy - wcy - 2, 5, 5, 0xFF40FF60u);
        }
    }
    if (ws->px != s->px) zoom_blit(s, ws); /* the HUD from here on is 1:1 on the screen */

    /* No bar over damaged enemies: the original only shows its HP in the hover tag
     * (FUN_0040ee70, drawn below). */

    /* Script labels (MESSAGEBOX, MESSAGEBOXVALUE), as 0x430f80 ops 26 and 27 draw
     * them: the label hangs from the character's screen position + (x, y) with its
     * bottom there (MESSAGEBOX) and grows upward a line (12 px) per '\n'; its width
     * is 6 px a character, the widest '\n'-ended line decides (a last line with no
     * '\n' counts for neither width nor height). A black box with 3 px of padding
     * at half the opacity sits behind; the text is drawn black at (+1, +1) and in
     * its colour at (0, 0), both with the opacity. A value is centred on its
     * own width, 12 px up, its shadow 1 px right and down, and has no box. */
    for (int i = 0; i < w->nlabels; i++) {
        const label_t *l = &w->labels[i];
        int lx, ly;
        sf_obl_world_to_pixel(l->x, l->y, &lx, &ly);
        int sx = zoom_sx(lx - wcx + g_shake_x) + l->ox, sy = zoom_sy(ly - wcy + g_shake_y) + l->oy;
        uint32_t col = 0xFF000000u | l->rgb;
        if (l->value) {
            int x0 = sx - ((int)strlen(l->text) * 6 >> 1);
            draw_text(s, x0 + 1, sy - 11, l->text, 0xFF000000u);
            draw_text(s, x0, sy - 12, l->text, col);
            continue;
        }
        int maxw = -1, lines = 0, cur = 0;
        for (const char *p = l->text; *p;) {
            (void)next_latin1(&p);
            if (p[-1] == '\n') {
                if (maxw < cur) maxw = cur;
                if (*p == '\n') p++;
                cur = 0;
                lines++;
            } else {
                cur++;
            }
        }
        int x0 = sx - maxw * 6 / 2, y0 = sy - lines * 12;
        blend_rect_alpha(s, x0 - 3, y0 - 3, maxw * 6 + 7, lines * 12 + 7, 0xFF000000u, l->alpha * 500 / 1000); /* both corners are in */
        draw_lines(s, x0 + 1, y0 + 1, 12, l->text, 0xFF000000u, l->alpha);
        draw_lines(s, x0, y0, 12, l->text, col, l->alpha);
    }

    /* Player HP bar + Area name positioned via sf_ui_layout. */
    sf_ui_rect hpr = sf_ui_resolve(ui, "hp_bar", s->w, s->h, 124, 12);
    if (!ib->has_hud) fill_rect(s, hpr.x, hpr.y, hpr.w, hpr.h, 0xFF181414u);
    if (!ib->has_hud && hpr.w > 4 && hpr.h > 4)
        fill_rect(s, hpr.x + 2, hpr.y + 2, (hpr.w - 4) * php / pmax_hp, hpr.h - 4, 0xFFD82828u);

    const char *aname = localized_area(w, i18n);
    int aw = 8 + text_px_width(aname);
    sf_ui_rect ar = sf_ui_resolve(ui, "area_banner", s->w, s->h, aw, 11);
    if (ar.w < aw) ar.w = aw;
    if (!g_game_ui) { /* the game's own goes with its compass (below) */
        fill_rect(s, ar.x, ar.y, ar.w, ar.h, 0xB010141Cu);
        draw_text(s, ar.x + 4, ar.y, aname, 0xFFE4E8F0u);
    }

    /* The owner's name over Transport's portal while the pointer is within
     * 32 px of its foot (0x4201b0): a black box at 800 per mille, the name in
     * (0x90, 0x90, 0xFF) over a black copy 1 px down and right. */
    if (w->portal_shown && inv && inv->hero[0]) {
        int sx, sy;
        sf_obl_world_to_pixel(w->portal_x, w->portal_y, &sx, &sy);
        sx = zoom_sx(sx - wcx + g_shake_x);
        sy = zoom_sy(sy - wcy + g_shake_y);
        if (mx >= sx - 32 && mx <= sx + 32 && my >= sy - 32 && my <= sy + 32) {
            int half = text_px_width(inv->hero) / 2;
            blend_rect_alpha(s, sx - half - 4, sy - 34, 2 * half + 5, 15, 0xFF000000u, 800);
            draw_shadow_text(s, sx - half, sy - 34, inv->hero, 0xFF9090FFu);
        }
    }

    for (int k = 0; k < 4; k++) { /* the owner's name over another player's portal */
        if (!w->rportal[k].active || !w->rportal[k].name[0]) continue;
        int sx, sy;
        sf_obl_world_to_pixel(w->rportal[k].x, w->rportal[k].y, &sx, &sy);
        sx = zoom_sx(sx - wcx + g_shake_x);
        sy = zoom_sy(sy - wcy + g_shake_y);
        if (mx >= sx - 32 && mx <= sx + 32 && my >= sy - 32 && my <= sy + 32) {
            int half = text_px_width(w->rportal[k].name) / 2;
            blend_rect_alpha(s, sx - half - 4, sy - 34, 2 * half + 5, 15, 0xFF000000u, 800);
            draw_shadow_text(s, sx - half, sy - 34, w->rportal[k].name, 0xFF9090FFu);
        }
    }

    /* Hover tag for enemy / NPC / named scenario object / ground drop (EXE FUN_0040ee70). */
    (void)pulse;
    (void)path;
    (void)path_n;
    (void)path_i;
    /* OpenSF "Hold Alt: Names of Every Drop": a tag like 0x40ee70's over every ground item on screen, pushed up
     * out of each other's way; alt_tag_at finds them for the click. The hovered drop's own tag gives way. */
    g_atag_n = 0;
    if (g_alt_tags && !(inv && inv->gprompt.open)) {
        for (int i = 0; i < MAX_DROPS; i++) {
            const drop_t *d = &w->drops[i];
            if (!d->active || !d->item) continue;
            char buf[96], key[96];
            if (d->amount > 0) {
                snprintf(buf, sizeof buf, "%d %s", (int)d->amount, sf_tr(i18n, "ui.gold", "Gold"));
            } else {
                const char *raw = d->item->name ? d->item->name : "";
                snprintf(key, sizeof key, "item.%s", raw);
                snprintf(buf, sizeof buf, "%s", sf_tr(i18n, key, raw));
            }
            if (!buf[0]) continue;
            int sx, sy;
            sf_obl_world_to_pixel(d->x, d->y, &sx, &sy);
            int half = text_px_width(buf) / 2, tw = 2 * half + 6, th = 16;
            int bx = zoom_sx(sx - wcx + g_shake_x) + 2 - half - 4, by = zoom_sy(sy - wcy + g_shake_y) - 24 - 2; /* the view's point on the screen */
            if (bx + tw < 0 || bx >= s->w || by + th < 0 || by >= s->h) continue;
            for (int tries = 0; tries < 24; tries++) { /* up past every tag already placed that it would cover */
                int clash = 0;
                for (int k = 0; k < g_atag_n && !clash; k++)
                    clash = bx < g_atag[k].x + g_atag[k].w + 1 && g_atag[k].x < bx + tw + 1 &&
                            by < g_atag[k].y + g_atag[k].h + 1 && g_atag[k].y < by + th + 1;
                if (!clash) break;
                by -= th + 2;
            }
            g_atag[g_atag_n] = (struct atag){ bx, by, tw, th, i };
            int over = pt_in(mx, my, bx, by, tw, th);
            blend_rect_alpha(s, bx, by, tw, th, over ? 0xFF2030A0u : 0xFF000060u, 500);
            blend_frame(s, bx - 1, by - 1, tw + 2, th + 2, 0xFF000000u, 800);
            draw_shadow_text(s, bx + 4, by + 2, buf, d->amount > 0 ? 0xFFE0E0E0u : item_rarity_color(d->item->rarity));
            g_atag_n++;
        }
        if (hover_kind == 4) hover_kind = 0;
    }
    /* 0x40ee70 returns first while the global text box is in mode 1, the gold amount box: no tag at all */
    if (hover_kind != 0 && !(inv && inv->gprompt.open)) {
        int32_t hx = 0, hy = 0;
        const char *raw_name = "";
        const char *prefix = "obj";
        char gold_buf[96] = "";
        uint32_t fg = 0xFFE0E0E0u;
        int ehp = 0, emax = 0, y_lift = 0, elem = -1, use_tag = 0;
        if (hover_kind == 1 && hover_idx >= 0 && hover_idx < MAX_ENEMIES) {
            const enemy_t *e = &w->enemies[hover_idx];
            hx = e->x; hy = e->y; raw_name = e->name; prefix = "enemy";
            ehp = e->hp; emax = e->max_hp;
            if (e->mct_idx >= 0 && e->mct_idx < w->mct.nenemies) {
                fg = mct_rgb(w->mct.enemies[e->mct_idx].rgba);
                y_lift = w->mct.enemies[e->mct_idx].label_y; /* 0x40ee70: the chart entry's +0x34 */
            }
            if (e->has_es && e->es.element >= 0 && e->es.element < 8) elem = e->es.element;
            for (int i = 0; e->hole && i < MAX_SOBJS; i++) { /* a hole's tag stands at the scenery the arrow is on */
                const sobj_t *so = &w->sobjs[i];
                if (!so->active || !so->shown || so->link < 0 || world_enemy_slot(w, so->link) != hover_idx) continue;
                hx = so->x; hy = so->y;
                break;
            }
        } else if (hover_kind == 2 && hover_idx >= 0 && hover_idx < MAX_NPCS) {
            const npc_t *n = &w->npcs[hover_idx];
            hx = n->x; hy = n->y; raw_name = n->name; prefix = "npc";
            if (n->mct_idx >= 0 && n->mct_idx < w->mct.nnpcs) {
                fg = mct_rgb(w->mct.npcs[n->mct_idx].rgba);
                y_lift = w->mct.npcs[n->mct_idx].label_y;
            }
        } else if (hover_kind == 3 && hover_idx >= 0 && hover_idx < MAX_SOBJS) {
            const sobj_t *so = &w->sobjs[hover_idx];
            hx = so->x; hy = so->y; raw_name = so->name; prefix = "obj";
            if (!raw_name[0] && so->usable && g_opt.usable_hint) use_tag = 1;
            for (int k = 0; k < w->mct.nobjs; k++)
                if (w->mct.objs[k].id == so->mct_id) {
                    fg = mct_rgb(w->mct.objs[k].rgba);
                    y_lift = w->mct.objs[k].label_y;
                    break;
                }
        } else if (hover_kind == 4 && hover_idx >= 0 && hover_idx < MAX_DROPS) {
            const drop_t *d = &w->drops[hover_idx];
            hx = d->x; hy = d->y;
            raw_name = (d->item && d->item->name) ? d->item->name : "";
            prefix = "item";
            fg = item_rarity_color(d->item ? d->item->rarity : 0);
            if (d->amount > 0) {
                snprintf(gold_buf, sizeof gold_buf, "%d %s", (int)d->amount,
                         sf_tr(i18n, "ui.gold", "Gold"));
                fg = 0xFFE0E0E0u;
            }
            y_lift = 24;
        } else if (hover_kind == 6 && hover_idx >= 0 && hover_idx < 3) {
            hx = w->remote[hover_idx].x; hy = w->remote[hover_idx].y; /* a player's name stands at his feet, on black, with no frame */
            snprintf(gold_buf, sizeof gold_buf, "%s", w->remote[hover_idx].name);
        }
        const char *disp = gold_buf;
        char key[96];
        if (use_tag) disp = sf_tr(i18n, "ui.usable", "Use"); /* OpenSF: an unnamed usable object */
        else if (!gold_buf[0] && raw_name[0]) {
            /* the plate is as wide as the name with its blanks ("  Warehouse  "); the translation's key and text go without */
            char bare[64];
            trim_name(bare, sizeof bare, raw_name);
            snprintf(key, sizeof key, "%s.%s", prefix, bare);
            int blanks = (int)strspn(raw_name, " "), tail = (int)strlen(raw_name) - blanks - (int)strlen(bare);
            snprintf(gold_buf, sizeof gold_buf, "%*s%s%*s", blanks, "", sf_tr(i18n, key, bare), tail > 0 ? tail : 0, "");
        }
        if (disp[0]) {
            int sx, sy;
            sf_obl_world_to_pixel(hx, hy, &sx, &sy);
            /* An enemy's name follows a full-width space (12 px) that its
             * element's StatusIcon.njp pattern (3 + element: Fire .. Metal)
             * fills, 2 px left of the text. The engine puts it 1 px under the
             * text's top in its 16 px bar; ours is 14 px, so it is centred:
             * the 11 px orb 1–2 px from the top and bottom borders. */
            int lead = hover_kind == 1 ? 12 : 0;
            /* 0x40ee70: the plate is (x - half - 4, top - 2) .. (x + half + 1, top + 13), both corners drawn, half =
             * the text's width / 2; the outline 1 more each side. A ground item's tag stands 2 px right (0x40f26f). */
            int half = (text_px_width(disp) + lead) / 2;
            int tw = 2 * half + 6;
            int th = 16;
            int bx = zoom_sx(sx - wcx + g_shake_x) + (hover_kind == 4 ? 2 : 0) - half - 4;
            int by = zoom_sy(sy - wcy + g_shake_y) - y_lift - 2;
            if (g_opt.balloon_on_screen) { /* the engine leaves a tag partly off the screen */
                if (bx < 4) bx = 4;
                if (bx + tw > s->w - 4) bx = s->w - 4 - tw;
                if (by < 4) by = 4;
            }
            if (hover_kind == 1 && emax > 0) {
                int fill_w = ehp > 0 ? tw * ehp / emax : 0;
                if (fill_w > tw) fill_w = tw;
                if (fill_w > 0) blend_rect_alpha(s, bx, by, fill_w, th, 0xFF802020u, 500);
                if (fill_w < tw) blend_rect_alpha(s, bx + fill_w, by, tw - fill_w, th, 0xFF000000u, 500);
            } else {
                blend_rect_alpha(s, bx, by, tw, th, hover_kind == 6 ? 0xFF000000u : 0xFF000060u, 500);
            }
            if (hover_kind != 6) blend_frame(s, bx - 1, by - 1, tw + 2, th + 2, 0xFF000000u, 800);
            draw_shadow_text(s, bx + 4 + lead, by + 2, disp, fg);
            if (elem >= 0 && ib->has_status_icon && ib->status_icon.npatterns > 3 + elem)
                sf_draw_pattern(s, &ib->status_icon, 3 + elem, bx + 2, by + 3, -1);
            if (elem >= 0 && OSF_X(hud_enemy_info)) hudx_enemy_info(s, i18n, elem, bx, by, tw);
        }
    }

    /* The compass is layer 16: over the world and the hover tag (17), under the
     * bar (13), the windows (14) and the menu (12); layers compose from 20 to 0. */
    if (g_game_ui) draw_compass(s, ib, aname);

    /* The bar is layer 13 and the windows 14, composed from 20 to 0: the bar, its EXP and MENU tabs included,
     * is drawn OVER the windows (0x4039f0 packets layer 5 against the windows' 4, where the larger is later),
     * so the windows come first here. */
    if (ib->has_hud) {
        if (inv->sheet_open && !inv->shop && ib->has_status && inv->eff)
            draw_sheet(s, inv, php, pmax_hp);
        else if (inv->magic_open && !inv->shop && ib->has_status && inv->eff && inv->ps)
            draw_magic(s, inv, i18n, mx, my);
    }
    /* StatusIcon.njp alerts (durability <= 10% pat 2, active mission pat 0) and
     * DRAWQUESTNAME, right-aligned over the bar when no right-side window covers them. */
    if (!inv->open && !inv->special_open && !inv->shop && !inv->full_window) { /* 0x4050f0: nothing in view mode 1 or 0x11 */
        int icon_off = -24;
        int icon_y = s->h - 120;
        if (ib->has_status_icon) {
            if (inv_low_durability(inv, 10)) {
                if ((inv_low_durability(inv, 0) || (inv->tick % 20) < 10) &&
                    ib->status_icon.npatterns > 2)
                    sf_draw_pattern(s, &ib->status_icon, 2, s->w - 24, icon_y, -1);
                icon_off = -48;
            }
            if (g_hud && hud_has_active_quest(g_hud))
                sf_draw_pattern(s, &ib->status_icon, 0, s->w + icon_off, icon_y, -1);
        }
        if (g_hud && g_hud->quest_flash > 0 && ib->has_tbd) {
            char name[96];
            if (quest_banner_name(g_hud, ib, i18n, name, sizeof name)) {
                /* The engine's line is the name inside two double-byte corner brackets (12 px cells; the
                 * glyphs are drawn as quotes in the half of the cell they fill): its text ends 4 px left of
                 * the icons and sits at y 0x170, the shadow at +1, +1. */
                int nw = text_px_width(name), qy = s->h - 112;
                int qx = s->w + icon_off - 4 - 12 - nw;
                draw_text(s, qx + 1 - 6, qy + 1, "\"", 0xFF000000u);
                draw_text(s, qx + 1, qy + 1, name, 0xFF000000u);
                draw_text(s, qx + 1 + nw, qy + 1, "\"", 0xFF000000u);
                draw_text(s, qx - 6, qy, "\"", 0xFFE0E0E0u);
                draw_text(s, qx, qy, name, 0xFFE0E0E0u);
                draw_text(s, qx + nw, qy, "\"", 0xFFE0E0E0u);
            }
        }
    }
    draw_inv_ui(s, inv, ui, i18n, mx, my);
    if (inv->special_open && !inv->open && !inv->shop && has_window(inv)) draw_special(s, inv, mx, my);
    draw_store_ui(s, inv, i18n, mx, my);
    draw_shop_ui(s, inv, ui, i18n, mx, my);
    if (g_prehud) g_prehud(s, g_prehud_arg); /* the map and the full-screen windows: under the bar too */
    /* the quick-spell strip (0x404ee0) is under the CLOSE tab: with a window that leaves it at x 224 (the dye
     * window) the tab covers its slots 4..6 in the original (2026-12-14); neither reaches the bar's art */
    if (ib->has_hud) magic_bar_walk(s, inv, -1, -1);
    side_windows_keep(s, inv, 0);
    draw_bar_tab(s, ib); /* packet layer 4 (0x4088b0), the windows' own: UNDER the bar (5), so it slides out of it */
    if (ib->has_hud) draw_hud(s, ib, inv, php, pmax_hp, pt);
    side_windows_keep(s, inv, 1);
    draw_staff(s, 0); /* 0x412380 runs after the bar's drawing: the roll goes over it */
    draw_volume_ui(s, au, ui, i18n);
    if (inv->magic_drag >= 0 && inv->magic_open) magic_icon(s, ib, inv->magic_drag + 2, mx - 3, my - 3, 1000);
    if (!au->vol_open && !dlg->open && !inv->gprompt.open) {
        if (inv->held) {
            int hw = item_w(inv->held) * CELL, hh = item_h(inv->held) * CELL;
            draw_icon_ex(s, ib, inv->held, &inv->held_st, mx - hw / 2, my - hh / 2, hw, hh,
                         1000, inv->tick);
            stack_count_draw(s, &inv->held_st, mx - hw / 2 + 3, my - hh / 2 + 2);
        }
        g_tip = (struct tip_req){ inv, i18n, NULL, NULL, 0, 0, mx, my };
        g_tip.hit = ui_hovered_item(s->w, s->h, inv, ui, mx, my, &g_tip.hst, &g_tip.hshop);
        g_tip.sheet = !g_tip.hit && !inv->held && inv->sheet_open && !inv->shop && inv->eff && ib->has_status;
        if (g_tip.hit && inv->tip_rest < (g_tip.hshop ? 2 : 3)) g_tip.hit = NULL;
        if (!g_tip_defer) ui_draw_tooltip(s);
    } else {
        g_tip.hit = NULL;
        g_tip.sheet = 0;
    }
    if (g_hud) hudx_draw(s, g_hud, inv, i18n, php, pmax_hp, pt);
    g_cam_x = wcx - g_shake_x; /* the view's: balloons go through zoom_sx */
    g_cam_y = wcy - g_shake_y;
    draw_levelup_msg(s, g_hud);
    draw_dialogue_ui(s, dlg, ui, i18n, mx, my);
    draw_gold_prompt(s, inv);
}

/* ---- the game's Mission List (Q), Help (H) and Producers (ScrollLock) ----
 * The two windows are Status.njp 10, the whole 640x412 above the bar; text is
 * the engine's: black at +1,+1 under the colour. Positions are the engine's
 * own, in its 640 wide screen. */


win_state g_win = { .mis_sel = -1, .staff_t = -1, .dye_tab = -1, .dye_dir = 7, .wg_shown = -1, .wg_settled = 1 };

void win_text(sf_surface *s, int x, int y, const char *txt, uint32_t col) {
    draw_text(s, x + 1, y + 1, txt, 0xFF000000u); /* +2: the 7 px letters in the engine's 12 px line */
    draw_text(s, x, y, txt, col);
}

int ui_page(sf_surface *s, const char *title) {
    int ox = (SCREEN_W - 640) / 2;
    if (!s) return ox;
    if (g_frame_art && g_frame_art->npatterns > 10) sf_draw_pattern_nokey(s, g_frame_art, 10, ox, 0, -1, 1000, NULL);
    else fill_rect(s, ox, 0, 640, 412, 0xFF280404u);
    win_text(s, ox + (640 - text_px_width(title)) / 2, PAGE_TITLE_Y, title, UI_HEAD);
    return ox;
}

void ui_plate(sf_surface *s, int x, int y, int w, int h) {
    blend_rect_alpha(s, x, y, w, h, 0xFF280404u, 700);
    stroke_rect(s, x, y, w, h, 0xFF040100u);         /* Status.njp 58's edge: gold outside, black inside */
    stroke_rect(s, x - 1, y - 1, w + 2, h + 2, 0xFF665938u);
}

/* A game string: its translation when the language file has `key`. */
static void win_game_text(sf_surface *s, const sf_i18n *i18n, const char *key, int x, int y,
                          const char *raw, const char *fmt, uint32_t col) {
    char plain[160], out[176];
    const char *tr = sf_tr(i18n, key, raw);
    if (tr == raw) scs_text_to_ascii(plain, sizeof plain, raw);
    else snprintf(plain, sizeof plain, "%s", tr);
    snprintf(out, sizeof out, fmt, plain);
    win_text(s, x, y, out, col);
}

static void blend_rect(sf_surface *s, int x, int y, int w, int h, uint32_t col, int alpha) {
    for (int yy = y < 0 ? 0 : y; yy < y + h && yy < s->h; yy++)
        for (int xx = x < 0 ? 0 : x; xx < x + w && xx < s->w; xx++) {
            uint32_t *p = &s->px[(long)yy * s->pitch + xx], d = *p, o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8)
                o |= (uint32_t)sf_blend_ch((int)((d >> sh) & 255), (int)((col >> sh) & 255), alpha) << sh;
            *p = o;
        }
}

/* Closes every window, as the engine does before it opens one of these. */
static void win_close_others(sf_game *g) {
    dye_cancel(g);
    g->inv->open = g->inv->sheet_open = g->inv->store_open = 0;
    g->inv->magic_open = g->inv->special_open = 0; /* 0x4170f0 closes every window */
    g->map_open = 0;
    if (g->au) g->au->vol_open = g->au->vol_drag = 0;
    g_win.missions = g_win.help = g_win.warp = 0;
    /* 0x4170f0 also zeroes the trade window (0x48ce44) and the card table (0x48ce6c): a TRADE, a TALK or a
     * CHANGECOLOR over either one drops it. */
    if (g->inv->shop) {
        shop_return_held(g->inv);
        g->inv->shop = NULL;
    }
    g->card_on = 0;
}

/* 0x4170f0: every window shut. Callers that hold a trade (the ESC key) put its goods back and clear g->inv->shop themselves. */
void ui_close_all(sf_game *g) { win_close_others(g); }

static int win_blocked(const sf_game *g) {
    return g->dlg->open || g->inv->shop || g->vis_len >= 0 || g->card_on;
}

/* The ESC tab above the bar's right end (0x445bd0: x 589..639, y 402..413 of the 640 x 480 frame).
 * With the trade window, the card game and the ESC window itself shut it opens the ESC window after
 * 0x4170f0 shut every other window, clip 0x3a; the click is the bar's either way. (bx, by) is the
 * mouse in the 640 x 480 frame. Returns 1 when the click was on the tab; *menu is set when it opens. */
int ui_esc_tab_click(sf_game *g, sf_audio *au, int bx, int by, int *menu) {
    if (!(bx > 588 && bx < 640 && by > 401 && by < 414)) return 0;
    if (!g->inv->shop && !g->card_on && !*menu) {
        win_close_others(g);
        g->inv->magic_open = g->inv->special_open = 0;
        g->inv->magic_drag = -1;
        *menu = 1;
        g_bar_flash[BAR_BTN_MENU] = BAR_FLASH_TICKS;
        audio_play_sfx(au, 0x3a, 0.7f);
    }
    return 1;
}

/* The bar's own buttons (0x445bd0) in the 640 x 480 frame, bar rows only (y > 411; the belt pockets
 * are handle_belt_click's). STATUS (537..577, 420..437) and ITEM (583..636, 429..448) toggle their
 * window, clip 0x3a opening and 0x39 closing, and do nothing under the ESC window, the trade window or
 * the card game; opening STATUS shuts the MAGIC tab, the stores, the map and the mission list, opening
 * ITEM the map, the mission list and the SPECIAL ITEM window. The MINE button (496..511, 424..439)
 * lays a mine (silent when there is none or the 10-tick pause runs). The two mode buttons (360..390 x
 * 448..457, 368..398 x 464..473) set the run flag, clip 0x3a. Returns 1 for any click on the bar. */
int ui_bar_click(sf_game *g, sf_audio *au, int bx, int by, int menu_open, int *run) {
    sf_inv *inv = g->inv;
    if (by <= 411) return 0;
    if (bx > 359 && bx < 391 && by > 447 && by < 458) {
        *run = 1;
        audio_play_sfx(au, 0x3a, 0.7f);
        return 1;
    }
    if (bx > 367 && bx < 399 && by > 463 && by < 474) {
        *run = 0;
        audio_play_sfx(au, 0x3a, 0.7f);
        return 1;
    }
    if (bx > 495 && bx < 512 && by > 423 && by < 440) {
        if (game_lay_mine(g)) audio_play_sfx(au, 0x3a, 0.7f);
        return 1;
    }
    int blocked = menu_open || inv->shop || g->card_on;
    if (bx > 536 && bx < 578 && by > 419 && by < 438) {
        if (blocked) return 1;
        g_bar_flash[BAR_BTN_STATUS] = BAR_FLASH_TICKS;
        if (!inv->sheet_open) {
            inv->sheet_open = 1;
            inv->magic_open = inv->store_open = 0;
            g->map_open = 0;
            g_win.missions = 0;
            audio_play_sfx(au, 0x3a, 0.7f);
        } else {
            inv->sheet_open = 0;
            audio_play_sfx(au, 0x39, 0.7f);
        }
        return 1;
    }
    if (bx > 582 && bx < 637 && by > 428 && by < 449) {
        if (blocked) return 1;
        g_bar_flash[BAR_BTN_ITEM] = BAR_FLASH_TICKS;
        if (!inv->open) {
            inv->open = 1;
            inv->special_open = 0;
            g->map_open = 0;
            g_win.missions = 0;
            audio_play_sfx(au, 0x3a, 0.7f);
        } else {
            inv->open = 0;
            audio_play_sfx(au, 0x39, 0.7f);
        }
        return 1;
    }
    return 1;
}

/* Q and the menu's "Mission List": opens the list, or closes it. */
void missions_open(sf_game *g) {
    int was = g_win.missions;
    if (win_blocked(g)) return;
    win_close_others(g);
    g_win.missions = !was;
    g_win.mis_sel = -1;
}

/* The quest banner's click (0x4050f0): the same opening, but the old selection (0x48d770) stays; only
 * the bar's icon puts it back to -1. */
static void missions_open_banner(sf_game *g) {
    int sel = g_win.mis_sel;
    missions_open(g);
    g_win.mis_sel = sel;
}

/* H and the menu's "HELP": the same for the help. */
void help_open(sf_game *g) {
    int was = g_win.help;
    if (win_blocked(g)) return;
    win_close_others(g);
    g_win.help = !was;
    g_win.help_page = 0;
}

/* Anything else that opened since takes their place. */
void win_yield(sf_game *g, int dead) {
    if (dead) win_close_others(g); /* 0x435b60: the fall closes every window */
    /* 0x41e4f0 each frame: while a modal text window exists (0x4587d0, flag 0xc0000000: the TALK box) every
     * window is closed (0x4170f0), unless the amount box is the active text box (0x48d708 == 1). */
    if (g->dlg->open && !g->inv->gprompt.open) win_close_others(g);
    if (!g_win.missions && !g_win.help && !g_win.warp) return;
    if ((win_blocked(g) && !g_win.warp) || dead || g->inv->open || g->inv->sheet_open || g->inv->store_open ||
        g->map_open || (g->au && g->au->vol_open))
        g_win.missions = g_win.help = g_win.warp = 0;
}

static const sf_tbd_table *mission_table(const sf_game *g, int no) {
    return g->items->has_tbd ? sf_tbd_find(&g->items->tbd, no) : NULL;
}

/* Row n of Table.Tbd 41 names QUESTn; 1 = taken, 2 = done, 0 = not listed. */
int mission_state(const sf_game *g, int n) {
    int v = n >= 0 && n < SF_SCR_NQUEST ? g->globals.quest[n] : 0;
    return v == 1 || v == 2 ? v : 0;
}

/* The list: 24 to a page in two columns, the page picked by the I and II
 * buttons (Status.njp 110..113). A click on a mission puts its text
 * (Table.Tbd 700 + n, a line per row) on the panel, Status.njp 58 over 59. */
static void draw_missions(sf_surface *s, const sf_game *g) {
    const sf_item_bank *ib = g->items;
    const sf_tbd_table *t = mission_table(g, 41);
    int ox = (s->w - 640) / 2;
    if (!ib->has_status || ib->status.npatterns <= 113) return;
    sf_draw_pattern_nokey(s, &ib->status, 10, ox, 0, -1, 1000, NULL);
    sf_draw_pattern_nokey(s, &ib->status, g_win.mis_page == 0 ? 112 : 110, ox, 0, -1, 1000, NULL);
    sf_draw_pattern_nokey(s, &ib->status, g_win.mis_page == 1 ? 113 : 111, ox, 0, -1, 1000, NULL);
    if (!t) return;
    for (int n = g_win.mis_page * MIS_PER_PAGE; n < t->rows && n < (g_win.mis_page + 1) * MIS_PER_PAGE; n++) {
        int st = mission_state(g, n), k = n % MIS_PER_PAGE;
        const char *name = sf_tbd_get_str(t, n, 0);
        if (!st) continue;
        int x = ox + MIS_X + (k / MIS_PER_COL) * MIS_COL_W, y = MIS_Y + (k % MIS_PER_COL) * MIS_ROW_H;
        char key[32];
        sf_draw_pattern(s, &ib->status, st == 1 ? 25 : 26, x, y, -1);
        snprintf(key, sizeof key, "quest.%d", n);
        if (name) win_game_text(s, g->i18n, key, x + 27, y + 6, name, "%s", st == 1 ? 0xFFE0E0E0u : 0xFF808080u);
    }
    int sel = g_win.mis_sel;
    const sf_tbd_table *text = sel >= 0 ? mission_table(g, 700 + sel) : NULL;
    if (sel < 0) return;
    static const int16_t cool[3] = { 800, 1000, 1200 };
    char key[32];
    sf_draw_pattern_nokey(s, &ib->status, 59, ox, 0, -1, 1000, cool);
    sf_draw_pattern_nokey(s, &ib->status, 58, ox, 0, -1, 1000, NULL);
    if (!text) return;
    snprintf(key, sizeof key, "quest.%d", sel);
    if (sf_tbd_get_str(t, sel, 0))
        win_game_text(s, g->i18n, key, ox + 190, 96, sf_tbd_get_str(t, sel, 0), "[%s]", 0xFFE0C000u);
    int pf = text_face(0); /* the mission text is Font00's (0x40cea0), the heading Font01's */
    for (int i = 0; i < text->rows; i++) {
        const char *line = sf_tbd_get_str(text, i, 0);
        snprintf(key, sizeof key, "quest.%d.%d", sel, i);
        if (line) win_game_text(s, g->i18n, key, ox + 190, 120 + 16 * i, line, "%s", 0xFFE0E0E0u);
    }
    text_face(pf);
}

/* ---- OpenSF HUD extras (none in the original; each behind its own OSF_X(hud_*) switch, off by
 * default). They only draw: no engine state, rand() or tick order is touched. */
int g_hud_bag_full;

/* hud_belt_count: every one carried of the pocket's item, belt and backpack, written once, on the first pocket that
 * holds it: the pockets share the backpack's spares ("Belt keys"), so a count on each would show those several times. */
static void hudx_belt_count(sf_surface *s, const sf_inv *inv, int pocket, int x, int y) {
    const int n = belt_item(inv, pocket);
    int c = 0;
    for (int i = 0; i < pocket; i++) {
        const int m = belt_item(inv, i);
        if (m >= 0 && inv->bag[m] == inv->bag[n]) return;
    }
    for (int i = 0; i < inv->bag_count; i++)
        if ((inv->bag_at[i].list == 0 || inv->bag_at[i].list == 1) && inv->bag[i] == inv->bag[n]) c += 1 + inv->bag_st[i].extra;
    char t[12];
    snprintf(t, sizeof t, "%d", c);
    draw_shadow_text(s, x, y - 1, t, 0xFFE0C080u); /* the item window's gold; top left: the bar's art has the pocket's key at the bottom right */
}

/* hud_class_progress: over the class name, the kill shares since the last level-up that 0x4134a0 weighs at the next
 * one (from level 5): magic 20 % Wizard, bowgun 30 % Hunter, subtypes 0 + 1 + 3 50 % Warrior, in that order, the
 * class held left out (as offered_class in pstat.c). Returns 1 when it drew. */
static int hudx_class_tip(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int mx, int my) {
    if (!inv->ps || mx < 17 || mx > 86 || my < 38 || my > 56) return 0;
    const int32_t *v = inv->ps->stats;
    int total = v[SF_PS_KILLS], cls = v[SF_PS_CLASS];
    const int64_t k[2] = { v[SF_PS_KILLS_MAGIC], v[SF_PS_KILLS_WEAPON + 5] };
    static const int NEED[3] = { 20, 30, 50 }, CLS[3] = { SF_CLASS_WIZARD, SF_CLASS_HUNTER, SF_CLASS_WARRIOR };
    static const char *const KEY[3] = { "ui.hx_wizard", "ui.hx_hunter", "ui.hx_warrior" };
    static const char *const DEF[3] = { "Wizard (magic)", "Hunter (bowgun)", "Warrior (swords, axes, ...)" };
    char lbl[5][48], val[5][16];
    int offer = cls;
    snprintf(lbl[0], sizeof lbl[0], "%s", sf_tr(i18n, "ui.hx_kills", "Kills since the last level"));
    snprintf(val[0], sizeof val[0], "%d", total);
    for (int i = 0; i < 3; i++) {
        /* 0x4134a0 truncates each share; the Warrior's is the sum of three truncated ones */
        int pct = i < 2 ? (total ? (int)(k[i] * 100 / total) : 0)
                        : total ? (int)(v[SF_PS_KILLS_WEAPON] * 100LL / total + v[SF_PS_KILLS_WEAPON + 1] * 100LL / total +
                                        v[SF_PS_KILLS_WEAPON + 3] * 100LL / total) : 0;
        snprintf(lbl[1 + i], sizeof lbl[1 + i], "%s", sf_tr(i18n, KEY[i], DEF[i]));
        snprintf(val[1 + i], sizeof val[1 + i], "%d%% / %d%%", pct, NEED[i]);
        if (offer == cls && cls != CLS[i] && pct >= NEED[i]) offer = CLS[i];
    }
    snprintf(lbl[4], sizeof lbl[4], "%s", sf_tr(i18n, "ui.hx_offer", "Offered at the next level"));
    /* the engine's class names, as the sheet prints them */
    snprintf(val[4], sizeof val[4], "%s", offer == cls ? "-" : offer == SF_CLASS_WIZARD ? (v[SF_PS_SEX] == 0 ? "Witch" : "Wizard")
                                          : offer == SF_CLASS_HUNTER ? "Hunter" : "Warrior");
    sheet_text_box(s, mx, my, (const char (*)[48])lbl, (const char (*)[16])val, 5, 0xFFE0E0E0u);
    return 1;
}

/* hud_enemy_info: the element's name in its colour, right of the tag (left of it at the screen's edge). The
 * enemy records have no level (sf_enemy_stats): there is none to show. */
static void hudx_enemy_info(sf_surface *s, const sf_i18n *i18n, int elem, int bx, int by, int tw) {
    static const char *const KEY[8] = { "ui.tt_elem_fire", "ui.tt_elem_water", "ui.tt_elem_earth", "ui.tt_elem_thunder",
                                        "ui.tt_elem_holy", "ui.tt_elem_dark", "ui.tt_elem_gel", "ui.tt_elem_metal" };
    static const char *const DEF[8] = { "Fire", "Water", "Earth", "Thunder", "Holy", "Dark", "Gel", "Metal" };
    static const uint32_t COL[8] = { 0xFFFF6040u, 0xFF60A0FFu, 0xFFC09050u, 0xFFFFE040u,
                                     0xFFFFFFC0u, 0xFFC070FFu, 0xFF70E070u, 0xFFB0B8C0u };
    const char *t = sf_tr(i18n, KEY[elem], DEF[elem]);
    int x = bx + tw + 4, w = text_px_width(t);
    if (x + w > s->w - 2) x = bx - 4 - w;
    draw_shadow_text(s, x, by + 2, t, COL[elem]);
}

/* hud_quest: the mission the bar last named (DRAWQUESTNAME) while it is taken, else the last taken one. The data
 * has no steps: its text (Table.Tbd 700 + n) is the whole briefing, shown as the Mission List does. */
static void hudx_quest(sf_surface *s, const sf_game *g, const sf_i18n *i18n) {
    int q = mission_state(g, g->quest_shown) == 1 ? (int)g->quest_shown : -1;
    for (int n = SF_SCR_NQUEST - 1; q < 0 && n >= 0; n--)
        if (mission_state(g, n) == 1) q = n;
    const sf_tbd_table *t = q >= 0 ? mission_table(g, 41) : NULL, *text = q >= 0 ? mission_table(g, 700 + q) : NULL;
    const char *raw = t ? sf_tbd_get_str(t, q, 0) : NULL;
    if (!raw) return;
    enum { MAXL = 12 };
    char line[MAXL][160], key[32];
    int n = 0, w = 0;
    for (int i = -1; i < (text ? text->rows : 0) && n < MAXL; i++) {
        const char *r = i < 0 ? raw : sf_tbd_get_str(text, i, 0);
        if (!r) continue;
        if (i < 0) snprintf(key, sizeof key, "quest.%d", q);
        else snprintf(key, sizeof key, "quest.%d.%d", q, i);
        const char *tr = sf_tr(i18n, key, r);
        if (tr == r) scs_text_to_ascii(line[n], sizeof line[n], r);
        else snprintf(line[n], sizeof line[n], "%s", tr);
        int lw = text_px_width(line[n]);
        if (lw > w) w = lw;
        n++;
    }
    int x = s->w - w - 12, y = 4;
    ui_plate(s, x - 4, y, w + 12, n * 13 + 6);
    for (int i = 0; i < n; i++)
        draw_shadow_text(s, x + 2, y + 3 + 13 * i, line[i], i ? 0xFFD0D0D0u : 0xFFE0C000u);
}

/* hud_warnings: one line each over the bar, centred. The companion's HP under 30 % (where its gauge starts to
 * blink); no healing item in the backpack or the belt while the player's HP is under half; a pickup refused for want
 * of room, for 90 ticks. */
static void hudx_warnings(sf_surface *s, const sf_inv *inv, const sf_i18n *i18n, int php, int pmax_hp,
                          const partner_t *pt) {
    const char *msg[3];
    int n = 0;
    if (pt && pt->present && pt->active && pt->hp > 0 && (int64_t)pt->hp * 100 < (int64_t)pt->st.hp_max * 30)
        msg[n++] = sf_tr(i18n, "ui.hx_pet_low", "The companion's HP is low");
    if (pmax_hp > 0 && php * 2 < pmax_hp) {
        int heal = 0;
        for (int i = 0; i < inv->bag_count && !heal; i++) {
            const sf_item *it = inv->bag[i];
            heal = (inv->bag_at[i].list == 0 || inv->bag_at[i].list == 1) && it->cat == SF_ITEM_CONSUMABLE &&
                   (it->drug[2] > 0 || it->drug[4] > 0);
        }
        if (!heal) msg[n++] = sf_tr(i18n, "ui.hx_no_potion", "No healing potions left");
    }
    if (g_hud_bag_full && inv->tick - (g_hud_bag_full - 1) < 90 && inv->tick >= g_hud_bag_full - 1)
        msg[n++] = sf_tr(i18n, "ui.hx_bag_full", "No room in the bag");
    for (int i = 0; i < n; i++) {
        int w = text_px_width(msg[i]), y = s->h - HUD_H - 52 - 14 * (n - 1 - i);
        draw_shadow_text(s, (s->w - w) / 2, y, msg[i], (inv->tick & 15) < 8 ? 0xFFFF7060u : 0xFFFFC0A0u);
    }
}

static void hudx_draw(sf_surface *s, const sf_game *g, const sf_inv *inv, const sf_i18n *i18n, int php, int pmax_hp,
                      const partner_t *pt) {
    if (!inv->sheet_open && !inv->magic_open && !inv->store_open && !inv->map_open && !inv->full_window && !inv->shop) {
        /* the companion's trip to town, over its HP gauge */
        char t[48];
        int left = g->pet.leaving > 0 ? PET_TRIP_TICKS : g->pet.away;
        t[0] = 0;
        if (left > 0) snprintf(t, sizeof t, sf_tr(i18n, "ui.p_hud", "In Town %d:%02d"), (left + 29) / 30 / 60, (left + 29) / 30 % 60);
        else if (g->pet.note_t > 0) snprintf(t, sizeof t, sf_tr(i18n, "ui.p_back", "+%d Gold"), (int)g->pet.note_gold);
        else if (g->pet.gold > 0) snprintf(t, sizeof t, sf_tr(i18n, "ui.p_full", "%d Gold: No Room"), (int)g->pet.gold);
        if (t[0]) draw_shadow_text(s, (s->w - 640) / 2 + 4, s->h - 480 + 380, t, 0xFFE0C080u);
    }
    if (OSF_X(hud_quest) && !inv->open && !inv->special_open && !inv->shop && !inv->full_window && !inv->map_open)
        hudx_quest(s, g, i18n);
    if (OSF_X(hud_warnings) && !inv->full_window && !inv->map_open) hudx_warnings(s, inv, i18n, php, pmax_hp, pt);
}

/* ---- The warp list (0x40c950; WARPGATE opens it, 0x44acd0 / 0x448490 its clicks) ----
 * A left-half window like the map: Status.njp 13 over x < 320, the places whose WARPn is set (table 40,
 * column 0 the name, 1 the scenario, 2 the spawn) ten to a page as rows of pattern 22 (frame), 24
 * (under the mouse) or 23 (under the mouse with the button held) at (52, 59 + 30 k), the name at (79, 65
 * + 30 k) in grey 0x80, 0xe0 when hovered (one pixel down and right while held). The rows' hit boxes
 * are x 32..288, y 63 + 30 k .. 85 + 30 k. A click plays clip 0x3a, sets the destination and closes every
 * window. Page arrows 11 / 12 (28..92 and 224..288 by 368..386; clip 0x3a) and the counter "%2d / %2d"
 * (the slash a full-width one) centred in 153 px from x 85 at y 370 (shadow 371). The game goes on
 * under it (the script is not stopped); a right click in the left half above the bar closes it, and
 * the page is kept between openings (+0xa934). */
enum { WARP_PER = 10 };

static int warp_flagged(const sf_game *g, const sf_tbd_table *t, int i) {
    return i < SF_SCR_NWARP && g->globals.warp[i] != 0 && t && i < t->rows;
}

static int warp_total(const sf_game *g, const sf_tbd_table *t) {
    int n = 0;
    for (int i = 0; t && i < t->rows; i++) n += warp_flagged(g, t, i);
    return n;
}

void warp_open(sf_game *g) {
    if (g->inv->shop || g->card_on || g_win.warp) return; /* 0x48ce44, 0x48ce6c, 0x48ce50 */
    win_close_others(g);
    g_win.warp = 1;
}

static void draw_warp(sf_surface *s, const sf_game *g) {
    const sf_item_bank *ib = g->items;
    const sf_tbd_table *t = mission_table(g, 40);
    int ox = (s->w - 640) / 2, mx = g_win.mx - ox, my = g_win.my;
    if (!ib->has_status || ib->status.npatterns <= 24) return;
    sf_draw_pattern_nokey(s, &ib->status, 13, ox, 0, -1, 1000, NULL);
    int pages = (warp_total(g, t) + 9) / 10, n = 0;
    for (int i = 0; t && i < t->rows; i++) {
        if (!warp_flagged(g, t, i)) continue;
        if (n >= g_win.warp_page * WARP_PER && n < (g_win.warp_page * 5 + 5) * 2) {
            int k = n % WARP_PER, pat = 22, shift = 0;
            uint32_t col = 0xFF808080u;
            if (mx >= 0x20 && mx <= 0x120 && my >= 0x3f + k * 0x1e && my <= 0x55 + k * 0x1e) {
                col = 0xFFE0E0E0u;
                shift = g_win.mdown;
                pat = g_win.mdown ? 23 : 24;
            }
            int y = k * 0x1e;
            sf_draw_pattern(s, &ib->status, pat, ox + 0x34, 0x3b + y, -1);
            const char *name = sf_tbd_get_str(t, i, 0);
            char key[32];
            snprintf(key, sizeof key, "warp.%d", i);
            if (name) win_game_text(s, g->i18n, key, ox + 0x4f + shift, 0x41 + y + shift, name, "%s", col);
        }
        n++;
    }
    if (g_win.warp_page > 0) sf_draw_pattern(s, &ib->status, 11, ox, 0, -1);
    if (g_win.warp_page < pages - 1 && pages > 1) sf_draw_pattern(s, &ib->status, 12, ox, 0, -1);
    if (pages != 0) {
        char txt[32];
        int la = g_opt.latin1_accents;
        if (g_font) g_opt.latin1_accents = 0; /* digits and the game's own full-width stroke: nothing to accent */
        snprintf(txt, sizeof txt, g_font ? "%2d \x81^ %2d" : "%2d  / %2d", g_win.warp_page + 1, pages);
        int x = ((0x99 - 6 * 8) >> 1) + 0x54; /* the string is 8 bytes long either way */
        draw_text(s, ox + x + 1, 0x173, txt, 0xFF000000u);
        draw_text(s, ox + x, 0x172, txt, 0xFFE0E0E0u);
        g_opt.latin1_accents = la;
    }
}

/* A left click on the list (0x40c950 reads the mouse in the same pass that draws it). */
static void warp_click(sf_game *g, int x, int y) {
    const sf_tbd_table *t = mission_table(g, 40);
    int total = warp_total(g, t), pages = (total + 9) / 10, n = 0;
    for (int i = 0; t && i < t->rows; i++) {
        if (!warp_flagged(g, t, i)) continue;
        if (n >= g_win.warp_page * WARP_PER && n < (g_win.warp_page * 5 + 5) * 2) {
            int k = n % WARP_PER;
            if (x >= 0x20 && x <= 0x120 && y >= 0x3f + k * 0x1e && y <= 0x55 + k * 0x1e) {
                if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
                g->warp_pending = 1;
                g->warp_scen = sf_tbd_get_int(t, i, 1, 0);
                g->warp_spawn = sf_tbd_get_int(t, i, 2, 0);
                win_close_others(g); /* 0x4170f0 */
                return;
            }
        }
        n++;
    }
    if (g_win.warp_page > 0 && x >= 0x1c && x <= 0x5c && y >= 0x170 && y <= 0x182) {
        g_win.warp_page--;
        if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
    }
    if (g_win.warp_page < pages - 1 && pages > 1 && x >= 0xe0 && x <= 0x120 && y >= 0x170 && y <= 0x182) {
        g_win.warp_page++;
        if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
    }
}

/* The press waits for the list's drawing pass, after the world's tick: a warp loads in the frame after the click's. */
void win_draw_tick(sf_game *g) {
    if (g_win.warp_press && g_win.warp) warp_click(g, g_win.warp_px, g_win.warp_py);
    g_win.warp_press = 0;
}

/* The help (0x40e710): the engine's one page, in its own words. The mouse over the keyboard, the player and the
 * companion on Status.njp 66. With the OpenSF Options switch "Extra Help Page" ON a second page lists OpenSF's own
 * keys and a hint line says how to turn it (off, a click or a key does nothing here). */
typedef struct { const char *lbl, *key, *def; } help_row;

static int help_pages(void) { return g_opt.help_extra ? HELP_PAGES : 1; }

static void help_rows(sf_surface *s, const sf_i18n *i18n, const help_row *r, int n,
                      int x, int y, int desc_x, int pitch, int tr_lbl) {
    for (int i = 0; i < n; i++) {
        char key[40];
        snprintf(key, sizeof key, "%s.k", r[i].key);
        win_text(s, x, y + i * pitch, tr_lbl ? sf_tr(i18n, key, r[i].lbl) : r[i].lbl, 0xFF8BA9C9u);
        win_text(s, desc_x, y + i * pitch, sf_tr(i18n, r[i].key, r[i].def), 0xFFC0C0C0u);
    }
}

/* The engine's strings, one line of its multi-line blocks each: the pad spaces are part of the text, so the
 * columns are 6 px cells counted from the block's x (the descriptions start 11 and 58 cells in on the
 * keyboard, the gestures 25 cells in on the mouse block). */
static void draw_help(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer) {
    static const char *MOUSE_N[7] = { "Attack While Moving", "Attack When Not Moving", "Use Magic", "Check Targets",
                                      "Companions's Attack", "Companion's Dash", "Let Companion Get Items" };
    static const char *KEY_L[10] = { "[F1]~[F9]", "[1]~[8]", "[N]", "[B]", "[P]", "[CTRL]", "[SHIFT]", "[SPACE]",
                                     "[H]", "[ENTER]" };
    static const char *KEY_R[10] = { "[S]", "[I]", "[M]", "[X]", "[Q]", "[R]", "[PrintScreen]", "[ScrollLock]",
                                     "[Pause]", "[ESC]" };
    static const char *DESC_L[10] = { "Actions with R-clicking", "Use Medicine in Belt Pocket",
                                      "Open the Navigation Window", "Land Mines", "Increased-Power Mode On", "Run",
                                      "Action w/o Movement", "Companion Active/Inactive", "Open Help Window",
                                      "Chat(w/ Shift, Chat w/ All)" };
    static const char *DESC_R[10] = { "Open Status Window", "Open Item Window", "Open Magic Window",
                                      "Open Special Item Window", "Open Mission List Window", "Switch Walk/Run",
                                      "Get Screen Shots", "Producers", "Save Image for Load Screen",
                                      "Open the Settings Menu" };
    static const help_row EXTRA_L[] = {
        { "[Arrows]", "help.x_arrows", "Walk, or scroll the Map" },
        { "[ENTER]", "help.x_enter", "Centre the Map on you" },
        { "[F12]", "help.x_save", "Save" },
        { "[V]", "help.x_vol", "Open the Volume Menu" },
        { "[F10]", "help.x_mute", "Sound On/Off" },
        { "[-] [+]","help.x_bgm", "Music Volume" },
        { "[F11]", "help.x_track", "Next Music" },
    };
    static const help_row EXTRA_R[] = {
        { "[PgUp][PgDn]", "help.x_scen", "Previous/Next Scenario" },
        { "[Home]", "help.x_weapon", "Weapon Layer (debug)" },
        { "[J]", "help.x_nav", "Walkable Ground (debug)" },
        { "[O]", "help.x_objs", "Map Objects On/Off" },
        { "[Left][Right]", "help.x_page", "Mission List: page" },
        { "[Up][Down]", "help.x_pick", "Dialogue: choose" },
    };
    const sf_item_bank *ib = g->items;
    const sf_i18n *i18n = g->i18n;
    int ox = (s->w - 640) / 2;
    if (!ib->has_status || ib->status.npatterns <= 66) return;
    sf_draw_pattern_nokey(s, &ib->status, 10, ox, 0, -1, 1000, NULL);
    if (g_opt.help_extra) {
        const char *hint = sf_tr(i18n, "help.hint", "Click or any key: other page - ESC: close"); /* OpenSF's */
        win_text(s, ox + 320 - text_px_width(hint) / 2, 362, hint, 0xFF808080u);
    }
    if (g_win.help_page == 1 && g_opt.help_extra) {
        win_text(s, ox + 42, 48, sf_tr(i18n, "help.t_extra", "OPENSF  \" EXTRA KEYS \""), 0xFFE0E040u);
        help_rows(s, i18n, EXTRA_L, (int)(sizeof EXTRA_L / sizeof *EXTRA_L), ox + 58, 72, ox + 142, 14, 0);
        help_rows(s, i18n, EXTRA_R, (int)(sizeof EXTRA_R / sizeof *EXTRA_R), ox + 322, 72, ox + 406, 14, 0);
        return;
    }
    win_text(s, ox + 42, 48, sf_tr(i18n, "help.t_mouse", "SHADOW FLARE  \" MOUSE ACTION HELP \""), 0xFFE0E040u);
    sf_draw_pattern_nokey(s, &ib->status, 66, ox + 64, 70, -1, 1000, NULL);
    blend_frame(s, ox + 63, 69, 232, 130, 0xFFFFFFFFu, 500); /* 0x40e710: a box packet (0x404), white, 500 */
    if (pl && pl->loaded) { /* standing, facing 7, as the engine shows them; a two-handed weapon (type 1, 3) stands as in the dye window */
        const sf_item *hw = g->inv->eq[SF_EQUIP_WEAPON];
        int hanim = hw && hw->subtype == 1 ? 24 : hw && hw->subtype == 3 ? 25 : P_ANIM_IDLE;
        if (hanim >= pl->caf.nanims) hanim = P_ANIM_IDLE;
        int16_t ptint[PLAYER_NLAYERS][3];
        uint32_t pmask = player_layers(g->inv, hanim, weapon_layer, ptint);
        sf_draw_caf_frame_layers(s, &pl->caf, &pl->sprites, pl->has_shadow ? &pl->shadow : NULL,
                                 hanim, 7, g_win.tick % caf_len(&pl->caf, hanim, 7),
                                 ox + 152, 148, pmask, -1, NULL, ptint, PLAYER_NLAYERS);
    }
    const partner_t *pt = &g->partner;
    if (pt->active && pt->ca.caf.nanims > 0)
        sf_draw_caf_frame_tinted(s, &pt->ca.caf, &pt->ca.sprites, pt->ca.has_shadow ? &pt->ca.shadow : NULL,
                                 0, 7, g_win.tick % caf_len(&pt->ca.caf, 0, 7), ox + 212, 158, 0, -1,
                                 pt->look.tint);
    /* Mouse actions: the names at (310, 68), line pitch 20, the gestures 25 cells (150 px) to the right.
     * Rows 0..2 follow the click scheme (0x48d540, always 1 here) and whether a spell is chosen (+0x1288 = 1
     * is the plain attack). */
    const char *gest[7] = {
        "L-click on Enemy",
        "SHIFT+L-click",
        g->inv->sel_spell < 0 ? "Magic Not Selected" : "R-click ",
        "L-click   Near  Object  ",
        "TAB+L-click on Enemy",
        "TAB+R-click on Enemy",
        "TAB+L-click on Items  ",
    };
    static const char *GKEY[7] = { "help.o_g0", "help.o_g1", "help.o_g2", "help.o_g3", "help.o_g4", "help.o_g5",
                                   "help.o_g6" };
    for (int i = 0; i < 7; i++) {
        char key[24];
        snprintf(key, sizeof key, "help.o_m%d", i);
        win_text(s, ox + 310, 68 + 20 * i, sf_tr(i18n, key, MOUSE_N[i]), 0xFF8BA9C9u);
        win_text(s, ox + 460, 68 + 20 * i,
                 sf_tr(i18n, i == 2 && g->inv->sel_spell >= 0 ? "help.o_g2b" : GKEY[i], gest[i]), 0xFFC0C0C0u);
    }
    /* Keyboard: two blocks of ten lines at (58, 232), pitch 14, the keys in the engine's blue and what they
     * do in grey; the right block 44 and 58 cells in. */
    win_text(s, ox + 42, 211, sf_tr(i18n, "help.t_keys", "SHADOW FLARE  \" KEYBOARD HELP \""), 0xFFE0E040u);
    for (int i = 0; i < 10; i++) {
        char key[24], lbl[24];
        const char *tilde = g_opt.latin1_accents ? "~ " : "\x81`"; /* the full-width wave dash: 12 px */
        for (int side = 0; side < 2; side++) {
            const char *src = side ? KEY_R[i] : KEY_L[i];
            char *o = lbl;
            for (; *src; src++) {
                if (*src == '~') { memcpy(o, tilde, 2); o += 2; }
                else *o++ = *src;
            }
            *o = 0;
            snprintf(key, sizeof key, "help.o_%c%d", side ? 'r' : 'l', i);
            win_text(s, ox + (side ? 322 : 58), 232 + 14 * i, lbl, 0xFF8BA9C9u);
            win_text(s, ox + (side ? 406 : 124), 232 + 14 * i,
                     sf_tr(i18n, key, side ? DESC_R[i] : DESC_L[i]), 0xFFC0C0C0u);
        }
    }
}

/* ---- The dye window (CHANGECOLOR; 0x40f9e0, Status.njp 102..109) ----
 * Tabs: 0 the weapon, 1 the shield (only one shown on the body), 2 the body
 * armor; a 4x4 grid of the 16 dyes, a default button, a cross that turns the
 * preview, OK and Cancel. A dye is the item instance's tag (0..15, -1 =
 * the item's own colour). Coordinates on the 640x480 screen. */
static const int DYE_SLOT[3] = { SF_EQUIP_WEAPON, SF_EQUIP_SHIELD, SF_EQUIP_BODY };

static int dye_has(const sf_inv *inv, int tab) {
    const sf_item *it = inv->eq[DYE_SLOT[tab]];
    return it && (tab != 1 || it->equip_layer >= 0);
}

/* The engine's tab walk: an empty tab moves on to the next, past the last
 * to none. */
static int dye_tab_now(const sf_inv *inv) {
    int t = g_win.dye_tab;
    if (t < 0) t = dye_has(inv, 0) ? 0 : dye_has(inv, 1) ? 1 : dye_has(inv, 2) ? 2 : -1;
    if (t == 0 && !inv->eq[SF_EQUIP_WEAPON]) t = 1;
    if (t == 1 && !inv->eq[SF_EQUIP_SHIELD]) t = 2;
    if (t == 2 && !inv->eq[SF_EQUIP_BODY]) t = -1;
    return t;
}

void dye_open(sf_game *g) {
    if (win_blocked(g) && !g->dlg->open) return;
    win_close_others(g);
    g->inv->magic_open = g->inv->special_open = 0;
    for (int t = 0; t < 3; t++) g_win.dye_save[t] = g->inv->eq_st[DYE_SLOT[t]].tag;
    g_win.dye = 1;
    g_win.dye_tab = 0;
}

/* Cancel, ESC and anything that closes every window: the colours go back. */
void dye_cancel(sf_game *g) {
    if (!g_win.dye) return;
    for (int t = 0; t < 3; t++)
        if (g->inv->eq[DYE_SLOT[t]]) g->inv->eq_st[DYE_SLOT[t]].tag = g_win.dye_save[t];
    g_win.dye = 0;
}

static int in_box(int x, int y, int x0, int y0, int x1, int y1) { /* the engine's open bounds */
    return x > x0 && x < x1 && y > y0 && y < y1;
}

/* The player (animation 9, facing 5) and the companion at the card table (0x40da90). */
void draw_card_figures(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer, int ox, int oy) {
    if (pl && pl->loaded && pl->caf.nanims > 9) {
        int16_t ptint[PLAYER_NLAYERS][3];
        uint32_t pmask = player_layers(g->inv, 9, weapon_layer, ptint);
        sf_draw_caf_frame_layers(s, &pl->caf, &pl->sprites, pl->has_shadow ? &pl->shadow : NULL, 9, 5,
                                 g_win.tick % caf_len(&pl->caf, 9, 5), ox + 504, oy + 320, pmask, -1, NULL, ptint,
                                 PLAYER_NLAYERS);
    }
    const partner_t *pt = &g->partner;
    if (pt->active && pt->ca.caf.nanims > 0)
        sf_draw_caf_frame_tinted(s, &pt->ca.caf, &pt->ca.sprites, pt->ca.has_shadow ? &pt->ca.shadow : NULL,
                                 0, 5, g_win.tick % caf_len(&pt->ca.caf, 0, 5), ox + 564, oy + 340, 0, -1,
                                 pt->look.tint);
}

static void draw_dye(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer) {
    const sf_item_bank *ib = g->items;
    const sf_inv *inv = g->inv;
    if (!ib->has_status || ib->status.npatterns <= 109) return;
    int ox = (s->w - 640) / 2, mx = g_win.mx - ox, my = g_win.my;
    sf_draw_pattern_nokey(s, &ib->status, 102, ox, 0, -1, 1000, NULL);
    sf_draw_pattern(s, &ib->status, 105, ox, 0, -1);
    if (in_box(mx, my, 0xc5, 299, 0xf1, 0x13d)) sf_draw_pattern_nokey(s, &ib->status, 106, ox, 0, -1, 1000, NULL);
    if (in_box(mx, my, 0x14e, 299, 0x1c4, 0x13d)) sf_draw_pattern_nokey(s, &ib->status, 104, ox, 0, -1, 1000, NULL);
    int tab = dye_tab_now(inv);
    if (tab >= 0) {
        static const int TAB_PAT[3] = { 108, 107, 103 };
        sf_draw_pattern(s, &ib->status, TAB_PAT[tab], ox, 0, -1);
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++)
                sf_draw_pattern_nokey(s, &ib->status, 109, ox + c * 32, r * 24, -1, 1000, equip_dye(r * 4 + c));
        int cur = inv->eq_st[DYE_SLOT[tab]].tag;
        if (cur >= 0 && cur < 16) {
            int bx = ox + (cur % 4) * 32 + 332, by = (cur / 4) * 24 + 187;
            blend_frame(s, bx, by, 26, 18, 0xFFFFFFFFu, 500); /* 0x40f9e0: a box packet (0x404), white, 500 */
        }
    }
    if (pl && pl->loaded) { /* the player as dyed, turned by the cross; two-handed weapons stand as they do */
        const sf_item *w = inv->eq[SF_EQUIP_WEAPON];
        int anim = w && w->subtype == 1 ? 24 : w && w->subtype == 3 ? 25 : P_ANIM_IDLE;
        if (anim >= pl->caf.nanims) anim = P_ANIM_IDLE;
        int16_t ptint[PLAYER_NLAYERS][3];
        uint32_t pmask = player_layers(inv, anim, weapon_layer, ptint);
        sf_draw_caf_frame_layers(s, &pl->caf, &pl->sprites, pl->has_shadow ? &pl->shadow : NULL, anim,
                                 g_win.dye_dir, g_win.tick % caf_len(&pl->caf, anim, g_win.dye_dir),
                                 ox + 269, 244, pmask, -1, NULL, ptint, PLAYER_NLAYERS);
    }
}

/* A left click on the dye window. Returns 1 when it took it. */
static int dye_click(sf_game *g, int x, int y) {
    sf_inv *inv = g->inv;
    int tab = dye_tab_now(inv);
    for (int r = 0; tab >= 0 && r < 4; r++)
        for (int c = 0; c < 4; c++)
            if (x >= 332 + 32 * c && x <= 357 + 32 * c && y >= 187 + 24 * r && y <= 204 + 24 * r)
                inv->eq_st[DYE_SLOT[tab]].tag = r * 4 + c;
    if (x > 0xad && x < 0xd6) { /* the three tabs */
        int t = y > 0xc6 && y < 0xd7 ? 0 : y > 0xde && y < 0xef ? 1 : y > 0xf6 && y < 0x107 ? 2 : -1;
        if (t >= 0 && dye_has(inv, t)) {
            g_win.dye_tab = t;
            if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
        }
    }
    if (in_box(x, y, 0xd7, 0xb3, 0x13b, 0x112)) { /* the cross: 3x3 cells of 33x31 */
        static const int DIR[9] = { 5, 4, 3, 6, -1, 2, 7, 0, 1 };
        int c = (x - 0xd8) / 33, r = (y - 0xb4) / 31;
        if (c >= 0 && c < 3 && r >= 0 && r < 3 && DIR[r * 3 + c] >= 0) g_win.dye_dir = DIR[r * 3 + c];
    }
    if (tab >= 0 && in_box(x, y, 399, 0x117, 0x1d0, 0x128)) inv->eq_st[DYE_SLOT[tab]].tag = -1; /* default */
    if (in_box(x, y, 0xc5, 299, 0xf1, 0x13d)) { /* OK */
        g_win.dye = 0;
        if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
    }
    if (in_box(x, y, 0x14e, 299, 0x1c4, 0x13d)) { /* Cancel */
        dye_cancel(g);
        if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
    }
    return 1;
}

void draw_windows(sf_surface *s, const sf_game *g, const char_assets *pl, uint32_t weapon_layer) {
    if (g_win.dye) draw_dye(s, g, pl, weapon_layer);
    if (g_win.warp) draw_warp(s, g);
    if (g_win.missions) draw_missions(s, g);
    if (g_win.help) draw_help(s, g, pl, weapon_layer);
}

/* A click with one of the two open. Returns 1 when the window took it: the
 * bar below stays live. Right button: closes (the engine's routines that
 * close on a click above the bar). */
int win_click(sf_game *g, int mx, int my, int left) {
    int x = mx - (SCREEN_W - 640) / 2;
    if (g_win.warp) {
        if (x >= 320 || my >= WIN_BOTTOM) return 0; /* 0x44acd0, 0x448490: the left half above the bar */
        if (!left) g_win.warp = 0;                  /* a right click closes it, silently */
        else { g_win.warp_press = 1; g_win.warp_px = x; g_win.warp_py = my; }
        return 1;
    }
    if (g_win.dye) {
        if (my >= WIN_BOTTOM) return 0;
        if (!left) { /* 0x44ade0: a right click above the bar puts the colours back (0x410360) and closes it */
            dye_cancel(g);
            return 1;
        }
        return dye_click(g, x, my);
    }
    if ((!g_win.missions && !g_win.help) || my >= WIN_BOTTOM) return 0;
    if (!left) {
        g_win.missions = g_win.help = 0;
        return 1;
    }
    if (g_win.help) {
        g_win.help_page = (g_win.help_page + 1) % help_pages();
        return 1;
    }
    if (g_win.mis_sel >= 0) { /* any click puts the text away */
        g_win.mis_sel = -1;
        return 1;
    }
    const sf_tbd_table *t = mission_table(g, 41);
    int page = my > 9 && my < 33 ? (x > 275 && x < 296 ? 0 : x > 343 && x < 364 ? 1 : -1) : -1;
    if (page >= 0) {
        g_win.mis_page = page;
        if (g->au) audio_play_sfx(g->au, 0x3a, 0.6f);
        return 1;
    }
    for (int k = 0; t && k < MIS_PER_PAGE; k++) {
        int n = g_win.mis_page * MIS_PER_PAGE + k;
        int rx = MIS_X + (k / MIS_PER_COL) * MIS_COL_W, ry = MIS_Y + (k % MIS_PER_COL) * MIS_ROW_H;
        if (n < t->rows && mission_state(g, n) && x >= rx && x < rx + MIS_ROW_W &&
            my >= ry && my < ry + MIS_ROW_H)
            g_win.mis_sel = n;
    }
    return 1;
}

/* A key with one of the two open: they take them all. help/missions: the
 * key is bound to that action (play_keys.c; H and Q by default). */
void win_key(sf_game *g, SDL_Keycode key, int help, int missions) {
    if (key == SDLK_LSHIFT || key == SDLK_RSHIFT || key == SDLK_LCTRL || key == SDLK_RCTRL ||
        key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI || key == SDLK_RGUI)
        return;
    if (g_win.help) {
        if (key == SDLK_ESCAPE || help) g_win.help = 0;
        else if (missions) missions_open(g);
        else g_win.help_page = (g_win.help_page + 1) % help_pages();
        return;
    }
    if (help) help_open(g);
    else if (missions) g_win.missions = 0;
    else if (g_win.mis_sel >= 0) g_win.mis_sel = -1;
    else if (key == SDLK_ESCAPE) g_win.missions = 0;
    else if (key == SDLK_LEFT || key == SDLK_PAGEUP) g_win.mis_page = 0;
    else if (key == SDLK_RIGHT || key == SDLK_PAGEDOWN) g_win.mis_page = 1;
    else if (key == SDLK_TAB) g_win.mis_page ^= 1;
}

/* The credits are a table of strings in the game's ShadowFlare.exe, each led
 * by a style digit; the routine that rolls them lists them in its own order
 * (ORDER: 0 = the title line, n = the n-th string before it in the file, 22
 * = the one after it, -1 = a gap). Anything unexpected and nothing is shown. */
static int staff_line_ok(const unsigned char *p, long n) {
    if (n < 2 || n >= STAFF_LEN || p[0] < '0' || p[0] > '3') return 0;
    for (long i = 0; i < n; i++)
        if (p[i] < 0x20 || p[i] > 0x7e) return 0;
    return 1;
}

static void staff_load(const char *gamedir) {
    static const char ANCHOR[] = "SHADOW FLARE STAFF";
    static const signed char ORDER[] = {
        0, 1, 2, -1, 3, 22, -1, 4, 5, -1, 6, 7, -1, 8, 22, -1, 9, 10, -1, 11, 12, -1,
        13, 14, 15, 16, -1, 17, 18, 19, 20, -1, 21,
    };
    enum { BACK = 21, NSTR = BACK + 2, ALEN = (int)sizeof ANCHOR - 1 };
    char path[2048];
    long at[NSTR], len[NSTR], size = 0, hit = -1;
    unsigned char *buf = NULL;
    g_win.staff_loaded = 1;
    g_win.staff_n = 0;
    if (!gamedir || !sf_path_ci(path, sizeof path, gamedir, "ShadowFlare.exe")) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
    if (size > 4096 && size < (16L << 20) && fseek(f, 0, SEEK_SET) == 0 && (buf = malloc((size_t)size + 1))) {
        if (fread(buf, 1, (size_t)size, f) != (size_t)size) { free(buf); buf = NULL; }
    }
    fclose(f);
    if (!buf) return;
    buf[size] = 0;
    for (long i = 1; i + ALEN < size && hit < 0; i++)
        if (buf[i] == (unsigned char)ANCHOR[0] && !memcmp(buf + i, ANCHOR, ALEN)) hit = i;
    int ok = hit > 0;
    if (ok) { /* the title: back to its style digit, on to its end */
        long a = hit, e = hit;
        while (a > 0 && buf[a - 1] && hit - a < STAFF_LEN) a--;
        while (e < size && buf[e]) e++;
        at[0] = a;
        len[0] = e - a;
        ok = staff_line_ok(buf + a, e - a);
        long q = e; /* the one string after it, past the padding */
        while (q < size && !buf[q] && q - e <= 4) q++;
        long qe = q;
        while (qe < size && buf[qe] && qe - q < STAFF_LEN) qe++;
        at[NSTR - 1] = q;
        len[NSTR - 1] = qe - q;
        ok = ok && q > e && q - e <= 4 && staff_line_ok(buf + q, qe - q);
    }
    for (int k = 1; ok && k <= BACK; k++) { /* and the ones before it */
        long p = at[k - 1], e = p;
        while (e > 0 && !buf[e - 1] && p - e <= 4) e--;
        long a = e;
        while (a > 0 && buf[a - 1] && e - a < STAFF_LEN) a--;
        at[k] = a;
        len[k] = e - a;
        ok = e < p && p - e <= 4 && staff_line_ok(buf + a, e - a);
    }
    if (ok) {
        int n = (int)(sizeof ORDER / sizeof *ORDER);
        for (int i = 0; i < n && i < STAFF_MAX; i++) {
            g_win.staff[i][0] = 0;
            if (ORDER[i] < 0) continue;
            memcpy(g_win.staff[i], buf + at[ORDER[i]], (size_t)len[ORDER[i]]);
            g_win.staff[i][len[ORDER[i]]] = 0;
        }
        g_win.staff_n = n < STAFF_MAX ? n : STAFF_MAX;
    }
    free(buf);
}

/* ScrollLock: rolls the credits, unless they are rolling. */
void staff_start(const char *gamedir) {
    if (!g_win.staff_loaded) staff_load(gamedir);
    if (g_win.staff_n > 0 && g_win.staff_t < 0) g_win.staff_t = 0, g_win.staff_new = 1;
}

/* ---- the CLOSE tab above the bar (0x4088b0, driven by 0x404760) ----
 * Status.njp 27..31, 39 x 16, at x 301: while any window is open it slides up from the bar's top
 * (20 ticks, y 413 -> 394), holds at y 393 blinking through patterns 27, 28, 29, 30, 30, 29, 28, 27
 * (4 ticks each), and slides back down (20 ticks) once every window is closed. A left click on it while it
 * holds (0x445b50: x 301..339 y 399..408, or x 314..326 y 393..398) plays clip 0x39 and presses it (state 3):
 * the next tick it shuts every window (0x4170f0) and falls, drawn as pattern 31 for that tick. One step a tick,
 * on packet layer 4, with the windows and under the bar (layer 5). */
static struct { int state, t, pat, y; } g_tab = { .pat = -1 };

void bar_tab_tick(sf_game *g, int esc_open) {
    const sf_inv *inv = g->inv;
    int any = inv && (inv->open || inv->special_open || inv->sheet_open || inv->magic_open || inv->store_open ||
                      inv->shop);
    any = any || esc_open || g->map_open || g_win.missions || g_win.help || g_win.dye || g_win.warp || (g->au && g->au->vol_open);
    if (!any) {
        if (g_tab.state == 2) g_tab.state = 4;
    } else if (g_tab.state == 0) {
        g_tab.state = 1;
    }
    g_tab.pat = -1;
    switch (g_tab.state) {
    case 1:
        g_tab.y = 0x19d - g_tab.t;
        g_tab.pat = 0x1b;
        if (++g_tab.t > 0x13) { g_tab.state = 2; g_tab.t = 0; }
        break;
    case 2: {
        static const int PAT[8] = { 0x1b, 0x1c, 0x1d, 0x1e, 0x1e, 0x1d, 0x1c, 0x1b };
        g_tab.y = 0x189;
        g_tab.pat = PAT[(g_tab.t >> 2) & 7];
        g_tab.t++;
        break;
    }
    case 3: /* pressed (0x4088b0 case 3): every window shut, except a trade that has an unpaid shop item in the hand */
        if (!g->inv->shop || !g->inv->held_shop) win_close_others(g);
        g_tab.state = 5;
        g_tab.t = 0;
        g_tab.pat = 0x1f;
        g_tab.y = 0x189;
        break;
    case 4:
        g_tab.state = 5;
        g_tab.t = 0;
        /* fall through */
    case 5:
        g_tab.y = 0x189 + g_tab.t;
        g_tab.pat = 0x1b;
        if (++g_tab.t > 0x13) { g_tab.state = 0; g_tab.t = 0; }
        break;
    default:
        break;
    }
}

/* 0x445b50, the left-click chain's third entry. (bx, by) in the 640 x 480 frame. Returns 1 when it took the click. */
int ui_tab_click(sf_audio *au, int bx, int by) {
    if (g_tab.state != 2) return 0;
    if (!((bx > 300 && bx < 340 && by > 398 && by < 409) || (bx > 313 && bx < 327 && by > 392 && by < 399))) return 0;
    g_tab.state = 3;
    audio_play_sfx(au, 0x39, 0.7f);
    return 1;
}

static void draw_bar_tab(sf_surface *s, const sf_item_bank *ib) {
    if (g_tab.pat < 0 || !ib->has_status) return;
    hud_pattern(s, &ib->status, g_tab.pat, (s->w - 640) / 2 + 0x12d, s->h - 480 + g_tab.y);
}

/* One 33 ms tick of the windows' clocks. */
void win_tick(void) {
    g_win.tick++;
    for (int k = 0; k < 3; k++) if (g_bar_flash[k] > 0) g_bar_flash[k]--;
    /* 0x4026e0 (the window thread) sets the clock to 0; 0x412380 draws, then counts: the first tick shows t = 0 */
    if (g_win.staff_new) g_win.staff_new = 0;
    else if (g_win.staff_t >= 0 && ++g_win.staff_t >= STAFF_END) g_win.staff_t = -1;
}

/* The credits: up the right side at 2 px a tick to y = 8, held there until
 * tick 800, gone in 30 more; the clock runs on to 1400 before ScrollLock
 * works again. Over the bar (credits.in: the original's lines run across it). */
void draw_staff(sf_surface *s, int bar_h) {
    int t = g_win.staff_t;
    if (t < 0) return;
    int alpha = t < STAFF_HOLD ? 1000 : (STAFF_HOLD + STAFF_FADE - t) * 1000 / STAFF_FADE;
    int y = (240 - t) * 2 < 8 ? 8 : (240 - t) * 2, x = s->w - 220;
    sf_surface clip = { s->px, s->w, s->h - bar_h, s->pitch };
    if (alpha <= 0 || clip.h <= 0) return;
    for (int i = 0; i < g_win.staff_n; i++) {
        const char *ln = g_win.staff[i];
        if (!ln[0]) { y += 8; continue; }
        uint32_t col = ln[0] == '0' ? 0xFFC0C040u : ln[0] == '1' ? 0xFFC0C0C0u
                     : ln[0] == '2' ? 0xFFE0E040u : 0xFFB0B0B0u;
        uint32_t cell[12 * STAFF_LEN * 6]; /* the line by itself, to blend it */
        int w = (int)strlen(ln + 1) * 6 + 1;
        sf_surface ts = { cell, w, 12, w };
        memset(cell, 0, sizeof(uint32_t) * (size_t)w * 12);
        win_text(&ts, 0, 0, ln + 1, col);
        for (int yy = 0; yy < 12; yy++)
            for (int xx = 0; xx < w; xx++)
                if (cell[yy * w + xx])
                    blend_rect(&clip, x + xx, y + yy, 1, 1, cell[yy * w + xx], alpha);
        y += 13;
    }
}


/* ---- ESC menu ----
 * After the game's own: a dark box, the chosen value white and the others
 * grey. OpenSF's video rows, then the original's: semi-transparent objects
 * and shadows, darkness, click range and click priority. */

static const char *const VIDEO_FILE = "opensf-video.cfg";

/* ---- OpenSF extras (OSF_EXTRAS in play.h) ---- */
osf_extras g_x, g_x_net;
int g_osf_tab;
typedef struct { const char *key, *def; int sec; size_t off; int on, cls; } osf_x_row;
static const osf_x_row OSF_XT[] = {
#define OSF_X_ROW(f, label, sec, on, cls) { #f, label, sec, offsetof(osf_extras, f), on, cls },
    OSF_EXTRAS(OSF_X_ROW)
#undef OSF_X_ROW
    { NULL, NULL, 0, 0, 0, 0 },
};
static const char *const EXTRAS_FILE = "opensf-extras.cfg";
static int g_x_loaded;

int osf_x_count(void) { return (int)(sizeof OSF_XT / sizeof OSF_XT[0]) - 1; }

int osf_x_find(const char *key) {
    for (int i = 0; i < osf_x_count(); i++)
        if (!strcmp(key, OSF_XT[i].key)) return i;
    return -1;
}

void osf_x_set(int i, int on) {
    if (i >= 0 && i < osf_x_count()) *(int *)((char *)&g_x + OSF_XT[i].off) = on != 0;
}

uint32_t extras_net_start(char *list, size_t sz) {
    const char *key[sizeof OSF_XT / sizeof OSF_XT[0]];
    int n = 0;
    size_t at = 0;
    if (sz) list[0] = 0;
    memset(&g_x_net, 0, sizeof g_x_net);
    for (int i = 0; i < osf_x_count(); i++) {
        if (OSF_XT[i].cls != OSF_HARD || !g_x.hard_net || !*(const int *)((const char *)&g_x + OSF_XT[i].off)) continue;
        *(int *)((char *)&g_x_net + OSF_XT[i].off) = 1;
        if (at < sz) at += (size_t)snprintf(list + at, sz - at, "%s%s", n ? ", " : "", OSF_XT[i].key);
        key[n++] = OSF_XT[i].key;
    }
    return sf_net_mods_hash(key, n);
}

void extras_load(void) {
    g_x_loaded = 1;
    for (int i = 0; i < osf_x_count(); i++) osf_x_set(i, OSF_XT[i].on); /* a key the file lacks keeps its default */
    FILE *f = fopen(EXTRAS_FILE, "r");
    if (!f) return;
    char line[160], k[64];
    int val;
    while (fgets(line, sizeof line, f))
        if (sscanf(line, " %63[^= \t\n] = %d", k, &val) == 2)
            for (int i = 0; i < osf_x_count(); i++)
                if (!strcmp(k, OSF_XT[i].key)) osf_x_set(i, val);
    fclose(f);
}

/* --test-extras: every switch on, written, cleared, read back; what a network session reads of each class. */
int extras_selftest(void) {
    int fail = 0, n = osf_x_count();
    extras_load();
    osf_extras keep = g_x;
    for (int i = 0; i < n; i++) osf_x_set(i, 1);
    extras_store();
    memset(&g_x, 0, sizeof g_x);
    extras_load();
    for (int i = 0; i < n; i++) fail += !*(const int *)((const char *)&g_x + OSF_XT[i].off);
    char mods[256];
    g_x.hard_net = 0; /* hard mods stay out: the original's build triple */
    fail += extras_net_start(mods, sizeof mods) != 0 || mods[0];
    g_net_active = 1;
    fail += !OSF_X(alt_tags) || OSF_X(auto_gold) || OSF_X(pet_bag);
    g_net_active = 0;
    g_x.hard_net = 1;
    fail += extras_net_start(mods, sizeof mods) == 0 || !strstr(mods, "auto_gold") || strstr(mods, "pet_bag") || strstr(mods, "alt_tags");
    g_x.auto_gold = 0; /* flipped in the session: nothing changes until it ends */
    g_net_active = 1;
    fail += !OSF_X(auto_gold) || OSF_X(pet_bag);
    g_net_active = 0;
    fail += OSF_X(auto_gold) || !OSF_X(pet_bag) || extras_net_start(mods, sizeof mods) != 0;
    fail += OSF_X(alt_tags) != 1 || osf_x_find("alt_tags") < 0 || osf_x_find("no_such") != -1;
    g_x = keep;
    extras_store();
    fprintf(stderr, "extras: %d switches, %s\n", n, fail ? "FAIL" : "ok");
    return fail != 0;
}

void extras_store(void) {
    if (!g_x_loaded) return;
    FILE *f = fopen(EXTRAS_FILE, "w");
    if (!f) return;
    fprintf(f, "# OpenSF extras (ESC > OpenSF Options): key=value, 1 = on, 0 = off\n");
    for (int i = 0; i < osf_x_count(); i++)
        fprintf(f, "%s=%d\n", OSF_XT[i].key, *(const int *)((const char *)&g_x + OSF_XT[i].off));
    fclose(f);
}



void video_load(video_cfg *v, float *sfx, float *bgm) {
    extras_load();
    FILE *f = fopen(VIDEO_FILE, "r");
    if (!f) return;
    int full, aspect, scale, a, b;
    if (fscanf(f, "%d %d %d %d %d", &full, &aspect, &scale, &a, &b) == 5 &&
        aspect >= 0 && aspect < 4 && scale >= 1 && scale <= 3) {
        *v = (video_cfg){ full != 0, aspect, scale, full != 0 };
        *sfx = a < 0 ? 0 : a > 100 ? 1.0f : a / 100.0f;
        *bgm = b < 0 ? 0 : b > 100 ? 1.0f : b / 100.0f;
        play_opt o = g_opt; /* second line: the original's options (the last two came later) */
        int unused, steady_unused, unused19, unused27 = 0; /* retired: 27th "Companion Streak Only on Dash", 13th "Fixed Spell Bar", 14th "Steady Attack", 19th "Weapon Set Buttons" */
        int n = fscanf(f, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", &o.objects,
                       &o.shadow, &o.darkness, &o.range, &o.prio[0], &o.prio[1], &o.prio[2],
                       &o.prio[3], &o.prio[4], &o.save_image, &o.range_box, &o.sfx_mix, &unused,
                       &steady_unused, &o.dbl_click, &o.end_credits, &o.usable_hint, &o.belt_press,
                       &unused19, &o.smooth_cam, &o.fixed_walk, &o.bg_sound, &o.close_btn, &o.balloon_on_screen, &o.latin1_accents, &o.help_extra, &unused27, &o.path_assist);
        if (n >= 9 && o.range >= 0 && o.range <= 4 && opt_prio_ok(o.prio)) {
            o.objects = o.objects != 0;
            o.shadow = o.shadow != 0;
            o.darkness = o.darkness != 0;
            o.save_image = n >= 10 ? o.save_image != 0 : g_opt.save_image;
            o.range_box = n >= 11 ? o.range_box != 0 : g_opt.range_box;
            o.sfx_mix = n >= 12 ? o.sfx_mix != 0 : g_opt.sfx_mix;
            o.dbl_click = n >= 15 ? o.dbl_click != 0 : g_opt.dbl_click;
            o.end_credits = n >= 16 ? o.end_credits != 0 : g_opt.end_credits;
            o.usable_hint = n >= 17 ? o.usable_hint != 0 : g_opt.usable_hint;
            o.belt_press = n >= 18 ? o.belt_press != 0 : g_opt.belt_press;
            o.smooth_cam = n >= 20 ? o.smooth_cam != 0 : g_opt.smooth_cam;
            o.fixed_walk = n >= 21 ? o.fixed_walk != 0 : g_opt.fixed_walk;
            o.bg_sound = n >= 22 ? o.bg_sound != 0 : g_opt.bg_sound;
            o.close_btn = n >= 23 ? o.close_btn != 0 : g_opt.close_btn;
            o.balloon_on_screen = n >= 24 ? o.balloon_on_screen != 0 : g_opt.balloon_on_screen;
            o.latin1_accents = n >= 25 ? o.latin1_accents != 0 : 1;
            o.help_extra = n >= 26 ? o.help_extra != 0 : 0;
            o.path_assist = n >= 28 ? o.path_assist != 0 : 0;
            g_opt = o;
        }
    }
    fclose(f);
}

void video_store(const video_cfg *v, float sfx, float bgm) {
    extras_store();
    FILE *f = fopen(VIDEO_FILE, "w");
    if (!f) return;
    fprintf(f, "%d %d %d %d %d\n", v->start_full, v->aspect, v->scale, (int)(sfx * 100 + 0.5f),
            (int)(bgm * 100 + 0.5f));
    fprintf(f, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", g_opt.objects,
            g_opt.shadow, g_opt.darkness, g_opt.range, g_opt.prio[0], g_opt.prio[1],
            g_opt.prio[2], g_opt.prio[3], g_opt.prio[4], g_opt.save_image, g_opt.range_box,
            g_opt.sfx_mix, 0, 0, g_opt.dbl_click, g_opt.end_credits,
            g_opt.usable_hint, g_opt.belt_press, 0,
            g_opt.smooth_cam, g_opt.fixed_walk, g_opt.bg_sound, g_opt.close_btn, g_opt.balloon_on_screen, g_opt.latin1_accents, g_opt.help_extra, 0, g_opt.path_assist);
    fclose(f);
}

/* ---- the ESC window: the original's (0x4103c0) ----
 * Status.njp patterns 0x3b (half see-through) and 0x3a over the world, rows at the engine's own
 * coordinates (640 x 480, centred sideways), the engine's 6 x 12 text with a black shadow, the
 * chosen value white (0xff) and the others grey (0x80), blue (0x40, 0x40, 0xe0) under the mouse.
 * The six toggles are kept in local copies and committed when the window closes. */

typedef struct { int valid, win, objects, shadow, dark, save_image, range_box; } esc_local;
static esc_local g_esc;

static void esc_init(const video_cfg *v) {
    g_esc = (esc_local){ 1, !v->start_full, g_opt.objects, g_opt.shadow, g_opt.darkness, g_opt.save_image,
                         g_opt.range_box };
}

void esc_toggle(const video_cfg *v, int row, int val) {
    if (!g_esc.valid) esc_init(v);
    int flag = !val; /* the first cell (ON / WINDOW) is 1 */
    switch (row) {
    case MR_SCREEN: g_esc.win = flag; break;
    case MR_OBJECTS: g_esc.objects = flag; break;
    case MR_SHADOW: g_esc.shadow = flag; break;
    case MR_DARK: g_esc.dark = flag; break;
    case MR_SAVE_IMAGE: g_esc.save_image = flag; break;
    case MR_RANGE_BOX: g_esc.range_box = flag; break;
    default: break;
    }
}

int esc_commit(video_cfg *v) {
    if (!g_esc.valid) return 0;
    /* "Screen Mode at Start" only sets the mode the next start uses (0x4103c0 writes DAT_0048d8b8, the window
     * itself is not touched): nothing to apply now. */
    int changed = 0;
    v->start_full = !g_esc.win;
    g_opt.objects = g_esc.objects;
    g_opt.shadow = g_esc.shadow;
    g_opt.darkness = g_esc.dark;
    g_opt.save_image = g_esc.save_image;
    g_opt.range_box = g_esc.range_box;
    g_esc.valid = 0;
    sf_blit_options(g_opt.shadow, g_opt.objects);
    return changed;
}

/* ---- SFlare.Cfg at exit (0x401d10, run by WM_USER+6 on "Save and Exit" and every other exit) ---- */
int g_exit_cfg;
int g_quit_event;
static sf_sfcfg g_cfg0;
static int g_cfg0_have;

void sfcfg_loaded(const sf_sfcfg *c) {
    g_cfg0 = *c;
    g_cfg0_have = 1;
}

static int32_t sfcfg_volume(float gain, int32_t loaded, int have) {
    if (have && gain == sf_sfcfg_gain(loaded)) return loaded; /* untouched: the file's own number */
    int pos = esc_gain_pos(gain);
    return pos <= 0 ? -10000 : pos * 3000 / 200 - 3000;       /* the slider's mapping, 0x4103c0 */
}

int sfcfg_save(const char *dir, const video_cfg *v, float sfx, float bgm) {
    sf_sfcfg c;
    if (g_cfg0_have) {
        c = g_cfg0;
    } else {
        memset(&c, 0, sizeof c);
        c.hud_layout = 1; /* the engine's value when the file is missing or wrong (0x401eb0) */
    }
    c.windowed = !v->start_full;
    c.shadow_trans = g_opt.shadow != 0;
    c.fade_occluders = g_opt.objects != 0;
    c.darkness = g_opt.darkness != 0;
    c.click_scheme = 1;
    c.save_image = g_opt.save_image != 0;
    c.click_range = g_opt.range;
    c.click_range_on = g_opt.range_box != 0;
    for (int i = 0; i < 5; i++) c.click_priority[i] = g_opt.prio[i];
    c.sfx_volume = sfcfg_volume(sfx, g_cfg0.sfx_volume, g_cfg0_have);
    c.bgm_volume = sfcfg_volume(bgm, g_cfg0.bgm_volume, g_cfg0_have);
    uint8_t out[SF_SFCFG_SIZE];
    sf_sfcfg_serialize(&c, out);
    char path[1100], bak[1200];
    if (!sf_path_ci(path, sizeof path, dir, "SFlare.Cfg")) snprintf(path, sizeof path, "%s/SFlare.Cfg", dir);
    snprintf(bak, sizeof bak, "%s.opensf-bak", path);
    int rc = 0;
    FILE *old = fopen(path, "rb");
    if (old) { /* the first time: keep the file the original game left */
        FILE *probe = fopen(bak, "rb");
        if (probe) {
            fclose(probe);
        } else {
            uint8_t buf[4096];
            size_t n = fread(buf, 1, sizeof buf, old);
            FILE *b = fopen(bak, "wb");
            if (!b || fwrite(buf, 1, n, b) != n) { if (b) fclose(b); fclose(old); return -1; }
            fclose(b);
            rc = 1;
        }
        fclose(old);
    }
    FILE *f = fopen(path, "wb"); /* a truncating create, like RKC_FILE::Create mode 1 */
    if (!f) return -1;
    int ok = fwrite(out, 1, sizeof out, f) == sizeof out;
    if (fclose(f) != 0) ok = 0;
    return ok ? rc : -1;
}

void esc_set_full(int full) {
    if (g_esc.valid) g_esc.win = !full;
}

float esc_pos_gain(int pos) {
    if (pos > 200) pos = 200;
    return pos <= 0 ? 0.0f : sf_sfcfg_gain(pos * 3000 / 200 - 3000);
}

int esc_gain_pos(float gain) {
    if (gain <= 0.0f) return 0;
    int p = (int)((2000.0 * log10((double)gain) + 3000.0) * 200.0 / 3000.0 + 0.5);
    return p < 0 ? 0 : p > 200 ? 200 : p;
}

static void esc_str(sf_surface *s, int ox, int x, int y, const char *txt, uint32_t col) {
    win_text(s, ox + x, y, txt, col);
}

/* Draws the ESC window when `s` is given. Returns the row under (mx, my) or -1; *value is the cell
 * (0 = first) of a toggle, the size or the priority row, or a slider's 0..200 position. */
int menu_walk(sf_surface *s, const sf_i18n *i18n, const video_cfg *v,
                     float sfx, float bgm, int mx, int my, int *value) {
    if (!g_esc.valid) esc_init(v);
    int ox = ((s ? s->w : SCREEN_W) - 640) / 2, hit = -1;
    mx -= ox;
    const char *on = sf_tr(i18n, "ui.m_on", "ON"), *off = sf_tr(i18n, "ui.m_off", "OFF");
    static const char *const labels[6][2] = {
        { "ui.m_screen_start", "Screen Mode at Start" }, { "ui.m_objects", "Semi-transparent Objects" },
        { "ui.m_shadow", "Semi-transparent Shadow" }, { "ui.m_dark", "Display Darkness" },
        { "ui.m_save_image", "Save Image at Game End" }, { "ui.m_range_box", "Click Range" },
    };
    /* the engine's cells are 6 characters padded by hand ("  ON  ", " OFF  ", " FULL "): the text is centred in 36 px */
    char padbuf[4][16];
    const char *pad[4] = { sf_tr(i18n, "ui.m_window", "WINDOW"), sf_tr(i18n, "ui.m_full", "FULL"), on, off };
    for (int k = 0; k < 4; k++) {
        int n = (int)strlen(pad[k]), l = n < 6 ? (6 - n) / 2 : 0, r = n < 6 ? 6 - n - l : 0;
        snprintf(padbuf[k], sizeof padbuf[k], "%*s%.8s%*s", l, "", pad[k], r, "");
    }
    const char *cells[6][2] = {
        { padbuf[0], padbuf[1] },
        { padbuf[2], padbuf[3] }, { padbuf[2], padbuf[3] }, { padbuf[2], padbuf[3] }, { padbuf[2], padbuf[3] },
        { padbuf[2], padbuf[3] },
    };
    const int flags[6] = { g_esc.win, g_esc.objects, g_esc.shadow, g_esc.dark, g_esc.save_image,
                           g_esc.range_box };
    const uint32_t WHITE = 0xFFFFFFFFu, GREY = 0xFF808080u, LABEL = 0xFFE0E0E0u, HOVER = 0xFF4040E0u;
    if (s) {
        if (g_frame_art && g_frame_art->npatterns > 59) {
            sf_draw_pattern_nokey(s, g_frame_art, 59, ox, 0, -1, 500, NULL);
            sf_draw_pattern_nokey(s, g_frame_art, 58, ox, 0, -1, 1000, NULL);
        } else {
            blend_rect(s, ox + 176, 80, 288, 252, 0xFF280404u, 500);
            stroke_rect(s, ox + 172, 76, 296, 260, 0xFF8A8070u);
        }
    }
    for (int r = 0; r < 6; r++) { /* the toggles: rows 0x56 + 16 r, cells at 0x178 and 0x1aa */
        int y = 0x56 + 0x10 * r;
        int in_row = my >= y && my < y + 0xc;
        if (s) esc_str(s, ox, 0xb8, y, sf_tr(i18n, labels[r][0], labels[r][1]), LABEL);
        for (int k = 0; k < 2; k++) {
            int x = k ? 0x1aa : 0x178, x1 = k ? 0x1d0 : 0x1aa;
            int over = in_row && mx >= x && mx < x1;
            if (over) { hit = r; *value = k; }
            if (s) esc_str(s, ox, x, y, cells[r][k], over ? HOVER : (flags[r] == !k ? WHITE : GREY));
        }
    }
    { /* Click Range: five sizes from 0x13d, 30 px apart */
        static const char *const keys[5][2] = { { "ui.m_mini", "MINI" }, { "ui.m_small", "SMAL" },
            { "ui.m_norm", "NORM" }, { "ui.m_large", "LARG" }, { "ui.m_max", "MAX." } };
        if (s) esc_str(s, ox, 0xb8, 0xb6, sf_tr(i18n, "ui.m_range", "Click Range"), LABEL);
        for (int k = 0; k < 5; k++) {
            int x = 0x13d + 0x1e * k;
            int over = mx >= x && mx < x + 0x18 && my >= 0xb6 && my < 0xc2;
            if (over) { hit = MR_RANGE; *value = k; }
            if (s) esc_str(s, ox, x - 1, 0xb6, sf_tr(i18n, keys[k][0], keys[k][1]),
                           over ? HOVER : (g_opt.range == k ? WHITE : GREY));
        }
    }
    { /* Click Priority: the five kinds, first ranked first, from 0x13d */
        const char *kinds[5] = {
            sf_tr(i18n, "ui.m_enemy", "ENEM"), sf_tr(i18n, "ui.m_obj", "OBJ."),
            sf_tr(i18n, "ui.m_item", "ITEM"), sf_tr(i18n, "ui.m_people", "PEOP"),
            sf_tr(i18n, "ui.m_comp", "COMP"),
        };
        const char *shown[5] = { "", "", "", "", "" };
        for (int k = 0; k < 5; k++) shown[4 - g_opt.prio[k]] = kinds[k];
        if (s) esc_str(s, ox, 0xb8, 0xc6, sf_tr(i18n, "ui.m_prio", "Click Priority"), LABEL);
        for (int k = 0; k < 5; k++) {
            int x = 0x13d + 0x1e * k;
            int over = mx >= x && mx < x + 0x18 && my >= 0xc6 && my < 0xd2;
            if (over) { hit = MR_PRIO; *value = k; }
            if (s) esc_str(s, ox, x - 1, 0xc6, shown[k], over ? HOVER : LABEL);
        }
    }
    for (int r = 0; r < 2; r++) { /* the sliders: a 200 px track from x 252 */
        int y = r ? 0xee : 0xda;
        const char *lbl = r ? sf_tr(i18n, "ui.m_bgm", "BGM VOLUME") : sf_tr(i18n, "ui.m_sfx", "EFF.VOLUME");
        int x0 = 252; /* (len + 32) * 6 of the English label: the track does not move with a translation */
        if (mx >= 0xb0 && mx < 0x1d0 && my >= y && my < y + 0x11) {
            int p = mx - x0;
            *value = p < 0 ? 0 : p > 200 ? 200 : p;
            hit = r ? MR_BGM : MR_SFX;
        }
        if (s) {
            esc_str(s, ox, 0xb8, y, lbl, LABEL);
            if (g_frame_art && g_frame_art->npatterns > 0x78) {
                int pos = esc_gain_pos(r ? bgm : sfx);
                int k = (int)(g_win.tick % 100) * 10;
                int alpha = k < 500 ? 1000 - k : k;
                sf_draw_pattern(s, g_frame_art, 0x78, ox + x0, y + 5, -1);
                sf_draw_pattern_ex(s, g_frame_art, 0x44, ox + x0 + pos, y + 5, -1, alpha, NULL, SF_PAT_ADD, 1000, 1000); /* packet flags 6: added */
            }
        }
    }
    { /* the five buttons, centred in 288 px from x 176 */
        static const struct { int row, y; const char *key, *def; } B[5] = {
            { MR_MISSIONS, 0xfe, "ui.m_missions", "Mission List" }, { MR_MAP, 0x10e, "ui.m_map", "MAP" },
            { MR_HELP, 0x11e, "ui.m_help", "HELP" },
            { MR_SAVE_TITLE, 0x12e, "ui.m_save_title", "Save and Return to Title" },
            { MR_SAVE_QUIT, 0x13e, "ui.m_save_exit", "Save and Exit" },
        };
        for (int k = 0; k < 5; k++) {
            const char *t = sf_tr(i18n, B[k].key, B[k].def);
            int over = mx >= 0xb0 && mx < 0x1d0 && my >= B[k].y && my < B[k].y + 0xc;
            if (over) hit = B[k].row;
            if (s) esc_str(s, ox, 0xb0 + (288 - text_px_width(t)) / 2, B[k].y, t, over ? HOVER : LABEL);
        }
    }
    if (s) { /* network play (0x4103c0): one row a player from y 0x156, 13 px apart, shadow at (+1, +1) */
        for (int k = 0; k < g_net_esc.n; k++) {
            win_text(s, ox + 0xac, 0x156 + 13 * k, g_net_esc.line[k], 0xFFC0C0C0u);
        }
    }
    { /* OpenSF's one extra button, on its own plate under the window */
        const char *t = sf_tr(i18n, "ui.m_opensf", "OpenSF Options");
        int w = text_px_width(t) + 20, x = (640 - w) / 2, y = 342 + (g_net_esc.n ? 13 * g_net_esc.n + 2 : 0);
        int over = mx >= x && mx < x + w && my >= y && my < y + 16;
        if (over) hit = MR_OPENSF;
        if (s) {
            ui_plate(s, ox + x, y, w, 16);
            win_text(s, ox + x + 10, y + 2, t, over ? UI_HOVER : UI_LABEL);
        }
    }
    return hit;
}

/* The "OpenSF" page, opened from the ESC window's one extra button: what is OpenSF's own, kept apart
 * from the original's (screen mode, aspect, window size, the switches, Key Bindings, Save, Exit
 * without Saving). Drawn on the game's own full window (ui_page) when `s` is given; returns the row under (mx, my) or -1,
 * *value = the cell (0 = first) of a row with cells. */
int osf_walk(sf_surface *s, const sf_i18n *i18n, const video_cfg *v, int mx, int my, int *value) {
    static const struct { const char *key, *def; int ncell, sec, cls; } R[OR_ROWS] = {
        [OR_SCREEN] = { "ui.m_screen", "Screen Mode", 2, OSF_SEC_GENERAL, OSF_PLAIN },
        [OR_ASPECT] = { "ui.m_aspect", "Aspect", 4, OSF_SEC_GENERAL, OSF_PLAIN },
        [OR_SIZE] = { "ui.m_size", "Window Size", 3, OSF_SEC_GENERAL, OSF_PLAIN },
        [OR_SFX_MIX] = { "ui.o_sfx_mix", "Per-sound Volume", 2, OSF_SEC_GENERAL, OSF_SOFT },
        [OR_DBL_CLICK] = { "ui.o_dbl_click", "Double Click on Items", 2, OSF_SEC_ITEMS, OSF_SOFT },
        /* the host would leave for the title and end everybody's game */
        [OR_END_CREDITS] = { "ui.o_end_credits", "Credits after the Last Epilogue", 2, OSF_SEC_GENERAL, OSF_SOLO },
        [OR_USABLE_HINT] = { "ui.o_usable_hint", "Highlight Usable Objects", 2, OSF_SEC_INTERFACE, OSF_SOFT },
        [OR_BELT_PRESS] = { "ui.o_belt_press", "Belt Press Effect", 2, OSF_SEC_INTERFACE, OSF_SOFT },
        [OR_SMOOTH_CAM] = { "ui.o_smooth_cam", "Smooth Camera", 2, OSF_SEC_CAMERA, OSF_SOFT },
        /* the others walk every player at the engine's pace */
        [OR_FIXED_WALK] = { "ui.o_fixed_walk", "Fixed Walk Speed", 2, OSF_SEC_CAMERA, OSF_SOLO },
        [OR_BG_SOUND] = { "ui.o_bg_sound", "Sound in Background", 2, OSF_SEC_GENERAL, OSF_SOFT },
        [OR_CLOSE_BTN] = { "ui.o_close_btn", "Window Close Button Quits", 2, OSF_SEC_GENERAL, OSF_SOFT },
        [OR_BALLOON] = { "ui.o_balloon", "Keep Balloons On Screen", 2, OSF_SEC_INTERFACE, OSF_SOFT },
        [OR_LATIN1] = { "ui.o_latin1", "Latin-1 Accents", 2, OSF_SEC_GENERAL, OSF_SOFT },
        [OR_HELP_EXTRA] = { "ui.o_help_extra", "Extra Help Page (OpenSF keys)", 2, OSF_SEC_INTERFACE, OSF_SOFT },
        /* the others are told the walk's end only, not its way */
        [OR_PATH] = { "ui.o_path_assist", "Path Finding on Clicks", 2, OSF_SEC_CAMERA, OSF_SOLO },
        [OR_KEYS] = { "ui.m_keys", "Key Bindings", 0, -1, OSF_PLAIN }, [OR_SAVE] = { "ui.m_save", "Save", 0, -1, OSF_PLAIN },
        [OR_EXIT] = { "ui.m_exit", "Exit without Saving", 0, -1, OSF_PLAIN }, [OR_BACK] = { "ui.o_back", "Back", 0, -1, OSF_PLAIN },
    };
    static const struct { const char *key, *def; } SEC[OSF_NSEC] = {
        { "ui.o_sec_general", "General" }, { "ui.o_sec_interface", "Interface" }, { "ui.o_sec_items", "Items" },
        { "ui.o_sec_companion", "Companion" }, { "ui.o_sec_camera", "Camera" },
    };
    const char *on = sf_tr(i18n, "ui.m_on", "ON"), *off = sf_tr(i18n, "ui.m_off", "OFF");
    const char *title = sf_tr(i18n, "ui.o_title", "OpenSF Options");
    const char *mark[] = { "", sf_tr(i18n, "ui.o_soft", "soft"), sf_tr(i18n, "ui.o_hard", "hard"), sf_tr(i18n, "ui.o_solo", "solo") };
    const char *cells[OR_ROWS][4] = {
        [OR_SCREEN] = { sf_tr(i18n, "ui.m_window", "WINDOW"), sf_tr(i18n, "ui.m_full", "FULL") },
        [OR_ASPECT] = { "4:3", "16:10", "16:9", "21:9" }, [OR_SIZE] = { "1x", "2x", "3x" },
    };
    for (int r = OR_SFX_MIX; r < OR_KEYS; r++) { cells[r][0] = on; cells[r][1] = off; }
    const int chosen[OR_KEYS] = { v->full, v->aspect, v->scale - 1, !g_opt.sfx_mix,
                                  !g_opt.dbl_click, !g_opt.end_credits, !g_opt.usable_hint,
                                  !g_opt.belt_press, !g_opt.smooth_cam,
                                  !g_opt.fixed_walk, !g_opt.bg_sound, !g_opt.close_btn, !g_opt.balloon_on_screen, !g_opt.latin1_accents, !g_opt.help_extra, !g_opt.path_assist };
    int tab = g_osf_tab >= 0 && g_osf_tab < OSF_NSEC ? g_osf_tab : 0;
    int nx = osf_x_count();
    int ox = ui_page(s, title), x0 = ox + PAGE_L, x1 = ox + PAGE_R, hit = -1;
    { /* the section tabs, spread over the width */
        int y = PAGE_TOP, tw = 0;
        for (int k = 0; k < OSF_NSEC; k++) tw += text_px_width(sf_tr(i18n, SEC[k].key, SEC[k].def));
        int gap = (x1 - x0 - tw) / OSF_NSEC, x = x0 + gap / 2;
        for (int k = 0; k < OSF_NSEC; k++) {
            const char *l = sf_tr(i18n, SEC[k].key, SEC[k].def);
            int w = text_px_width(l);
            int over = my >= y && my < y + MENU_ROW && mx >= x - gap / 2 && mx < x + w + gap / 2;
            if (over) { hit = OR_TAB; *value = k; }
            if (s) {
                if (k == tab) ui_plate(s, x - 10, y - 2, w + 20, 17);
                win_text(s, x, y, l, k == tab ? UI_HEAD : over ? UI_HOVER : UI_LABEL);
            }
            x += w + gap;
        }
    }
    int list[OR_ROWS + 64], n = 0;
    for (int r = 0; r < OR_KEYS; r++) if (R[r].sec == tab) list[n++] = r;
    for (int i = 0; i < nx && n < OR_KEYS + 64; i++) if (OSF_XT[i].sec == tab) list[n++] = OR_X0 + i;
    { /* the buttons, in one line at the foot */
        int tw = 0;
        for (int r = OR_KEYS; r < OR_ROWS; r++) tw += text_px_width(sf_tr(i18n, R[r].key, R[r].def));
        int nb = OR_ROWS - OR_KEYS, gap = (x1 - x0 - tw) / nb, x = x0 + gap / 2;
        for (int r = OR_KEYS; r < OR_ROWS; r++) {
            const char *l = sf_tr(i18n, R[r].key, R[r].def);
            int w = text_px_width(l), over = my >= PAGE_FOOT - 3 && my < PAGE_FOOT + 15 && mx >= x - 10 && mx < x + w + 10;
            if (over) hit = r;
            if (s) {
                ui_plate(s, x - 10, PAGE_FOOT - 2, w + 20, 17);
                win_text(s, x, PAGE_FOOT, l, over ? UI_HOVER : UI_LABEL);
            }
            x += w + gap;
        }
    }
    for (int j = 0; j < n; j++) {
        int r = list[j], y = PAGE_TOP + 28 + j * MENU_ROW;
        int over = my >= y && my < y + MENU_ROW && mx >= x0 && mx < x1;
        const char *label, *cl[4] = { on, off };
        const char *const *cv = cl;
        int ncell = 2, pick, cls, dim; /* dim: off in this network session, whatever the switch says */
        if (r >= OR_X0) {
            const osf_x_row *x = &OSF_XT[r - OR_X0];
            char k[64];
            snprintf(k, sizeof k, "ui.x_%s", x->key);
            label = sf_tr(i18n, k, x->def);
            pick = !*(const int *)((const char *)&g_x + x->off);
            cls = x->cls;
            dim = g_net_active && cls >= OSF_HARD && !*(const int *)((const char *)&g_x_net + x->off);
        } else {
            label = sf_tr(i18n, R[r].key, R[r].def);
            ncell = R[r].ncell;
            cv = cells[r];
            pick = r < OR_KEYS ? chosen[r] : -1;
            cls = R[r].cls;
            dim = g_net_active && cls == OSF_SOLO;
        }
        if (s) win_text(s, x0 + 12, y + 1, label, dim ? UI_GREY : UI_LABEL);
        int x = x1 - 12;
        for (int k = ncell - 1; k >= 0; k--) {
            x -= text_px_width(cv[k]);
            int on_cell = over && mx >= x - 4 && mx < x + text_px_width(cv[k]) + 4;
            if (on_cell) {
                hit = r;
                *value = k;
            }
            if (s) win_text(s, x, y + 1, cv[k], on_cell && !dim ? UI_HOVER : k == pick && !dim ? UI_WHITE : UI_GREY);
            x -= 12;
        }
        if (s) win_text(s, x - 12 - text_px_width(mark[cls]), y + 1, mark[cls], UI_GREY);
    }
    return hit;
}

/* Original-style ESC confirmation dialog (0x4103c0, Status.njp pat 58/59):
 * draws the prompt and YES/NO buttons when `s` is given. Returns 1 over YES,
 * 2 over NO, 0 otherwise. */
int confirm_walk(sf_surface *s, const sf_i18n *i18n, int mode, int mx, int my) {
    if (mode == CONFIRM_NONE) return 0;
    int sw = s ? s->w : SCREEN_W;
    int ox = (sw - 640) / 2;
    if (s) {
        if (g_frame_art && g_frame_art->npatterns > 59) {
            sf_draw_pattern_nokey(s, g_frame_art, 59, ox, 0, -1, 500, NULL);
            sf_draw_pattern_nokey(s, g_frame_art, 58, ox, 0, -1, 1000, NULL);
        } else {
            blend_rect(s, ox + 176, 80, 288, 252, 0xFF280404u, 500);
            stroke_rect(s, ox + 172, 76, 296, 260, 0xFF8A8070u);
        }
    }
    if (mode == CONFIRM_SAVING) {
        if (s) {
            const char *msg = sf_tr(i18n, "ui.saving", "Now saving the data ");
            win_text(s, ox + 176 + (288 - text_px_width(msg)) / 2, 170, msg, 0xFF8080E0u);
        }
        return 0;
    }
    const char *msg = mode == CONFIRM_RETURN_TITLE
                    ? sf_tr(i18n, "ui.confirm_title", "Return to the Title Screen?         ") /* the engine centres its strings with these blanks */
                    : sf_tr(i18n, "ui.confirm_exit", "Is it O.K. to exit the game?        ");
    const char *yes_lbl = sf_tr(i18n, "ui.yes", "YES");
    const char *no_lbl = sf_tr(i18n, "ui.no", "NO");
    int yes_x = ox + 336, no_x = ox + 384, btn_y = 202;
    int yes_w = text_px_width(yes_lbl) + 6;
    int no_w = text_px_width(no_lbl) + 6;
    if (yes_w < 24) yes_w = 24;
    if (no_w < 36) no_w = 36;
    int over_yes = pt_in(mx, my, yes_x, btn_y, yes_w, 12);
    int over_no = pt_in(mx, my, no_x, btn_y, no_w, 12);
    if (s) {
        win_text(s, ox + 176 + (288 - text_px_width(msg)) / 2, 170, msg, 0xFFE0E0E0u);
        win_text(s, yes_x, btn_y, yes_lbl, over_yes ? 0xFF6080FFu : 0xFFE0E0E0u);
        win_text(s, no_x, btn_y, no_lbl, over_no ? 0xFF6080FFu : 0xFFE0E0E0u);
    }
    return over_yes ? 1 : over_no ? 2 : 0;
}

/* "Ctrl+Click Moves, Sells, Buys": bag entry i to the first free spot of `to` (0 = the backpack). The free spot is found
 * before anything moves, so a refusal changes nothing. */
static int quick_move_one(sf_inv *inv, int i, int to) {
    const sf_item *it = inv->bag[i];
    if (to == PET_LIST && !pet_takes(it)) return 0;
    sf_econ_state st = inv->bag_st[i];
    int gx, gy;
    if (inv_stack(inv, to, it, &st)) { inv_remove(inv, i); return 1; }
    if (!(to == 0 ? pack_find(inv, item_w(it), item_h(it), 0, &gx, &gy)
                  : grid_find(inv, to, item_w(it), item_h(it), &gx, &gy)))
        return 0;
    inv_remove(inv, i);
    return inv_put(inv, it, &st, (sf_cell){ to, gx, gy, 0 });
}

/* With the hand empty and the storage or a shop open: Ctrl+click on a backpack item moves it to the storage tab or
 * warehouse shown, or sells it (as the double click does); on a storage item moves it to the backpack; on a shelf
 * item buys it (as the right click does). `all` (Shift too): every item of the same kind there. */
int ui_quick_move(sf_game *g, sf_inv *inv, sf_audio *au, const sf_ui_layout *ui, int mx, int my, int all) {
    if (inv->held || inv->gprompt.open || g->identify_pick || !inv->bank || !has_window(inv)) return 0;
    if (!inv->shop && !inv->store_open) return 0;
    if (!inv->shop && pet_bag_shut(inv)) return 0;
    int from = -1, gx = 0, gy = 0;
    if (inv->open && mx >= WIN_X + GRID_X && my >= GRID_Y && mx < WIN_X + GRID_X + PACK_W * CELL &&
        my < GRID_Y + PACK_H * CELL) {
        from = 0;
        gx = (mx - WIN_X - GRID_X) / CELL;
        gy = (my - GRID_Y) / CELL;
    } else if (inv->store_open && !inv->shop && pt_in(mx, my, STORE_GX, STORE_GY, STORE_W * CELL, STORE_H * CELL)) {
        from = store_list(inv);
        gx = (mx - STORE_GX) / CELL;
        gy = (my - STORE_GY) / CELL;
    } else if (inv->shop && trade_window(inv)) {
        int row = shop_row_at(inv, ui, mx, my);
        if (row < 0) return 0;
        const sf_item *it = inv->shop->stock[row];
        handle_shop_click(inv, ui, au, &g->gold, mx, my, SDL_BUTTON_RIGHT, 0); /* the right click's purchase */
        while (all) {
            int r = -1;
            for (int k = 0; k < inv->shop->n && r < 0; k++)
                if (inv->shop->stock[k] == it) r = k;
            if (r < 0 || (it->cat == SF_ITEM_MISC && it->id == 1) || !shop_buy(inv, ui, &g->gold, r)) break;
        }
        return 1;
    } else {
        return 0;
    }
    int idx = list_item_at(inv, from, gx, gy);
    if (idx < 0) return 0;
    const sf_item *it = inv->bag[idx];
    int to = from == 0 ? (store_list(inv)) : 0, moved = 0;
    for (;;) {
        if (from == 0 && inv->shop) { /* sell, as the double click with the shop open */
            int32_t sp = item_sell_price(it, &inv->bag_st[idx], inv->price_w);
            sf_econ_state st = inv->bag_st[idx];
            sf_cell at = inv->bag_at[idx];
            if (sp <= 0 || (it->cat == SF_ITEM_MISC && it->id == 0)) break;
            inv_remove(inv, idx);
            if (!inv_add_gold(inv, &g->gold, sp)) { inv_put(inv, it, &st, at); break; }
        } else if (!quick_move_one(inv, idx, to)) {
            break;
        }
        moved++;
        idx = -1;
        for (int k = 0; all && k < inv->bag_count && idx < 0; k++)
            if (inv->bag[k] == it && inv->bag_at[k].list == from) idx = k;
        if (idx < 0) break;
    }
    if (moved) audio_play_sfx(au, inv->shop ? 0x55 : item_move_sfx(it, 1), 0.7f);
    inv->gold = inv_gold_total(inv);
    g->gold = inv->gold;
    return 1;
}

int ui_mouse_click(sf_game *g, sf_inv *inv, sf_audio *au, const sf_ui_layout *ui,
                          const sf_i18n *i18n, const sf_surface *screen, int has_hud,
                          int *php, int pmax_hp, int mx, int my, int button, uint64_t now_ms) {
    if (button == SDL_BUTTON_LEFT && (OSF_X(ctrl_move) || (inv->store_open && inv->store_wh == PET_WINDOW)) && (SDL_GetModState() & SDL_KMOD_CTRL) &&
        ui_quick_move(g, inv, au, ui, mx, my, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0)) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (inv->shop) {
        if (handle_shop_click(inv, ui, au, &g->gold, mx, my, button, now_ms)) {
            game_player_stats(g, NULL);
            return 1;
        }
        int inv_hit = handle_inv_click(inv, ui, i18n, au, &g->gold, php, pmax_hp, mx, my, button, now_ms);
        if (!inv->open) {
            shop_return_held(inv);
            inv->shop = NULL;
        }
        if (inv_hit) {
            game_player_stats(g, NULL);
            return 1;
        }
        if (has_hud && my >= screen->h - HUD_H &&
            handle_belt_click(inv, screen, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
            game_player_stats(g, NULL);
            return 1;
        }
        /* Keep trade modal so unpaid shop items cannot be dropped on ground. */
        return 1;
    }
    if (g->identify_pick && button == SDL_BUTTON_LEFT && inv->open && has_window(inv) &&
        pt_in(mx, my, WIN_X, 0, WIN_W, 412)) {
        /* The Identify pick (0x446320): the item window takes every click inside it; only a backpack cell
         * with an unidentified item does anything. */
        if (mx >= WIN_X + GRID_X && my >= GRID_Y && mx < WIN_X + GRID_X + PACK_W * CELL &&
            my < GRID_Y + PACK_H * CELL &&
            game_identify_click(g, inv, (mx - WIN_X - GRID_X) / CELL, (my - GRID_Y) / CELL))
            game_player_stats(g, NULL);
        return 1;
    }
    if (button == SDL_BUTTON_RIGHT && bar_strip_hit(inv, mx, my)) return 1;
    if (button == SDL_BUTTON_RIGHT && handle_left_window_rclick(inv, au, mx, my)) return 1;
    if (button == SDL_BUTTON_LEFT &&
        (handle_magic_click(inv, au, mx, my) || handle_sheet_click(inv, au, mx, my) ||
         handle_special_click(inv, au, mx, my))) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (button == SDL_BUTTON_LEFT && !inv->open && !inv->special_open && !inv->shop && !inv->full_window &&
        inv->bank && inv->bank->has_status_icon) {
        int icon_off = -24;
        /* 0x4050f0 plays no sound on any of these three clicks */
        if (inv_low_durability(inv, 10)) {
            if (pt_in(mx, my, screen->w - 24, screen->h - 112, 24, 16)) {
                /* opens the item window over the warp list, the map, the mission list and Help (and the amount box's flag) */
                inv->gprompt.open = 0;
                g_win.warp = 0;
                g->map_open = 0;
                inv->open = 1;
                return 1;
            }
            icon_off = -48;
        }
        if (hud_has_active_quest(g) &&
            pt_in(mx, my, screen->w + icon_off, screen->h - 112, 24, 16)) {
            missions_open(g);
            return 1;
        }
        char qn[96];
        if (quest_banner_name(g, inv->bank, i18n, qn, sizeof qn)) { /* the name, with its two bracket cells, opens it too */
            int right = screen->w + icon_off - 4, qw = text_px_width(qn) + 24;
            if (pt_in(mx, my, right - qw, screen->h - 112, qw, 12)) {
                missions_open_banner(g);
                return 1;
            }
        }
    }
    if (inv->special_open && !inv->open && has_window(inv)) {
        int in_win = pt_in(mx, my, screen->w - 320, 0, 320, 412);
        if (button == SDL_BUTTON_RIGHT) {
            /* 0x44ae20: a right click outside the window closes it and goes on (0); inside, a medicine of the
             * fourth list is used (hand full or not), a click on any of the four 9-cell areas (2, 1, 1, 2 rows
             * from y 72, 168, 232, 296) keeps it, anything else closes it. Both swallow the click. */
            if (!in_win) {
                inv->special_open = 0;
            } else {
                int x0 = screen->w - 320 + GRID_X, hit = 0;
                for (int k = 0; k < NSPEC; k++) {
                    int rows = (k == 0 || k == 3) ? 2 : 1;
                    if (mx >= x0 && mx < x0 + 9 * CELL && my >= SPEC_Y[k] && my < SPEC_Y[k] + rows * CELL) hit = 1;
                }
                int n = special_item_at(inv, mx, my);
                if (n >= 0 && inv->bag_at[n].list == SPEC_LIST0 + 3 && game_use_drug(g, n))
                    audio_play_sfx(au, 0x10, 0.7f);
                if (!hit) inv->special_open = 0;
                return 1;
            }
        } else if (in_win) {
            return 1; /* 0x448620: a left click in the window is the window's */
        }
    }
    if (handle_store_click(inv, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (handle_inv_click(inv, ui, i18n, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
        game_player_stats(g, NULL);
        return 1;
    }
    if (has_hud && my >= screen->h - HUD_H &&
        handle_belt_click(inv, screen, au, &g->gold, php, pmax_hp, mx, my, button, now_ms)) {
        game_player_stats(g, NULL);
        return 1;
    }
    return 0;
}

