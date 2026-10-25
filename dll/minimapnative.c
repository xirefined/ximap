/* minimapnative - Ashita's Minimap plugin (atom0s) drawn as part of FINAL FANTASY XI's own interface.
 *
 * The game draws its whole interface into a small render target (the menu canvas, 1010x568 here): first a copy of the
 * 3D scene, then every window; then it copies the canvas onto the screen. The Minimap plugin draws its map, dots and
 * arrow afterwards, straight onto the screen, so it sits on top of every game window.
 *
 * This DLL patches the game device's vtable and
 *   - keeps the plugin's draws off the screen: from its map draw (a strip of two textures, the map and its mask) to
 *     the end of that scene, every screen-space draw is held instead of drawn;
 *   - draws them in the next frame's canvas, right after the scene copy, so every game window is drawn over the map;
 *   - around the map, draws a window of the game's own kind (window type 1) the way the game draws its windows: its
 *     striped background, its corners, its silver lines and their side pieces, and a title in the game's title
 *     letters, all from the game's own textures, with the game's states and vertex colours (measured from frame
 *     captures of the game's windows). It is part of the canvas, so it is the size the game's interface is, and a
 *     larger map makes a larger window, not larger lines and letters.
 * The game's textures are found by a hash of their pixels when the game binds them (a window must have been drawn
 * once). Anything else that changes the game's textures or canvas (hdui) sees these draws as the game's own: hdui
 * draws the window in HD, and the map at its canvas' resolution.
 *
 * Chaining: each slot keeps the pointer that was in it (another hook, or d3d8's own) and calls it. Uninstall puts it
 * back only while the slot still points here; otherwise this stays in that chain, passing straight through. Install
 * after anything that changes the canvas (hdui), so these hooks see the game's own calls.
 * All state lives on the game's render thread. */
#define COBJMACROS
#include <windows.h>
#include <d3d8.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "letters.h"

#define EXPORT __declspec(dllexport)
#define VSLOT(m) (offsetof(IDirect3DDevice8Vtbl, m) / sizeof(void *))

typedef HRESULT(__stdcall *Reset_t)(IDirect3DDevice8 *, D3DPRESENT_PARAMETERS *);
typedef HRESULT(__stdcall *Present_t)(IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(__stdcall *SetRT_t)(IDirect3DDevice8 *, IDirect3DSurface8 *, IDirect3DSurface8 *);
typedef HRESULT(__stdcall *EndScene_t)(IDirect3DDevice8 *);
typedef HRESULT(__stdcall *SetTex_t)(IDirect3DDevice8 *, DWORD, IDirect3DBaseTexture8 *);
typedef HRESULT(__stdcall *DPUP_t)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);

enum { H_RESET, H_PRESENT, H_SETRT, H_ENDSCENE, H_SETTEX, H_DPUP, NH };
static int g_vi[NH];                         /* each hook's vtable index */
static void *g_hookfn[NH];
#define MAXI 8
static void *g_stack[NH][MAXI];              /* per slot: the next pointer of each instance written into it */
static int g_top[NH], g_depth[NH];
static void **g_vtbl;
static IDirect3DDevice8 *g_dev;
static volatile int g_active;

/* call the next function in the chain (from the outermost instance) */
#define NEXT(T, h, ...) ({ g_depth[h]++; HRESULT r_ = ((T)g_stack[h][g_top[h] - 1])(__VA_ARGS__); g_depth[h]--; r_; })
/* first line of every hook: an older instance of ours further down a chain passes straight through */
#define PASS(T, h, ...) do { int d_ = g_depth[h]; if (d_ > 0 || !g_active) { \
        int i_ = g_top[h] - 1 - d_; if (i_ < 0) return D3DERR_INVALIDCALL; \
        g_depth[h]++; HRESULT r_ = ((T)g_stack[h][i_])(__VA_ARGS__); g_depth[h]--; return r_; } } while (0)

/* --- settings (from the addon) ---------------------------------------------------------------------------------- */
static int g_on = 1, g_shape = 0;            /* shape: 0 square, 1 circle */
static float g_pad = 8, g_alpha = 1;         /* pad: canvas texels between the map and the window's edge */
static char g_title[32] = "Map";

