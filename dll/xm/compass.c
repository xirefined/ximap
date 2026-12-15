/* ximap: the line under the game's compass, and the compass replaced (a piece of ximap.c, included by it in order: one unit) */
/* --- the game's line under its compass (its day, the time, where you are), shown again in the map's window --------
 * The game draws it right after its compass's dial, below its middle: the day's orb (a 16-texel cell of its colorbal
 * sheet) and the text, glyph by glyph. Those draws are only read, never changed: each glyph is known by its place on
 * the font sheet (font0.h), the orb by its cell; the next frame the square window's bottom row shows the same, drawn by
 * us (the orb from the sheet read from the game's files, the text in the game's font). */
static int g_label_on = 3;                   /* the options: 1 the day and time, 2 the place */
static float g_dial[3]; static int g_dial_seen;   /* the dial's vertices summed this frame (x, y, how many): its middle */
static float g_dial_area, g_dial_alpha;      /* this frame: its quads' area (the same however it turns), its least alpha */
/* its area after each of its quads, this frame and whole (the most seen, or steady a while): the compass's run of
 * draws can be broken by another draw between its quads, so where it ends, what has been drawn so far is measured
 * against the whole compass as far as the same quad */
enum { NDQ = 8 };
static float g_dial_cum[NDQ], g_full_at[NDQ]; static int g_dial_nq;
static struct { float x; char c; } g_lch[48]; static int g_nlch;   /* this frame's glyphs below the dial */
static int g_lorb = -1;                      /* this frame's orb (its cell: row * 4 + column), or -1 */
/* the weather: its icon as the game draws it in its compass's run (0-7: fire, ice, wind, earth, thunder, water, light,
 * dark; -1 none), this frame's and the line's; shown left of the zone's name (g_wx_on) */
static int g_wx_frame = -1, g_weather = -1, g_wx_on = 1;
EXPORT void xm_weather(int on) { g_wx_on = on; }
EXPORT int xm_weather_now(void) { return g_weather; }
/* (zoning: the line last read is another zone's; forgotten, so the window shows no old place, time or weather) */
EXPORT void xm_label_forget(void);
static char g_ltext[48]; static int g_ldays = -1;   /* last frame's line, and its orb */
static char g_lread[48]; static DWORD g_lread_at;   /* the line as last read from the compass, and when */
static int g_ltest;                          /* (the replay tool set the line) */
/* a quad of the game's below the dial: a glyph (its texels a character's on the font sheet) or the orb */
static void label_note(const vtx_t *q) {
    float u0 = fminf(q[0].u, q[3].u) * 256, v0 = fminf(q[0].v, q[3].v) * 256, u1 = fmaxf(q[0].u, q[3].u) * 256, v1 = fmaxf(q[0].v, q[3].v) * 256;
    for (int c = 0; c < 95; c++) {
        if (fabsf(FONT0[c].u0 - u0) < 0.6f && fabsf(FONT0[c].v0 - v0) < 0.6f && fabsf(FONT0[c].u1 - u1) < 0.6f && fabsf(FONT0[c].v1 - v1) < 0.6f) {
            if (g_nlch < 48) { g_lch[g_nlch].x = fminf(q[0].x, q[3].x); g_lch[g_nlch++].c = (char)(0x20 + c); }
            return;
        }
    }
    /* (the orb: a 14-texel square in a 16-texel cell of the colorbal sheet's top half; on a 64-texel sheet, its u, v
     * are a quarter of the font sheet's) */
    float ou0 = u0 / 4, ov0 = v0 / 4, ou1 = u1 / 4, ov1 = v1 / 4;
    if (ou1 - ou0 > 12 && ou1 - ou0 < 16 && ov1 - ov0 > 12 && ov1 - ov0 < 16 && ov1 <= 32) g_lorb = (int)(ov0 / 16) * 4 + (int)(ou0 / 16);
}
/* --- the game's compass replaced (an option): its widget not drawn, the map's window in its place -------------------
 * The game draws its compass as one run of draws: the dial (four quads of a tilted disc), its letters, the dots, the
 * line below it (its text and day's orb, then the target's name after it), the tracking arrow. With the option on,
 * that run is not drawn: from the dial, every draw in the compass's area (around the dial's middle, and the line's
 * band to the right) until the first one outside it. What the line says is still read first (above). The map's window
 * goes where the compass was, as the game places its windows: at its left margin, two texels above the window below
 * it (the chat log), found from the game's windows' backgrounds the frame before. */
static int g_replace, g_replace_snap;        /* the option; and coming and going at once (not with the compass's animation) */
static int g_rep_drawn;                      /* this frame's window drawn where the compass's run ended */
static int g_rep_on; static float g_rep_prev; /* coming and going at once: the window there, and the compass's last measure */
static int g_cmp_run;                        /* inside the compass's run of draws this frame */
static float g_cmp_c[2]; static DWORD g_cmp_seen;   /* the dial's middle, last frame; when the game last drew its compass */
/* zoning (replacing the compass): the game draws its compass's line for a moment without the dial, so the run is not
 * seen and the line showed; until the compass is back (or a minute), small quads in the line's band under where the
 * dial last was are not drawn */
