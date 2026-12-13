/* ximap: the tracked target, the current target and the game's map points (a piece of ximap.c, included by it in order: one unit) */
/* --- the tracked target (the game's Wide Scan track), as the compass shows it ---------------------------------------
 * The addon knows the map point under the player (the plugin's middle: g_mp) and learns from it how the world maps
 * onto the map texture; it gives the target's map point. That point is put where it is on our map (the plugin's map
 * point to its screen, then turned and moved as the marks are). The marker is the compass's (measured from a
 * capture of the compass tracking): the tracking arrow (btwait), upright, pointing down, half its sheet's size, tinted
 * c02080f0, in the frame the game's own shows; its tip on the target, or, further than the map shows, astride the
 * map's edge (its middle on it) on the line from the player: drawn then over the window's frame, after the game's
 * copy of the canvas (on the map it is drawn with the map, under any game window over it). */
static struct { int on; float u, v; DWORD c; } g_track;
static int g_news_on = 1;                    /* the compass's letters on the map's edge: 0 none, 1 all four, 2 north only */
static float g_news_k = 1, g_track_k = 1;     /* their size, and the tracking arrow's (1: the compass's) */
static double g_mp[4];                       /* the map point under the player: have, u, v, and the map's texture (an id) */
static unsigned g_mp_at;                     /* (the frame it was last set in) */
/* when: 0 with the map (in the canvas, and on the screen before the canvas's copy), 1 over it all (after the copy);
 * it is drawn at the one its place calls for */
/* a marker pointing down at a map point (u, v), w x h canvas texels, its sheet's corners uv (top left, top right, bottom
 * left, bottom right, in texels of a 64 sheet): the point inside the crop, its tip on it; past the crop's edge, its
 * middle on the edge, where the line from the player (the map's middle) to the point crosses it (into the corners of a
 * square) */
static void draw_pin(const maff_t *m, const place_t *p, int when, float u, float v, float w, float h, int ti, const float uv[4][2], DWORD cc) {
    /* the plugin's screen point (canvas texels) for the map point: the map's mapping turned round */
    float a = m->g[0][1], b = m->g[0][2], c = m->g[1][1], d = m->g[1][2], det = a * d - b * c;
    if (fabsf(det) < 1e-12f) return;
    float du = u - m->g[0][0], dv = v - m->g[1][0];
    float x = m->px + (d * du - b * dv) / det, y = m->py + (-c * du + a * dv) / det;
    float ox = (x - p->pcx) / p->k, oy = (y - p->pcy) / p->k;            /* (as the marks: turned with the map) */
    float dx = ox * p->c + oy * p->s, dy = -ox * p->s + oy * p->c;
    /* (by its middle, half its height above its tip: off once that is past the edge, then kept on it, so the marker
     * slides onto the edge without a jump; by its tip, it jumped half its height as the point left the map) */
    float mx = dx, my = dy - h / 2;
    int off = crop_dist(p->cx + mx, p->cy + my, p->cx, p->cy, p->hx, p->hy, p->rr) > 0;
    /* (drawn over the window's frame once any of it is past the edge, its top or its tip: with the map, that part was
     * cut off under the frame until the whole of it jumped out) */
    int over = off || crop_dist(p->cx + dx, p->cy + dy - h, p->cx, p->cy, p->hx, p->hy, p->rr) > 0 ||
               crop_dist(p->cx + dx, p->cy + dy, p->cx, p->cy, p->hx, p->hy, p->rr) > 0;
    if (over != when) return;
    if (off) {
        float lo = 0, hi = 1;
        for (int i = 0; i < 24; i++) { float t = (lo + hi) / 2; if (crop_dist(p->cx + mx * t, p->cy + my * t, p->cx, p->cy, p->hx, p->hy, p->rr) > 0) hi = t; else lo = t; }
        mx *= lo; my *= lo;
    }
    float tx = p->cx + mx, ty = p->cy + my + h / 2;   /* (its tip) */
    float x0 = tx - w / 2, y0 = ty - h;
    DWORD k = col(cc);
    vtx_t q[4] = { { x0 * g_okx, y0 * g_oky, 0, 1, k, uv[0][0] / 64, uv[0][1] / 64 }, { (x0 + w) * g_okx, y0 * g_oky, 0, 1, k, uv[1][0] / 64, uv[1][1] / 64 },
                   { x0 * g_okx, (y0 + h) * g_oky, 0, 1, k, uv[2][0] / 64, uv[2][1] / 64 }, { (x0 + w) * g_okx, (y0 + h) * g_oky, 0, 1, k, uv[3][0] / 64, uv[3][1] / 64 } };
    ui_states(0);
    IDirect3DDevice8_SetTexture(g_dev, 0, tex_hd(ti));   /* (xihdui's HD copy, if its pack has one: xihdui swaps nothing on the screen) */
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    strip(q, 4);
}
static void draw_track(const maff_t *m, const place_t *p, int when) {
    if (!g_track.on || !g_t[T_ARROW]) return;
    float r[4]; anim_rect(1, r);
    float uv[4][2] = { { r[0], r[1] }, { r[2], r[1] }, { r[0], r[3] }, { r[2], r[3] } };
    draw_pin(m, p, when, g_track.u, g_track.v, (r[2] - r[0]) * 0.5f * g_track_k, (r[3] - r[1]) * 0.5f * g_track_k, T_ARROW, uv, g_track.c);
}
/* the current target, as the game marks it in the field: its menu cursor (the frame it shows now, pointing right on its
 * sheet) turned to point down, as the game draws it over the target (measured from a capture: the cell at a canvas texel
 * a texel, untinted); on the map at half that, its tip on the target, as the tracking arrow */
static struct { int on; float u, v, k; } g_tgt;
EXPORT void xm_target(int on, float u, float v, float size) {
    g_tgt.on = on; g_tgt.u = u; g_tgt.v = v; g_tgt.k = size < 0.25f ? 0.25f : size > 4 ? 4 : size;
}
static void draw_target(const maff_t *m, const place_t *p, int when) {
    if (!g_tgt.on || !g_t[T_CURSOR]) return;
    float r[4]; anim_rect(0, r);
    /* (turned a quarter clockwise: the sheet's right edge, its tip, at the bottom) */
    float uv[4][2] = { { r[0], r[3] }, { r[0], r[1] }, { r[2], r[3] }, { r[2], r[1] } };
    draw_pin(m, p, when, g_tgt.u, g_tgt.v, (r[3] - r[1]) * 0.5f * g_tgt.k, (r[2] - r[0]) * 0.5f * g_tgt.k, T_CURSOR, uv, 0xff808080);
}
/* The game's map points (home points, survival guides, zone changes, waypoints, ...) as its map screen shows them:
 * each with its icon, centred on its map point (u, v; from the addon, which reads them from the game's list and places
 * them as the tracked target), inside the crop (none past its edge). An icon is the game's own number for it (its
 * point kinds' table: 0x0C home point and telepoint, 0x0D survival guide, 0x0E zone change, 0x0F Atmos, 0x10 beginner,
 * 0x11 up, 0x12 down, 0x13 waypoint, Eschan portal and Ethereal ingress), drawn as the map screen draws it: the cells of
 * its sprite in the game's keytops3 list (icon to sprite: the game's table; the cells read from ROM\119\51, 2026-12-13),
 * each a piece of a sheet, its corners and its tint. Seen on the test server, the map screen's own: Southern San
 * d'Oria's home points and beginners' points, Phomiuna Aqueducts' up arrow (both its cells), the Garden of Ru'Hmet's and
 * Western Adoulin's zone changes and waypoints (photobut). */
