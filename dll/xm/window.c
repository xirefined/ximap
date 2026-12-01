/* ximap: the game's animations, drawing the window, and its recipe for each window type (a piece of ximap.c, included by it in order: one unit) */
/* --- the game's animations: its menu cursor and the compass's tracking arrow ---------------------------------------
 * Six frames each, on their sheets. When the game draws one, the frame it draws (its rectangle on the sheet) is the
 * one ours shows; the frames' order and how long each is shown are learned from it, so ours go on the same way while
 * the game draws none (until then: the frame seen in a capture). */
typedef struct { float r[6][4]; int n, cur; DWORD changed, seen; float dur; unsigned drawn, two; } anim_t;
static anim_t g_anim[2];
static const float ANIM_FIRST[2][4] = { { 0, 22, 32, 42 }, { 22, 9, 42, 32 } };   /* (texels) */
static void anim_note(int a, const vtx_t *q) {
    anim_t *m = &g_anim[a];
    float r[4] = { roundf(fminf(q[0].u, q[3].u) * 64), roundf(fminf(q[0].v, q[3].v) * 64), roundf(fmaxf(q[0].u, q[3].u) * 64), roundf(fmaxf(q[0].v, q[3].v) * 64) };
    if (r[0] < 0 || r[1] < 0 || r[2] > 64 || r[3] > 64 || r[2] - r[0] < 8 || r[2] - r[0] > 40 || r[3] - r[1] < 8 || r[3] - r[1] > 40) return;   /* (a frame of the sheet) */
    DWORD now = GetTickCount();
    m->seen = now;
    if (m->n > 0 && !memcmp(r, m->r[m->cur], sizeof r)) { m->drawn = g_presents; return; }
    if (m->drawn == g_presents && m->n > 0) m->two = g_presents;   /* (another frame in the same frame: two shown) */
    m->drawn = g_presents;
    int k = -1;
    for (int i = 0; i < m->n && k < 0; i++) if (!memcmp(r, m->r[i], sizeof r)) k = i;
    if (k < 0) { if (m->n >= 6) return; k = m->n++; memcpy(m->r[k], r, sizeof r); }   /* (in the order the game shows them) */
    /* (the frame's time learned only from a step to the next frame, the six known, while one is shown: two of the
     * game's cursors shown at once, each at its own frame, change it far more often than either steps) */
    float dt = (float)(now - m->changed);
    if (m->changed && dt >= 30 && dt < 1000 && m->n == 6 && k == (m->cur + 1) % 6 && g_presents - m->two > 2)
        m->dur = m->dur > 0 ? m->dur * 0.8f + dt * 0.2f : dt;
    m->cur = k; m->changed = now;
}
/* (for /xm status) animation a (0 the menu cursor, 1 the tracking arrow), as learned: out[0] frames seen (0..6), [1] a
 * frame's time (ms; 0 not learned yet), [2..25] the frames' rectangles in the order the game shows them (texels on its
 * 64x64 sheet: x0, y0, x1, y1). Returns how many it has (26) */
EXPORT int xm_anim_read(int a, double *out, int n) {
    double o[26] = { 0 };
    if (a < 0 || a > 1) return 0;
    const anim_t *m = &g_anim[a];
    o[0] = m->n; o[1] = m->dur;
    for (int i = 0; i < m->n; i++) for (int j = 0; j < 4; j++) o[2 + i * 4 + j] = m->r[i][j];
    for (int i = 0; i < n && i < 26; i++) out[i] = o[i];
    return 26;
}
/* the frame to show now (texels on the sheet) */
static void anim_rect(int a, float r[4]) {
    const anim_t *m = &g_anim[a];
    if (m->n == 0) { memcpy(r, ANIM_FIRST[a], 4 * sizeof(float)); return; }
    int k = m->cur;
    DWORD now = GetTickCount();
    if (now - m->seen > 50 && m->n == 6 && m->dur > 0) k = (m->cur + (int)((now - m->changed) / m->dur)) % 6;   /* (the game draws none: it draws its own every frame while shown) */
    memcpy(r, m->r[k], 4 * sizeof(float));
}