/* --- the game's window textures, by size, format and a hash of level 0 (FNV-1a over its rows) ------------------- */
enum { T_BG, T_LINE, T_CORNER, T_SIDE, T_TITLE, NT };
static const struct { UINT w, h; D3DFORMAT fmt; uint64_t hash; } WANT[NT] = {
    { 128, 128, D3DFMT_DXT1, 0x3d6023f3590f0383ULL },    /* the striped background */
    { 32, 32, D3DFMT_DXT1, 0xd29b906f305dbe53ULL },      /* the silver lines along a window's top and bottom */
    { 32, 32, D3DFMT_DXT1, 0xea0286fcad53b5afULL },      /* its corners */
    { 32, 32, D3DFMT_DXT1, 0x457956d323db6a23ULL },      /* the faint lines down its sides */
    { 256, 256, D3DFMT_DXT3, 0xc01d4de925c57886ULL },    /* the title letters' sheet */
};
static IDirect3DBaseTexture8 *g_t[NT];       /* held (AddRef) once found */
#define NSEEN 512
static void *g_seen[NSEEN]; static int g_nseen;   /* textures of a wanted size already hashed and not wanted */

static uint64_t tex_hash(IDirect3DTexture8 *t, const D3DSURFACE_DESC *d) {
    UINT bs = d->Format == D3DFMT_DXT1 ? 8 : 16, rb = (d->Width + 3) / 4 * bs, rows = (d->Height + 3) / 4;
    D3DLOCKED_RECT lr;
    if (FAILED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, D3DLOCK_READONLY))) return 0;
    uint64_t h = 1469598103934665603ULL;
    for (UINT y = 0; y < rows; y++) {
        const uint8_t *p = (const uint8_t *)lr.pBits + y * lr.Pitch;
        for (UINT i = 0; i < rb; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    }
    IDirect3DTexture8_UnlockRect(t, 0);
    return h;
}
/* for the replay tool: a texture standing in for one the test machine cannot create (DXT3 under Windows' own d3d8),
 * with the size, format and hash of the one it stands for */
static struct { void *t; UINT w, h; D3DFORMAT fmt; uint64_t hash; } g_alias[8]; static int g_nalias;
EXPORT void mmn_test_alias(void *t, UINT w, UINT h, DWORD fmt, uint64_t hash) {
    if (g_nalias < 8) { g_alias[g_nalias].t = t; g_alias[g_nalias].w = w; g_alias[g_nalias].h = h; g_alias[g_nalias].fmt = fmt; g_alias[g_nalias++].hash = hash; }
}
static void identify(IDirect3DBaseTexture8 *b) {
    for (int i = 0; i < NT; i++) if (g_t[i] == b) return;
    for (int a = 0; a < g_nalias; a++) if (g_alias[a].t == b)
        for (int i = 0; i < NT; i++) if (!g_t[i] && WANT[i].w == g_alias[a].w && WANT[i].h == g_alias[a].h && WANT[i].fmt == g_alias[a].fmt && WANT[i].hash == g_alias[a].hash) {
            g_t[i] = b; IDirect3DBaseTexture8_AddRef(b); return; }
    for (int i = 0; i < g_nseen; i++) if (g_seen[i] == b) return;
    if (IDirect3DBaseTexture8_GetType(b) != D3DRTYPE_TEXTURE) return;
    IDirect3DTexture8 *t = (IDirect3DTexture8 *)b;
    D3DSURFACE_DESC d;
    if (FAILED(IDirect3DTexture8_GetLevelDesc(t, 0, &d))) return;
    int cand = 0;
    for (int i = 0; i < NT; i++) if (!g_t[i] && WANT[i].w == d.Width && WANT[i].h == d.Height && WANT[i].fmt == d.Format) cand = 1;
    if (!cand) return;
    uint64_t h = tex_hash(t, &d);
    for (int i = 0; i < NT; i++)
        if (!g_t[i] && WANT[i].w == d.Width && WANT[i].h == d.Height && WANT[i].fmt == d.Format && WANT[i].hash == h) {
            g_t[i] = b; IDirect3DBaseTexture8_AddRef(b); return;
        }
    g_seen[g_nseen++ % NSEEN] = b; if (g_nseen > NSEEN) g_nseen = NSEEN;
}