#define MAXPTS 64
static struct { int n; float uv[MAXPTS][2]; int icon[MAXPTS]; } g_pts;
static float g_pts_k = 1, g_pts_a = 1;
EXPORT void xm_points_alpha(float a) { g_pts_a = a < 0 ? 0 : a > 1 ? 1 : a; }
/* a cell: its texture (T_), its piece of it (texels of the game's sheet, tw by th), its corners (the sprite's own units,
 * in the order of the piece's: top left, top right, bottom left, bottom right; y down) and its tint (RGB as the cell has
 * it, 0x80 a channel's own under the game's x2; a: the cell's alpha, 0x80 solid, doubled as drawn) */
typedef struct { int t, tw, th; float u0, v0, u1, v1; float q[4][2]; DWORD rgb; int a; } ptcell_t;
typedef struct { int n; ptcell_t c[2]; } pticon_t;
static const pticon_t PT_ICON[8] = {
    /* 0x0C home point (maphp: the crystal leans in its picture; the cell turns it upright) */
    { 1, { { T_PHP, 32, 32, 0, 0, 32, 32, { { 0, 5 }, { 9, -2 }, { 7, 14 }, { 16, 7 } }, 0x808080, 0x7f } } },
    /* 0x0D survival guide */
    { 1, { { T_PSG, 32, 32, 0, 0, 32, 32, { { 2, 2 }, { 14, 2 }, { 2, 14 }, { 14, 14 } }, 0x808080, 0x7f } } },
    /* 0x0E zone change: photobut's lower left piece, tinted blue and blended */
    { 1, { { T_PPHOTO, 64, 64, 0, 22, 21, 43, { { 2, 1 }, { 13, 1 }, { 2, 12 }, { 13, 12 } }, 0x205070, 0x70 } } },
    /* 0x0F Atmos */
    { 1, { { T_PAT, 32, 32, 0, 0, 32, 32, { { 0, -3 }, { 18, -3 }, { 0, 15 }, { 18, 15 } }, 0x808080, 0x7f } } },
    /* 0x10 beginners' point: a piece of ustats */
    { 1, { { T_PSTATS, 128, 64, 16, 48, 32, 64, { { 2, 0 }, { 14, 0 }, { 2, 12 }, { 14, 12 } }, 0x808080, 0x7f } } },
    /* 0x11 up: two of the menu cursor's (anc) pieces, one over the other, turned to point up, tinted */
    { 2, { { T_CURSOR, 64, 64, 32, 1, 64, 22, { { 4, 13 }, { 4, -1 }, { 12, 13 }, { 12, -1 } }, 0x00507f, 0x7f },
           { T_CURSOR, 64, 64, 32, 43, 64, 64, { { 4, 13 }, { 4, -1 }, { 12, 13 }, { 12, -1 } }, 0x00507f, 0x7f } } },
    /* 0x12 down: the same two, the other way */
    { 2, { { T_CURSOR, 64, 64, 32, 43, 64, 64, { { 12, -1 }, { 12, 13 }, { 4, -1 }, { 4, 13 } }, 0x00507f, 0x7f },
           { T_CURSOR, 64, 64, 32, 1, 64, 22, { { 12, -1 }, { 12, 13 }, { 4, -1 }, { 4, 13 } }, 0x00507f, 0x7f } } },
    /* 0x13 waypoint, Eschan portal, Ethereal ingress: as the zone change */
    { 1, { { T_PPHOTO, 64, 64, 0, 22, 21, 43, { { 2, 1 }, { 13, 1 }, { 2, 12 }, { 13, 12 } }, 0x205070, 0x70 } } },
};
static const pticon_t *pt_icon(int icon) { icon &= 0xFF; return icon >= 0x0C && icon <= 0x13 ? &PT_ICON[icon - 0x0C] : NULL; }
/* An unregistered point (its icon's 0x100: a home point, survival guide, waypoint... the server hasn't registered for the
 * player) flashes, as the game's map screen makes it: each frame its entry's alpha (0 to 0x80) rises by 6 a 60th of a
 * second to full, then, for these, falls by 1.5 a 60th to nothing, and rises again (FFXiMain's map entries' animation:
 * the 0x1000 flag its point list sets for an unregistered point picks the slow fall; read from the game's code,
 * 2026-12-13). The game counts at least one 60th a frame, so its own screen flashes faster above 60 FPS; this keeps the
 * 60ths of real time. 0..1 */
#define PT_RISE (128.0f / 6 / 60)               /* (0.356 s) */
#define PT_FALL (128.0f / 1.5f / 60)            /* (1.422 s) */
static float pt_flash(void) {
    static LARGE_INTEGER f; LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    float s = (float)fmod((double)t.QuadPart / (double)f.QuadPart, PT_RISE + PT_FALL);
    return s < PT_RISE ? s / PT_RISE : 1 - (s - PT_RISE) / PT_FALL;
}
/* the icon can be drawn: each of its cells' textures had */
static int pt_ready(int icon) {
    const pticon_t *ic = pt_icon(icon);
    if (!ic) return 0;
    for (int j = 0; j < ic->n; j++) if (!g_t[ic->c[j].t]) return 0;
    return 1;
}
/* (a diagnosis) the last drawing of them: calls, drawn, past the crop, no icon; the first one's place (canvas texels),
 * the map's middle there, and the frame */