static int g_zoning; static DWORD g_zoning_at;
/* (a diagnosis, armed by /xm zonetrace: from the next zoning for 40 seconds, each draw in the compass's area (and
 * the line's band) written down with what decided it; "skip" lines for those not drawn) */
static FILE *g_zt; static DWORD g_zt_from; static int g_zt_n; static diag_ask_t g_zt_ask;
EXPORT int xm_zonetrace(const char *path, int now) { return diag_ask(&g_zt_ask, path, now); }
static void zt_present(void) {                /* (opened or closed as asked: diag_ask, pins.c) */
    char p[MAX_PATH]; int now;
    if (!diag_take(&g_zt_ask, p, &now)) return;
    if (g_zt) { fclose(g_zt); g_zt = NULL; }
    g_zt = p[0] ? fopen(p, "w") : NULL; g_zt_from = 0; g_zt_n = 0;
    if (g_zt) { fprintf(g_zt, "ms frame bb zoning dial run plugin replace stride texw texh kind x0 y0 x1 y1 (canvas units) cmp_cx cmp_cy\n"); fflush(g_zt); }
    if (g_zt && now) g_zt_from = GetTickCount();   /* (now: from this moment, not the next zoning) */
}
static void diag_present(void) { trace_present(); zt_present(); }
static int zt_on(void) {
    if (!g_zt) return 0;
    if (!g_zt_from) return 0;
    if (GetTickCount() - g_zt_from > 40000 || g_zt_n > 20000) { fclose(g_zt); g_zt = NULL; return 0; }
    return 1;
}
/* 1: arriving, or (2) leaving, till the arrival: the compass is drawn for half a second more, and does not end it (it did: the line
 * then drawn without it showed on the black screen); 0: logged out */
EXPORT void xm_zoning(int on) { g_tex_forget = 1; g_zoning = on; g_zoning_at = GetTickCount(); if (on && g_zt && !g_zt_from) g_zt_from = GetTickCount(); }
static int g_cmp_last;                       /* the game drew its compass in the last frame */
/* how much of the compass shows (0..1): the game animates it in and out, shrinking it or fading it; its dial's area
 * against its full area (the largest seen, or one it has kept for a couple of seconds: the interface's size may
 * change), and its alpha against its own (192) */
static float g_cmp_vis, g_cmp_full, g_cmp_prev; static int g_cmp_steady;
static float g_wins[2][24][4]; static int g_nwins[2];   /* the game's windows (their backgrounds' boxes): this frame, last */
static float g_cover[4];                     /* (a game's window stood in for, by the tests: canvas texels x0, y0, x1, y1) */
EXPORT void xm_test_cover(float x0, float y0, float x1, float y1) { g_cover[0] = x0; g_cover[1] = y0; g_cover[2] = x1; g_cover[3] = y1; }
static float g_placed[4];                    /* where the map is (its left, top, width, height, canvas texels), for the addon */
/* the game's own window's background (a 128x128 tiled 1:1 from its top left): its box, this frame */
static void note_window(const vtx_t *q) {
    float x0 = fminf(q[0].x, q[3].x), y0 = fminf(q[0].y, q[3].y), x1 = fmaxf(q[0].x, q[3].x), y1 = fmaxf(q[0].y, q[3].y);
    if (fabsf(q[0].u) > 1e-4f || x1 - x0 < 40 || g_nwins[g_cur] >= 24) return;
    /* (nor the Window Effect's ghost of one opening or closing, stretched past its place: the map's window blinked for a
     * prompt opening beside it) */
    if (x1 - x0 > fabsf(q[3].u - q[0].u) * 128 + 2) return;
    float *w = g_wins[g_cur][g_nwins[g_cur]++]; w[0] = x0; w[1] = y0; w[2] = x1; w[3] = y1;
}
/* where the window goes (its left and its bottom), from last frame's compass and windows; 0 when the compass was not
 * seen */