/* --- the plugin's draws, held from one frame and drawn in the next frame's canvas ---------------------------------- */
static const D3DRENDERSTATETYPE RS[] = { D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_SRCBLEND,
    D3DRS_DESTBLEND, D3DRS_CULLMODE, D3DRS_ALPHAREF, D3DRS_ALPHAFUNC, D3DRS_ALPHABLENDENABLE, D3DRS_FOGENABLE,
    D3DRS_LIGHTING, D3DRS_COLORWRITEENABLE, D3DRS_TEXTUREFACTOR, D3DRS_ZFUNC };
static const D3DTEXTURESTAGESTATETYPE TSS[] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP,
    D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_TEXCOORDINDEX, D3DTSS_ADDRESSU, D3DTSS_ADDRESSV, D3DTSS_MAGFILTER,
    D3DTSS_MINFILTER, D3DTSS_MIPFILTER, D3DTSS_TEXTURETRANSFORMFLAGS };
#define NRS (sizeof RS / sizeof RS[0])
#define NTSS (sizeof TSS / sizeof TSS[0])
typedef struct { DWORD rs[NRS], tss[2][NTSS], s2op, fvf; IDirect3DBaseTexture8 *tex[2]; } states_t;
typedef struct { D3DPRIMITIVETYPE pt; UINT count, stride, off, bytes; states_t st; } rec_t;
#define MAXREC 768
#define RECBYTES (MAXREC * 4 * 40)
typedef struct { rec_t r[MAXREC]; uint8_t v[RECBYTES]; int n; UINT used; float map[4]; int have_map; } frame_t;
static frame_t g_fr[2];
static int g_cur;                            /* g_fr[g_cur] is being recorded; the other is drawn */

static void states_get(states_t *s) {
    IDirect3DDevice8 *d = g_dev;
    for (unsigned i = 0; i < NRS; i++) IDirect3DDevice8_GetRenderState(d, RS[i], &s->rs[i]);
    for (int k = 0; k < 2; k++) for (unsigned i = 0; i < NTSS; i++) IDirect3DDevice8_GetTextureStageState(d, k, TSS[i], &s->tss[k][i]);
    IDirect3DDevice8_GetTextureStageState(d, 2, D3DTSS_COLOROP, &s->s2op);
    IDirect3DDevice8_GetVertexShader(d, &s->fvf);
    for (int k = 0; k < 2; k++) IDirect3DDevice8_GetTexture(d, k, &s->tex[k]);   /* (held: AddRef'd by Get) */
}
static void states_set(const states_t *s) {
    IDirect3DDevice8 *d = g_dev;
    for (unsigned i = 0; i < NRS; i++) IDirect3DDevice8_SetRenderState(d, RS[i], s->rs[i]);
    for (int k = 0; k < 2; k++) for (unsigned i = 0; i < NTSS; i++) IDirect3DDevice8_SetTextureStageState(d, k, TSS[i], s->tss[k][i]);
    IDirect3DDevice8_SetTextureStageState(d, 2, D3DTSS_COLOROP, s->s2op);
    IDirect3DDevice8_SetVertexShader(d, s->fvf);
    for (int k = 0; k < 2; k++) IDirect3DDevice8_SetTexture(d, k, s->tex[k]);
}
static void states_release(states_t *s) {
    for (int k = 0; k < 2; k++) if (s->tex[k]) { IDirect3DBaseTexture8_Release(s->tex[k]); s->tex[k] = NULL; }
}
static void frame_clear(frame_t *f) {
    for (int i = 0; i < f->n; i++) states_release(&f->r[i].st);
    f->n = 0; f->used = 0; f->have_map = 0;
}

/* --- per frame -------------------------------------------------------------------------------------------------- */
static UINT g_bbw, g_bbh;                    /* the back buffer */
static int g_rt_bb = 1;                      /* the render target is the back buffer */
static UINT g_rtw, g_rth;                    /* the render target's size */
static UINT g_cw, g_ch;                      /* the canvas (the render target the scene is copied into) */
static IDirect3DBaseTexture8 *g_tex0;        /* stage 0's texture, as the game set it */
static int g_drawn;                          /* this frame's canvas has had our draws */
static int g_plugin;                         /* inside the plugin's draws (from its map to the end of its scene) */
static int g_self;                           /* our own calls, going down the chain */
static double g_stats[4];                    /* frames drawn, draws replayed, draws held, window drawn */