static struct { int calls, drawn, crop, notex; float tx, ty, cx, cy; unsigned at; } g_ptsd;
/* one icon at (tx, ty) (our canvas texels, placed and turned), s: its size (a survival guide's width) */
static void draw_point_icon(int icon, float tx, float ty, float s) {
    const pticon_t *ic = pt_icon(icon);
    float pa = g_pts_a * (icon & 0x100 ? pt_flash() : 1);   /* (its alpha: an unregistered one flashing) */
    icon &= 0xFF;
    float k = s / 12;                            /* (the survival guide's cell is 12 of the sprite's units across) */
    /* (the home point as before: its crystal turned upright, a little smaller, so that its length is the icon's size) */
    if (icon == 0x0C) {
        DWORD cc = col((DWORD)(pa * 255 + 0.5f) << 24 | 0x808080u);
        float h = s * 0.38f, c = 0.70710678f, sn = -0.70710678f;
        static const float CU[4][2] = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
        IDirect3DBaseTexture8 *pt = tex_hd(T_PHP);
        float e = cell_inset(pt, 1, 2 * h * g_okx);
        vtx_t q[4];
        for (int j = 0; j < 4; j++) {
            float ux = CU[j][0] * h, uy = CU[j][1] * h;
            q[j] = (vtx_t){ (tx + ux * c - uy * sn) * g_okx, (ty + ux * sn + uy * c) * g_oky, 0, 1, cc, CU[j][0] > 0 ? 1.0f - e : e, CU[j][1] > 0 ? 1.0f - e : e };
        }
        IDirect3DDevice8_SetTexture(g_dev, 0, pt);
        strip(q, 4);
        return;
    }
    /* (centred on the point: the middle of its cells' corners) */
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    for (int j = 0; j < ic->n; j++) for (int v = 0; v < 4; v++) for (int a = 0; a < 2; a++) {
        if (ic->c[j].q[v][a] < lo[a]) lo[a] = ic->c[j].q[v][a];
        if (ic->c[j].q[v][a] > hi[a]) hi[a] = ic->c[j].q[v][a];
    }
    float mx = (lo[0] + hi[0]) / 2, my = (lo[1] + hi[1]) / 2;
    for (int j = 0; j < ic->n; j++) {
        const ptcell_t *c = &ic->c[j];
        IDirect3DBaseTexture8 *pt = tex_hd(c->t);
        /* (sampled clear of its piece's edge: a neighbouring piece's texels showed as a line along it) */
        float wpx = hypotf(c->q[1][0] - c->q[0][0], c->q[1][1] - c->q[0][1]) * k * g_okx;
        float eu = cell_inset(pt, (c->u1 - c->u0) / c->tw, wpx), ev = eu * c->tw / c->th;
        float U[2] = { c->u0 / c->tw + eu, c->u1 / c->tw - eu }, V[2] = { c->v0 / c->th + ev, c->v1 / c->th - ev };
        int a = (int)(2 * c->a * pa + 0.5f);
        DWORD cc = col((DWORD)(a > 255 ? 255 : a) << 24 | c->rgb);
        vtx_t q[4];
        for (int v = 0; v < 4; v++)
            q[v] = (vtx_t){ (tx + (c->q[v][0] - mx) * k) * g_okx, (ty + (c->q[v][1] - my) * k) * g_oky, 0, 1, cc, U[v & 1], V[v >> 1] };
        IDirect3DDevice8_SetTexture(g_dev, 0, pt);
        strip(q, 4);
    }
}
static void draw_points(const maff_t *m, const place_t *p) {
    g_ptsd.calls++; g_ptsd.at = g_presents;
    if (!g_pts.n) return;
    g_ptsd.drawn = g_ptsd.crop = g_ptsd.notex = 0;
    float a = m->g[0][1], b = m->g[0][2], c = m->g[1][1], d = m->g[1][2], det = a * d - b * c;
    if (fabsf(det) < 1e-12f) return;
    float s = 10 * g_pts_k;                     /* (its size: the game's 32-texel icon at about a third) */
    ui_states(0);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    for (int i = 0; i < g_pts.n; i++) {
        if (!pt_ready(g_pts.icon[i])) { g_ptsd.notex++; continue; }
        float du = g_pts.uv[i][0] - m->g[0][0], dv = g_pts.uv[i][1] - m->g[1][0];
        float x = m->px + (d * du - b * dv) / det, y = m->py + (-c * du + a * dv) / det;
        float ox = (x - p->pcx) / p->k, oy = (y - p->pcy) / p->k;
        float tx = p->cx + ox * p->c + oy * p->s, ty = p->cy - ox * p->s + oy * p->c;
        if (i == 0) { g_ptsd.tx = tx; g_ptsd.ty = ty; g_ptsd.cx = p->cx; g_ptsd.cy = p->cy; }
        if (crop_dist(tx, ty, p->cx, p->cy, p->hx, p->hy, p->rr) > 0) { g_ptsd.crop++; continue; }
        g_ptsd.drawn++;
        draw_point_icon(g_pts.icon[i], tx, ty, s);
    }
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
}
/* the map points to show: n of them (no more than 64), their map points (u, v pairs) and icons (the game's numbers,
 * 0x0C to 0x13, plus 0x100 for one the player hasn't registered: it flashes); their size (1: the game's map screen's, a
 * little smaller) */
/* a dot at (x, y) (our canvas texels, placed and turned) under one of the map points' icons, shown: not drawn, the
 * icon is its place's (the home point's crystal, a survival guide's book: NPCs, the plugin draws them as dots too,
 * and the dot showed under the icon) */
static int under_point(float x, float y, const maff_t *m, const place_t *p) {
    if (!g_pts.n || g_pts_a <= 0.004f) return 0;
    float a = m->g[0][1], b = m->g[0][2], c = m->g[1][1], d = m->g[1][2], det = a * d - b * c, r = 10 * g_pts_k * 0.4f;
    if (fabsf(det) < 1e-12f) return 0;
    for (int i = 0; i < g_pts.n; i++) {
        if (!pt_ready(g_pts.icon[i])) continue;
        float du = g_pts.uv[i][0] - m->g[0][0], dv = g_pts.uv[i][1] - m->g[1][0];
        float px = m->px + (d * du - b * dv) / det, py = m->py + (-c * du + a * dv) / det;
        float ox = (px - p->pcx) / p->k, oy = (py - p->pcy) / p->k;
        if (hypotf(p->cx + ox * p->c + oy * p->s - x, p->cy - ox * p->s + oy * p->c - y) <= r) return 1;
    }
    return 0;
}
EXPORT void xm_points(int n, const float *uv, const int *icon, float k) {
    n = n < 0 ? 0 : n > MAXPTS ? MAXPTS : n;
    for (int i = 0; i < n; i++) { g_pts.uv[i][0] = uv[2 * i]; g_pts.uv[i][1] = uv[2 * i + 1]; g_pts.icon[i] = icon[i]; }
    g_pts.n = n; g_pts_k = k < 0.25f ? 0.25f : k > 4 ? 4 : k;
}
/* (a diagnosis) the points held, times 64, plus which of their sheets are loaded (bits 0..5: maphp, mapsg, mapat,
 * photobut, ustats, the menu cursor's anc) */
