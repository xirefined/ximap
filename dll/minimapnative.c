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
#include <stdlib.h>
#include "letters.h"

#define EXPORT __declspec(dllexport)
#define VSLOT(m) (offsetof(IDirect3DDevice8Vtbl, m) / sizeof(void *))

typedef HRESULT(__stdcall *Reset_t)(IDirect3DDevice8 *, D3DPRESENT_PARAMETERS *);
typedef HRESULT(__stdcall *Present_t)(IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(__stdcall *SetRT_t)(IDirect3DDevice8 *, IDirect3DSurface8 *, IDirect3DSurface8 *);
typedef HRESULT(__stdcall *EndScene_t)(IDirect3DDevice8 *);
typedef HRESULT(__stdcall *SetTex_t)(IDirect3DDevice8 *, DWORD, IDirect3DBaseTexture8 *);
typedef HRESULT(__stdcall *DPUP_t)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
typedef HRESULT(__stdcall *SetXf_t)(IDirect3DDevice8 *, D3DTRANSFORMSTATETYPE, const D3DMATRIX *);

enum { H_RESET, H_PRESENT, H_SETRT, H_ENDSCENE, H_SETTEX, H_DPUP, H_SETXF, NH };
static int g_vi[NH];                         /* each hook's vtable index */
static void *g_hookfn[NH][8];               /* each slot's hook, one function per instance */
#define MAXI 8
static void *g_stack[NH][MAXI];              /* per slot: the next pointer of each instance written into it */
static int g_top[NH];
static void **g_vtbl;
static IDirect3DDevice8 *g_dev;
static volatile int g_active;

/* Each instance of a hook is its own function and knows its place (inst): the top one does the work and calls the
 * function that was in the slot when it was written there; one further down (something hooked over it, and it was
 * uninstalled or written again on top) passes straight through to its own next. */
#define NEXT(T, h, ...) (((T)g_stack[h][inst])(__VA_ARGS__))
#define PASS(T, h, ...) do { if (!g_active || inst != g_top[h] - 1) return ((T)g_stack[h][inst])(__VA_ARGS__); } while (0)

/* --- settings (from the addon) ---------------------------------------------------------------------------------- */
static int g_on = 1, g_shape = 0;            /* shape: 0 square, 1 circle */
static float g_pad = 8, g_alpha = 1;         /* pad: canvas texels between the map and the window's edge */
static char g_title[32] = "Map";

/* --- the game's window textures, by size, format and a hash of level 0 (FNV-1a over its rows) -------------------
 * The game keeps the window pieces in two formats (compressed DXT1, or 16-bit A1R5G5B5, depending on how it is set
 * up): the same pictures, either is used. */
enum { T_BG, T_LINE, T_CORNER, T_SIDE, T_TITLE, T_ROUND, T_FONT, NT };
static const struct { int piece; UINT w, h; D3DFORMAT fmt; uint64_t hash; } WANT[] = {
    { T_BG, 128, 128, D3DFMT_DXT1, 0x3d6023f3590f0383ULL },        /* the striped background */
    { T_BG, 128, 128, D3DFMT_A1R5G5B5, 0xd5cc6d6417e10383ULL },
    { T_LINE, 32, 32, D3DFMT_DXT1, 0xd29b906f305dbe53ULL },        /* the silver lines along a window's top and bottom */
    { T_LINE, 32, 32, D3DFMT_A1R5G5B5, 0x0fb94660515fcf83ULL },
    { T_CORNER, 32, 32, D3DFMT_DXT1, 0xea0286fcad53b5afULL },      /* its corners */
    { T_CORNER, 32, 32, D3DFMT_A1R5G5B5, 0x836b52bae34b7883ULL },
    { T_SIDE, 32, 32, D3DFMT_DXT1, 0x457956d323db6a23ULL },        /* the faint lines down its sides */
    { T_SIDE, 32, 32, D3DFMT_A1R5G5B5, 0xd63cd9004b136383ULL },
    { T_TITLE, 256, 256, D3DFMT_DXT3, 0xc01d4de925c57886ULL },     /* the title letters' sheet */
    { T_ROUND, 64, 64, D3DFMT_DXT1, 0x70c3d41a703b40c4ULL },       /* the round buttons (the config pages') */
    { T_FONT, 256, 256, D3DFMT_DXT3, 0x82458ab4778b3364ULL },      /* the menu font (the round buttons' numbers) */
};
#define NWANT (sizeof WANT / sizeof WANT[0])
static IDirect3DBaseTexture8 *g_t[NT];       /* held (AddRef) once found */
#define NSEEN 512
static void *g_seen[NSEEN]; static int g_nseen;   /* textures of a wanted size already hashed and not wanted */

/* level 0's rows as stored: bytes in a row (of pixels, or of 4x4 blocks) and how many rows; 0 for other formats */
static int rows_of(D3DFORMAT f, UINT w, UINT h, UINT *rb, UINT *rows) {
    if (f == D3DFMT_DXT1 || f == D3DFMT_DXT3) { *rb = (w + 3) / 4 * (f == D3DFMT_DXT1 ? 8 : 16); *rows = (h + 3) / 4; return 1; }
    if (f == D3DFMT_A1R5G5B5 || f == D3DFMT_X1R5G5B5 || f == D3DFMT_R5G6B5 || f == D3DFMT_A4R4G4B4) { *rb = w * 2; *rows = h; return 1; }
    if (f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8) { *rb = w * 4; *rows = h; return 1; }
    return 0;
}
static uint64_t tex_hash(IDirect3DTexture8 *t, const D3DSURFACE_DESC *d) {
    UINT rb, rows;
    if (!rows_of(d->Format, d->Width, d->Height, &rb, &rows)) return 0;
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
/* the piece this is (-1: none), by size, format and hash */
static int piece_of(UINT w, UINT h, D3DFORMAT fmt, uint64_t hash) {
    for (unsigned k = 0; k < NWANT; k++) if (WANT[k].w == w && WANT[k].h == h && WANT[k].fmt == fmt && WANT[k].hash == hash) return WANT[k].piece;
    return -1;
}
/* for the replay tool: a texture standing in for one the test machine cannot create (DXT3 under Windows' own d3d8),
 * with the size, format and hash of the one it stands for */
static struct { void *t; UINT w, h; D3DFORMAT fmt; uint64_t hash; } g_alias[8]; static int g_nalias;
/* for the replay tool: learning the window from the game's windows off (to show a kept recipe) */
static int g_learn = 1;
EXPORT void mmn_test_learn(int on) { g_learn = on; }
EXPORT void mmn_test_alias(void *t, UINT w, UINT h, DWORD fmt, uint64_t hash) {
    if (g_nalias < 8) { g_alias[g_nalias].t = t; g_alias[g_nalias].w = w; g_alias[g_nalias].h = h; g_alias[g_nalias].fmt = fmt; g_alias[g_nalias++].hash = hash; }
}
/* A copy of each window piece, kept in the addon's folder once the game has drawn it (it is the game's: it stays on
 * this PC), so after a reload the window is drawn at once, before the game draws a window of its own. The copy is the
 * game's texture as it is, so anything that replaces the game's textures by their pixels (hdui) replaces it too. */
static char g_cache[MAX_PATH];
static void cache_path(int i, char *p, size_t n) { snprintf(p, n, "%s\\window%d.bin", g_cache, i); }
static void cache_save(int i, IDirect3DTexture8 *t) {
    if (!g_cache[0]) return;
    char p[MAX_PATH]; cache_path(i, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (f) { fclose(f); return; }
    D3DSURFACE_DESC d; D3DLOCKED_RECT lr; UINT rb, rows;
    if (FAILED(IDirect3DTexture8_GetLevelDesc(t, 0, &d)) || !rows_of(d.Format, d.Width, d.Height, &rb, &rows)) return;
    uint32_t hd[5] = { d.Width, d.Height, (uint32_t)d.Format, rb, rows };
    if (FAILED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, D3DLOCK_READONLY))) return;
    if ((f = fopen(p, "wb")) != NULL) {
        fwrite("MMNW", 1, 4, f); fwrite(hd, 4, 5, f);
        for (uint32_t y = 0; y < rows; y++) fwrite((const uint8_t *)lr.pBits + y * lr.Pitch, 1, rb, f);
        fclose(f);
    }
    IDirect3DTexture8_UnlockRect(t, 0);
}
static void cache_load(void) {
    for (int i = 0; i < NT; i++) {
        if (g_t[i]) continue;
        char p[MAX_PATH]; cache_path(i, p, sizeof p);
        FILE *f = fopen(p, "rb");
        if (!f) continue;
        char m[4]; uint32_t hd[5]; uint8_t *data = NULL; IDirect3DTexture8 *t = NULL; UINT rb, rows;
        if (fread(m, 1, 4, f) == 4 && !memcmp(m, "MMNW", 4) && fread(hd, 4, 5, f) == 5 &&
            rows_of((D3DFORMAT)hd[2], hd[0], hd[1], &rb, &rows) && rb == hd[3] && rows == hd[4] && rb * rows <= (1u << 20) &&
            (data = malloc(rb * rows)) != NULL && fread(data, 1, rb * rows, f) == rb * rows) {
            uint64_t h = 1469598103934665603ULL;
            for (uint32_t k = 0; k < rb * rows; k++) { h ^= data[k]; h *= 1099511628211ULL; }
            if (piece_of(hd[0], hd[1], (D3DFORMAT)hd[2], h) == i &&
                SUCCEEDED(IDirect3DDevice8_CreateTexture(g_dev, hd[0], hd[1], 1, 0, (D3DFORMAT)hd[2], D3DPOOL_MANAGED, &t))) {
                D3DLOCKED_RECT lr;
                if (SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) {
                    for (uint32_t y = 0; y < rows; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, data + y * rb, rb);
                    IDirect3DTexture8_UnlockRect(t, 0);
                    g_t[i] = (IDirect3DBaseTexture8 *)t;     /* (ours: released at uninstall like the game's) */
                } else IDirect3DTexture8_Release(t);
            }
        }
        free(data); fclose(f);
    }
}
static void identify(IDirect3DBaseTexture8 *b) {
    for (int i = 0; i < NT; i++) if (g_t[i] == b) return;
    for (int a = 0; a < g_nalias; a++) if (g_alias[a].t == b) {
        int i = piece_of(g_alias[a].w, g_alias[a].h, g_alias[a].fmt, g_alias[a].hash);
        if (i >= 0 && !g_t[i]) { g_t[i] = b; IDirect3DBaseTexture8_AddRef(b); }
        return;
    }
    for (int i = 0; i < g_nseen; i++) if (g_seen[i] == b) return;
    if (IDirect3DBaseTexture8_GetType(b) != D3DRTYPE_TEXTURE) return;
    IDirect3DTexture8 *t = (IDirect3DTexture8 *)b;
    D3DSURFACE_DESC d;
    if (FAILED(IDirect3DTexture8_GetLevelDesc(t, 0, &d))) return;
    int cand = 0;
    for (unsigned k = 0; k < NWANT; k++) if (!g_t[WANT[k].piece] && WANT[k].w == d.Width && WANT[k].h == d.Height && WANT[k].fmt == d.Format) cand = 1;
    if (!cand) return;
    int i = piece_of(d.Width, d.Height, d.Format, tex_hash(t, &d));
    if (i >= 0 && !g_t[i]) { g_t[i] = b; IDirect3DBaseTexture8_AddRef(b); cache_save(i, t); return; }
    g_seen[g_nseen++ % NSEEN] = b; if (g_nseen > NSEEN) g_nseen = NSEEN;
}

/* --- the plugin's draws, held from one frame and drawn in the next frame's canvas ---------------------------------- */
static const D3DRENDERSTATETYPE RS[] = { D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_SRCBLEND,
    D3DRS_DESTBLEND, D3DRS_CULLMODE, D3DRS_ALPHAREF, D3DRS_ALPHAFUNC, D3DRS_ALPHABLENDENABLE, D3DRS_FOGENABLE,
    D3DRS_LIGHTING, D3DRS_COLORWRITEENABLE, D3DRS_TEXTUREFACTOR, D3DRS_ZFUNC, D3DRS_BLENDOP };
static const D3DTEXTURESTAGESTATETYPE TSS[] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP,
    D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_TEXCOORDINDEX, D3DTSS_ADDRESSU, D3DTSS_ADDRESSV, D3DTSS_MAGFILTER,
    D3DTSS_MINFILTER, D3DTSS_MIPFILTER, D3DTSS_TEXTURETRANSFORMFLAGS };