/* --- drawing the window, as the game draws its windows ---------------------------------------------------------- */
#define FVF_UI (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
static DWORD col(DWORD c) {                  /* the window's fade on a vertex colour */
    DWORD a = (DWORD)((c >> 24) * g_alpha + 0.5f);
    return (a > 255 ? 255 : a) << 24 | (c & 0xffffff);
}
static int g_xf; static float g_xs, g_xcx, g_xcy;   /* the window's pieces scaled about (g_xcx, g_xcy) by g_xs (the Window Effect) */
static void strip(const vtx_t *v, int n) {
    vtx_t t[256];
    if (g_xf && n <= 256) {
        for (int i = 0; i < n; i++) { t[i] = v[i]; t[i].x = g_xcx + (v[i].x - g_xcx) * g_xs; t[i].y = g_xcy + (v[i].y - g_xcy) * g_xs; }
        v = t;
    }
    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLESTRIP, n - 2, v, sizeof(vtx_t));
}
static void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD c00, DWORD c10, DWORD c01, DWORD c11) {
    vtx_t q[4] = { { x0, y0, 0, 1, col(c00), u0, v0 }, { x1, y0, 0, 1, col(c10), u1, v0 },
                   { x0, y1, 0, 1, col(c01), u0, v1 }, { x1, y1, 0, 1, col(c11), u1, v1 } };
    strip(q, 4);
}
/* the game's states for its windows: modulate x2, blending over (background, letters) or adding (lines) */
static void ui_states(int add) {
    IDirect3DDevice8 *d = g_dev;
    IDirect3DDevice8_SetRenderState(d, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_ZWRITEENABLE, FALSE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_ALPHATESTENABLE, TRUE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_ALPHAREF, 0);
    IDirect3DDevice8_SetRenderState(d, D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    IDirect3DDevice8_SetRenderState(d, D3DRS_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice8_SetRenderState(d, D3DRS_DESTBLEND, add ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
    IDirect3DDevice8_SetRenderState(d, D3DRS_BLENDOP, D3DBLENDOP_ADD);
    IDirect3DDevice8_SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_FOGENABLE, FALSE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_LIGHTING, FALSE);
    IDirect3DDevice8_SetRenderState(d, D3DRS_COLORWRITEENABLE, 15);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLORARG2, D3DTA_CURRENT);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE2X);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_TEXCOORDINDEX, 0);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    IDirect3DDevice8_SetTextureStageState(d, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    IDirect3DDevice8_SetTextureStageState(d, 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    IDirect3DDevice8_SetTexture(d, 1, NULL);
    IDirect3DDevice8_SetVertexShader(d, FVF_UI);
}

/* --- the window's recipe: how the game draws its windows in each window type ------------------------------------
 * Measured from captures of the game's own windows: a background tiled 1:1, lines along its top and bottom, four
 * corners, two sides, and under a title three pieces taken from the top line. */
typedef struct {
    IDirect3DBaseTexture8 *t;
    float u0, v0, u1, v1;                    /* corners: their texture rectangle; lines and sides: the rows or columns */
    float du, dv;                            /* tiled pieces: texture per canvas texel along them */
    float w, h;                              /* size: a line's height, a side's width, a corner's size */
    DWORD c[4];                              /* vertex colours: top left, top right, bottom left, bottom right */
    DWORD src, dst, op;                      /* blending */
} rp_t;
enum { P_BG, P_TOP, P_BOT, P_TL, P_TR, P_BL, P_BR, P_SL, P_SR, P_GAP, NP };
typedef struct { rp_t p[NP]; DWORD letter; } recipe_t;

#include "../typecol.h"                         /* each type's colours (alpha: 0x80 is opaque under modulate x2) */
static void rp_set(rp_t *p, IDirect3DBaseTexture8 *t, float u0, float v0, float u1, float v1, float du, float dv, float w, float h,
                   DWORD c0, DWORD c1, DWORD c2, DWORD c3, DWORD dst, DWORD op) {
    *p = (rp_t){ t, u0, v0, u1, v1, du, dv, w, h, { c0, c1, c2, c3 }, D3DBLEND_SRCALPHA, dst, op };
}
/* the window type in use, from its textures (made from the DAT) */
static int recipe_build(recipe_t *r, int type) {
    for (int i = 0; i < T_TITLE; i++) if (!g_t[i]) return 0;
    const DWORD (*c)[4] = TYPECOL[type].c, *d = TYPECOL[type].dst;
    const float k = 1 / 32.0f;
    memset(r, 0, sizeof *r);
#define C(i) c[i][0], c[i][1], c[i][2], c[i][3]
    rp_set(&r->p[P_BG], g_t[T_BG], 0, 0, 0, 0, 1 / 128.0f, 1 / 128.0f, 0, 0, C(P_BG), d[P_BG], D3DBLENDOP_ADD);
    rp_set(&r->p[P_TOP], g_t[T_LINE], 0, k, 0, 6 * k, k, 0, 0, 5, C(P_TOP), d[P_TOP], D3DBLENDOP_ADD);
    rp_set(&r->p[P_BOT], g_t[T_LINE], 0, 26 * k, 0, 31 * k, k, 0, 0, 5, C(P_BOT), d[P_BOT], D3DBLENDOP_ADD);
    rp_set(&r->p[P_TL], g_t[T_CORNER], k, k, 25 * k, 25 * k, 0, 0, 24, 24, C(P_TL), d[P_TL], D3DBLENDOP_ADD);
    rp_set(&r->p[P_TR], g_t[T_CORNER], 7 * k, k, 31 * k, 25 * k, 0, 0, 24, 24, C(P_TR), d[P_TR], D3DBLENDOP_ADD);
    rp_set(&r->p[P_BL], g_t[T_CORNER], k, 7 * k, 25 * k, 31 * k, 0, 0, 24, 24, C(P_BL), d[P_BL], D3DBLENDOP_ADD);
    rp_set(&r->p[P_BR], g_t[T_CORNER], 7 * k, 7 * k, 31 * k, 31 * k, 0, 0, 24, 24, C(P_BR), d[P_BR], D3DBLENDOP_ADD);
    rp_set(&r->p[P_SL], g_t[T_SIDE], k, 0, 6 * k, 0, 0, k, 5, 0, C(P_SL), d[P_SL], D3DBLENDOP_ADD);
    rp_set(&r->p[P_SR], g_t[T_SIDE], 26 * k, 0, 31 * k, 0, 0, k, 5, 0, C(P_SR), d[P_SR], D3DBLENDOP_ADD);
    rp_set(&r->p[P_GAP], g_t[T_LINE], 0, k, 0, 5 * k, k, 0, 0, 4, C(P_GAP), d[P_GAP], D3DBLENDOP_REVSUBTRACT);
#undef C
    r->letter = TYPECOL[type].letter;
    return 1;
}
/* the recipe to draw with now, or NULL (the game's files not read) */
static const recipe_t *recipe(void) {
    static recipe_t r;
    return recipe_build(&r, g_type) ? &r : NULL;
}

static DWORD lerp_col(DWORD a, DWORD b, float t) {
    DWORD o = 0;
    for (int s = 0; s < 32; s += 8) { float x = ((a >> s) & 255) + (((b >> s) & 255) - (float)((a >> s) & 255)) * t; o |= (DWORD)(x + 0.5f) << s; }
    return o;
}
static const letter_t *letter(char c) {
    for (unsigned i = 0; i < sizeof LETTERS / sizeof LETTERS[0]; i++) if (LETTERS[i].ch == c) return &LETTERS[i];
    return NULL;
}
static float title_width(void) {
    float w = 0; int n = 0;
    for (const char *c = g_title; *c; c++) { const letter_t *l = letter(*c); w += l ? l->w - 1 : 4; n++; }
    return n ? w + 1 : 0;
}
static void blend(const rp_t *p) {
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_SRCBLEND, p->src);
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_DESTBLEND, p->dst);
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_BLENDOP, p->op);
    IDirect3DDevice8_SetTexture(g_dev, 0, p->t);
}
/* the title's letters, the first at x, standing on the baseline (the game sets each a texel into the one before) */
static void title_letters(const recipe_t *r, float x, float base) {
    ui_states(0);
    IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_TITLE]);
    for (const char *c = g_title; *c; c++) {
        const letter_t *l = letter(*c);
        if (!l) { x += 4; continue; }
        float y = base + l->top;
        quad(x, y, x + l->w, y + l->h, l->x / 256.0f, l->y / 256.0f, (l->x + l->w) / 256.0f, (l->y + l->h) / 256.0f, r->letter, r->letter, r->letter, r->letter);
        x += l->w - 1;
    }
}