static void read_bb(void) {
    IDirect3DSurface8 *s = NULL; D3DSURFACE_DESC d;
    g_self++;
    if (SUCCEEDED(IDirect3DDevice8_GetBackBuffer(g_dev, 0, D3DBACKBUFFER_TYPE_MONO, &s)) && s) {
        if (SUCCEEDED(IDirect3DSurface8_GetDesc(s, &d))) { g_bbw = d.Width; g_bbh = d.Height; }
        IDirect3DSurface8_Release(s);
    }
    g_self--;
}

/* --- drawing the window, as the game draws window type 1 --------------------------------------------------------- */
typedef struct { float x, y, z, rhw; DWORD c; float u, v; } vtx_t;
#define FVF_UI (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
static DWORD col(DWORD c) {                  /* the window's fade on a vertex colour */
    DWORD a = (DWORD)((c >> 24) * g_alpha + 0.5f);
    return (a > 255 ? 255 : a) << 24 | (c & 0xffffff);
}
static void strip(const vtx_t *v, int n) { IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLESTRIP, n - 2, v, sizeof(vtx_t)); }
static void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD c00, DWORD c10, DWORD c01, DWORD c11) {
    vtx_t q[4] = { { x0, y0, 0, 1, col(c00), u0, v0 }, { x1, y0, 0, 1, col(c10), u1, v0 },
                   { x0, y1, 0, 1, col(c01), u0, v1 }, { x1, y1, 0, 1, col(c11), u1, v1 } };
    strip(q, 4);
}
static void use_tex(int t) { IDirect3DDevice8_SetTexture(g_dev, 0, g_t[t]); }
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

/* the game's colours (alpha: 0x80 is opaque under modulate x2) */
#define C_BG_TOP   0x31414141u               /* the background fades in from its top */
#define C_BG_BOT   0x91808080u
#define C_LINE     0x61808080u
#define C_SIDE     0x0d808080u
#define C_NONE     0x00808080u
#define C_LETTER   0xc0808080u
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
/* the title's letters, the first at x, standing on the baseline (the game sets each a texel into the one before) */
static void title_letters(float x, float base) {
    use_tex(T_TITLE);
    for (const char *c = g_title; *c; c++) {
        const letter_t *l = letter(*c);
        if (!l) { x += 4; continue; }
        float y = base + l->top;
        quad(x, y, x + l->w, y + l->h, l->x / 256.0f, l->y / 256.0f, (l->x + l->w) / 256.0f, (l->y + l->h) / 256.0f, C_LETTER, C_LETTER, C_LETTER, C_LETTER);
        x += l->w - 1;
    }
}

/* the line under a window's title, as the game puts it there: three short pieces of the top line over it, faded in
 * over 16 texels before the title and out over 16 after; y(x) gives the line's top at x (a straight line, or the
 * circle's top) and the pieces follow it */
typedef float (*edge_fn)(float x, float *nx, float *ny);   /* the line's outer edge at x, and its inward normal */
static void title_pieces(float t0, float t1, edge_fn edge) {
    struct { float a, b, u0, u1; DWORD c0, c1; } P[3] = {
        { t0 - 14, t0 + 2, 0.5f, 1.0f, C_NONE, C_LINE }, { t0 + 2, t1 - 1, 0, (t1 - 3 - t0) / 32, C_LINE, C_LINE },
        { t1 - 1, t1 + 15, 0, 0.5f, C_LINE, C_NONE } };
    use_tex(T_LINE);
    for (int p = 0; p < 3; p++) {
        enum { N = 9 }; vtx_t v[2 * N];
        for (int i = 0; i < N; i++) {
            float t = i / (float)(N - 1), x = P[p].a + (P[p].b - P[p].a) * t, nx, ny, y = edge(x, &nx, &ny);
            DWORD c = col(lerp_col(P[p].c0, P[p].c1, t));
            float u = P[p].u0 + (P[p].u1 - P[p].u0) * t;
            v[2 * i] = (vtx_t){ x, y, 0, 1, c, u, 1 / 32.0f };
            v[2 * i + 1] = (vtx_t){ x + 4 * nx, y + 4 * ny, 0, 1, c, u, 5 / 32.0f };
        }
        strip(v, 2 * N);
    }
}
static float g_ey, g_ecx, g_er;              /* the edge the title's line follows */
static float flat_edge(float x, float *nx, float *ny) { (void)x; *nx = 0; *ny = 1; return g_ey; }
static float ring_edge(float x, float *nx, float *ny) {
    float dx = x - g_ecx, dy = sqrtf(fmaxf(g_er * g_er - dx * dx, 0));
    *nx = -dx / g_er; *ny = dy / g_er;
    return g_ey + (g_er - dy);
}