EXPORT int xm_points_state(void) {
    static const int T[6] = { T_PHP, T_PSG, T_PAT, T_PPHOTO, T_PSTATS, T_CURSOR };
    int b = 0;
    for (int i = 0; i < 6; i++) if (g_t[T[i]]) b |= 1 << i;
    return g_pts.n * 64 + b;
}
EXPORT void xm_points_debug(double *out) {
    out[0] = g_ptsd.calls; out[1] = g_ptsd.drawn; out[2] = g_ptsd.crop; out[3] = g_ptsd.notex;
    out[4] = g_ptsd.tx; out[5] = g_ptsd.ty; out[6] = g_ptsd.cx; out[7] = g_ptsd.cy; out[8] = (double)(g_presents - g_ptsd.at);
    out[9] = g_pts.n ? g_pts.uv[0][0] : 0; out[10] = g_pts.n ? g_pts.uv[0][1] : 0;
}
/* The compass's letters (its news sheet: N E / W S, 16x16 cells, drawn 16x16; N red c0804141, the others c0616161,
 * as the game draws them, measured from a capture), each astride the map's edge in its direction: north is where the
 * map's texture goes up (v less), east where it goes right, so they turn with the map. Drawn in the canvas over the
 * window's frame, as the game draws its compass: at the interface's resolution (HD with xihdui, which replaces the
 * game's menu art in the canvas only), and under any game window drawn over them. */
static void draw_news(const maff_t *m, const place_t *p) {
    if (!g_news_on || !g_t[T_NEWS]) return;
    static const float DU[4] = { 0, 1, 0, -1 }, DV[4] = { -1, 0, 1, 0 };          /* N E S W */
    static const float CU[4] = { 0, 16, 16, 0 }, CV[4] = { 0, 0, 16, 16 };          /* their cells */
    float a = m->g[0][1], b = m->g[0][2], c = m->g[1][1], d = m->g[1][2], det = a * d - b * c;
    if (fabsf(det) < 1e-12f) return;
    float s = 16 * g_news_k;
    ui_states(0);
    IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_NEWS]);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    /* (each cell sampled clear of its neighbours, not wrapped: the E's foot showed the S's top below it as a line) */
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    float e = cell_inset(g_t[T_NEWS], 0.5f, s * g_okx);
    for (int i = 0; i < (g_news_on == 2 ? 1 : 4); i++) {
        /* the direction on the plugin's screen (the map's mapping turned round), then turned as the marks are */
        float ox = (d * DU[i] - b * DV[i]) / det, oy = (-c * DU[i] + a * DV[i]) / det;
        float dx = ox * p->c + oy * p->s, dy = -ox * p->s + oy * p->c, n = hypotf(dx, dy);
        if (n < 1e-9f) continue;
        dx *= (fmaxf(p->hx, p->hy) * 3) / n; dy *= (fmaxf(p->hx, p->hy) * 3) / n;                                 /* (well past the edge) */
        float lo = 0, hi = 1;
        for (int k = 0; k < 24; k++) { float t = (lo + hi) / 2; if (crop_dist(p->cx + dx * t, p->cy + dy * t, p->cx, p->cy, p->hx, p->hy, p->rr) > 0) hi = t; else lo = t; }
        float x0 = p->cx + dx * lo - s / 2, y0 = p->cy + dy * lo - s / 2;
        DWORD col0 = col(i == 0 ? 0xc0804141u : 0xc0616161u);
        float u0 = CU[i] / 32 + e, v0 = CV[i] / 32 + e, u1 = (CU[i] + 16) / 32 - e, v1 = (CV[i] + 16) / 32 - e;
        vtx_t q[4] = { { x0 * g_okx, y0 * g_oky, 0, 1, col0, u0, v0 }, { (x0 + s) * g_okx, y0 * g_oky, 0, 1, col0, u1, v0 },
                       { x0 * g_okx, (y0 + s) * g_oky, 0, 1, col0, u0, v1 }, { (x0 + s) * g_okx, (y0 + s) * g_oky, 0, 1, col0, u1, v1 } };
        strip(q, 4);
    }
}
/* the compass's letters on the map's edge (on: 0 none, 1 all four, 2 north only), their size and the tracking arrow's
 * (1: the compass's own) */
EXPORT void xm_compass(int on, float letters, float tracker) {
    g_news_on = on; g_news_k = letters < 0.25f ? 0.25f : letters > 4 ? 4 : letters; g_track_k = tracker < 0.25f ? 0.25f : tracker > 4 ? 4 : tracker;
}
/* the target's map point (on: 1 shown, 0 none); colour: its tint (ARGB, 0x80 a channel's own under the game's x2) */
EXPORT void xm_track(int on, float u, float v, DWORD colour) { g_track.on = on; g_track.u = u; g_track.v = v; g_track.c = colour; }
/* the map point under the player, as of the last frame: out[0] 1 when known, [1] u, [2] v, [3] the map texture (an
 * id: another map, another number); no more than n are written */
EXPORT int xm_map_point(double *out, int n) {
    for (int i = 0; i < n && i < 4; i++) out[i] = g_mp[i];
    if (n > 0 && g_presents - g_mp_at > 2) out[0] = 0;  /* (the map not drawn lately: none) */
    return 4;
}

/* The sharp map. The game copies the 3D scene into its canvas with alpha 0, and the canvas onto the screen with an
 * alpha test that skips alpha 0: wherever its interface has drawn nothing, the screen keeps the scene at full
 * resolution. The map does the same: drawn in the canvas (for whatever the game draws over it), then its shape's alpha
 * set back to 0 there, and just before the game copies the canvas onto the screen, drawn again on the screen at full
 * resolution. Where a game window covers it, the canvas has alpha again and the window is copied over it; the
 * window around the map stays the game's. (If the copy were drawn without that test, it covers this: as before.) */
static struct { int on, after; const frame_t *f; const rec_t *mr; const uint8_t *mv; maff_t m; place_t p; float sx, sy, d, psize, span; } g_hr;
/* the small map's zoom against the plugin's (the plugin's zoom over its own: below 1, it shows less than the plugin
 * draws): the plugin draws at the zoom that shows the most of the two maps, while the big one is open */
