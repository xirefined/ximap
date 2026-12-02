/* ximap: the map, drawn again in the window (a piece of ximap.c, included by it in order: one unit) */
/* --- the map, drawn again here -----------------------------------------------------------------------------------
 * The plugin's map draw is a quad of two textures: the map (uv0) and the mask (uv1, 0..1 over the mask). From it the
 * part of the map the plugin shows is known as a mapping from the screen to the map texture, whatever the plugin
 * turned or scaled; ximap draws that map again, in its own place and size, cropped to its own shape (a
 * square, its corners rounded as chosen, up to a circle) that never turns: turning the map turns it behind the crop. */
static float g_lx, g_ly, g_lsize, g_lheight;   /* where the map goes, canvas texels (size 0: where the plugin has it); its height (0: square) */
static float g_radius, g_border_w, g_vignette;
static int g_turn;                           /* the map turned to the camera's facing */
static float g_fwd[2] = { 0, 1 };           /* the camera's facing on the ground: x, z of the view's third column */
static int g_view_seen;                      /* this frame's camera view has been read */
static DWORD g_border;                       /* ARGB; alpha 0: no border */

typedef struct { float x, y, z, rhw; DWORD c; float u0, v0, u1, v1; } mvtx_t;   /* the plugin's map vertices */
typedef struct { float px, py, g[4][3]; } maff_t;   /* u0, v0, u1, v1 = base + gx * (x - px) + gy * (y - py) */
static int map_affine(const uint8_t *v, UINT stride, float sx, float sy, maff_t *m) {
    const mvtx_t *a = (const mvtx_t *)v, *b = (const mvtx_t *)(v + stride), *c = (const mvtx_t *)(v + 2 * stride);
    float e1x = (b->x - a->x) / sx, e1y = (b->y - a->y) / sy, e2x = (c->x - a->x) / sx, e2y = (c->y - a->y) / sy;
    float det = e1x * e2y - e1y * e2x;
    if (fabsf(det) < 1e-6f) return 0;
    const float o0[4] = { a->u0, a->v0, a->u1, a->v1 }, o1[4] = { b->u0, b->v0, b->u1, b->v1 }, o2[4] = { c->u0, c->v0, c->u1, c->v1 };
    m->px = a->x / sx; m->py = a->y / sy;
    for (int k = 0; k < 4; k++) {
        float d1 = o1[k] - o0[k], d2 = o2[k] - o0[k];
        m->g[k][0] = o0[k]; m->g[k][1] = (d1 * e2y - d2 * e1y) / det; m->g[k][2] = (e1x * d2 - e2x * d1) / det;
    }
    return 1;
}
static float maff(const maff_t *m, int k, float x, float y) { return m->g[k][0] + m->g[k][1] * (x - m->px) + m->g[k][2] * (y - m->py); }
/* the plugin's mask: its middle and its size, in canvas texels */
static int mask_place(const maff_t *m, float *cx, float *cy, float *size) {
    float a = m->g[2][1], b = m->g[2][2], c = m->g[3][1], d = m->g[3][2], det = a * d - b * c;
    if (fabsf(det) < 1e-9f) return 0;
    float du = 0.5f - m->g[2][0], dv = 0.5f - m->g[3][0];
    *cx = m->px + (d * du - b * dv) / det; *cy = m->py + (-c * du + a * dv) / det;
    *size = hypotf(d / det, -c / det);              /* how far one whole mask width is on screen */
    return 1;
}

/* the crop's outline, inset by d (negative: outside), as points around it: a square of half size h with corners of
 * radius rr (rr = h: a circle) */