static void window_square(float X0, float Y0, float X1, float Y1) {
    ui_states(0);
    use_tex(T_BG);
    quad(X0, Y0, X1, Y1, 0, 0, (X1 - X0) / 128, (Y1 - Y0) / 128, C_BG_TOP, C_BG_TOP, C_BG_BOT, C_BG_BOT);
}
static void trim_square(float X0, float Y0, float X1, float Y1) {
    ui_states(1);
    const float k = 1 / 32.0f;
    use_tex(T_CORNER);
    quad(X0, Y0, X0 + 24, Y0 + 24, k, k, 25 * k, 25 * k, C_NONE, C_LINE, C_NONE, C_NONE);
    quad(X1 - 24, Y0, X1, Y0 + 24, 7 * k, k, 31 * k, 25 * k, C_LINE, C_NONE, C_NONE, C_NONE);
    quad(X0, Y1 - 24, X0 + 24, Y1, k, 7 * k, 25 * k, 31 * k, C_NONE, C_NONE, C_NONE, C_LINE);
    quad(X1 - 24, Y1 - 24, X1, Y1, 7 * k, 7 * k, 31 * k, 31 * k, C_NONE, C_NONE, C_LINE, C_NONE);
    use_tex(T_LINE);
    float len = (X1 - X0 - 48) / 32;
    quad(X0 + 24, Y0, X1 - 24, Y0 + 5, 0, k, len, 6 * k, C_LINE, C_LINE, C_LINE, C_LINE);
    quad(X0 + 24, Y1 - 5, X1 - 24, Y1, 0, 26 * k, len, 31 * k, C_LINE, C_LINE, C_LINE, C_LINE);
    if (Y1 - Y0 > 48) {
        use_tex(T_SIDE);
        float h = (Y1 - Y0 - 48) / 32;
        quad(X0, Y0 + 24, X0 + 5, Y1 - 24, k, 0, 6 * k, h, C_NONE, C_SIDE, C_NONE, C_SIDE);
        quad(X1 - 5, Y0 + 24, X1, Y1 - 24, 26 * k, 0, 31 * k, h, C_SIDE, C_NONE, C_SIDE, C_NONE);
    }
    if (g_title[0]) {
        float w = title_width(), t0 = floorf((X0 + X1) / 2 - w / 2) + 0.5f;
        g_ey = Y0;
        title_pieces(t0, t0 + w, flat_edge);
        ui_states(0);
        title_letters(t0, Y0 + 5);
    }
}

enum { NSEG = 120 };
static void window_circle(float cx, float cy, float r, float R) {
    ui_states(0);
    use_tex(T_BG);
    vtx_t v[2 * NSEG + 2];
    for (int i = 0; i <= NSEG; i++) {
        float a = i * 6.2831853f / NSEG, s = sinf(a), c = cosf(a);
        float xo = cx + R * s, yo = cy - R * c, xi = cx + r * s, yi = cy - r * c;
        v[2 * i] = (vtx_t){ xo, yo, 0, 1, col(lerp_col(C_BG_TOP, C_BG_BOT, (yo - (cy - R)) / (2 * R))), (xo - (cx - R)) / 128, (yo - (cy - R)) / 128 };
        v[2 * i + 1] = (vtx_t){ xi, yi, 0, 1, col(lerp_col(C_BG_TOP, C_BG_BOT, (yi - (cy - R)) / (2 * R))), (xi - (cx - R)) / 128, (yi - (cy - R)) / 128 };
    }
    strip(v, 2 * NSEG + 2);
}
static void trim_circle(float cx, float cy, float R) {
    ui_states(1);
    use_tex(T_LINE);
    vtx_t v[2 * NSEG + 2];
    for (int i = 0; i <= NSEG; i++) {
        float a = i * 6.2831853f / NSEG, s = sinf(a), c = cosf(a), u = R * a / 32;
        v[2 * i] = (vtx_t){ cx + R * s, cy - R * c, 0, 1, col(C_LINE), u, 1 / 32.0f };
        v[2 * i + 1] = (vtx_t){ cx + (R - 5) * s, cy - (R - 5) * c, 0, 1, col(C_LINE), u, 6 / 32.0f };
    }
    strip(v, 2 * NSEG + 2);
    if (g_title[0]) {
        float w = title_width(), t0 = floorf(cx - w / 2) + 0.5f;
        g_ey = cy - R; g_ecx = cx; g_er = R;
        title_pieces(t0, t0 + w, ring_edge);
        ui_states(0);
        title_letters(t0, cy - R + 5);
    }
}