static float g_kz = 1;
EXPORT void xm_view_zoom(float kz) { g_kz = kz > 0.01f ? kz : 1; }
/* the zooms by what the plugin draws, not by what it was told: it takes a zoom a frame or more after the command, and
 * a ratio sent at once showed the small map at the wrong zoom meanwhile (a flicker as the big map opened). How much of
 * the map the plugin shows across its square (span, in map texture units) goes as 1 / its zoom: span * zoom is learned
 * while the plugin is at the zoom it was told, and each map's zoom is then that over its own zoom, against the span
 * drawn now. zs, zb: the small and big maps' zooms; zp: the plugin's, as told */
static float g_zs, g_zb, g_zp, g_zC, g_zspan0, g_zlast; static int g_zpend; static void *g_ztex;
EXPORT void xm_zooms(float zs, float zb, float zp) { g_zs = zs; g_zb = zb; g_zp = zp; }
static void zoom_learn(float span, void *tex) {
    if (tex != g_ztex) { g_ztex = tex; g_zC = 0; g_zpend = 0; g_zlast = g_zp; }   /* (another map: learned again) */
    if (g_zp != g_zlast) { g_zpend = 1; g_zspan0 = span; g_zlast = g_zp; }
    if (g_zpend && (fabsf(span / g_zspan0 - 1) > 0.003f || ++g_zpend > 30)) g_zpend = 0;   /* (taken, or as good as) */
    if (!g_zpend && g_zp > 0 && span > 0) g_zC = span * g_zp;
}
/* (its map's span at zoom 1, as learned: its texture's 0..1 across the map; 0 not yet) */
EXPORT float xm_zoom_c(void) { return g_zC; }
/* a map at zoom z: the plugin's pixels per its own, over psize / its size (the ratio as sent until learned) */
static float zoom_k(float z, float span, float sent) { return g_zC > 0 && z > 0 && span > 0 ? (g_zC / z) / span : sent; }
/* (for replay: a frame of the plugin drawing this span with these zooms told; the small and big maps' ratios) */
EXPORT void xm_test_zooms(float span, float zs, float zb, float zp, float *out) {
    xm_zooms(zs, zb, zp); zoom_learn(span, (void *)1);
    out[0] = zoom_k(zs, span, zp / zs); out[1] = zoom_k(zb, span, zp / zb);
}
/* the big map (on): a square on the screen over everything, drawn after the game's interface, no window: its place
 * and size (canvas texels), its zoom against the plugin's, its opacity, its corners */
static struct { int on, grid, turn, band_style, band_border; float vignette; float x, y, size, kz, alpha, radius, dot_k, dot_ol, arrow_k, pts_k; } g_big = { .dot_k = 1, .arrow_k = 1, .pts_k = 1 };
EXPORT void xm_big(int on, float x, float y, float size, float kz, float alpha, float radius) {
    g_big.on = on; g_big.x = x; g_big.y = y; g_big.size = size; g_big.kz = kz > 0.01f ? kz : 1;
    g_big.alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha; g_big.radius = radius < 0 ? 0 : radius;
}
/* the big map's grid band round it (on) */
/* on: 1, the band of squares round the big map (the game's map's); 3, also round the grid where it is the squares of a
 * map you lack (xm_empty_fit) */
EXPORT void xm_big_grid(int on) { g_big.grid = on; }
/* (the diagnoses' files (/xm trace, zonetrace, areatrace): asked on the addon's thread, opened and closed at the next
 * Present, on the thread that writes them (diag_present). Closed on the asking thread, the drawing could write into a
 * freed FILE: Windower's Lua, and Ashita's commands, run on threads of their own) */
typedef struct { char path[MAX_PATH]; int arg; volatile LONG asked; } diag_ask_t;
static SRWLOCK g_diag_lock = SRWLOCK_INIT;
/* 1 once asked (the file can be written: tried here, so the addon can say so at once); path NULL: closed, 0 */
static int diag_ask(diag_ask_t *a, const char *path, int arg) {
    if (path) { FILE *t = fopen(path, "w"); if (!t) return 0; fclose(t); }
    AcquireSRWLockExclusive(&g_diag_lock);
    snprintf(a->path, sizeof a->path, "%s", path ? path : ""); a->arg = arg; a->asked = 1;
    ReleaseSRWLockExclusive(&g_diag_lock);
    return path != NULL;
}
/* 1 and the path ('' to close) and its number when asked since the last Present */
static int diag_take(diag_ask_t *a, char *path, int *arg) {
    if (!a->asked) return 0;
    AcquireSRWLockExclusive(&g_diag_lock);
    memcpy(path, a->path, MAX_PATH); *arg = a->arg; a->asked = 0;
    ReleaseSRWLockExclusive(&g_diag_lock);
    return 1;
}
/* (a diagnosis: each frame's plugin map as read, and the big map as placed, written to a file for some frames) */
static FILE *g_trace; static int g_trace_n; static diag_ask_t g_trace_ask;
EXPORT int xm_trace(const char *path, int frames) {
    return diag_ask(&g_trace_ask, frames > 0 ? path : NULL, frames);
}
static void trace_present(void) {
    char p[MAX_PATH]; int frames;
    if (!diag_take(&g_trace_ask, p, &frames)) return;
    if (g_trace) { fclose(g_trace); g_trace = NULL; }
    if (!p[0]) return;
    g_trace = fopen(p, "w"); g_trace_n = frames;
    if (g_trace) fprintf(g_trace, "frame ms pcx pcy psize span g00 g01 g02 g10 g11 g12 mp_u mp_v kz_small big_k big_turn\n");
}
static void trace_line(const maff_t *m, const place_t *p, float psize, float span, float bk, float bt) {
    if (!g_trace) return;
    fprintf(g_trace, "%u %lu %.4f %.4f %.4f %.6f %.6f %.7f %.7f %.6f %.7f %.7f %.6f %.6f %.5f %.5f %.5f\n", g_presents, (unsigned long)GetTickCount(),
            p->pcx, p->pcy, psize, span, m->g[0][0], m->g[0][1], m->g[0][2], m->g[1][0], m->g[1][1], m->g[1][2],
            maff(m, 0, p->pcx, p->pcy), maff(m, 1, p->pcx, p->pcy), p->k, bk, bt);
    if (--g_trace_n <= 0) { fclose(g_trace); g_trace = NULL; }
}
/* the big map turned with the camera (1), else north up */
EXPORT void xm_big_turn(int camera) { g_big.turn = camera; }
/* the squares band's look (0 dark, 1 parchment), its border (on), the big map's vignette (0..1) */
EXPORT void xm_big_style(int band, int border, float vignette) {
    g_big.band_style = band; g_big.band_border = border; g_big.vignette = vignette < 0 ? 0 : vignette > 1 ? 1 : vignette;
}
/* (for replay: the camera's facing, degrees from north, in place of the capture's) */
static int g_cam_test_on; static float g_cam_test;
EXPORT void xm_test_camera(float deg) { g_cam_test_on = 1; g_cam_test = deg * 3.14159265f / 180; }
/* the big map's dots' size, their outline, its arrow's size (as xm_marks, for the small map) */
EXPORT void xm_big_marks(float dot, float outline, float arrow) {
    g_big.dot_k = dot < 0.25f ? 0.25f : dot > 4 ? 4 : dot; g_big.arrow_k = arrow < 0.25f ? 0.25f : arrow > 4 ? 4 : arrow;
    g_big.dot_ol = outline < 0 ? 0 : outline > 6 ? 6 : outline;
}
/* the big map's map points' icons' size (as xm_points' k, for the small map) */
EXPORT void xm_big_points(float k) { g_big.pts_k = k < 0.25f ? 0.25f : k > 4 ? 4 : k; }
static void clear_alpha(const place_t *p, float d) {
    float o[NOUT][2];
    outline(p->cx, p->cy, p->hx, p->hy, p->rr, d, o);
    flat_states();
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_ALPHABLENDENABLE, FALSE);
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_ALPHATESTENABLE, FALSE);
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA);
    vtx_t fan[NOUT + 2];
    fan[0] = (vtx_t){ p->cx, p->cy, 0, 1, 0, 0, 0 };
    for (int i = 0; i <= NOUT; i++) fan[1 + i] = (vtx_t){ o[i % NOUT][0], o[i % NOUT][1], 0, 1, 0, 0, 0 };
    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLEFAN, NOUT, fan, sizeof(vtx_t));
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_COLORWRITEENABLE, 15);
}
/* on the screen, before the game's copy of the canvas */
static void draw_sharp(void) {
    if (!g_hr.on) return;
    g_hr.on = 0;
    g_self++;
    states_t keep; states_get(&keep);
    g_okx = g_hr.sx; g_oky = g_hr.sy;
    float a = g_alpha; g_alpha = g_hr.d;          /* (the map's fade, as in the canvas) */
    if (g_big.on) { g_map_alpha = g_alpha; g_marks_alpha = g_alpha; }
    g_grow = GROW;
    draw_map(g_hr.mr, g_hr.mv, &g_hr.m, &g_hr.p);
    if (g_vignette > 0.004f) vignette(&g_hr.p);
    if ((g_border >> 24) && g_border_w > 0) { flat_states(); border(&g_hr.p); }
    g_grow = 0;
    draw_marks(g_hr.f, g_hr.sx, g_hr.sy, &g_hr.p);
    draw_points(&g_hr.m, &g_hr.p); draw_track(&g_hr.m, &g_hr.p, 0); draw_target(&g_hr.m, &g_hr.p, 0);
    g_map_alpha = -1; g_marks_alpha = 1;
    g_okx = g_oky = 1; g_alpha = a;
    states_set(&keep); states_release(&keep);
    g_self--;
    g_hr.after = 1;
}
/* the big map's grid: the game's map squares (A to O across, 1 to 15 down: the map's image has a 1/32 margin, then
 * squares a 16th of it, as the game's "(G-7)" says; found against captures) as a band round the map, outside it,
 * split where each square's line meets the edge, each part with its letter or number, at any turn of the map */