#define KC 12
#define NOUT (4 * (KC + 1))
static void outline(float cx, float cy, float hx, float hy, float rr, float d, float o[NOUT][2]) {
    static const float SX[4] = { 1, -1, -1, 1 }, SY[4] = { 1, 1, -1, -1 };
    float rad = fmaxf(rr - d, 0), offx = hx - d - rad, offy = hy - d - rad;
    int n = 0;
    for (int c = 0; c < 4; c++) for (int k = 0; k <= KC; k++) {
        float a = (c * 90 + k * 90.0f / KC) * 0.01745329f;
        o[n][0] = cx + SX[c] * offx + rad * cosf(a); o[n][1] = cy + SY[c] * offy + rad * sinf(a); n++;
    }
}
/* how far a point is outside the crop (negative inside) */
static float crop_dist(float x, float y, float cx, float cy, float hx, float hy, float rr) {
    float qx = fabsf(x - cx) - (hx - rr), qy = fabsf(y - cy) - (hy - rr);
    return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - rr;
}

/* where positions go: 1 in the canvas; on the screen (the sharp map, below), screen pixels per canvas texel */
static float g_okx = 1, g_oky = 1;
typedef struct { float cx, cy, hx, hy, rr; float pcx, pcy, k, c, s, mf; } place_t;   /* ours (half its width, height); the plugin's middle; plugin per ours;
                                                                                * the turn (cos, sin: clockwise on screen) */
static void map_vertex(mvtx_t *o, float x, float y, const maff_t *m, const place_t *p, DWORD c) {
    float dx = x - p->cx, dy = y - p->cy;                       /* the same spot on the plugin's map (turned) */
    float px = p->pcx + (dx * p->c - dy * p->s) * p->k, py = p->pcy + (dx * p->s + dy * p->c) * p->k;
    *o = (mvtx_t){ x * g_okx, y * g_oky, 0, 1, c, maff(m, 0, px, py), maff(m, 1, px, py), 0.5f, 0.5f };   /* (the mask's white middle) */
}
static DWORD with_alpha(DWORD c, float a) { DWORD x = (DWORD)((c >> 24) * a + 0.5f); return (x > 255 ? 255 : x) << 24 | (c & 0xffffff); }
static float g_map_alpha = -1, g_marks_alpha = 1;   /* (the big map's opacity over the plugin's: -1, 1 as the plugin's) */
/* the sharp map's map and border reach this much further out, solid, than the canvas's (texels): the canvas is cleared
 * as far, so that its window background never stays over their edge (see clear_alpha's call) */
#define GROW 0.5f
static float g_grow;
static void draw_map(const rec_t *r, const uint8_t *v, const maff_t *m, const place_t *p) {
    DWORD c = ((const mvtx_t *)v)->c;
    if (g_map_alpha >= 0) c = (c & 0xffffff) | (DWORD)(g_map_alpha * 255 + 0.5f) << 24;
    float o[NOUT][2], e[NOUT][2];
    outline(p->cx, p->cy, p->hx, p->hy, p->rr, -g_grow, o);
    outline(p->cx, p->cy, p->hx, p->hy, p->rr, -g_grow - 0.75f, e);    /* (a soft edge, three quarters of a texel) */
    states_set(&r->st);
    mvtx_t fan[NOUT + 2], ring[2 * NOUT + 2];
    map_vertex(&fan[0], p->cx, p->cy, m, p, c);
    for (int i = 0; i <= NOUT; i++) map_vertex(&fan[1 + i], o[i % NOUT][0], o[i % NOUT][1], m, p, c);
    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLEFAN, NOUT, fan, sizeof(mvtx_t));
    for (int i = 0; i <= NOUT; i++) {
        map_vertex(&ring[2 * i], o[i % NOUT][0], o[i % NOUT][1], m, p, c);
        map_vertex(&ring[2 * i + 1], e[i % NOUT][0], e[i % NOUT][1], m, p, with_alpha(c, 0));
    }
    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLESTRIP, 2 * NOUT, ring, sizeof(mvtx_t));
}
/* plain colour between two insets of the crop's outline (alpha from a at d0 to b at d1) */
static void flat_states(void) {
    ui_states(0);
    IDirect3DDevice8 *d = g_dev;
    IDirect3DDevice8_SetTexture(d, 0, NULL);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
}
static void band(const place_t *p, float d0, float d1, DWORD c0, DWORD c1) {
    float a[NOUT][2], b[NOUT][2];
    outline(p->cx, p->cy, p->hx, p->hy, p->rr, d0, a); outline(p->cx, p->cy, p->hx, p->hy, p->rr, d1, b);
    vtx_t s[2 * NOUT + 2];
    for (int i = 0; i <= NOUT; i++) {
        s[2 * i] = (vtx_t){ a[i % NOUT][0] * g_okx, a[i % NOUT][1] * g_oky, 0, 1, col(c0), 0, 0 };
        s[2 * i + 1] = (vtx_t){ b[i % NOUT][0] * g_okx, b[i % NOUT][1] * g_oky, 0, 1, col(c1), 0, 0 };
    }
    strip(s, 2 * NOUT + 2);
}
/* With xihdui's larger canvas, as fine as the screen, the border is the canvas's outside and the sharp copy's inside
 * (clear_alpha's call), so the two must line up to the pixel. Where that canvas lands on the screen, against its texels
 * times the scale k: Direct3D 8's pixels are centred on whole numbers, so the game's copy (from 0 to the screen's width)
 * puts it half a texel right and down, and xihdui moves it back half a pixel. The sharp copy is drawn as far over: it
 * was not, and the border was thin at the left and top and thick at the right and bottom. (With the game's own canvas,
 * its texels larger than pixels, the sharp copy's border is drawn whole, a little further out, as it was.) */