static int compass_anchor(float *x0, float *y1) {
    if ((LONG)(GetTickCount() - g_cmp_seen) > 500) return 0;
    const int o = g_cur ^ 1;
    float below = 1e9f;
    for (int i = 0; i < g_nwins[o]; i++) {           /* (the window under the compass: at the left margin, below its middle) */
        const float *w = g_wins[o][i];
        if (w[0] < 20 && w[1] > g_cmp_c[1] && w[1] < below) below = w[1];
    }
    *x0 = 15.5f;                                     /* (the game's left margin) */
    *y1 = below < 1e9f ? below - 2 : g_cmp_c[1] + 40;
    return 1;
}
/* the game's compass replaced (on); snap: the window there at once (else as the compass animates, by the addon) */
EXPORT void xm_replace(int on, int snap) { g_replace = on; g_replace_snap = snap; }
/* (for the replay tool) the game's compass as if seen, its dial's middle at cx, cy */
EXPORT void xm_test_compass(float cx, float cy) { g_cmp_c[0] = cx; g_cmp_c[1] = cy; g_cmp_seen = GetTickCount() + 600000; }
/* (for replay) the dial's middle as last seen (canvas texels) */
EXPORT void xm_compass_at(float *out) { out[0] = g_cmp_c[0]; out[1] = g_cmp_c[1]; }
/* how much the game's compass shows (0..1, last frame: 0 not drawn): the replacing window shows as much */
EXPORT float xm_compass_seen(void) { return (LONG)(GetTickCount() - g_cmp_seen) < 0 ? 1 : g_cmp_vis; }
/* where the map is (its left, top and size, canvas texels): out[0..2]; no more than n are written */
static float g_winrect[4];                   /* the window's last place (canvas texels: x0, y0, x1, y1) */
EXPORT int xm_placed(double *out, int n) { for (int i = 0; i < n && i < 4; i++) out[i] = g_placed[i]; return 4; }

/* at the end of a frame: its line, in order */
static void label_frame(void) {
    if (g_dial_seen && g_dial[2] > 0) { g_cmp_c[0] = g_dial[0] / g_dial[2]; g_cmp_c[1] = g_dial[1] / g_dial[2]; g_cmp_seen = GetTickCount(); if (g_zoning == 1) g_zoning = 0; }
    if (g_zoning && GetTickCount() - g_zoning_at > 60000) g_zoning = 0;
    g_cmp_last = g_dial_seen && g_dial[2] > 0;
    if (!g_cmp_last) { g_rep_on = 0; g_rep_prev = 0; if (g_replace && g_eff_on) g_eff_want = 0; }   /* (no compass: it comes again from nothing) */
    if (g_cmp_last) {
        float a = g_dial_area;
        g_cmp_steady = fabsf(a - g_cmp_prev) < a * 0.005f ? g_cmp_steady + 1 : 0; g_cmp_prev = a;
        if (a > g_cmp_full || g_cmp_steady > 120) g_cmp_full = a;
        if (g_cmp_steady > 120) for (int i = 0; i < g_dial_nq && i < NDQ; i++) g_full_at[i] = g_dial_cum[i];
        float v = fminf(g_cmp_full > 0 ? a / g_cmp_full : 1, g_dial_alpha / 192.0f);
        g_cmp_vis = v > 0.98f ? 1 : v < 0 ? 0 : v;
    } else g_cmp_vis = 0;
    g_cmp_run = 0; g_rep_drawn = 0; g_nwins[g_cur] = 0;
    if (g_ltest) { g_nlch = 0; g_lorb = -1; g_dial_seen = 0; return; }
    /* no compass this frame (a menu over it, the game hiding it): the line as last read, its time going on (a
     * Vana'diel minute is 2.4 seconds), its orb and place as they were */
    if (!g_cmp_last) {
        int h, m, n = 0;
        if (g_lread[0] && sscanf(g_lread, "%d:%d%n", &h, &m, &n) == 2 && n > 0) {
            int t = (h * 60 + m + (int)((GetTickCount() - g_lread_at) / 2400)) % 1440;
            snprintf(g_ltext, sizeof g_ltext, "%d:%02d%s", t / 60, t % 60, g_lread + n);
        }
        g_nlch = 0; g_lorb = -1; g_dial_seen = 0; g_wx_frame = -1;
        return;
    }
    for (int i = 1; i < g_nlch; i++) for (int j = i; j > 0 && g_lch[j - 1].x > g_lch[j].x; j--) { float x = g_lch[j].x; char c = g_lch[j].c; g_lch[j] = g_lch[j - 1]; g_lch[j - 1].x = x; g_lch[j - 1].c = c; }
    int n = 0;
    for (int i = 0; i < g_nlch && n < (int)sizeof g_ltext - 1; i++) g_ltext[n++] = g_lch[i].c;
    g_ltext[n] = 0;
    char *close = strchr(g_ltext, ')');               /* (the time and the place: what follows is not ours) */
    if (close) close[1] = 0;
    n = (int)strlen(g_ltext);
    while (n > 0 && g_ltext[n - 1] == ' ') g_ltext[--n] = 0;
    g_ldays = g_lorb; g_weather = g_wx_frame; g_wx_frame = -1;
    if (g_ltext[0]) { snprintf(g_lread, sizeof g_lread, "%s", g_ltext); g_lread_at = GetTickCount(); }
    g_nlch = 0; g_lorb = -1; g_dial_seen = 0;
}