static float g_text_k;   /* (below: the text's size) */
static float text_width(const char *s, int n);
static void draw_text(float x, float y, const char *s, float xmax, DWORD c, float k);
static void grect(float x0, float y0, float x1, float y1, DWORD c) { quad(x0 * g_okx, y0 * g_oky, x1 * g_okx, y1 * g_oky, 0, 0, 0, 0, c, c, c, c); }
/* (a four-cornered shape in one colour: p0, p1 along one side, p2, p3 along the other; screen units as the band's) */
static void gquad(const float p0[2], const float p1[2], const float p2[2], const float p3[2], DWORD c) {
    DWORD cc = col(c);
    vtx_t q[4] = { { p0[0] * g_okx, p0[1] * g_oky, 0, 1, cc, 0, 0 }, { p1[0] * g_okx, p1[1] * g_oky, 0, 1, cc, 0, 0 },
                   { p2[0] * g_okx, p2[1] * g_oky, 0, 1, cc, 0, 0 }, { p3[0] * g_okx, p3[1] * g_oky, 0, 1, cc, 0, 0 } };
    strip(q, 4);
}
static void gline(float x0, float y0, float x1, float y1, float w, DWORD c) {   /* (w wide, centred on the line) */
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-3f) return;
    float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    float a[2] = { x0 + nx, y0 + ny }, b[2] = { x1 + nx, y1 + ny }, c0[2] = { x0 - nx, y0 - ny }, d[2] = { x1 - nx, y1 - ny };
    gquad(a, b, c0, d, c);
}
/* the map's u, v at a point of ours (canvas texels) */
static void uv_at(const maff_t *m, const place_t *p, float X, float Y, float o[2]) {
    float dx = X - p->cx, dy = Y - p->cy;
    float px = p->pcx + (dx * p->c - dy * p->s) * p->k, py = p->pcy + (dx * p->s + dy * p->c) * p->k;
    o[0] = maff(m, 0, px, py); o[1] = maff(m, 1, px, py);
}
/* the squares band in its own terms (a along it, b out from the map) to ours, for edge e (top, bottom, left, right) */
static void band_pt(int e, float a, float b, float x0, float y0, float x1, float y1, float o[2]) {
    if (e == 0) { o[0] = a; o[1] = y0 - b; } else if (e == 1) { o[0] = a; o[1] = y1 + b; }
    else if (e == 2) { o[0] = x0 - b; o[1] = a; } else { o[0] = x1 + b; o[1] = a; }
}
/* a polygon (a, b) cut to where A a + B b + C >= 0; its new count */
static int band_clip(float p[8][2], int n, float A, float B, float C) {
    float q[8][2]; int m = 0;
    for (int i = 0; i < n && m < 7; i++) {
        const float *u = p[i], *v = p[(i + 1) % n];
        float fu = A * u[0] + B * u[1] + C, fv = A * v[0] + B * v[1] + C;
        if (fu >= 0) { q[m][0] = u[0]; q[m][1] = u[1]; m++; }
        if ((fu >= 0) != (fv >= 0) && m < 8) { float t = fu / (fu - fv); q[m][0] = u[0] + (v[0] - u[0]) * t; q[m][1] = u[1] + (v[1] - u[1]) * t; m++; }
    }
    memcpy(p, q, sizeof q);
    return m;
}
/* a convex polygon of the band's, filled in one colour */
static void band_fan(int e, float p[8][2], int n, float x0, float y0, float x1, float y1, DWORD c) {
    vtx_t v[8]; DWORD cc = col(c);
    for (int i = 0; i < n; i++) { float o[2]; band_pt(e, p[i][0], p[i][1], x0, y0, x1, y1, o); v[i] = (vtx_t){ o[0] * g_okx, o[1] * g_oky, 0, 1, cc, 0, 0 }; }
    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLEFAN, n - 2, v, sizeof(vtx_t));
}
/* a place on the grid of a map you lack, in squares, as the map's own u, v: its square k's lines are where the band puts
 * the map's ((1 + 2 k) / 32 + 0.5 / 512, below) */