static int fine(float k) { return k > 1 && g_hs_ok && g_hsc.live; }
static float over(float k) { return k > 1 ? 0.5f * k - 0.5f : 0; }   /* (the game's own canvas too: its copy puts it as far over) */
/* the map's edges on whole screen pixels (their edges are on the halves), so its border is as thick on every side */
static void snap1(float *c, float *h, float k) {
    if (!fine(k)) return;
    float d = over(k), a = (floorf((*c - *h) * k + d + 1) - 0.5f - d) / k, b = (floorf((*c + *h) * k + d + 1) - 0.5f - d) / k;
    *c = (a + b) / 2; *h = (b - a) / 2;
}
static void snap(place_t *p, float kx, float ky) { snap1(&p->cx, &p->hx, kx); snap1(&p->cy, &p->hy, ky); p->rr = fminf(p->rr, fminf(p->hx, p->hy)); }
static place_t on_screen(place_t p, float kx, float ky) { if (kx > 0 && ky > 0) { p.cx += over(kx) / kx; p.cy += over(ky) / ky; } return p; }
/* the vignette: darker toward the crop's edge, over a third of the way in (and the map's soft edge, three quarters of
 * a texel outside it, as dark as the edge). Its shades follow the crop rounded at least as much as they reach in, so they
 * turn its corners round, darkest in the corner itself (following its sharp corners, they creased along the diagonal).
 * A texture of its darkness over the crop's square, made again when the map's size, its corners or the strength
 * change, drawn smoothly (bands of geometry show steps and facets at the screen's resolution). Made again only for a
 * change of a quarter texel or more (snap1 moves the size by less with the window's place), and at most every 4 frames
 * (a 512 by 512 texture, two crop_dist a texel, on the game's thread: dragging the size, or the window sliding into
 * the compass's place, made it every frame); meanwhile the last one is drawn stretched over the square. */
