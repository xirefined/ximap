/* ximap: text in the game's menu font (a piece of ximap.c, included by it in order: one unit) */
/* --- text in the game's menu font (the line from under the compass, the tracked target's name) --------------------- */
static char g_name[64];                      /* the tracked target's name ('': none) */
static char g_zname[64];                     /* the zone's name, above the map ('': not shown) */
/* the moon's phase in the bottom row, after the time: shown, how full (0..100), waxing (1) or waning (0) */
static int g_moon_on, g_moon_pct, g_moon_wax;
EXPORT void xm_moon(int on, int pct, int waxing) { g_moon_on = on; g_moon_pct = pct < 0 ? 0 : pct > 100 ? 100 : pct; g_moon_wax = waxing; }
static void flat_states(void);
/* a small moon (s across, its top left x, y): the dark disc, and the lit part as the phase has it, growing from the
 * right while waxing and going from the right while waning, its edge the terminator's ellipse */
static void draw_moon(float x, float y, float s, float pct, int wax) {
    enum { N = 24 };
    float r = s / 2, cx = x + r, cy = y + r, f = pct / 100;
    flat_states();
    vtx_t v[2 * N + 2];
    DWORD dark = col(0x80303848u), lit = col(0xe0f0ecd8u);
    for (int i = 0; i <= N; i++) {               /* (the disc, as rows from top to bottom) */
        float yy = -r + 2 * r * i / N, w = sqrtf(fmaxf(r * r - yy * yy, 0));
        v[2 * i] = (vtx_t){ (cx - w) * g_okx, (cy + yy) * g_oky, 0, 1, dark, 0, 0 };
        v[2 * i + 1] = (vtx_t){ (cx + w) * g_okx, (cy + yy) * g_oky, 0, 1, dark, 0, 0 };
    }
    strip(v, 2 * N + 2);
    if (f <= 0.005f) return;
    for (int i = 0; i <= N; i++) {               /* (the lit part: from the terminator to the lit side's edge) */
        float yy = -r + 2 * r * i / N, w = sqrtf(fmaxf(r * r - yy * yy, 0)), t = (1 - 2 * f) * w;
        float a = wax ? t : -w, b = wax ? w : -t;  /* (waxing: lit on the right; waning: on the left) */
        v[2 * i] = (vtx_t){ (cx + a) * g_okx, (cy + yy) * g_oky, 0, 1, lit, 0, 0 };
        v[2 * i + 1] = (vtx_t){ (cx + b) * g_okx, (cy + yy) * g_oky, 0, 1, lit, 0, 0 };
    }
    strip(v, 2 * N + 2);
}
EXPORT void xm_zone_name(const char *s) { snprintf(g_zname, sizeof g_zname, "%s", s ? s : ""); }
EXPORT void xm_label_forget(void) { g_lread[0] = 0; g_ltext[0] = 0; g_ldays = -1; g_weather = -1; g_wx_frame = -1; }
static float g_zpad = -1;                    /* the room above the zone's name and below it (-1: the window's padding) */
EXPORT void xm_zone_pad(float p) { g_zpad = p; }
static int g_zwrap;                          /* the zone's name wrapped (at its spaces, or after a dash) when too long */
EXPORT void xm_zone_wrap(int on) { g_zwrap = on; }
static float text_width(const char *s, int n);
/* s in lines no wider than w (texels at size k), broken at a space (dropped) or after a dash, three at most; a word
 * too long for a line, or what is left after the third, is that line's whole rest (cut with "..." when drawn).
 * Returns how many */