#define NRS (sizeof RS / sizeof RS[0])
#define NTSS (sizeof TSS / sizeof TSS[0])
typedef struct { DWORD rs[NRS], tss[2][NTSS], s2op, fvf; IDirect3DBaseTexture8 *tex[2]; } states_t;
typedef struct { D3DPRIMITIVETYPE pt; UINT count, stride, off, bytes; states_t st; } rec_t;
#define MAXREC 768
#define RECBYTES (MAXREC * 4 * 40)
typedef struct { rec_t r[MAXREC]; uint8_t v[RECBYTES]; int n; UINT used; float map[4]; int have_map, map_rec; } frame_t;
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
    f->n = 0; f->used = 0; f->have_map = 0; f->map_rec = -1;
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

/* --- the window's recipe: how the game draws its windows in the window type it is set to ------------------------
 * Each window type has its own textures, colours and fades. The pieces are learned from the game's own windows as it
 * draws them (a background tiled 1:1, then lines along its top and bottom, four corners, two sides, and under a
 * title three pieces taken from the line), so the window follows the game's window type as soon as the game draws a
 * window of the new type. Until one has been seen (and saved), the recipe is window type 1's, measured from captures. */
typedef struct {
    IDirect3DBaseTexture8 *t;                /* (held) */
    float u0, v0, u1, v1;                    /* corners: their texture rectangle; lines and sides: the rows or columns */
    float du, dv;                            /* tiled pieces: texture per canvas texel along them */
    float w, h;                              /* size: a line's height, a side's width, a corner's size */
    DWORD c[4];                              /* vertex colours: top left, top right, bottom left, bottom right */
    DWORD src, dst, op;                      /* blending */
} rp_t;
enum { P_BG, P_TOP, P_BOT, P_TL, P_TR, P_BL, P_BR, P_SL, P_SR, P_GAP, NP };
typedef struct { rp_t p[NP]; DWORD letter; int have; } recipe_t;   /* have: bits of the pieces found */
static recipe_t g_rc;                        /* the window drawn with (from the game; or window type 1's) */
static int g_rc_learned;                     /* g_rc came from the game's windows (else type 1's, from g_t) */
#define NEED ((1 << P_BG) | (1 << P_TOP) | (1 << P_BOT) | (1 << P_TL) | (1 << P_TR) | (1 << P_BL) | (1 << P_BR))