/* the plugin's held draws, in canvas texels */
static void replay(const frame_t *f, float sx, float sy) {
    static uint8_t buf[4 * 64 * 40];
    for (int i = 0; i < f->n; i++) {
        const rec_t *r = &f->r[i];
        if (r->bytes > sizeof buf) continue;
        memcpy(buf, f->v + r->off, r->bytes);
        for (UINT o = 0; o + 8 <= r->bytes; o += r->stride) { float *p = (float *)(buf + o); p[0] /= sx; p[1] /= sy; }
        states_set(&r->st);
        IDirect3DDevice8_DrawPrimitiveUP(g_dev, r->pt, r->count, buf, r->stride);
        g_stats[1]++;
    }
}

/* our draws in the canvas: the window, the map in it, the window's lines and title over its edge */
static void draw_ours(void) {
    const frame_t *f = &g_fr[g_cur ^ 1];
    if (!g_on || !f->have_map || !g_cw || !g_bbw) return;
    g_self++;
    states_t keep; states_get(&keep);
    float sx = g_bbw / (float)g_cw, sy = g_bbh / (float)g_ch;
    float mx0 = f->map[0] / sx, my0 = f->map[1] / sy, mx1 = f->map[2] / sx, my1 = f->map[3] / sy;
    int win = g_alpha > 0.004f;
    for (int i = 0; i < NT && win; i++) if (!g_t[i]) win = 0;
    float X0 = floorf(mx0 - g_pad) + 0.5f, Y0 = floorf(my0 - g_pad) + 0.5f, X1 = ceilf(mx1 + g_pad) - 0.5f, Y1 = ceilf(my1 + g_pad) - 0.5f;
    float cx = (mx0 + mx1) / 2, cy = (my0 + my1) / 2, r = (mx1 - mx0) / 2, R = r + g_pad;
    if (win) { if (g_shape) window_circle(cx, cy, r - 0.5f, R); else window_square(X0, Y0, X1, Y1); }
    replay(f, sx, sy);
    if (win) { if (g_shape) trim_circle(cx, cy, R); else trim_square(X0, Y0, X1, Y1); g_stats[3]++; }
    states_set(&keep); states_release(&keep);
    g_stats[0]++;
    g_self--;
}