/* the gap in the line under a window's title, as the game makes it: three short pieces of the top line taken away
 * from it, faded in over 16 texels before the title and out over 16 after; edge(x) gives the line's outer edge at x
 * and the pieces follow it */
typedef float (*edge_fn)(float x, float *nx, float *ny);   /* the line's outer edge at x, and its inward normal */
static void title_pieces(const recipe_t *r, float t0, float t1, edge_fn edge) {
    const rp_t *g = &r->p[P_GAP];
    DWORD full = g->c[0], none = full & 0xffffff;
    struct { float a, b, u0, u1; DWORD c0, c1; } P[3] = {
        { t0 - 14, t0 + 2, 0.5f, 1.0f, none, full }, { t0 + 2, t1 - 1, 0, (t1 - 3 - t0) * g->du, full, full },
        { t1 - 1, t1 + 15, 0, 0.5f, full, none } };
    blend(g);
    for (int p = 0; p < 3; p++) {
        enum { N = 9 }; vtx_t v[2 * N];
        for (int i = 0; i < N; i++) {
            float t = i / (float)(N - 1), x = P[p].a + (P[p].b - P[p].a) * t, nx, ny, y = edge(x, &nx, &ny);
            DWORD c = col(lerp_col(P[p].c0, P[p].c1, t));
            float u = P[p].u0 + (P[p].u1 - P[p].u0) * t;
            v[2 * i] = (vtx_t){ x, y, 0, 1, c, u, g->v0 };
            v[2 * i + 1] = (vtx_t){ x + g->h * nx, y + g->h * ny, 0, 1, c, u, g->v1 };
        }
        strip(v, 2 * N);
    }
    IDirect3DDevice8_SetRenderState(g_dev, D3DRS_BLENDOP, D3DBLENDOP_ADD);
}
static float g_ey;                           /* the edge the title's line follows */
static float flat_edge(float x, float *nx, float *ny) { (void)x; *nx = 0; *ny = 1; return g_ey; }