/* the game's colours in window type 1 (alpha: 0x80 is opaque under modulate x2) */
#define C_BG_TOP   0x31414141u               /* the background fades in from its top */
#define C_BG_BOT   0x91808080u
#define C_LINE     0x61808080u
#define C_SIDE     0x0d808080u
#define C_NONE     0x00808080u
#define C_LETTER   0xc0808080u
static void rp_set(rp_t *p, IDirect3DBaseTexture8 *t, float u0, float v0, float u1, float v1, float du, float dv, float w, float h,
                   DWORD c0, DWORD c1, DWORD c2, DWORD c3, DWORD dst, DWORD op) {
    *p = (rp_t){ t, u0, v0, u1, v1, du, dv, w, h, { c0, c1, c2, c3 }, D3DBLEND_SRCALPHA, dst, op };
}
/* window type 1, from the textures found by their hashes (not held: g_t holds them) */
static int recipe_type1(recipe_t *r) {
    for (int i = 0; i < T_TITLE; i++) if (!g_t[i]) return 0;
    const float k = 1 / 32.0f;
    memset(r, 0, sizeof *r);
    rp_set(&r->p[P_BG], g_t[T_BG], 0, 0, 0, 0, 1 / 128.0f, 1 / 128.0f, 0, 0, C_BG_TOP, C_BG_TOP, C_BG_BOT, C_BG_BOT, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD);
    rp_set(&r->p[P_TOP], g_t[T_LINE], 0, k, 0, 6 * k, k, 0, 0, 5, C_LINE, C_LINE, C_LINE, C_LINE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_BOT], g_t[T_LINE], 0, 26 * k, 0, 31 * k, k, 0, 0, 5, C_LINE, C_LINE, C_LINE, C_LINE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_TL], g_t[T_CORNER], k, k, 25 * k, 25 * k, 0, 0, 24, 24, C_NONE, C_LINE, C_NONE, C_NONE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_TR], g_t[T_CORNER], 7 * k, k, 31 * k, 25 * k, 0, 0, 24, 24, C_LINE, C_NONE, C_NONE, C_NONE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_BL], g_t[T_CORNER], k, 7 * k, 25 * k, 31 * k, 0, 0, 24, 24, C_NONE, C_NONE, C_NONE, C_LINE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_BR], g_t[T_CORNER], 7 * k, 7 * k, 31 * k, 31 * k, 0, 0, 24, 24, C_NONE, C_NONE, C_LINE, C_NONE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_SL], g_t[T_SIDE], k, 0, 6 * k, 0, 0, k, 5, 0, C_NONE, C_SIDE, C_NONE, C_SIDE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_SR], g_t[T_SIDE], 26 * k, 0, 31 * k, 0, 0, k, 5, 0, C_SIDE, C_NONE, C_SIDE, C_NONE, D3DBLEND_ONE, D3DBLENDOP_ADD);
    rp_set(&r->p[P_GAP], g_t[T_LINE], 0, k, 0, 5 * k, k, 0, 0, 4, C_LINE, C_LINE, C_LINE, C_LINE, D3DBLEND_ONE, D3DBLENDOP_REVSUBTRACT);
    r->letter = C_LETTER;
    r->have = NEED | (1 << P_SL) | (1 << P_SR) | (1 << P_GAP);
    return 1;
}
static void recipe_release(recipe_t *r) {
    for (int i = 0; i < NP; i++) if (r->p[i].t) { IDirect3DBaseTexture8_Release(r->p[i].t); r->p[i].t = NULL; }
}
static void recipe_hold(recipe_t *r) { for (int i = 0; i < NP; i++) if (r->p[i].t) IDirect3DBaseTexture8_AddRef(r->p[i].t); }
/* the recipe to draw with now, or NULL */
static const recipe_t *recipe(void) {
    static recipe_t t1;
    if (g_rc_learned) return &g_rc;
    return recipe_type1(&t1) ? &t1 : NULL;
}

/* learning, from the game's own draws in the canvas: a background tiled 1:1 starts a window; the pieces on its edges
 * that follow are its frame */