/* --- hooks ------------------------------------------------------------------------------------------------------ */
static HRESULT __stdcall hk_SetTexture(IDirect3DDevice8 *self, DWORD stage, IDirect3DBaseTexture8 *t) {
    PASS(SetTex_t, H_SETTEX, self, stage, t);
    if (!g_self && stage == 0) { g_tex0 = t; if (t) identify(t); }
    return NEXT(SetTex_t, H_SETTEX, self, stage, t);
}
static HRESULT __stdcall hk_SetRenderTarget(IDirect3DDevice8 *self, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) {
    PASS(SetRT_t, H_SETRT, self, rt, z);
    if (!g_self && rt) {
        D3DSURFACE_DESC d;
        if (SUCCEEDED(IDirect3DSurface8_GetDesc(rt, &d))) { g_rtw = d.Width; g_rth = d.Height; g_rt_bb = d.Width == g_bbw && d.Height == g_bbh; }
    }
    return NEXT(SetRT_t, H_SETRT, self, rt, z);
}
static int tex_is_bb_sized(IDirect3DBaseTexture8 *b) {
    if (!b || IDirect3DBaseTexture8_GetType(b) != D3DRTYPE_TEXTURE) return 0;
    D3DSURFACE_DESC d;
    return SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &d)) && d.Width == g_bbw && d.Height == g_bbh;
}
/* a screen-space draw over the whole render target (the game's copy of the scene into the canvas) */
static int covers(const void *v, UINT nv, UINT stride) {
    if (nv < 3 || stride < 16) return 0;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (UINT i = 0; i < nv; i++) { const float *q = (const float *)((const uint8_t *)v + i * stride);
        x0 = fminf(x0, q[0]); y0 = fminf(y0, q[1]); x1 = fmaxf(x1, q[0]); y1 = fmaxf(y1, q[1]); }
    return x0 <= 1 && y0 <= 1 && x1 >= g_rtw - 2 && y1 >= g_rth - 2;
}
static HRESULT __stdcall hk_DrawPrimitiveUP(IDirect3DDevice8 *self, D3DPRIMITIVETYPE pt, UINT count, const void *v, UINT stride) {
    PASS(DPUP_t, H_DPUP, self, pt, count, v, stride);
    if (g_self || !g_on) return NEXT(DPUP_t, H_DPUP, self, pt, count, v, stride);
    UINT nv = pt == D3DPT_TRIANGLESTRIP || pt == D3DPT_TRIANGLEFAN ? count + 2 : pt == D3DPT_TRIANGLELIST ? count * 3 : 0;
    /* the canvas: our draws go in once, right after the game's copy of the scene (or before its first draw) */
    if (!g_rt_bb && !g_drawn && g_rtw >= 640 && g_rtw < g_bbw) {
        g_cw = g_rtw; g_ch = g_rth; g_drawn = 1;
        if (covers(v, nv, stride) || tex_is_bb_sized(g_tex0)) { HRESULT r = NEXT(DPUP_t, H_DPUP, self, pt, count, v, stride); draw_ours(); return r; }
        draw_ours();
        return NEXT(DPUP_t, H_DPUP, self, pt, count, v, stride);
    }
    /* the plugin's map: a screen-space strip of two textures (the map, its mask) on the back buffer */
    if (g_rt_bb && !g_plugin && pt == D3DPT_TRIANGLESTRIP && count == 2 && stride == 36) {
        IDirect3DBaseTexture8 *t1 = NULL;
        g_self++; IDirect3DDevice8_GetTexture(self, 1, &t1); g_self--;
        if (t1) { IDirect3DBaseTexture8_Release(t1); g_plugin = 1; }
    }
    if (g_plugin && g_rt_bb && (stride == 28 || stride == 36) && nv && nv * stride <= 4 * 64 * 40) {
        frame_t *f = &g_fr[g_cur];
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (UINT i = 0; i < nv; i++) { const float *q = (const float *)((const uint8_t *)v + i * stride);
            x0 = fminf(x0, q[0]); y0 = fminf(y0, q[1]); x1 = fmaxf(x1, q[0]); y1 = fmaxf(y1, q[1]); }
        if (!f->have_map) { f->map[0] = x0; f->map[1] = y0; f->map[2] = x1; f->map[3] = y1; f->have_map = 1; }
        const float m = 24;                       /* (the plugin's frame, larger than the map, is not kept: ours is drawn) */
        int inside = x0 >= f->map[0] - m && y0 >= f->map[1] - m && x1 <= f->map[2] + m && y1 <= f->map[3] + m;
        if (inside && f->n < MAXREC && f->used + nv * stride <= RECBYTES) {
            rec_t *r = &f->r[f->n++];
            r->pt = pt; r->count = count; r->stride = stride; r->off = f->used; r->bytes = nv * stride;
            memcpy(f->v + f->used, v, r->bytes); f->used += r->bytes;
            g_self++; states_get(&r->st); g_self--;
        }
        g_stats[2]++;
        return D3D_OK;                            /* held: drawn in the next frame's canvas */
    }
    return NEXT(DPUP_t, H_DPUP, self, pt, count, v, stride);
}
static HRESULT __stdcall hk_EndScene(IDirect3DDevice8 *self) {
    PASS(EndScene_t, H_ENDSCENE, self);
    g_plugin = 0;
    return NEXT(EndScene_t, H_ENDSCENE, self);
}
static HRESULT __stdcall hk_Present(IDirect3DDevice8 *self, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) {
    PASS(Present_t, H_PRESENT, self, a, b, w, r);
    g_cur ^= 1; frame_clear(&g_fr[g_cur]);       /* this frame's held draws are drawn in the next */
    g_drawn = 0; g_plugin = 0;
    return NEXT(Present_t, H_PRESENT, self, a, b, w, r);
}
static void release_all(void) {
    frame_clear(&g_fr[0]); frame_clear(&g_fr[1]);
}
static HRESULT __stdcall hk_Reset(IDirect3DDevice8 *self, D3DPRESENT_PARAMETERS *pp) {
    PASS(Reset_t, H_RESET, self, pp);
    release_all(); g_cw = g_ch = 0; g_drawn = 0; g_plugin = 0; g_nseen = 0;
    HRESULT r = NEXT(Reset_t, H_RESET, self, pp);
    read_bb();
    return r;
}