#define VT 512
static IDirect3DTexture8 *g_vtexs[2]; static float g_vkeys[2][4]; static int g_vslot;   /* (a cache each: the small map's, the big map's) */
static unsigned g_vat[2];                    /* (the frame each was made at) */
#define g_vtex g_vtexs[g_vslot]
#define g_vkey g_vkeys[g_vslot]
static float vq(float v) { return roundf(v * 4) / 4; }   /* (a quarter texel) */
static void vignette(const place_t *p) {
    const float m = 1;                           /* (the square reaches a texel past the crop, for its soft edge) */
    float w = fminf(p->hx, p->hy) * 0.35f, Hx = p->hx + m, Hy = p->hy + m;
    int differs = g_vkey[0] != vq(p->hx) || g_vkey[3] != vq(p->hy) || g_vkey[1] != vq(p->rr) || g_vkey[2] != roundf(g_vignette * 255);
    if (!g_vtex || (differs && g_presents - g_vat[g_vslot] >= 4)) {
        if (!g_vtex && FAILED(IDirect3DDevice8_CreateTexture(g_dev, VT, VT, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_vtex))) { g_vtex = NULL; return; }
        D3DLOCKED_RECT lr;
        if (FAILED(IDirect3DTexture8_LockRect(g_vtex, 0, &lr, NULL, 0))) return;
        for (int y = 0; y < VT; y++) for (int x = 0; x < VT; x++) {
            float dx = ((x + 0.5f) / VT * 2 - 1) * Hx, dy = ((y + 0.5f) / VT * 2 - 1) * Hy;
            float in = -crop_dist(dx, dy, 0, 0, p->hx, p->hy, p->rr);          /* (how far inside the crop) */
            float ins = -crop_dist(dx, dy, 0, 0, p->hx, p->hy, fmaxf(p->rr, w));   /* (... rounded: the shades) */
            /* (all of the map's soft edge as dark as its edge, a quarter texel's fade past it: fading with it, the map
             * half there showed half darkened, a light line round it) */
            float t = fminf(fmaxf(ins / w, 0), 1), cov = fminf(fmaxf((in + 1) * 4, 0), 1);
            float a = g_vignette * (1 - t) * (1 - t) * cov;
            ((uint32_t *)((uint8_t *)lr.pBits + y * lr.Pitch))[x] = (uint32_t)(a * 255 + 0.5f) << 24;
        }
        IDirect3DTexture8_UnlockRect(g_vtex, 0);
        g_vkey[0] = vq(p->hx); g_vkey[3] = vq(p->hy); g_vkey[1] = vq(p->rr); g_vkey[2] = roundf(g_vignette * 255); g_vat[g_vslot] = g_presents;
    }
    IDirect3DDevice8 *d = g_dev;
    ui_states(0);
    IDirect3DDevice8_SetTexture(d, 0, (IDirect3DBaseTexture8 *)g_vtex);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    DWORD c = col(0xff000000u);                  /* (the window's fade) */
    float x0 = (p->cx - Hx) * g_okx, y0 = (p->cy - Hy) * g_oky, x1 = (p->cx + Hx) * g_okx, y1 = (p->cy + Hy) * g_oky;
    /* (two triangles, not a strip of four: xihdui reshapes some of the game's quads in its canvas, and took this one's
     * top 12 texels higher, a dark band above the map with the window see-through (0.31.0.1)) */
    vtx_t q[6] = { { x0, y0, 0, 1, c, 0, 0 }, { x1, y0, 0, 1, c, 1, 0 }, { x0, y1, 0, 1, c, 0, 1 },
                   { x1, y0, 0, 1, c, 1, 0 }, { x1, y1, 0, 1, c, 1, 1 }, { x0, y1, 0, 1, c, 0, 1 } };
    IDirect3DDevice8_DrawPrimitiveUP(d, D3DPT_TRIANGLELIST, 2, q, sizeof(vtx_t));
}
static float border_w(void) {
    float k = g_cw ? g_bbw / (float)g_cw : 1;
    return fine(k) ? fmaxf(roundf(g_border_w * k), 1) / k : g_border_w + g_grow;
}
static void border(const place_t *p) {
    /* (from the map's edge out, in the canvas and on the screen alike: where one takes over from the other, in its
     * middle, does not show; its width whole screen pixels, as the map's edges are (snap)) */
    float w = border_w();
    band(p, fine(g_cw ? g_bbw / (float)g_cw : 1) ? 0 : 0.25f, -w, g_border, g_border);
    band(p, -w, -w - 0.75f, g_border, g_border & 0xffffff);
}

/* the dots and the arrow: moved with the map (the plugin's middle to ours, the plugin's scale to ours), each keeping
 * its size; one whose middle is outside the crop is not drawn, nor the plugin's frame (ours is drawn instead) */
/* (the plugin's marks are quads, nearly all with the same states: those in a row with the same states and layout are
 * drawn at once, as a triangle list, and the states set only when they change) */