static recipe_t g_lr;                        /* being learned (textures not held until kept) */
static float g_lw[4];                        /* its window */
static int g_lr_on, g_lr_done;               /* a window is being read; this frame has one complete */
static recipe_t g_lr_keep;                   /* the complete one this frame */
static void recipe_merge(recipe_t *n, const recipe_t *from);
static void learn_quad(IDirect3DDevice8 *d, IDirect3DBaseTexture8 *t, const vtx_t *q) {
    if (!t || IDirect3DBaseTexture8_GetType(t) != D3DRTYPE_TEXTURE) return;
    D3DSURFACE_DESC td;
    if (FAILED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &td))) return;
    float x0 = fminf(q[0].x, q[3].x), x1 = fmaxf(q[0].x, q[3].x), y0 = fminf(q[0].y, q[3].y), y1 = fmaxf(q[0].y, q[3].y);
    float w = x1 - x0, h = y1 - y0;
    const float e = 0.6f;
    DWORD src, dst, op;
    g_self++;
    IDirect3DDevice8_GetRenderState(d, D3DRS_SRCBLEND, &src); IDirect3DDevice8_GetRenderState(d, D3DRS_DESTBLEND, &dst);
    IDirect3DDevice8_GetRenderState(d, D3DRS_BLENDOP, &op);
    g_self--;
    DWORD c[4] = { q[0].c, q[1].c, q[2].c, q[3].c };
    /* a background: 128 texels square, tiled one texel to a canvas texel from its top left */
    if (td.Width == 128 && td.Height == 128 && w >= 48 && h >= 24 && fabsf(q[0].u) < 1e-4f && fabsf(q[0].v) < 1e-4f &&
        fabsf((q[3].u - q[0].u) - w / 128) < 0.05f && fabsf((q[3].v - q[0].v) - h / 128) < 0.05f && op == D3DBLENDOP_ADD) {
        memset(&g_lr, 0, sizeof g_lr);
        g_lw[0] = x0; g_lw[1] = y0; g_lw[2] = x1; g_lw[3] = y1; g_lr_on = 1;
        g_lr.p[P_BG] = (rp_t){ t, 0, 0, 0, 0, (q[3].u - q[0].u) / w, (q[3].v - q[0].v) / h, 0, 0, { c[0], c[1], c[2], c[3] }, src, dst, op };
        g_lr.have = 1 << P_BG;
        return;
    }
    if (!g_lr_on) return;
    float X0 = g_lw[0], Y0 = g_lw[1], X1 = g_lw[2], Y1 = g_lw[3];
    if (x0 < X0 - e || x1 > X1 + e || y0 < Y0 - e || y1 > Y1 + e) return;   /* (not this window's frame) */
    rp_t p = { t, q[0].u, q[0].v, q[3].u, q[3].v, 0, 0, w, h, { c[0], c[1], c[2], c[3] }, src, dst, op };
    int k = -1;
    if (op == D3DBLENDOP_REVSUBTRACT && fabsf(y0 - Y0) < e && h <= 8) {          /* under a title: the gap */
        if (!(g_lr.have & (1 << P_GAP)) || (c[0] >> 24) > (g_lr.p[P_GAP].c[0] >> 24)) {
            DWORD full = c[0]; for (int i = 1; i < 4; i++) if ((c[i] >> 24) > (full >> 24)) full = c[i];
            p.c[0] = p.c[1] = p.c[2] = p.c[3] = full; p.du = 1 / 32.0f; k = P_GAP;
        }
    } else if (td.Width == 256 && (g_lr.have & (1 << P_GAP)) && fabsf(y0 - Y0) < 12) {   /* the title's letters */
        g_lr.letter = c[0];
    } else if (op == D3DBLENDOP_ADD && h <= 8 && w > 24 && fabsf(x0 - (X0 + 24)) < e && fabsf(x1 - (X1 - 24)) < e) {
        p.du = (q[3].u - q[0].u) / w;
        if (fabsf(y0 - Y0) < e) k = P_TOP; else if (fabsf(y1 - Y1) < e) k = P_BOT;
    } else if (op == D3DBLENDOP_ADD && w >= 20 && w <= 28 && h >= 20 && h <= 28) {
        if (fabsf(x0 - X0) < e && fabsf(y0 - Y0) < e) k = P_TL;
        else if (fabsf(x1 - X1) < e && fabsf(y0 - Y0) < e) k = P_TR;
        else if (fabsf(x0 - X0) < e && fabsf(y1 - Y1) < e) k = P_BL;
        else if (fabsf(x1 - X1) < e && fabsf(y1 - Y1) < e) k = P_BR;
    } else if (op == D3DBLENDOP_ADD && w <= 8 && h > 0) {
        p.dv = (q[3].v - q[0].v) / h;
        if (fabsf(x0 - X0) < e) k = P_SL; else if (fabsf(x1 - X1) < e) k = P_SR;
    }
    if (k < 0) return;
    g_lr.p[k] = p; g_lr.have |= 1 << k;
    if ((g_lr.have & NEED) == NEED) {
        if (g_lr_done && g_lr_keep.p[P_BG].t == g_lr.p[P_BG].t) recipe_merge(&g_lr, &g_lr_keep);   /* (a short window: no sides) */
        g_lr_keep = g_lr; g_lr_done = 1;
    }   /* (the frame's last complete window, its title and
                                                                       * sides as they come: the game draws its own after ours) */
}
static void cache_save_recipe(const recipe_t *r);
/* pieces a window did not show (sides on a short window, a title's gap on an untitled one), from another of its kind */
static void recipe_merge(recipe_t *n, const recipe_t *from) {
    for (int i = 0; i < NP; i++) if (!(n->have & (1 << i)) && (from->have & (1 << i))) { n->p[i] = from->p[i]; n->have |= 1 << i; }
    if (!n->letter) n->letter = from->letter;
}
/* at the end of a frame: a window of another kind than the one drawn with becomes the recipe */
static void learn_frame(void) {
    if (g_lr_done) {
        recipe_t *n = &g_lr_keep;
        if (g_rc_learned && g_rc.p[P_BG].t == n->p[P_BG].t) recipe_merge(n, &g_rc);
        if (!n->letter) n->letter = C_LETTER;
        if (!(n->have & (1 << P_GAP))) { n->p[P_GAP] = n->p[P_TOP]; n->p[P_GAP].h = n->p[P_TOP].h - 1; n->p[P_GAP].op = D3DBLENDOP_REVSUBTRACT; }
        int same = g_rc_learned;
        same = same && g_rc.have == n->have;
        for (int i = 0; i < NP && same; i++) same = g_rc.p[i].t == n->p[i].t && !memcmp(g_rc.p[i].c, n->p[i].c, sizeof n->p[i].c);
        if (!same) {
            recipe_hold(n);
            if (g_rc_learned) recipe_release(&g_rc);
            g_rc = *n; g_rc_learned = 1;
            cache_save_recipe(&g_rc);
        }
    }
    g_lr_on = g_lr_done = 0;
}

/* the recipe kept in the addon's folder (window.bin: its textures, the game's, and its numbers), so after a reload the
 * window is drawn in the window type last seen, at once */