/* --- install ---------------------------------------------------------------------------------------------------- */
static void put(int h, void *fn) {
    DWORD old; void **p = &g_vtbl[g_vi[h]];
    VirtualProtect(p, sizeof *p, PAGE_EXECUTE_READWRITE, &old); *p = fn; VirtualProtect(p, sizeof *p, old, &old);
}
EXPORT int mmn_install(void *dev) {
    if (!dev) return 1;
    if (g_active) return 0;
    g_dev = dev; g_vtbl = *(void ***)dev;
    g_vi[H_RESET] = VSLOT(Reset); g_vi[H_PRESENT] = VSLOT(Present); g_vi[H_SETRT] = VSLOT(SetRenderTarget);
    g_vi[H_ENDSCENE] = VSLOT(EndScene); g_vi[H_SETTEX] = VSLOT(SetTexture); g_vi[H_DPUP] = VSLOT(DrawPrimitiveUP);
    g_hookfn[H_RESET] = hk_Reset; g_hookfn[H_PRESENT] = hk_Present; g_hookfn[H_SETRT] = hk_SetRenderTarget;
    g_hookfn[H_ENDSCENE] = hk_EndScene; g_hookfn[H_SETTEX] = hk_SetTexture; g_hookfn[H_DPUP] = hk_DrawPrimitiveUP;
    for (int h = 0; h < NH; h++) if (g_top[h] >= MAXI) return 2;
    for (int h = 0; h < NH; h++) { g_stack[h][g_top[h]++] = g_vtbl[g_vi[h]]; put(h, g_hookfn[h]); }
    g_active = 1;
    read_bb();
    return 0;
}
/* 1: removed; 0: something hooked over us, so we stay in its chain passing through */
EXPORT int mmn_uninstall(void) {
    if (!g_active) return 1;
    g_active = 0;
    int clean = 1;
    for (int h = 0; h < NH; h++) {
        if (g_vtbl[g_vi[h]] == g_hookfn[h]) { put(h, g_stack[h][--g_top[h]]); }
        else clean = 0;
    }
    release_all();
    for (int i = 0; i < NT; i++) if (g_t[i]) { IDirect3DBaseTexture8_Release(g_t[i]); g_t[i] = NULL; }
    g_nseen = 0;
    return clean;
}
/* on: hold the plugin's draws and draw them (and the window) in the canvas; shape 0 square, 1 circle; pad in canvas
 * texels; alpha 0..1 (the window's fade); title in the game's title letters ("" for none) */
EXPORT void mmn_config(int on, int shape, float pad, float alpha, const char *title) {
    g_on = on; g_shape = shape; g_pad = pad < 0 ? 0 : pad; g_alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    snprintf(g_title, sizeof g_title, "%s", title ? title : "");
}
/* [0] the game's textures found (bits: background, line, corner, side, title sheet), [1..4] the map on screen
 * (x0, y0, x1, y1), [5..6] the canvas, [7] frames drawn, [8] draws replayed, [9] draws held, [10] windows drawn,
 * [11..12] the back buffer */
EXPORT void mmn_status(double *o) {
    int bits = 0;
    for (int i = 0; i < NT; i++) if (g_t[i]) bits |= 1 << i;
    const frame_t *f = &g_fr[g_cur ^ 1];
    o[0] = bits;
    for (int i = 0; i < 4; i++) o[1 + i] = f->have_map ? f->map[i] : 0;
    o[5] = g_cw; o[6] = g_ch;
    for (int i = 0; i < 4; i++) o[7 + i] = g_stats[i];
    o[11] = g_bbw; o[12] = g_bbh;
}