enum { ZLINES = 3 };
static int wrap_lines(const char *s, float w, float k, char out[ZLINES][64]) {
    int n = 0, len = (int)strlen(s), at = 0;
    while (at < len && n < ZLINES) {
        while (s[at] == ' ') at++;
        int rest = len - at, end = -1, next = -1;
        if (n == ZLINES - 1 || text_width(s + at, rest) * k <= w) { end = rest; next = rest; }
        else for (int i = 1; i < rest; i++) {    /* (the last break that fits) */
            int e = s[at + i] == ' ' ? i : s[at + i - 1] == '-' ? i : -1;
            if (e > 0 && text_width(s + at, e) * k <= w) { end = e; next = s[at + i] == ' ' ? i + 1 : i; }
        }
        if (end < 0) { end = rest; next = rest; }   /* (one word too long: the rest, cut) */
        snprintf(out[n++], 64, "%.*s", end, s + at);
        at += next;
    }
    return n;
}
static float text_width(const char *s, int n) {
    float w = 0;
    for (int i = 0; i < n && s[i]; i++) { unsigned c = (unsigned char)s[i]; if (c < 0x20 || c > 0x7e) c = '?'; w += FONT0[c - 0x20].adv - 1; }
    return w + 1;
}
/* s from x (its top at y), k times the game's size, shortened with "..." to end by xmax; colour as the game's
 * interface text (c0808080: white under its x2) */
static void draw_text(float x, float y, const char *s, float xmax, DWORD c, float k) {
    if (!g_t[T_FONT]) return;
    /* (as see-through as nothing: not drawn at all; xihdui, which draws the text again in its own font, showed it at
     * full while the rest of the window was faded out, as a zone loads and the plugin's map is not yet drawn) */
    if ((c >> 24) * g_alpha < 1) return;
    char cut[96];
    int n = (int)strlen(s);
    if (x + text_width(s, n) * k > xmax) {
        float dots = (text_width("...", 3) - 1) * k;
        while (n > 0 && x + text_width(s, n) * k + dots > xmax) n--;
        while (n > 0 && s[n - 1] == ' ') n--;
        snprintf(cut, sizeof cut, "%.*s...", n, s); s = cut;
    }
    ui_states(0);
    IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_FONT]);
    for (; *s; s++) {
        unsigned ch = (unsigned char)*s; if (ch < 0x20 || ch > 0x7e) ch = '?';
        const struct { unsigned char u0, v0, u1, v1, adv; signed char dx, dy; } *g = (const void *)&FONT0[ch - 0x20];
        int fine = g->v0 >= 128 ? 2 : 1;             /* (the sheet's finer letters: two texels a unit) */
        float w = (float)((g->u1 - g->u0) / fine) * k, h = (float)((g->v1 - g->v0) / fine) * k;
        if (x + w > xmax + 0.5f) break;
        float gx = x + g->dx * k, gy = y + g->dy * k;
        quad(gx, gy, gx + w, gy + h, g->u0 / 256.0f, g->v0 / 256.0f, g->u1 / 256.0f, g->v1 / 256.0f, c, c, c, c);   /* (spaces too, as the game draws them: what reads its text, xihdui, keeps the words) */
        x += (g->adv - 1) * k;
    }
}
/* the game's line under its compass shown in the window too: on, bits: 1 its day and time, 2 its place */
EXPORT void xm_label(int on) { g_label_on = on; }
/* the window's text (the line, the tracked name) at k times the size it takes from the window */
static float g_text_k = 1;
EXPORT void xm_text_size(float k) { g_text_k = k < 0.4f ? 0.4f : k > 2 ? 2 : k; }
/* the line read last frame (its text into out, n bytes at most), and its orb's cell (-1: none) */
EXPORT int xm_label_read(char *out, int n) { if (out && n > 0) snprintf(out, n, "%s", g_ltext); return g_ldays; }
/* (for the replay tool) a line as if read from the game's */
EXPORT void xm_test_label(const char *text, int orb) { snprintf(g_ltext, sizeof g_ltext, "%s", text ? text : ""); g_ldays = orb; g_ltest = 1; }
/* (for replay: the weather as if read) */
EXPORT void xm_test_weather(int w) { g_weather = w; g_ltest = 1; }
/* the tracked target's name ('' or NULL: none) */
EXPORT void xm_track_name(const char *name) { snprintf(g_name, sizeof g_name, "%s", name ? name : ""); }

#include "../soundwatch.h"
#include "../gdiphook.h"
#include "../buttons.h"
#define NAME_ROOM 14                         /* the row the tracked target's name takes below the buttons' */