static void window_square(const recipe_t *r, float X0, float Y0, float X1, float Y1) {
    const rp_t *b = &r->p[P_BG];
    ui_states(0); blend(b);
    quad(X0, Y0, X1, Y1, 0, 0, (X1 - X0) * b->du, (Y1 - Y0) * b->dv, b->c[0], b->c[1], b->c[2], b->c[3]);
}
static void corner(const rp_t *p, float x, float y) {
    blend(p);
    quad(x, y, x + p->w, y + p->h, p->u0, p->v0, p->u1, p->v1, p->c[0], p->c[1], p->c[2], p->c[3]);
}
static void trim_square(const recipe_t *r, float X0, float Y0, float X1, float Y1) {
    ui_states(1);
    const rp_t *tl = &r->p[P_TL], *tr = &r->p[P_TR], *bl = &r->p[P_BL], *br = &r->p[P_BR];
    corner(tl, X0, Y0); corner(tr, X1 - tr->w, Y0); corner(bl, X0, Y1 - bl->h); corner(br, X1 - br->w, Y1 - br->h);
    const rp_t *t = &r->p[P_TOP], *b = &r->p[P_BOT];
    float lx0 = X0 + tl->w, lx1 = X1 - tr->w;
    blend(t); quad(lx0, Y0, lx1, Y0 + t->h, 0, t->v0, (lx1 - lx0) * t->du, t->v1, t->c[0], t->c[1], t->c[2], t->c[3]);
    lx0 = X0 + bl->w; lx1 = X1 - br->w;
    blend(b); quad(lx0, Y1 - b->h, lx1, Y1, 0, b->v0, (lx1 - lx0) * b->du, b->v1, b->c[0], b->c[1], b->c[2], b->c[3]);
    for (int s = 0; s < 2; s++) {
        const rp_t *p = &r->p[s ? P_SR : P_SL];
        float sy0 = Y0 + (s ? tr->h : tl->h), sy1 = Y1 - (s ? br->h : bl->h), x = s ? X1 - p->w : X0;
        if (sy1 <= sy0) continue;
        blend(p); quad(x, sy0, x + p->w, sy1, p->u0, 0, p->u1, (sy1 - sy0) * p->dv, p->c[0], p->c[1], p->c[2], p->c[3]);
    }
    if (g_title[0] && g_t[T_TITLE]) {
        float w = title_width(), t0 = floorf((X0 + X1) / 2 - w / 2) + 0.5f;
        g_ey = Y0;
        title_pieces(r, t0, t0 + w, flat_edge);
        title_letters(r, t0, Y0 + t->h);
    }
}