static uint8_t g_mk_list[6 * 40 * 256]; static UINT g_mk_n, g_mk_stride;
static void marks_flush(void) {
    if (g_mk_n) IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLELIST, g_mk_n / 3, g_mk_list, g_mk_stride);
    g_mk_n = 0;
}
/* the marks' look: the dots' size and the arrow's (1: the plugin's), and a dark outline round each dot (canvas texels,
 * 0 none): the dot drawn larger in black first, its own shape, under all the dots */
static float g_dot_k = 1, g_arrow_k = 1, g_dot_ol = 0;
/* the dots as the game's map screen draws them (on): its orbs, red for monsters, green for NPCs, blue for players
 * (markred, markgree, markblue, from its files: xihdui's HD ones where xihdui is loaded). Which a dot is, by its colour:
 * the plugin's colour for each (RGB) */
static int g_orbs; static DWORD g_kind_rgb[4] = { 0, 0, 0, 0xb4f0f0 };  /* (and [3]: the trusts', ximap's own kind) */
/* the party (its members and the alliance's, trusts and players; the plugin draws them as NPCs or players; called
 * trusts here, the kind having begun as theirs): shown or not, their colour and its alpha, and where each is (map
 * points, as the tracked target's); a plugin's dot where one stands is theirs */
#define NPARTY 17
static int g_trust_on = 1, g_trust_n; static float g_trust_a = 1, g_trust_uv[2 * NPARTY];
static maff_t g_tm; static int g_tm_ok;      /* (this draw's map: its map points to the plugin's screen) */
EXPORT void xm_trusts(int on, DWORD rgb, float alpha, int n, const float *uv) {
    g_trust_on = on; g_kind_rgb[3] = rgb & 0xffffff; g_trust_a = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    g_trust_n = n < 0 ? 0 : n > NPARTY ? NPARTY : n;
    for (int i = 0; i < 2 * g_trust_n; i++) g_trust_uv[i] = uv[i];
}
/* a trust within w (the dot's width) of the plugin's screen point x, y (canvas texels) */
static int trust_at(float x, float y, float w) {
    if (!g_tm_ok || !g_trust_n) return 0;
    float a = g_tm.g[0][1], b = g_tm.g[0][2], c = g_tm.g[1][1], d = g_tm.g[1][2], det = a * d - b * c;
    if (fabsf(det) < 1e-12f) return 0;
    for (int i = 0; i < g_trust_n; i++) {
        float du = g_trust_uv[2 * i] - g_tm.g[0][0], dv = g_trust_uv[2 * i + 1] - g_tm.g[1][0];
        float px = g_tm.px + (d * du - b * dv) / det, py = g_tm.py + (-c * du + a * dv) / det;
        if (hypotf(px - x, py - y) <= 0.75f * w + 0.5f) return 1;
    }
    return 0;
}
/* my arrow as the game's map screen draws it (on): its red orb (the marker sheet's), and on its edge the tracking
 * arrow (btwait, one frame) tinted red, pointing as I face (measured from a capture of the map screen: the orb 12
 * units across (its 16-texel cell at 3/4), 66808080; the arrow 10 by 11 (its 20x23 cell at about half), 66803141, its
 * middle 10.5 units out along my facing) */
static int g_game_arrow;
EXPORT void xm_player_arrow(int game) { g_game_arrow = game; }
static void put_quad(IDirect3DBaseTexture8 *t, const float xy[4][2], float u0, float v0, float u1, float v1, DWORD c) {
    vtx_t q[4] = { { xy[0][0], xy[0][1], 0, 1, c, u0, v0 }, { xy[1][0], xy[1][1], 0, 1, c, u1, v0 },
                   { xy[2][0], xy[2][1], 0, 1, c, u0, v1 }, { xy[3][0], xy[3][1], 0, 1, c, u1, v1 } };
    IDirect3DDevice8_SetTexture(g_dev, 0, t);
    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(vtx_t));
}
static void ui_states(int add);
static IDirect3DBaseTexture8 *ballx(void); static float ball_margin(void);   /* (my ball's own picture: below) */
/* how far into a sheet's cell to sample (in texture units) so that its neighbours never show: half a texel of the mip
 * level the GPU reads it from. Drawn smaller than its texels (xihdui's HD sheets are 8 times the game's, drawn a few
 * times smaller still), it reads a smaller level, where the next cell's edge is blurred in a few texels further, and
 * half a texel of the top level is not enough (it showed as a thin line beside the marker on the big map). cell: the
 * cell's width as a part of the sheet; px: drawn that many pixels wide */