static void grid_uv(float o[2]) { for (int i = 0; i < 2; i++) o[i] = o[i] / 16 + 16.5f / 512; }
static void draw_grid(const maff_t *m, const place_t *p) {
    if (!g_t[T_FONT]) return;
    float x0 = p->cx - p->hx, y0 = p->cy - p->hy, x1 = p->cx + p->hx, y1 = p->cy + p->hy;
    /* (the band, all round alike: as wide as two digits need beside the map, and at least the letters' height) */
    float tk = 0.85f * g_text_k, W = fmaxf(10 * tk + 3, text_width("15", 2) * tk + 4), Ws = W;
    /* its look: parchment (the map's own tan, dark brown letters and lines) or dark (the game's windows') */
    int parch = g_big.band_style == 1;
    DWORD base = parch ? 0xe8cdb98cu : 0xd0181c24u, alt = parch ? 0xe8b0966au : 0x40c0c8d8u, ink = 0xc0808080u,
          line = parch ? 0xff5a3c22u : 0xa0a0a8b8u;
    flat_states();
    grect(x0 - Ws, y0 - W, x1 + Ws, y0, base);
    grect(x0 - Ws, y1, x1 + Ws, y1 + W, base);
    grect(x0 - Ws, y0, x0, y1, base);
    grect(x1, y0, x1 + Ws, y1, base);
    float c0[2], cx1[2], cy1[2];                  /* (how the map's u, v change a texel across, a texel down) */
    uv_at(m, p, p->cx, p->cy, c0); uv_at(m, p, p->cx + 1, p->cy, cx1); uv_at(m, p, p->cx, p->cy + 1, cy1);
    int sq = g_hr.f == &g_efr && !g_gm_drawn && g_ef_map;     /* (the grid of a map you lack: its u, v in squares, made the map's) */
    if (sq) { grid_uv(c0); grid_uv(cx1); grid_uv(cy1); }
    struct { float pos, off; int has; } div[4][16]; int nd[4] = { 0 };
    /* each edge on its own (top, bottom, left, right): along it, the map's u and v change evenly, at any turn; it is
     * split at the lines of whichever changes more along it (north up: the columns above and below, the rows beside),
     * each part a slanted cell that carries the map's line on across the band, at its angle */
    for (int e = 0; e < 4; e++) {
        int across = e < 2;                       /* (top and bottom run across) */
        float ex0 = e == 3 ? x1 : x0, ey0 = e == 1 ? y1 : y0, ex1 = e == 2 ? x0 : x1, ey1 = e == 0 ? y0 : y1;
        float uv0[2], uv1[2]; uv_at(m, p, ex0, ey0, uv0); uv_at(m, p, ex1, ey1, uv1);
        if (sq) { grid_uv(uv0); grid_uv(uv1); }
        int axis = fabsf(uv1[0] - uv0[0]) >= fabsf(uv1[1] - uv0[1]) ? 0 : 1;   /* (0: the columns, A-O; 1: the rows, 1-15) */
        float a0 = across ? ex0 : ey0, a1 = across ? ex1 : ey1, t0 = uv0[axis], t1 = uv1[axis];
        if (fabsf(t1 - t0) < 1e-6f) continue;
        /* (the map's lines of this axis on the screen: across the change of u (or v), d; outward from the map, n; a
         * line's run along the edge for the band's width, off) */
        float gx = cx1[axis] - c0[axis], gy = cy1[axis] - c0[axis], dx = -gy, dy = gx;
        float nx = e == 2 ? -1 : e == 3 ? 1 : 0, ny = e == 0 ? -1 : e == 1 ? 1 : 0, ex = across ? 1 : 0, ey = across ? 0 : 1;
        float dn = dx * nx + dy * ny, de = dx * ex + dy * ey;
        if (dn < 0) { dn = -dn; de = -de; }
        float Wb = across ? W : Ws;              /* (this band's width) */
        float off = dn > 1e-6f ? Wb * de / dn : 0;
        if (off > 2 * Wb) off = 2 * Wb; else if (off < -2 * Wb) off = -2 * Wb;
        float b0 = e == 0 ? y0 - W : e == 1 ? y1 : e == 2 ? x0 - Ws : x1;   /* (the band's outer and inner sides) */
        float lo = fminf(a0, a1), hi = fmaxf(a0, a1);
        for (int j = 0; j < 15; j++) {
            /* (the map's grid lines run down the middle of a texel of the game's own 512-texel maps: half of one past
             * the squares' edges. A larger map pack (Remapster's 2048) keeps that grid, enlarged: still half a 512th,
             * not half of its own texel, which put the band's lines 1.5 of its texels short of the map's) */
            float ua = (1 + 2 * j) / 32.0f + 0.5f / 512, ub = ua + 1 / 16.0f;
            float s0 = a0 + (ua - t0) / (t1 - t0) * (a1 - a0), s1 = a0 + (ub - t0) / (t1 - t0) * (a1 - a0);
            if (s0 > s1) { float t = s0; s0 = s1; s1 = t; }
            /* (in the band's own terms: along it, a; out from the map, b (0 to Wb). Its ends are mitred: the corner
             * squares split on their diagonals, half to each band, so the band reaches lo - b to hi + b) */
            float poly[8][2] = { { s0, 0 }, { s1, 0 }, { s1 + off, Wb }, { s0 + off, Wb } }; int n = 4;
            n = band_clip(poly, n, 1, 1, -lo);   /* (a + b >= lo) */
            n = band_clip(poly, n, -1, 1, hi);   /* (a - b <= hi) */
            if (n < 3) continue;
            if (j & 1) { flat_states(); band_fan(e, poly, n, x0, y0, x1, y1, alt); }   /* (every other square a little different: a ruler) */
            if (nd[e] < 16) { div[e][nd[e]].pos = s0; div[e][nd[e]].off = off; div[e][nd[e]++].has = 1; }
            char t[4]; if (axis) snprintf(t, sizeof t, "%d", j + 1); else snprintf(t, sizeof t, "%c", 'A' + j);
            /* (its name in the band's middle, across and along: where the cell is at half the band's width) */
            float m0 = fmaxf(s0 + off / 2, lo - Wb / 2), m1 = fminf(s1 + off / 2, hi + Wb / 2), mid = (m0 + m1) / 2;
            float tw = text_width(t, (int)strlen(t)) * tk;
            if (m1 - m0 < tw + 2) continue;      /* (too little of it shows for its name) */
            /* (the letters in the middle of the band, across and along: their glyphs 10 units tall) */
            if (across) draw_text((mid - tw / 2) * g_okx, (b0 + (W - 10 * tk) / 2) * g_oky, t, 1e9f, ink, tk * g_okx);
            else draw_text((b0 + Ws / 2 - tw / 2) * g_okx, (mid - 5 * tk) * g_oky, t, 1e9f, ink, tk * g_okx);
        }
    }
    if (g_big.band_border) {                      /* (a border: round the band, along the map's edge, at each division, on the mitres) */
        flat_states();
        float lw = 0.75f;
        gline(x0 - Ws, y0 - W, x1 + Ws, y0 - W, lw, line); gline(x0 - Ws, y1 + W, x1 + Ws, y1 + W, lw, line);
        gline(x0 - Ws, y0 - W, x0 - Ws, y1 + W, lw, line); gline(x1 + Ws, y0 - W, x1 + Ws, y1 + W, lw, line);
        gline(x0, y0, x1, y0, lw, line); gline(x0, y1, x1, y1, lw, line); gline(x0, y0, x0, y1, lw, line); gline(x1, y0, x1, y1, lw, line);
        gline(x0, y0, x0 - Ws, y0 - W, lw, line); gline(x1, y0, x1 + Ws, y0 - W, lw, line);
        gline(x0, y1, x0 - Ws, y1 + W, lw, line); gline(x1, y1, x1 + Ws, y1 + W, lw, line);
        for (int e = 0; e < 4; e++) for (int i = 0; i < nd[e]; i++) {
            /* (a division, clipped as the cells are: to its band, mitred at the corners) */
            float lo = e < 2 ? x0 : y0, hi = e < 2 ? x1 : y1, Wb = e < 2 ? W : Ws;
            float l[8][2] = { { div[e][i].pos, 0 }, { div[e][i].pos + div[e][i].off, Wb } };
            float ta = 0, tb = 1, da = l[1][0] - l[0][0], db = Wb;
            /* (a + b >= lo and a - b <= hi along the line a = pos + da t, b = db t) */
            float f0 = l[0][0] - lo, fd = da + db;
            if (fabsf(fd) > 1e-6f) { float tt = -f0 / fd; if (fd > 0) ta = fmaxf(ta, tt); else tb = fminf(tb, tt); } else if (f0 < 0) continue;
            float g0 = hi - l[0][0], gd = db - da;
            if (fabsf(gd) > 1e-6f) { float tt = -g0 / gd; if (gd > 0) ta = fmaxf(ta, tt); else tb = fminf(tb, tt); } else if (g0 < 0) continue;
            if (tb - ta < 1e-3f) continue;
            float pa[2], pb[2];
            band_pt(e, l[0][0] + da * ta, db * ta, x0, y0, x1, y1, pa); band_pt(e, l[0][0] + da * tb, db * tb, x0, y0, x1, y1, pb);
            gline(pa[0], pa[1], pb[0], pb[1], lw, line);
        }
    }
}
/* on the screen, after the game's copy of the canvas: the tracking arrow astride the map's edge */
static void draw_after(void) {
    if (!g_hr.after) return;
    g_hr.after = 0;
    g_self++;
    states_t keep; states_get(&keep);
    g_okx = g_hr.sx; g_oky = g_hr.sy;
    float a = g_alpha; g_alpha = g_hr.d;
    draw_track(&g_hr.m, &g_hr.p, 1); draw_target(&g_hr.m, &g_hr.p, 1);
    if (g_big.on && g_big.size > 1 && g_hr.mr) {   /* (the big map: over everything, the same map at its own size and zoom) */
        place_t b = g_hr.p;
        float h = g_big.size / 2;
        b.cx = g_big.x + h; b.cy = g_big.y + h; b.hx = b.hy = h; b.rr = fminf(g_big.radius, h);
        b.k = g_hr.psize / g_big.size * zoom_k(g_zb, g_hr.span, g_big.kz);
        { float tt = atan2f(g_hr.m.g[0][2], g_hr.m.g[0][1]); trace_line(&g_hr.m, &g_hr.p, g_hr.psize, g_hr.span, b.k, tt); }
        /* (north up, however the small map turns: the turn that puts the map's u across, from how the plugin draws it) */
        float t = atan2f(g_hr.m.g[0][2], g_hr.m.g[0][1]);
        if (g_big.turn) t += g_cam_test_on ? g_cam_test : atan2f(g_fwd[0], g_fwd[1]);   /* (with the camera: its facing up, as the small map's camera turn) */
        b.c = cosf(t); b.s = sinf(t);
        g_alpha = g_big.alpha; g_map_alpha = g_big.alpha; g_marks_alpha = g_big.alpha;
        draw_map(g_hr.mr, g_hr.mv, &g_hr.m, &b);
        if (g_big.vignette > 0.004f) {           /* (its own vignette, in its own cache) */
            float kv = g_vignette; g_vignette = g_big.vignette; g_vslot = 1;
            vignette(&b);
            g_vignette = kv; g_vslot = 0;
        }
        float kd = g_dot_k, ko = g_dot_ol, ka = g_arrow_k, kp = g_pts_k;   /* (its own dots', arrow's and points' sizes) */
        g_dot_k = g_big.dot_k; g_dot_ol = g_big.dot_ol; g_arrow_k = g_big.arrow_k; g_pts_k = g_big.pts_k;
        draw_marks(g_hr.f, g_hr.sx, g_hr.sy, &b);
        draw_points(&g_hr.m, &b);
        g_dot_k = kd; g_dot_ol = ko; g_arrow_k = ka; g_pts_k = kp;
        draw_track(&g_hr.m, &b, 0); draw_track(&g_hr.m, &b, 1); draw_target(&g_hr.m, &b, 0); draw_target(&g_hr.m, &b, 1);
        if ((g_big.grid & 1) && (g_hr.f != &g_efr || g_gm_drawn || ((g_big.grid & 2) && g_ef_map))) draw_grid(&g_hr.m, &b);   /* (the grid alone: no squares to name; the game's map: its own, its texture its picture) */
        g_map_alpha = -1; g_marks_alpha = 1;
    }
    g_okx = g_oky = 1; g_alpha = a;
    states_set(&keep); states_release(&keep);
    g_self--;
}