static void cache_save_recipe(const recipe_t *r) {
    if (!g_cache[0]) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\window.bin", g_cache);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fwrite("MMNR", 1, 4, f);
    for (int i = 0; i < NP; i++) {
        const rp_t *q = &r->p[i];
        uint32_t hd[5] = { 0 }; D3DSURFACE_DESC d; D3DLOCKED_RECT lr; UINT rb = 0, rows = 0;
        IDirect3DTexture8 *t = (IDirect3DTexture8 *)q->t;
        int ok = t && SUCCEEDED(IDirect3DTexture8_GetLevelDesc(t, 0, &d)) && rows_of(d.Format, d.Width, d.Height, &rb, &rows) &&
                 SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, D3DLOCK_READONLY));
        if (ok) { hd[0] = d.Width; hd[1] = d.Height; hd[2] = d.Format; hd[3] = rb; hd[4] = rows; }
        fwrite(hd, 4, 5, f);
        if (ok) { for (UINT y = 0; y < rows; y++) fwrite((const uint8_t *)lr.pBits + y * lr.Pitch, 1, rb, f); IDirect3DTexture8_UnlockRect(t, 0); }
        float fl[8] = { q->u0, q->v0, q->u1, q->v1, q->du, q->dv, q->w, q->h };
        uint32_t dw[7] = { q->c[0], q->c[1], q->c[2], q->c[3], q->src, q->dst, q->op };
        fwrite(fl, 4, 8, f); fwrite(dw, 4, 7, f);
    }
    uint32_t tail[2] = { r->letter, (uint32_t)r->have };
    fwrite(tail, 4, 2, f);
    fclose(f);
}
static void cache_load_recipe(void) {
    if (!g_cache[0] || g_rc_learned) return;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\window.bin", g_cache);
    FILE *f = fopen(p, "rb");
    if (!f) return;
    recipe_t r; memset(&r, 0, sizeof r);
    char m[4]; int ok = fread(m, 1, 4, f) == 4 && !memcmp(m, "MMNR", 4);
    IDirect3DTexture8 *made[NP] = { 0 }; uint32_t key[NP][5] = { { 0 } };   /* (pieces sharing a texture share one) */
    for (int i = 0; i < NP && ok; i++) {
        uint32_t hd[5]; UINT rb, rows;
        ok = fread(hd, 4, 5, f) == 5;
        if (ok && hd[0]) {
            ok = rows_of((D3DFORMAT)hd[2], hd[0], hd[1], &rb, &rows) && rb == hd[3] && rows == hd[4] && rb * rows <= (1u << 20);
            uint8_t *data = ok ? malloc(rb * rows) : NULL;
            ok = ok && data && fread(data, 1, rb * rows, f) == rb * rows;
            int same = -1;
            for (int j = 0; j < i && ok; j++) if (made[j] && !memcmp(key[j], hd, sizeof hd) && r.p[j].t) {
                /* (the same texture as an earlier piece, if its pixels are the same) */
                D3DLOCKED_RECT lr;
                if (SUCCEEDED(IDirect3DTexture8_LockRect(made[j], 0, &lr, NULL, D3DLOCK_READONLY))) {
                    int eq = 1;
                    for (UINT y = 0; y < rows && eq; y++) eq = !memcmp((const uint8_t *)lr.pBits + y * lr.Pitch, data + y * rb, rb);
                    IDirect3DTexture8_UnlockRect(made[j], 0);
                    if (eq) same = j;
                }
            }
            IDirect3DTexture8 *t = NULL;
            if (ok && same >= 0) { t = made[same]; IDirect3DTexture8_AddRef(t); }
            else if (ok && SUCCEEDED(IDirect3DDevice8_CreateTexture(g_dev, hd[0], hd[1], 1, 0, (D3DFORMAT)hd[2], D3DPOOL_MANAGED, &t))) {
                D3DLOCKED_RECT lr;
                if (SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) {
                    for (UINT y = 0; y < rows; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, data + y * rb, rb);
                    IDirect3DTexture8_UnlockRect(t, 0);
                } else { IDirect3DTexture8_Release(t); t = NULL; ok = 0; }
            }
            free(data);
            made[i] = t; memcpy(key[i], hd, sizeof hd);
            r.p[i].t = (IDirect3DBaseTexture8 *)t;
        }
        float fl[8]; uint32_t dw[7];
        ok = ok && fread(fl, 4, 8, f) == 8 && fread(dw, 4, 7, f) == 7;
        if (ok) {
            rp_t *q = &r.p[i];
            q->u0 = fl[0]; q->v0 = fl[1]; q->u1 = fl[2]; q->v1 = fl[3]; q->du = fl[4]; q->dv = fl[5]; q->w = fl[6]; q->h = fl[7];
            for (int c = 0; c < 4; c++) q->c[c] = dw[c];
            q->src = dw[4]; q->dst = dw[5]; q->op = dw[6];
        }
    }
    uint32_t tail[2];
    ok = ok && fread(tail, 4, 2, f) == 2 && (tail[1] & NEED) == NEED;
    fclose(f);
    if (!ok) { recipe_release(&r); return; }
    r.letter = tail[0]; r.have = tail[1];
    g_rc = r; g_rc_learned = 1;                  /* (its textures: held by the recipe) */
}