static float cell_inset(IDirect3DBaseTexture8 *t, float cell, float px) {
    D3DSURFACE_DESC d; float w = 64;
    if (t && IDirect3DBaseTexture8_GetType(t) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &d)) && d.Width) w = (float)d.Width;
    float per = px > 0.5f ? cell * w / px : 1;          /* (texels to a pixel: the levels read are either side of log2 of
                                                           it, blended: the coarser one's texel, the power of 2 above) */
    float lv = 1; while (lv < per && lv < 64) lv *= 2;
    return 0.5f * lv / w;
}
/* at (X, Y) on the screen (pixels), facing (dx, dy) (a unit vector, the screen's), a: its opacity; len: the plugin's
 * arrow's length there (pixels), which the whole marker (the orb's back to the arrow's tip: 22 units) is as long as */
static void draw_player(float X, float Y, float dx, float dy, float a, float len) {
    float k = len / 22, S = 12 * k / 2, w = 10 * k / 2, h = 11 * k / 2, rx = dy, ry = -dx;
    /* (at full opacity, solid: 80, doubled by the game's states; the map screen draws it at 66, a little see-through,
     * and on our maps the dots showed through it) */
    DWORD ca = (DWORD)(a * 0x80 + 0.5f) << 24;
    ui_states(0);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    float o[4][2] = { { X - S, Y - S }, { X + S, Y - S }, { X - S, Y + S }, { X + S, Y + S } };
    /* (each cell inset half a texel of the level drawn: the next cell's edge showed as a line beside it; no more, or the
     * ball's edge is cut; and not wrapped: the arrow's bottom is the sheet's, at 1.0) */
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    /* (the arrow points down in its sheet: down is my facing. Its middle 10.5 out, as the map screen's (measured, 0.19.4):
     * a small gap between the ball and its base, as the game's; 0.25.1 tucked it under the ball (9), and the gap was
     * gone) */
    float cx = X + dx * 10.5f * k, cy = Y + dy * 10.5f * k;
    float q[4][2] = { { cx - rx * w - dx * h, cy - ry * w - dy * h }, { cx + rx * w - dx * h, cy + ry * w - dy * h },
                      { cx - rx * w + dx * h, cy - ry * w + dy * h }, { cx + rx * w + dx * h, cy + ry * w + dy * h } };
    IDirect3DBaseTexture8 *at = tex_point();   /* (xihdui's own picture of my point, if it has one: textures.c) */
    float ia = cell_inset(at, 20 / 64.0f, 2 * w);
    put_quad(at, q, 1 / 64.0f + ia, 41 / 64.0f + ia, 21 / 64.0f - ia, 1.0f - ia, ca | 0x803141);
    /* (the ball after the arrow: from its own picture, its margin drawn round it (see ballx); else from the sheet) */
    IDirect3DBaseTexture8 *bt = ballx();
    if (bt) {
        float B = S * ball_margin();
        float ob[4][2] = { { X - B, Y - B }, { X + B, Y - B }, { X - B, Y + B }, { X + B, Y + B } };
        put_quad(bt, ob, 0, 0, 1, 1, ca | 0x808080);   /* (ui_states: smooth, its levels used) */
    } else {
        IDirect3DBaseTexture8 *mt = tex_hd(T_MARKER);
        float in = cell_inset(mt, 16 / 64.0f, 2 * S);
        put_quad(mt, o, 32 / 64.0f + in, 16 / 64.0f + in, 48 / 64.0f - in, 32 / 64.0f - in, ca | 0x808080);
    }
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
}