static DWORD lerp_col(DWORD a, DWORD b, float t) {
    DWORD o = 0;
    for (int s = 0; s < 32; s += 8) { float x = ((a >> s) & 255) + (((b >> s) & 255) - (float)((a >> s) & 255)) * t; o |= (DWORD)(x + 0.5f) << s; }
    return o;
}
static DWORD bilerp(const DWORD c[4], float tx, float ty) { return lerp_col(lerp_col(c[0], c[1], tx), lerp_col(c[2], c[3], tx), ty); }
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
 * (a straight line, or the circle's top) and the pieces follow it */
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
static float g_ey, g_ecx, g_er;              /* the edge the title's line follows */
static float flat_edge(float x, float *nx, float *ny) { (void)x; *nx = 0; *ny = 1; return g_ey; }
static float ring_edge(float x, float *nx, float *ny) {
    float dx = x - g_ecx, dy = sqrtf(fmaxf(g_er * g_er - dx * dx, 0));
    *nx = -dx / g_er; *ny = dy / g_er;
    return g_ey + (g_er - dy);
}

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
        if (!(r->have & (1 << (s ? P_SR : P_SL)))) continue;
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

enum { NSEG = 120 };
static void window_circle(const recipe_t *r, float cx, float cy, float rin, float R) {
    const rp_t *b = &r->p[P_BG];
    ui_states(0); blend(b);
    vtx_t v[2 * NSEG + 2];
    for (int i = 0; i <= NSEG; i++) {
        float a = i * 6.2831853f / NSEG, s = sinf(a), c = cosf(a);
        float xo = cx + R * s, yo = cy - R * c, xi = cx + rin * s, yi = cy - rin * c;
        v[2 * i] = (vtx_t){ xo, yo, 0, 1, col(bilerp(b->c, (xo - (cx - R)) / (2 * R), (yo - (cy - R)) / (2 * R))), (xo - (cx - R)) * b->du, (yo - (cy - R)) * b->dv };
        v[2 * i + 1] = (vtx_t){ xi, yi, 0, 1, col(bilerp(b->c, (xi - (cx - R)) / (2 * R), (yi - (cy - R)) / (2 * R))), (xi - (cx - R)) * b->du, (yi - (cy - R)) * b->dv };
    }
    strip(v, 2 * NSEG + 2);
}
static void trim_circle(const recipe_t *r, float cx, float cy, float R) {
    const rp_t *t = &r->p[P_TOP];
    ui_states(1); blend(t);
    vtx_t v[2 * NSEG + 2];
    for (int i = 0; i <= NSEG; i++) {
        float a = i * 6.2831853f / NSEG, s = sinf(a), c = cosf(a), u = R * a * t->du;
        v[2 * i] = (vtx_t){ cx + R * s, cy - R * c, 0, 1, col(t->c[0]), u, t->v0 };
        v[2 * i + 1] = (vtx_t){ cx + (R - t->h) * s, cy - (R - t->h) * c, 0, 1, col(t->c[0]), u, t->v1 };
    }
    strip(v, 2 * NSEG + 2);
    if (g_title[0] && g_t[T_TITLE]) {
        float w = title_width(), t0 = floorf(cx - w / 2) + 0.5f;
        g_ey = cy - R; g_ecx = cx; g_er = R;
        title_pieces(r, t0, t0 + w, ring_edge);
        title_letters(r, t0, cy - R + t->h);
    }
}

/* --- the map, drawn again here -----------------------------------------------------------------------------------
 * The plugin's map draw is a quad of two textures: the map (uv0) and the mask (uv1, 0..1 over the mask). From it the
 * part of the map the plugin shows is known as a mapping from the screen to the map texture, whatever the plugin
 * turned or scaled; minimapnative draws that map again, in its own place and size, cropped to its own shape (a
 * square with rounded corners, or a circle) that never turns: turning the map turns it behind the crop. */
static float g_lx, g_ly, g_lsize;           /* where the map goes, canvas texels (size 0: where the plugin has it) */
static float g_radius, g_border_w, g_vignette;
static int g_turn, g_turn_flip;              /* the map turned to the camera's facing (and, if it shows mirrored, the other way) */
static float g_fwd[2] = { 0, 1 };
static int g_view_seen;                      /* this frame's camera view has been read */            /* the camera's facing on the ground: x, z of the view's third column */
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
static void outline(float cx, float cy, float h, float rr, float d, float o[NOUT][2]) {
    static const float SX[4] = { 1, -1, -1, 1 }, SY[4] = { 1, 1, -1, -1 };
    float rad = fmaxf(rr - d, 0), off = h - d - rad;
    int n = 0;
    for (int c = 0; c < 4; c++) for (int k = 0; k <= KC; k++) {
        float a = (c * 90 + k * 90.0f / KC) * 0.01745329f;
        o[n][0] = cx + SX[c] * off + rad * cosf(a); o[n][1] = cy + SY[c] * off + rad * sinf(a); n++;
    }
}
/* how far a point is outside the crop (negative inside) */
static float crop_dist(float x, float y, float cx, float cy, float h, float rr) {
    float qx = fabsf(x - cx) - (h - rr), qy = fabsf(y - cy) - (h - rr);
    return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - rr;
}

typedef struct { float cx, cy, h, rr; float pcx, pcy, k, c, s; } place_t;   /* ours; the plugin's middle; plugin per ours;
                                                                                * the turn (cos, sin: clockwise on screen) */
static void map_vertex(mvtx_t *o, float x, float y, const maff_t *m, const place_t *p, DWORD c) {
    float dx = x - p->cx, dy = y - p->cy;                       /* the same spot on the plugin's map (turned) */
    float px = p->pcx + (dx * p->c - dy * p->s) * p->k, py = p->pcy + (dx * p->s + dy * p->c) * p->k;
    *o = (mvtx_t){ x, y, 0, 1, c, maff(m, 0, px, py), maff(m, 1, px, py), 0.5f, 0.5f };   /* (the mask's white middle) */
}
static DWORD with_alpha(DWORD c, float a) { DWORD x = (DWORD)((c >> 24) * a + 0.5f); return (x > 255 ? 255 : x) << 24 | (c & 0xffffff); }
static void draw_map(const rec_t *r, const uint8_t *v, const maff_t *m, const place_t *p) {
    DWORD c = ((const mvtx_t *)v)->c;
    float o[NOUT][2], e[NOUT][2];
    outline(p->cx, p->cy, p->h, p->rr, 0, o);
    outline(p->cx, p->cy, p->h, p->rr, -0.75f, e);             /* (a soft edge, three quarters of a texel) */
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
    outline(p->cx, p->cy, p->h, p->rr, d0, a); outline(p->cx, p->cy, p->h, p->rr, d1, b);
    vtx_t s[2 * NOUT + 2];
    for (int i = 0; i <= NOUT; i++) {
        s[2 * i] = (vtx_t){ a[i % NOUT][0], a[i % NOUT][1], 0, 1, col(c0), 0, 0 };
        s[2 * i + 1] = (vtx_t){ b[i % NOUT][0], b[i % NOUT][1], 0, 1, col(c1), 0, 0 };
    }
    strip(s, 2 * NOUT + 2);
}
/* the vignette: darker toward the crop's edge, over a third of the way in */
static void vignette(const place_t *p) {
    float w = p->h * 0.35f;
    enum { N = 6 };
    for (int i = 0; i < N; i++) {
        float t0 = i / (float)N, t1 = (i + 1) / (float)N;
        float a0 = g_vignette * (1 - t0) * (1 - t0), a1 = g_vignette * (1 - t1) * (1 - t1);
        band(p, t0 * w, t1 * w, (DWORD)(a0 * 255 + 0.5f) << 24, (DWORD)(a1 * 255 + 0.5f) << 24);
    }
}
static void border(const place_t *p) {
    band(p, 0.25f, -g_border_w, g_border, g_border);
    band(p, -g_border_w, -g_border_w - 0.75f, g_border, g_border & 0xffffff);
}

/* the dots and the arrow: moved with the map (the plugin's middle to ours, the plugin's scale to ours), each keeping
 * its size; one whose middle is outside the crop is not drawn, nor the plugin's frame (ours is drawn instead) */
static void draw_marks(const frame_t *f, float sx, float sy, const place_t *p) {
    static uint8_t buf[4 * 64 * 40];
    for (int i = 0; i < f->n; i++) {
        const rec_t *r = &f->r[i];
        if (i == f->map_rec || r->bytes > sizeof buf || r->stride < 8) continue;
        memcpy(buf, f->v + r->off, r->bytes);
        UINT nv = r->bytes / r->stride;
        float mx = 0, my = 0, x0 = 1e9f, x1 = -1e9f;
        for (UINT o = 0; o < r->bytes; o += r->stride) { float *q = (float *)(buf + o); q[0] /= sx; q[1] /= sy; mx += q[0]; my += q[1];
            x0 = fminf(x0, q[0]); x1 = fmaxf(x1, q[0]); }
        mx /= nv; my /= nv;
        if (x1 - x0 > p->k * p->h) continue;               /* (larger than half the map: the plugin's frame, not a mark) */
        float ox = (mx - p->pcx) / p->k, oy = (my - p->pcy) / p->k;   /* (turned back: the map turns, so do they) */
        float nx = p->cx + ox * p->c + oy * p->s, ny = p->cy - ox * p->s + oy * p->c;
        if (crop_dist(nx, ny, p->cx, p->cy, p->h, p->rr) > 0) continue;
        for (UINT o = 0; o < r->bytes; o += r->stride) {
            float *q = (float *)(buf + o), dx = q[0] - mx, dy = q[1] - my;
            q[0] = nx + dx * p->c + dy * p->s; q[1] = ny - dx * p->s + dy * p->c;
        }
        states_set(&r->st);
        IDirect3DDevice8_DrawPrimitiveUP(g_dev, r->pt, r->count, buf, r->stride);
        g_stats[1]++;
    }
}

#include "soundwatch.h"
#include "dat.h"
#include "buttons.h"

/* our draws in the canvas: the window, the map in it, the window's lines and title over its edge */
static void draw_ours(void) {
    const frame_t *f = &g_fr[g_cur ^ 1];
    if (!g_on || !f->have_map || f->map_rec < 0 || !g_cw || !g_bbw) return;
    float sx = g_bbw / (float)g_cw, sy = g_bbh / (float)g_ch;
    const rec_t *mr = &f->r[f->map_rec];
    const uint8_t *mv = f->v + mr->off;
    maff_t m; place_t p; float psize;
    if (mr->stride != sizeof(mvtx_t) || !map_affine(mv, mr->stride, sx, sy, &m) || !mask_place(&m, &p.pcx, &p.pcy, &psize) || psize < 1) return;
    float size = g_lsize > 0 ? g_lsize : psize;
    p.cx = g_lsize > 0 ? g_lx + size / 2 : p.pcx; p.cy = g_lsize > 0 ? g_ly + size / 2 : p.pcy;
    p.h = size / 2; p.k = psize / size;
    /* the window as visible as the map: whoever fades the map (the addon's rules, the plugin, another addon), the
     * window fades with it */
    float keep_alpha = g_alpha;
    g_alpha *= (((const mvtx_t *)mv)->c >> 24) / 255.0f;
    float turn = g_turn ? atan2f(g_fwd[0], g_fwd[1]) : 0;      /* camera: its facing up (measured: +x east, +z north) */
    if (g_turn_flip) turn = -turn;
    p.c = cosf(turn); p.s = sinf(turn);
    p.rr = g_shape ? p.h : fminf(fmaxf(g_radius, 0), p.h);
    g_self++;
    states_t keep; states_get(&keep);
    const recipe_t *rc = recipe();
    int win = g_alpha > 0.004f && rc != NULL;
    float mx0 = p.cx - p.h, my0 = p.cy - p.h, mx1 = p.cx + p.h, my1 = p.cy + p.h;
    float X0 = floorf(mx0 - g_pad) + 0.5f, Y0 = floorf(my0 - g_pad) + 0.5f, X1 = ceilf(mx1 + g_pad) - 0.5f, Y1 = ceilf(my1 + g_pad) - 0.5f;
    float R = p.h + g_pad;
    /* the zoom buttons at the bottom right: below the map in the square (the window grows to hold them), in the
     * circle's bounding corner */
    int btns = g_btn_on && g_t[T_ROUND] && g_t[T_FONT];
    if (btns) {
        if (!g_shape) Y1 += BTN_ROOM;
        float bx = (g_shape ? p.cx + R : X1) - 8 - BTN, by = (g_shape ? p.cy + R : Y1) - 7 - BTN;
        g_btn[1].x = bx + 2; g_btn[1].y = by + 2; g_btn[0].x = bx + 2 - BTN_STEP; g_btn[0].y = by + 2;
        g_btn_k[0] = sx; g_btn_k[1] = sy;
    }
    if (win) { if (g_shape) window_circle(rc, p.cx, p.cy, p.h - 0.5f, R); else window_square(rc, X0, Y0, X1, Y1); }
    draw_map(mr, mv, &m, &p);
    if (g_vignette > 0.004f) { flat_states(); vignette(&p); }
    if ((g_border >> 24) && g_border_w > 0) { flat_states(); border(&p); }
    draw_marks(f, sx, sy, &p);
    if (win) { if (g_shape) trim_circle(rc, p.cx, p.cy, R); else trim_square(rc, X0, Y0, X1, Y1); g_stats[3]++; }
    if (btns && win) draw_buttons(); else g_btn_shown = 0;
    states_set(&keep); states_release(&keep);
    g_alpha = keep_alpha;
    g_stats[0]++;
    g_self--;
}

/* --- hooks ------------------------------------------------------------------------------------------------------ */
static HRESULT hk_SetTexture_(int inst, IDirect3DDevice8 *self, DWORD stage, IDirect3DBaseTexture8 *t) {
    PASS(SetTex_t, H_SETTEX, self, stage, t);
    if (!g_self && stage == 0) { g_tex0 = t; if (t) identify(t); }
    return NEXT(SetTex_t, H_SETTEX, self, stage, t);
}
static HRESULT hk_SetRenderTarget_(int inst, IDirect3DDevice8 *self, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) {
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
static HRESULT hk_DrawPrimitiveUP_(int inst, IDirect3DDevice8 *self, D3DPRIMITIVETYPE pt, UINT count, const void *v, UINT stride) {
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
    /* the game's own windows: how they are drawn in the window type it is set to */
    if (g_learn && !g_rt_bb && pt == D3DPT_TRIANGLESTRIP && count == 2 && stride == sizeof(vtx_t)) learn_quad(self, g_tex0, (const vtx_t *)v);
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
            if (f->map_rec < 0 && stride == 36 && pt == D3DPT_TRIANGLESTRIP && count == 2) f->map_rec = f->n;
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
/* the camera: the game's view transform, for its facing */
static HRESULT hk_SetTransform_(int inst, IDirect3DDevice8 *self, D3DTRANSFORMSTATETYPE st, const D3DMATRIX *m) {
    PASS(SetXf_t, H_SETXF, self, st, m);
    /* (the first view of a frame is the camera's; the game also sets another for its shadows, and identities) */
    if (!g_self && !g_view_seen && st == D3DTS_VIEW && m && (m->_13 != 0 || m->_33 != 0) && !(m->_11 == 1 && m->_33 == 1)) {
        g_fwd[0] = -m->_13; g_fwd[1] = -m->_33; g_view_seen = 1;   /* (the game's view looks down -z) */
    }
    return NEXT(SetXf_t, H_SETXF, self, st, m);
}
static HRESULT hk_EndScene_(int inst, IDirect3DDevice8 *self) {
    PASS(EndScene_t, H_ENDSCENE, self);
    g_plugin = 0;
    return NEXT(EndScene_t, H_ENDSCENE, self);
}
/* Something that hooks the device after us (hdui loaded or reloaded after minimapnative) would see the game's calls
 * first and change them (its canvas, its textures) before we do. So once a frame, any slot no longer ours gets our
 * hook on top again; what was there becomes our next, and our older instance further down passes straight through
 * (see PASS). hdui is made for this: under a later hook it keeps working, and unloaded it stays in place doing
 * nothing. */
static void put(int h, void *fn);
static void stay_on_top(void) {
    if (!g_active) return;
    for (int h = 0; h < NH; h++)
        if (g_vtbl[g_vi[h]] != g_hookfn[h][g_top[h] - 1] && g_top[h] < MAXI) { g_stack[h][g_top[h]] = g_vtbl[g_vi[h]]; put(h, g_hookfn[h][g_top[h]]); g_top[h]++; }
}
static HRESULT hk_Present_(int inst, IDirect3DDevice8 *self, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) {
    PASS(Present_t, H_PRESENT, self, a, b, w, r);
    g_cur ^= 1; frame_clear(&g_fr[g_cur]);       /* this frame's held draws are drawn in the next */
    learn_frame();
    g_drawn = 0; g_plugin = 0; g_view_seen = 0;
    HRESULT hr = NEXT(Present_t, H_PRESENT, self, a, b, w, r);
    stay_on_top();
    return hr;
}
static void release_all(void) {
    frame_clear(&g_fr[0]); frame_clear(&g_fr[1]);
}
static HRESULT hk_Reset_(int inst, IDirect3DDevice8 *self, D3DPRESENT_PARAMETERS *pp) {
    PASS(Reset_t, H_RESET, self, pp);
    release_all(); g_cw = g_ch = 0; g_drawn = 0; g_plugin = 0; g_nseen = 0;
    HRESULT r = NEXT(Reset_t, H_RESET, self, pp);
    read_bb();
    return r;
}

/* the hooks' instances: hk_<name>_<n> is instance n */
#define INST(n)     static HRESULT __stdcall hk_SetTexture_##n(IDirect3DDevice8 *d, DWORD s, IDirect3DBaseTexture8 *t) { return hk_SetTexture_(n, d, s, t); }     static HRESULT __stdcall hk_SetRenderTarget_##n(IDirect3DDevice8 *d, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) { return hk_SetRenderTarget_(n, d, rt, z); }     static HRESULT __stdcall hk_DrawPrimitiveUP_##n(IDirect3DDevice8 *d, D3DPRIMITIVETYPE pt, UINT c, const void *v, UINT st) { return hk_DrawPrimitiveUP_(n, d, pt, c, v, st); }     static HRESULT __stdcall hk_SetTransform_##n(IDirect3DDevice8 *d, D3DTRANSFORMSTATETYPE st, const D3DMATRIX *m) { return hk_SetTransform_(n, d, st, m); }     static HRESULT __stdcall hk_EndScene_##n(IDirect3DDevice8 *d) { return hk_EndScene_(n, d); }     static HRESULT __stdcall hk_Present_##n(IDirect3DDevice8 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { return hk_Present_(n, d, a, b, w, r); }     static HRESULT __stdcall hk_Reset_##n(IDirect3DDevice8 *d, D3DPRESENT_PARAMETERS *pp) { return hk_Reset_(n, d, pp); }
INST(0) INST(1) INST(2) INST(3) INST(4) INST(5) INST(6) INST(7)
#define FILL(h, name) do { g_hookfn[h][0] = name##_0; g_hookfn[h][1] = name##_1; g_hookfn[h][2] = name##_2; g_hookfn[h][3] = name##_3;     g_hookfn[h][4] = name##_4; g_hookfn[h][5] = name##_5; g_hookfn[h][6] = name##_6; g_hookfn[h][7] = name##_7; } while (0)

/* --- install ---------------------------------------------------------------------------------------------------- */
static void put(int h, void *fn) {
    DWORD old; void **p = &g_vtbl[g_vi[h]];
    VirtualProtect(p, sizeof *p, PAGE_EXECUTE_READWRITE, &old); *p = fn; VirtualProtect(p, sizeof *p, old, &old);
}
EXPORT int mmn_install(void *dev) {
    if (!dev) return 1;
    if (g_active) return 0;
    /* stay loaded for the life of the game: when something hooks the device after us, uninstalling leaves our hooks in
     * its chain as pass-throughs, so this code must outlive the addon (unloaded, the next frame calls freed memory) */
    HMODULE self;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)mmn_install, &self);
    g_dev = dev; g_vtbl = *(void ***)dev;
    g_vi[H_RESET] = VSLOT(Reset); g_vi[H_PRESENT] = VSLOT(Present); g_vi[H_SETRT] = VSLOT(SetRenderTarget);
    g_vi[H_ENDSCENE] = VSLOT(EndScene); g_vi[H_SETTEX] = VSLOT(SetTexture); g_vi[H_DPUP] = VSLOT(DrawPrimitiveUP);
    g_vi[H_SETXF] = VSLOT(SetTransform);
    FILL(H_RESET, hk_Reset); FILL(H_PRESENT, hk_Present); FILL(H_SETRT, hk_SetRenderTarget); FILL(H_ENDSCENE, hk_EndScene);
    FILL(H_SETTEX, hk_SetTexture); FILL(H_DPUP, hk_DrawPrimitiveUP); FILL(H_SETXF, hk_SetTransform);
    for (int h = 0; h < NH; h++) if (g_top[h] >= MAXI) return 2;
    for (int h = 0; h < NH; h++) { g_stack[h][g_top[h]] = g_vtbl[g_vi[h]]; put(h, g_hookfn[h][g_top[h]]); g_top[h]++; }
    g_fr[0].map_rec = g_fr[1].map_rec = -1;
    sound_hook(1);                               /* (the game's click known when it plays it) */
    g_active = 1;
    read_bb();
    return 0;
}
/* 1: removed; 0: something hooked over us, so we stay in its chain passing through */
EXPORT int mmn_uninstall(void) {
    if (!g_active) return 1;
    sound_hook(0); sound_forget(); dat_free();
    g_active = 0;
    int clean = 1;
    for (int h = 0; h < NH; h++) {
        if (g_vtbl[g_vi[h]] == g_hookfn[h][g_top[h] - 1]) { g_top[h]--; put(h, g_stack[h][g_top[h]]); }
        else clean = 0;
    }
    release_all();
    for (int i = 0; i < NT; i++) if (g_t[i]) { IDirect3DBaseTexture8_Release(g_t[i]); g_t[i] = NULL; }
    if (g_rc_learned) { recipe_release(&g_rc); g_rc_learned = 0; }
    g_nseen = 0;
    return clean;
}
/* on: hold the plugin's draws and draw them (and the window) in the canvas; shape 0 square, 1 circle; pad in canvas
 * texels; alpha 0..1 (the window's fade); title in the game's title letters ("" for none) */
EXPORT void mmn_config(int on, int shape, float pad, float alpha, const char *title) {
    g_on = on; g_shape = shape; g_pad = pad < 0 ? 0 : pad; g_alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    snprintf(g_title, sizeof g_title, "%s", title ? title : "");
}
/* the folder the window pieces are kept in (the addon's): copies found there are used at once, and pieces the game
 * draws later are saved there */
EXPORT void mmn_cache(const char *dir) {
    snprintf(g_cache, sizeof g_cache, "%s", dir ? dir : "");
    if (g_active) { cache_load(); cache_load_recipe(); }
}
/* where the map goes, in canvas texels (the game's interface units): its left, top and size (size 0: where and as
 * large as the plugin draws it) */
EXPORT void mmn_layout(float x, float y, float size) { g_lx = x; g_ly = y; g_lsize = size; }
/* turn: 0 as the plugin draws it (north up, or the plugin's own turn with the character), 1 to the camera's facing;
 * flip: the other way round */
EXPORT void mmn_turn(int turn, int flip) { g_turn = turn; g_turn_flip = flip; }
/* the map's look: corner radius (square; texels), a border (ARGB, alpha 0 for none; width in texels), and the
 * vignette's strength (0..1) */
EXPORT void mmn_style(float radius, DWORD border, float border_w, float vignette) {
    g_radius = radius; g_border = border; g_border_w = border_w; g_vignette = vignette < 0 ? 0 : vignette > 1 ? 1 : vignette;
}
/* [0] the game's textures found (bits: background, line, corner, side, title sheet), [1..4] the map on screen
 * (x0, y0, x1, y1), [5..6] the canvas, [7] frames drawn, [8] draws replayed, [9] draws held, [10] windows drawn,
 * [11..12] the back buffer, [13] the window learned from the game's (1) or type 1's (0), [14] its background's
 * top-left colour, [15] the pieces it has (bits) */
/* out: n doubles, the caller's room (no more than n are written, whatever is added here); returns how many there are */
#define NSTATUS 16
EXPORT int mmn_status(double *out, int n) {
    double o[NSTATUS];
    int bits = 0;
    for (int i = 0; i < NT; i++) if (g_t[i]) bits |= 1 << i;
    const frame_t *f = &g_fr[g_cur ^ 1];
    o[0] = bits;
    for (int i = 0; i < 4; i++) o[1 + i] = f->have_map ? f->map[i] : 0;
    o[5] = g_cw; o[6] = g_ch;
    for (int i = 0; i < 4; i++) o[7 + i] = g_stats[i];
    o[11] = g_bbw; o[12] = g_bbh;
    o[13] = g_rc_learned; o[14] = g_rc_learned ? g_rc.p[P_BG].c[0] : 0; o[15] = g_rc_learned ? g_rc.have : 0;
    for (int i = 0; i < n && i < NSTATUS; i++) out[i] = o[i];
    return NSTATUS;
}
