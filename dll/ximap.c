/* ximap - Ashita's Minimap plugin (atom0s) drawn as part of FINAL FANTASY XI's own interface.
 *
 * The game draws its whole interface into a small render target (the menu canvas, 1010x568 here): first a copy of the
 * 3D scene, then every window; then it copies the canvas onto the screen. The Minimap plugin draws its map, dots and
 * arrow afterwards, straight onto the screen, so it sits on top of every game window.
 *
 * This DLL patches the game device's vtable and
 *   - keeps the plugin's draws off the screen: from its map draw (a strip of two textures, the map and its mask) to
 *     the end of that scene, every screen-space draw is held instead of drawn;
 *   - draws them in the next frame's canvas, right after the scene copy, so every game window is drawn over the map;
 *   - around the map, draws a window of the game's own kind, in the window type the game is set to, the way the game
 *     draws its windows: background, corners, lines and side pieces, and a title in the game's title letters, with
 *     the game's states and vertex colours (measured from frame captures of the game's windows). It is part of the
 *     canvas, so it is the size the game's interface is, and a larger map makes a larger window, not larger lines and
 *     letters.
 * The window's textures are read from the game's own files (dat.h) as the bytes the game uploads; the window type is
 * found by comparing the game's windows' background with the eight read. Anything else that changes the game's
 * textures or canvas (hdui) sees these draws as the game's own: hdui draws the window in HD, and the map at its
 * canvas' resolution.
 *
 * Chaining: each slot keeps the pointer that was in it (another hook, or d3d8's own) and calls it, once, at install.
 * Uninstall puts it back only while the slot still points here; otherwise this stays in that chain as a hop: its
 * function's first bytes become a jump straight to the next (no work of ours a call). A hop of ours that is on top
 * again (what was over it gone) is taken out whenever we install or uninstall, and a newly loaded copy asks the older
 * copies still loaded to take theirs out the same way (xm_unwind), so reloads do not pile up in the draw path.
 * Under hooks that speak our addons' shared protocol (hdui 0.12.8+, xiperf, and ours: xi_chain_next, xi_chain_relink)
 * we leave the chain altogether: the hook that calls ours is told to call what ours calls. Only where the walk down
 * the chain meets a hook without it does ours stay, as a hop. Our own draws go through the device's vtable (the top of the chain) like any other call, and pass our
 * hooks by g_self; what the game set is asked of the device the same way (game_rt, game_tex0). So whatever is hooked
 * above or below (hdui, in either order) sees the same, and the load order does not matter.
 * The drawing's state lives on the game's render thread; the sound hooks run on the game's sound threads, and what they
 * share with the buttons' sounds is guarded (soundwatch.h). */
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
typedef struct { float x, y, z, rhw; DWORD c; float u, v; } vtx_t;   /* the game's interface vertices */
#include "font0.h"

typedef HRESULT(__stdcall *Reset_t)(IDirect3DDevice8 *, D3DPRESENT_PARAMETERS *);
typedef HRESULT(__stdcall *Present_t)(IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(__stdcall *SetRT_t)(IDirect3DDevice8 *, IDirect3DSurface8 *, IDirect3DSurface8 *);
typedef HRESULT(__stdcall *EndScene_t)(IDirect3DDevice8 *);
typedef HRESULT(__stdcall *DPUP_t)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
typedef HRESULT(__stdcall *SetXf_t)(IDirect3DDevice8 *, D3DTRANSFORMSTATETYPE, const D3DMATRIX *);

enum { H_RESET, H_PRESENT, H_SETRT, H_ENDSCENE, H_DPUP, H_SETXF, NH };
static int g_vi[NH];                         /* each hook's vtable index */
#define MAXI 32                              /* (instances a slot: hops left under other hooks take one each) */
static void *g_hookfn[NH][MAXI];            /* each slot's hook, one function per instance */
static void *g_stack[NH][MAXI];              /* per slot: the next pointer of each instance written into it */
static int g_top[NH];
static void **g_vtbl;
static IDirect3DDevice8 *g_dev;
static volatile int g_active;

/* Each instance of a hook is its own function and knows its place (inst): the top one does the work and calls the
 * function that was in the slot when it was written there; one further down (something hooked over it, and it was
 * uninstalled or written again on top) passes straight through to its own next. */
/* (the profile, while on: the time in our hooks, less the time below us, is ours; our own draws, back through the
 * hooks, count as ours) */
static int g_prof, g_pf_depth; static LONGLONG g_pf_total, g_pf_next, g_pf_ours, g_pf_mark, g_pf_max, g_pf_frames, g_pf_calls;
static LONGLONG pf_now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
#define PF_IN LONGLONG pf0_ = (g_pf_depth++ == 0 && g_prof) ? (g_pf_calls++, pf_now()) : 0
#define PF_OUT do { if (--g_pf_depth == 0 && pf0_) g_pf_total += pf_now() - pf0_; } while (0)
#define NEXT(T, h, ...) ({ LONGLONG pn_ = (g_pf_depth == 1 && g_prof) ? pf_now() : 0; HRESULT nr_ = ((T)g_stack[h][inst])(__VA_ARGS__); \
                           if (pn_) { g_pf_next += pf_now() - pn_; } nr_; })
/* (the addon's heartbeat: it calls xm_alive each frame. An addon stopped without its unload (Ashita drops one on a Lua
 * error, its unload not run) left its DLL active, drawing its window with its last settings and hiding the game's
 * compass for good. Unheard for ORPHAN frames, the hooks pass straight through, as uninstalled, till it is heard again;
 * never before it is first heard (the replay tool and the tests call no heartbeat)) */
#define ORPHAN 30
static unsigned g_presents;                  /* frames shown */
static unsigned g_alive_at; static int g_alive_seen;
#define ORPHANED() (g_alive_seen && g_presents - g_alive_at > ORPHAN)
#define PASS(T, h, ...) do { if (!g_active || inst != g_top[h] - 1 || ORPHANED()) return NEXT(T, h, __VA_ARGS__); } while (0)

/* --- settings (from the addon) ---------------------------------------------------------------------------------- */
static int g_on = 1;
static float g_pad = 8, g_alpha = 1;         /* pad: canvas texels between the map and the window's edge */
/* each side's own (-1: pad's): left, top, right, bottom (below the rows under the map, or the map), and between the
 * map and the rows under it */
enum { PAD_L, PAD_T, PAD_R, PAD_B, PAD_U };
static float g_pads[5] = { -1, -1, -1, -1, -1 };
static float pad_of(int i) { return g_pads[i] >= 0 ? g_pads[i] : g_pad; }
EXPORT void xm_pads(float l, float t, float r, float b, float under) { g_pads[0] = l; g_pads[1] = t; g_pads[2] = r; g_pads[3] = b; g_pads[4] = under; }
static char g_title[32] = "Map";
static float g_win_k = 1;                    /* the window's own opacity (its background, frame and title), apart from the rest */
/* the game's Window Effect, as it opens and closes its windows (measured from its draws): step n of 25, 60 a second.
 * Opening, the window grows from its middle by (n/25)^2, and a copy of it by 1.6 n/25 at (0.75 - n/25) of its
 * opacity (gone below 0); what is in it shows once it is open. Closing, the same backwards at half opacity, what is
 * in it gone at once. */
static int g_eff_on, g_eff_want = 1, g_eff_frozen; static float g_eff_n = 25; static LONGLONG g_eff_t;
/* (the game's own length of it, N steps: 25, or what hdui sets for its speed; 0 with the option off. With hdui's step
 * function in the game's place it runs at hdui's pace, 240 steps a second; else at the game's, 60 a second. Only read: the game's int and the call at the opening's site, found by the addon) */
static const volatile int *g_eff_np; static const uint8_t *g_eff_site; static int g_eff_N = 25, g_eff_timed;
static float g_eff_rate = 240;               /* (steps a second, timed) */
/* hdui's state, as hdui shares it ("Local\hdui_state_<pid>", read only; a seqlock: seq odd while it writes) */
typedef struct { uint32_t abi, size, seq, live, frame; float winspeed; int32_t wfx_hdui, wfx_n, wfx_steps_per_tick; char version[16]; } hdui_state_t;
static const volatile uint8_t *g_hs; static hdui_state_t g_hsc; static int g_hs_ok;   /* (the block; its last good copy; that copy is) */
static void effect_source(void);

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
/* no map from the plugin (it hides itself where you have not found the map, or the zone has none): a frame of our own
 * in its place, an empty map (see empty_frame); on, and my facing on its screen (x right, y down) */
static frame_t g_efr; static int g_empty; static float g_emp_dir[2] = { 0, -1 };
/* ximap's own map drawn whatever the plugin draws (the plugin's held draws unused): the addon's map_source, 'game' */
static int g_own;
EXPORT void xm_own(int on) { g_own = on; }
/* the game's own map drawn in the empty map's place (gamemap.h): its picture, on, my place on it (0..1), a yalm in it */
static IDirect3DTexture8 *g_gm_tex; static int g_gm_on; static float g_gm_uv[2], g_gm_k;
/* the empty map's own opacity and my arrow's on it (the map and arrow opacity settings: the plugin applies them to its own) */
static float g_emp_alpha = 1, g_emp_arrow = 1;
static void gm_release(void);
/* the entities on it, as the addon finds them (the plugin draws none): each one's map point (u, v, as the empty map's
 * texture) and kind (0 monster, 1 NPC, 2 player, 3 trust); each of the first three kinds' colour's alpha (0: not
 * shown; the trusts': xm_trusts) */
#define EMP_DOTS 512
#define EMP_DOT 2.1f                         /* (a dot's side, canvas texels: the plugin's, measured in a replay) */
static float g_ed_uv[2 * EMP_DOTS], g_ed_a[3]; static unsigned char g_ed_kind[EMP_DOTS]; static int g_ed_n;
EXPORT void xm_empty_dots(int n, const float *uv, const int *kind, float am, float an, float ap) {
    if (n < 0) n = 0;
    if (n > EMP_DOTS) n = EMP_DOTS;
    for (int i = 0; i < n; i++) { g_ed_uv[2 * i] = uv[2 * i]; g_ed_uv[2 * i + 1] = uv[2 * i + 1]; g_ed_kind[i] = (unsigned char)(kind[i] < 0 || kind[i] > 3 ? 1 : kind[i]); }
    g_ed_n = n; g_ed_a[0] = am; g_ed_a[1] = an; g_ed_a[2] = ap;
}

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
static int g_rt_ask;                         /* another target was set: asked of the device at the next draw */
static UINT g_rtw, g_rth;                    /* the render target's size */
static UINT g_call_w, g_call_h;              /* the render target as the call that set it had it (0: the back buffer) */
static UINT g_cw, g_ch;                      /* the canvas (the render target the scene is copied into) */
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

/* --- the window's textures: made from the game's own DAT files (dat.h) --------------------------------------------
 * Each window type's background, line, corner and side, and the three sheets (title letters, round buttons, menu
 * font), made from the DAT's DXT blocks as they are: the same bytes the game uploads, so whatever knows the game's
 * textures by their bytes (hdui's HD pack) knows these too. Where the device cannot make a DXT texture (the replay
 * tool under Windows' own d3d8 has no DXT3), the blocks are decoded to A8R8G8B8 instead. */
#include "dat.h"
enum { T_BG, T_LINE, T_CORNER, T_SIDE, T_TITLE, T_ROUND, T_FONT, T_CURSOR, T_ARROW, T_NEWS, T_DIAL, T_DAYS, T_MRED, T_MGREEN, T_MBLUE, T_MARKER, T_PHP, T_PSG, T_PAT, T_PSAND, NT };
static IDirect3DBaseTexture8 *g_t[NT];       /* drawn with now: the window type's four, then the sheets (not held here) */
static IDirect3DTexture8 *g_wt[DAT_TYPES][4], *g_st[DAT_SHEETS];   /* made from the DAT (ours) */
static const int SH_DP[DAT_SHEETS] = { DP_TITLE, DP_ROUND, DP_FONT, DP_CURSOR, DP_ARROW, DP_NEWS, DP_DIAL, DP_DAYS, DP_MRED, DP_MGREEN, DP_MBLUE, DP_MARKER, DP_PHP, DP_PSG, DP_PAT, DP_PSAND };
/* hdui's HD pictures of the sheets drawn on the screen, outside the game's canvas, where hdui does not swap them in
 * (it looks only at the canvas): read from its pack (hdui_textures.bin: 'HDR1' or 'HDR2', u32 count; each entry the
 * game's texture's width, height, format and FNV-1a hash of its level 0 (the DAT's blocks: our datpiece hash), in
 * HDR2 a text set (int32, -1 none: not which copy it is), then the HD width, height, levels (0x100: one level of DXT5 blocks) and each level's BGRA
 * rows or blocks). The marker sheets, the orbs, the tracking arrow and the days' balls (hdui's "parts": the window's
 * bottom row is in the canvas, but hdui's own swap did not reach it); the same layout, larger */
static IDirect3DTexture8 *g_hdt[DAT_SHEETS];
static IDirect3DTexture8 *g_elt[8];          /* the weather's icons (ours, from the DAT) */
static char g_hdpack[MAX_PATH]; static int g_hd_read;
static ULONGLONG g_hd_stamp[2];              /* (the pack's size and time written, as read: rebuilt, read again) */
static void hd_stamp(ULONGLONG out[2]) {
    WIN32_FILE_ATTRIBUTE_DATA a; out[0] = out[1] = 0;
    if (g_hdpack[0] && GetFileAttributesExA(g_hdpack, GetFileExInfoStandard, &a)) {
        out[0] = (ULONGLONG)a.nFileSizeHigh << 32 | a.nFileSizeLow;
        out[1] = (ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime;
    }
}
/* the pack's path (the addon tells it now and then: read again when it changed, or the file did) */
EXPORT void xm_hd_pack(const char *path) {
    if (path && !strcmp(path, g_hdpack) && g_hd_read) {
        ULONGLONG now[2]; hd_stamp(now);
        if (now[0] == g_hd_stamp[0] && now[1] == g_hd_stamp[1]) return;
    }
    snprintf(g_hdpack, sizeof g_hdpack, "%s", path ? path : ""); g_hd_read = 0;   /* (read at the next frame) */
}
static void hd_release(void) { for (int i = 0; i < DAT_SHEETS; i++) if (g_hdt[i]) { IDirect3DTexture8_Release(g_hdt[i]); g_hdt[i] = NULL; } }
static void hd_load(void) {
    if (g_hd_read) return;
    g_hd_read = 1; hd_release(); hd_stamp(g_hd_stamp);
    static const int WANT[] = { 3, 4, 7, 8, 9, 10, 11, 12, 13, 14, 15 };   /* (sheets: the menu cursor (the target's), tracking arrow, the days' balls, the three orbs, the markers, the points' icons) */
    FILE *f = g_hdpack[0] ? fopen(g_hdpack, "rb") : NULL;
    if (!f) return;
    char magic[4]; uint32_t n;
    if (fread(magic, 1, 4, f) != 4 || (memcmp(magic, "HDR1", 4) && memcmp(magic, "HDR2", 4)) || fread(&n, 4, 1, f) != 1 || n > 100000) { fclose(f); return; }
    int v2 = !memcmp(magic, "HDR2", 4);
    for (uint32_t e = 0; e < n; e++) {
        uint32_t a[3], b[3]; uint64_t h; int32_t kind = -1;
        if (fread(a, 4, 3, f) != 3 || fread(&h, 8, 1, f) != 1 || (v2 && fread(&kind, 4, 1, f) != 1) || fread(b, 4, 3, f) != 3) break;
        int dxt = (b[2] & 0x100) != 0, lv = dxt ? 1 : (int)b[2];
        if (!b[0] || !b[1] || b[0] > 8192 || b[1] > 8192 || lv < 1 || lv > 14) break;
        long bytes = 0;
        for (int l = 0; l < lv; l++) { uint32_t lw = b[0] >> l ? b[0] >> l : 1, lh = b[1] >> l ? b[1] >> l : 1; bytes += dxt ? (long)(lw / 4) * (lh / 4) * 16 : (long)lw * lh * 4; }
        int s = -1;
        (void)kind;                              /* (an entry's faded copy or extra comes after it, the same texture's: the
                                                    first is the one, as hdui.c reads the pack; nothing in an entry says) */
        for (unsigned k = 0; k < sizeof WANT / sizeof *WANT; k++) {
            int i = WANT[k]; const datpiece_t *p = &g_sheet_dat[i];
            DWORD fmt = DP_SIZE[SH_DP[i]].dxt == 1 ? 0x31545844u : 0x33545844u;
            if (p->blocks && !g_hdt[i] && p->hash == h && a[0] == (uint32_t)DP_SIZE[SH_DP[i]].w && a[1] == (uint32_t)DP_SIZE[SH_DP[i]].h && a[2] == fmt) s = i;
        }
        if (s < 0) { if (fseek(f, bytes, SEEK_CUR)) break; continue; }
        IDirect3DTexture8 *t = NULL;
        if (FAILED(IDirect3DDevice8_CreateTexture(g_dev, b[0], b[1], lv, 0, dxt ? D3DFMT_DXT5 : D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t))) break;
        int ok = 1;
        for (int l = 0; l < lv && ok; l++) {
            uint32_t lw = b[0] >> l ? b[0] >> l : 1, lh = b[1] >> l ? b[1] >> l : 1;
            D3DLOCKED_RECT lr; if (FAILED(IDirect3DTexture8_LockRect(t, l, &lr, NULL, 0))) { ok = 0; break; }
            if (dxt) { for (uint32_t y = 0; y < lh / 4; y++) ok &= fread((uint8_t *)lr.pBits + y * lr.Pitch, 16, lw / 4, f) == lw / 4; }
            else for (uint32_t y = 0; y < lh; y++) ok &= fread((uint8_t *)lr.pBits + y * lr.Pitch, 4, lw, f) == lw;
            IDirect3DTexture8_UnlockRect(t, l);
        }
        if (!ok) { IDirect3DTexture8_Release(t); break; }
        g_hdt[s] = t;
    }
    fclose(f);
}
/* a sheet's picture to draw on the screen: hdui's HD one if its pack has it, else ours (T_ index) */
static IDirect3DBaseTexture8 *tex_hd(int ti) {
    int i = ti - T_TITLE;
    return i >= 0 && i < DAT_SHEETS && g_hdt[i] ? (IDirect3DBaseTexture8 *)g_hdt[i] : g_t[ti];
}
/* (for the tests) how many of hdui's HD pictures were read: bits by sheet */
EXPORT int xm_hd_read(void) { int m = 0; for (int i = 0; i < DAT_SHEETS; i++) if (g_hdt[i]) m |= 1 << i; return m; }
static int g_type;                           /* the window type drawn (0..7: types 1..8) */
static int g_made;                           /* the textures are made (or were tried) */
static uint32_t *g_bgpx[DAT_TYPES];          /* the eight backgrounds, decoded (A8R8G8B8) */
static uint32_t *g_anpx[2];                  /* the menu cursor's and the tracking arrow's sheets, decoded */
static uint32_t *g_dialpx;                   /* the compass's dial, decoded */
#define NTSEEN 128
/* (by the texture and its shape: a texture freed and another made at its address (the game's, or xiperf's reusing
 * them) is looked at again unless it is the same size, format and levels) */
typedef struct { void *t; UINT w, h, levels; D3DFORMAT fmt; } texkey_t;
static struct { texkey_t k; int type; } g_tseen[NTSEEN]; static int g_ntseen;
static unsigned g_tseen_age;

static uint32_t rgb565(unsigned c) {
    unsigned r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
static uint32_t mix(uint32_t a, uint32_t b, int wa, int wb, int n) {
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= (((a >> s & 255) * wa + (b >> s & 255) * wb) / n) << s;
    return o;
}
/* DXT1 or DXT3 blocks to A8R8G8B8 rows */
static void dxt_decode(const uint8_t *blocks, int w, int h, int dxt, uint32_t *out) {
    int bs = dxt == 1 ? 8 : 16;
    for (int by = 0; by < h / 4; by++) for (int bx = 0; bx < w / 4; bx++) {
        const uint8_t *b = blocks + (by * (w / 4) + bx) * bs, *cb = dxt == 1 ? b : b + 8;
        unsigned c0 = cb[0] | cb[1] << 8, c1 = cb[2] | cb[3] << 8;
        uint32_t p[4] = { rgb565(c0) | 0xff000000u, rgb565(c1) | 0xff000000u, 0, 0 };
        if (dxt == 3 || c0 > c1) { p[2] = mix(p[0], p[1], 2, 1, 3) | 0xff000000u; p[3] = mix(p[0], p[1], 1, 2, 3) | 0xff000000u; }
        else { p[2] = mix(p[0], p[1], 1, 1, 2) | 0xff000000u; p[3] = 0; }
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            uint32_t c = p[cb[4 + y] >> (2 * x) & 3];
            if (dxt == 3) { unsigned a = b[y * 2 + x / 2] >> (4 * (x & 1)) & 15; c = (c & 0xffffff) | (a * 17) << 24; }
            out[(by * 4 + y) * w + bx * 4 + x] = c;
        }
    }
}
static IDirect3DTexture8 *make_tex(const datpiece_t *p, int dp) {
    if (!p->blocks) return NULL;
    int w = DP_SIZE[dp].w, h = DP_SIZE[dp].h, dxt = DP_SIZE[dp].dxt;
    UINT rb = w / 4 * (dxt == 1 ? 8 : 16);
    IDirect3DTexture8 *t = NULL; D3DLOCKED_RECT lr;
    g_self++;
    if (SUCCEEDED(IDirect3DDevice8_CreateTexture(g_dev, w, h, 1, 0, dxt == 1 ? D3DFMT_DXT1 : D3DFMT_DXT3, D3DPOOL_MANAGED, &t))) {
        if (SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) {
            for (int y = 0; y < h / 4; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, p->blocks + y * rb, rb);
            IDirect3DTexture8_UnlockRect(t, 0);
        } else { IDirect3DTexture8_Release(t); t = NULL; }
    }
    uint32_t *px = t ? NULL : malloc((size_t)w * h * 4);
    if (px && SUCCEEDED(IDirect3DDevice8_CreateTexture(g_dev, w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t))) {
        dxt_decode(p->blocks, w, h, dxt, px);
        if (SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) {
            for (int y = 0; y < h; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, px + y * w, w * 4);
            IDirect3DTexture8_UnlockRect(t, 0);
        } else { IDirect3DTexture8_Release(t); t = NULL; }
    }
    free(px);
    g_self--;
    return t;
}
static void use_type(int type) {
    if (type < 0 || type >= DAT_TYPES) type = 0;
    g_type = type;
    for (int i = 0; i < 4; i++) g_t[i] = (IDirect3DBaseTexture8 *)g_wt[type][i];
    for (int i = 0; i < DAT_SHEETS; i++) g_t[T_TITLE + i] = (IDirect3DBaseTexture8 *)g_st[i];
}
static void textures_release(void) {
    hd_release(); g_hd_read = 0;
    for (int i = 0; i < 8; i++) if (g_elt[i]) { IDirect3DTexture8_Release(g_elt[i]); g_elt[i] = NULL; }
    for (int t = 0; t < DAT_TYPES; t++) for (int i = 0; i < 4; i++) if (g_wt[t][i]) { IDirect3DTexture8_Release(g_wt[t][i]); g_wt[t][i] = NULL; }
    for (int i = 0; i < DAT_SHEETS; i++) if (g_st[i]) { IDirect3DTexture8_Release(g_st[i]); g_st[i] = NULL; }
    for (int i = 0; i < NT; i++) g_t[i] = NULL;
    for (int t = 0; t < DAT_TYPES; t++) { free(g_bgpx[t]); g_bgpx[t] = NULL; }
    for (int a = 0; a < 2; a++) { free(g_anpx[a]); g_anpx[a] = NULL; }
    free(g_dialpx); g_dialpx = NULL;
    g_ntseen = 0; g_made = 0;
}
/* (from the first frame after the DAT is read: the device is ready then) */
static void textures_make(void) {
    if (g_made) { if (!g_hd_read) hd_load(); return; }
    if (!g_dat_read) return;
    static const int WIN[4] = { DP_BG, DP_LINE, DP_CORNER, DP_SIDE }, SH[DAT_SHEETS] = { DP_TITLE, DP_ROUND, DP_FONT, DP_CURSOR, DP_ARROW, DP_NEWS, DP_DIAL, DP_DAYS, DP_MRED, DP_MGREEN, DP_MBLUE, DP_MARKER, DP_PHP, DP_PSG, DP_PAT, DP_PSAND };
    for (int t = 0; t < DAT_TYPES; t++) for (int i = 0; i < 4; i++) g_wt[t][i] = make_tex(&g_win_dat[t][i], WIN[i]);
    for (int i = 0; i < DAT_SHEETS; i++) g_st[i] = make_tex(&g_sheet_dat[i], SH[i]);
    for (int t = 0; t < DAT_TYPES; t++) if (g_win_dat[t][0].blocks && (g_bgpx[t] = malloc(128 * 128 * 4)) != NULL)
        dxt_decode(g_win_dat[t][0].blocks, 128, 128, 1, g_bgpx[t]);
    for (int a = 0; a < 2; a++) if (g_sheet_dat[3 + a].blocks && (g_anpx[a] = malloc(64 * 64 * 4)) != NULL)
        dxt_decode(g_sheet_dat[3 + a].blocks, 64, 64, 3, g_anpx[a]);
    if (g_sheet_dat[6].blocks && (g_dialpx = malloc(32 * 32 * 4)) != NULL) dxt_decode(g_sheet_dat[6].blocks, 32, 32, 3, g_dialpx);
    for (int i = 0; i < 8; i++) g_elt[i] = make_tex(&g_el_dat[i], DP_EL0 + i);
    g_made = 1; g_hd_read = 0;   /* (hdui's HD pictures read again for the new ones) */
    use_type(g_type);
}
/* the window type drawn (1..8), until the game draws a window of its own (the replay tool) */
EXPORT void xm_window_type(int type) { use_type(type - 1); }

/* --- the window type the game is set to: its windows' background, against the eight read from its files ----------
 * When the game draws in its interface with a 128x128 texture, that texture's pixels (whatever its format: the game
 * keeps it as DXT1, 16-bit, or uncompressed after fastdxt) are compared with the eight types' backgrounds; one that
 * matches is the type in use. Each texture is looked at once (the answers forgotten every 15000 looks, in case
 * the game reuses a texture's place for another), and only read, never kept. */
static uint32_t px16(unsigned c, D3DFORMAT f) {
    unsigned r, g, b;
    if (f == D3DFMT_R5G6B5) { r = c >> 11 & 31; g = c >> 5 & 63; b = c & 31; return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2); }
    if (f == D3DFMT_A4R4G4B4) { r = c >> 8 & 15; g = c >> 4 & 15; b = c & 15; return r * 17 << 16 | g * 17 << 8 | b * 17; }
    r = c >> 10 & 31; g = c >> 5 & 31; b = c & 31;   /* (A1R5G5B5, X1R5G5B5) */
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}
/* a w x w texture's level 0 as A8R8G8B8 into out; 0 when its format is not one of these */
static int tex_pixels(IDirect3DTexture8 *t, D3DFORMAT f, int w, uint32_t *out) {
    D3DLOCKED_RECT lr;
    if (f != D3DFMT_DXT1 && f != D3DFMT_DXT3 && f != D3DFMT_A8R8G8B8 && f != D3DFMT_X8R8G8B8 && f != D3DFMT_A1R5G5B5 &&
        f != D3DFMT_X1R5G5B5 && f != D3DFMT_R5G6B5 && f != D3DFMT_A4R4G4B4) return 0;
    if (FAILED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, D3DLOCK_READONLY))) return 0;
    const uint8_t *p = lr.pBits;
    if (f == D3DFMT_DXT1 || f == D3DFMT_DXT3) {
        UINT rb = w / 4 * (f == D3DFMT_DXT1 ? 8 : 16);
        uint8_t *bl = malloc(rb * (w / 4));
        if (bl) { for (int y = 0; y < w / 4; y++) memcpy(bl + y * rb, p + y * lr.Pitch, rb); dxt_decode(bl, w, w, f == D3DFMT_DXT1 ? 1 : 3, out); free(bl); }
        IDirect3DTexture8_UnlockRect(t, 0);
        return bl != NULL;
    }
    for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) {
        const uint8_t *q = p + y * lr.Pitch;
        out[y * w + x] = f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8 ? ((const uint32_t *)q)[x] : px16(((const uint16_t *)q)[x], f);
    }
    IDirect3DTexture8_UnlockRect(t, 0);
    return 1;
}
/* which type's background this is (0..7), or -1: the mean difference of its colours under 6 (of 255) */
static int bg_type(const uint32_t *px) {
    int best = -1; double bd = 6 * 3 * 128 * 128;
    for (int t = 0; t < DAT_TYPES; t++) {
        if (!g_bgpx[t]) continue;
        double d = 0;
        for (int i = 0; i < 128 * 128 && d < bd; i++)
            for (int s = 0; s < 24; s += 8) d += abs((int)(px[i] >> s & 255) - (int)(g_bgpx[t][i] >> s & 255));
        if (d < bd) { bd = d; best = t; }
    }
    return best;
}
static int g_find_type = 1;                  /* (off only in the replay tool, to draw a given type) */
EXPORT void xm_test_find_type(int on) { g_find_type = on; }
/* the menu cursor's or the tracking arrow's sheet (0, 1), or -1: its colours' mean difference from the one read under
 * 6 (of 255) */
static int anim_sheet(const uint32_t *px) {
    for (int a = 0; a < 2; a++) {
        if (!g_anpx[a]) continue;
        double d = 0, lim = 6.0 * 3 * 64 * 64;
        for (int i = 0; i < 64 * 64 && d < lim; i++)
            for (int s = 0; s < 24; s += 8) d += abs((int)(px[i] >> s & 255) - (int)(g_anpx[a][i] >> s & 255));
        if (d < lim) return a;
    }
    return -1;
}
/* the compass's dial: its colours' mean difference from the one read under 6 (of 255) */
static int is_dial(const uint32_t *px) {
    if (!g_dialpx) return 0;
    double d = 0, lim = 6.0 * 3 * 32 * 32;
    for (int i = 0; i < 32 * 32 && d < lim; i++)
        for (int s = 0; s < 24; s += 8) d += abs((int)(px[i] >> s & 255) - (int)(g_dialpx[i] >> s & 255));
    return d < lim;
}
/* what a texture the game draws its interface with is to us: a window type's background (0..7: that type is the one
 * in use), the menu cursor's sheet (100), the tracking arrow's (101), the compass's dial (102), or nothing (-1); each
 * looked at once */
static texkey_t g_tk_last; static int g_tk_last_kind;   /* (the last one asked about: the game draws runs) */
static int tex_kind(IDirect3DBaseTexture8 *b) {
    if (!g_find_type) return -1;
    textures_make();                             /* (the sheets decoded once the game's files are read) */
    if (!g_made) return -1;
    if (++g_tseen_age > 60 * 5 * 50) { g_ntseen = 0; g_tseen_age = 0; g_tk_last.t = NULL; }   /* (forgotten now and then) */
    texkey_t key = { b, 0, 0, 0, D3DFMT_UNKNOWN };
    if (IDirect3DBaseTexture8_GetType(b) == D3DRTYPE_TEXTURE) {
        D3DSURFACE_DESC kd;
        if (SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &kd))) { key.w = kd.Width; key.h = kd.Height; key.fmt = kd.Format; }
        key.levels = IDirect3DBaseTexture8_GetLevelCount(b);
    }
    if (!memcmp(&key, &g_tk_last, sizeof key)) { if (g_tk_last_kind >= 0 && g_tk_last_kind < DAT_TYPES && g_tk_last_kind != g_type) use_type(g_tk_last_kind); return g_tk_last_kind; }
    int kind = -2;
    for (int i = 0; i < g_ntseen && kind == -2; i++) if (!memcmp(&g_tseen[i].k, &key, sizeof key)) kind = g_tseen[i].type;
    if (kind == -2) {
        kind = -1;
        D3DSURFACE_DESC d;
        if (IDirect3DBaseTexture8_GetType(b) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &d)) &&
            d.Width == 16 && d.Height == 16 && d.Format == D3DFMT_DXT3) {   /* (a weather icon: its blocks the DAT's) */
            D3DLOCKED_RECT lr;
            if (SUCCEEDED(IDirect3DTexture8_LockRect((IDirect3DTexture8 *)b, 0, &lr, NULL, D3DLOCK_READONLY))) {
                uint8_t bl[256];
                for (int r = 0; r < 4; r++) memcpy(bl + r * 64, (const uint8_t *)lr.pBits + r * lr.Pitch, 64);
                IDirect3DTexture8_UnlockRect((IDirect3DTexture8 *)b, 0);
                for (int i = 0; i < 8; i++) if (g_el_dat[i].blocks && !memcmp(bl, g_el_dat[i].blocks, 256)) kind = 110 + i;
            }
        } else if (IDirect3DBaseTexture8_GetType(b) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &d)) &&
            d.Width == d.Height && (d.Width == 128 || d.Width == 64 || d.Width == 32)) {
            uint32_t *px = malloc(d.Width * d.Width * 4);
            if (px && tex_pixels((IDirect3DTexture8 *)b, d.Format, d.Width, px)) {
                if (d.Width == 128) kind = bg_type(px);
                else if (d.Width == 64) { int a = anim_sheet(px); if (a >= 0) kind = 100 + a; }
                else if (is_dial(px)) kind = 102;
            }
            free(px);
        }
        if (g_ntseen >= NTSEEN) g_ntseen = 0;    /* (full: started again, not left uncached) */
        g_tseen[g_ntseen].k = key; g_tseen[g_ntseen++].type = kind;
    }
    if (kind >= 0 && kind < DAT_TYPES) { if (kind != g_type) use_type(kind); }
    g_tk_last = key; g_tk_last_kind = kind;
    return kind;
}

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

#include "typecol.h"                         /* each type's colours (alpha: 0x80 is opaque under modulate x2) */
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
 * change, drawn smoothly (bands of geometry show steps and facets at the screen's resolution). */
#define VT 512
static IDirect3DTexture8 *g_vtexs[2]; static float g_vkeys[2][4]; static int g_vslot;   /* (a cache each: the small map's, the big map's) */
#define g_vtex g_vtexs[g_vslot]
#define g_vkey g_vkeys[g_vslot]
static void vignette(const place_t *p) {
    const float m = 1;                           /* (the square reaches a texel past the crop, for its soft edge) */
    float w = fminf(p->hx, p->hy) * 0.35f, Hx = p->hx + m, Hy = p->hy + m;
    if (!g_vtex || g_vkey[0] != p->hx || g_vkey[3] != p->hy || g_vkey[1] != p->rr || g_vkey[2] != g_vignette) {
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
        g_vkey[0] = p->hx; g_vkey[3] = p->hy; g_vkey[1] = p->rr; g_vkey[2] = g_vignette;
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
    vtx_t q[4] = { { x0, y0, 0, 1, c, 0, 0 }, { x1, y0, 0, 1, c, 1, 0 }, { x0, y1, 0, 1, c, 0, 1 }, { x1, y1, 0, 1, c, 1, 1 } };
    strip(q, 4);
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
 * (markred, markgree, markblue, from its files: hdui's HD ones where hdui is loaded). Which a dot is, by its colour:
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
 * level the GPU reads it from. Drawn smaller than its texels (hdui's HD sheets are 8 times the game's, drawn a few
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
    IDirect3DBaseTexture8 *at = tex_hd(T_ARROW);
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
/* --- the dots' pictures, made from the game's orbs ------------------------------------------------------------------
 * Each orb (hdui's HD one where hdui is loaded) put in the middle of a square with an empty margin an eighth of it all
 * round: drawn OX / OXI (4/3) times the dot's size so the orb itself is the dot's size. The square is as large as the
 * orb needs (32 texels for the game's 8, 128 for hdui's 64; 256 at most), with all its smaller levels, so an HD orb
 * keeps its detail and a large one drawn small is smooth. The orb is made solid: its alpha against its most (the
 * game's orbs are partly see-through in their own pictures), so a dot at full opacity hides what is under it, and only
 * the opacity set (or the plugin's) makes it see-through; its edge stays smooth. With it, two more:
 *   - a grey copy of the blue orb, its shading kept (its brightest texel white): tinted by the vertex colour, the orb
 *     in any colour (the party's; every kind's with the game's orbs off);
 *   - a ring for each, in the margin: an outline hugging the orb's edge, OXR of 32 texels across (about a screen pixel
 *     at the dots' size), drawn under it in black. Only round the orb, never under it: the orb's own colours stay (a
 *     dark orb drawn larger under it darkened the whole dot, its edges see-through)
 * g_ox[k][0]: the picture, [1]: its ring; k 0..2 the kinds' orbs, 3 the grey one. Made again when the source changes */
#define OX 32                                /* (the ratio, as if 32 across: the orb 24, the margin 4) */
#define OXI 24
#define OXR 2.6f
#define OXMAX 256
static IDirect3DTexture8 *g_ox[4][2]; static IDirect3DBaseTexture8 *g_ox_src[4];
/* a texture's top level as A8R8G8B8 (malloc'd; NULL if its format is not one known: A8R8G8B8, DXT1, DXT3, DXT5) */
static uint32_t *tex_rgba(IDirect3DBaseTexture8 *b, int *w, int *h) {
    D3DSURFACE_DESC d; D3DLOCKED_RECT lr;
    if (!b || IDirect3DBaseTexture8_GetType(b) != D3DRTYPE_TEXTURE || FAILED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &d))) return NULL;
    int dxt = d.Format == D3DFMT_DXT1 ? 1 : d.Format == D3DFMT_DXT3 ? 3 : d.Format == D3DFMT_DXT5 ? 5 : 0;
    if ((!dxt && d.Format != D3DFMT_A8R8G8B8) || d.Width < 4 || d.Height < 4 || d.Width > 1024 || d.Height > 1024) return NULL;
    uint32_t *o = malloc((size_t)d.Width * d.Height * 4);
    if (!o) return NULL;
    if (FAILED(IDirect3DTexture8_LockRect((IDirect3DTexture8 *)b, 0, &lr, NULL, D3DLOCK_READONLY))) { free(o); return NULL; }
    if (!dxt) for (UINT y = 0; y < d.Height; y++) memcpy(o + y * d.Width, (uint8_t *)lr.pBits + y * lr.Pitch, d.Width * 4);
    else {
        int bs = dxt == 1 ? 8 : 16, bw = d.Width / 4, bh = d.Height / 4;
        uint8_t *blk = malloc((size_t)bw * bh * bs);
        if (blk) {
            for (int y = 0; y < bh; y++) memcpy(blk + y * bw * bs, (uint8_t *)lr.pBits + y * lr.Pitch, bw * bs);
            if (dxt != 5) dxt_decode(blk, d.Width, d.Height, dxt, o);
            else for (int by = 0; by < bh; by++) for (int bx = 0; bx < bw; bx++) {   /* (DXT5: DXT1's colours, interpolated alpha) */
                const uint8_t *q = blk + (by * bw + bx) * 16, *cb = q + 8;
                unsigned a0 = q[0], a1 = q[1], av[8] = { a0, a1 };
                for (int i = 2; i < 8; i++) av[i] = a0 > a1 ? ((8 - i) * a0 + (i - 1) * a1) / 7 : i < 6 ? ((6 - i) * a0 + (i - 1) * a1) / 5 : i == 6 ? 0 : 255;
                uint64_t ab = 0; for (int i = 0; i < 6; i++) ab |= (uint64_t)q[2 + i] << (8 * i);
                unsigned c0 = cb[0] | cb[1] << 8, c1 = cb[2] | cb[3] << 8;
                uint32_t p[4] = { rgb565(c0), rgb565(c1), mix(rgb565(c0), rgb565(c1), 2, 1, 3), mix(rgb565(c0), rgb565(c1), 1, 2, 3) };
                for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
                    int t = y * 4 + x;
                    o[(by * 4 + y) * d.Width + bx * 4 + x] = (p[cb[4 + y] >> (2 * x) & 3] & 0xffffff) | av[(ab >> (3 * t)) & 7] << 24;
                }
            }
            free(blk);
        }
    }
    IDirect3DTexture8_UnlockRect((IDirect3DTexture8 *)b, 0);
    *w = d.Width; *h = d.Height;
    return o;
}
/* a square picture of side s uploaded with all its levels (each the one above averaged, its colours by their alpha) */
static IDirect3DTexture8 *ox_upload(const uint32_t *px, int s) {
    IDirect3DTexture8 *t = NULL; D3DLOCKED_RECT lr;
    if (FAILED(IDirect3DDevice8_CreateTexture(g_dev, s, s, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t))) return NULL;
    static uint32_t lv[OXMAX * OXMAX], nx[OXMAX * OXMAX];
    memcpy(lv, px, (size_t)s * s * 4);
    DWORD n = IDirect3DTexture8_GetLevelCount(t);
    for (DWORD l = 0, w = s; l < n; l++, w /= 2) {
        if (l > 0) {
            for (DWORD y = 0; y < w; y++) for (DWORD x = 0; x < w; x++) {
                float c[4] = { 0, 0, 0, 0 };
                for (int j = 0; j < 4; j++) {
                    uint32_t p = lv[(2 * y + (j >> 1)) * (2 * w) + 2 * x + (j & 1)]; float a = (p >> 24) / 255.0f;
                    c[0] += a * (p >> 16 & 255); c[1] += a * (p >> 8 & 255); c[2] += a * (p & 255); c[3] += a;
                }
                float a = c[3] / 4;
                nx[y * w + x] = (uint32_t)(a * 255 + 0.5f) << 24 | (c[3] > 0 ? (uint32_t)(c[0] / c[3] + 0.5f) << 16 | (uint32_t)(c[1] / c[3] + 0.5f) << 8 | (uint32_t)(c[2] / c[3] + 0.5f) : 0);
            }
            memcpy(lv, nx, (size_t)w * w * 4);
        }
        if (SUCCEEDED(IDirect3DTexture8_LockRect(t, l, &lr, NULL, 0))) {
            for (DWORD y = 0; y < w; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, lv + y * w, w * 4);
            IDirect3DTexture8_UnlockRect(t, l);
        }
    }
    return t;
}
static void ox_release(int k) { for (int j = 0; j < 2; j++) if (g_ox[k][j]) { IDirect3DTexture8_Release(g_ox[k][j]); g_ox[k][j] = NULL; } g_ox_src[k] = NULL; }
/* k's picture (ring 0) or its ring (1), made if need be; NULL: none (the orbs not read) */
static IDirect3DBaseTexture8 *orbx(int k, int ring) {
    /* (the grey one from an orb hdui has in HD, the blue one first: only its shading is kept; xihdui's pack has the
     * red and the green ones, not the blue (2026-10-30)) */
    int src_t = k < 3 ? T_MRED + k : T_MBLUE;
    if (k == 3) for (int t = T_MBLUE; t >= T_MRED; t--) if (tex_hd(t) && tex_hd(t) != g_t[t]) { src_t = t; break; }
    IDirect3DBaseTexture8 *src = tex_hd(src_t);
    if (!src) return NULL;
    if (g_ox_src[k] != src || !g_ox[k][0]) {
        ox_release(k); g_ox_src[k] = src;
        int w, h; uint32_t *in = tex_rgba(src, &w, &h);
        if (!in) return NULL;
        int S = 32; while (S < OXMAX && S * OXI / OX < (w > h ? w : h)) S *= 2;   /* (the orb at least its own size) */
        int P = S * (OX - OXI) / 2 / OX, I = S - 2 * P;
        static uint32_t pic[OXMAX * OXMAX]; static float al[OXMAX * OXMAX];
        float vmax = 1;
        if (k == 3) for (int i = 0; i < w * h; i++) if ((in[i] >> 24) > 128) {
            unsigned r = in[i] >> 16 & 255, g = in[i] >> 8 & 255, b = in[i] & 255, v = r > g ? (r > b ? r : b) : (g > b ? g : b);
            if (v > vmax) vmax = (float)v;
        }
        float amax = 0.05f;
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {   /* (the orb, bilinear, into the middle) */
            float sx = (x - P + 0.5f) / I * w - 0.5f, sy = (y - P + 0.5f) / I * h - 0.5f, c[4] = { 0, 0, 0, 0 };
            if (x < P || y < P || x >= S - P || y >= S - P) { pic[y * S + x] = 0; al[y * S + x] = 0; continue; }
            int x0 = (int)floorf(sx), y0 = (int)floorf(sy); float fx = sx - x0, fy = sy - y0;
            for (int j = 0; j < 4; j++) {
                int xx = x0 + (j & 1), yy = y0 + (j >> 1); xx = xx < 0 ? 0 : xx >= w ? w - 1 : xx; yy = yy < 0 ? 0 : yy >= h ? h - 1 : yy;
                float wt = ((j & 1) ? fx : 1 - fx) * ((j >> 1) ? fy : 1 - fy); uint32_t p = in[yy * w + xx]; float a = (p >> 24) / 255.0f;
                c[0] += wt * a * (p >> 16 & 255); c[1] += wt * a * (p >> 8 & 255); c[2] += wt * a * (p & 255); c[3] += wt * a;
            }
            float a = c[3], r = a > 0 ? c[0] / a : 0, g = a > 0 ? c[1] / a : 0, b = a > 0 ? c[2] / a : 0;
            if (k == 3) { float v = fminf((r > g ? (r > b ? r : b) : (g > b ? g : b)) * 255 / vmax, 255); r = g = b = v; }
            al[y * S + x] = a; amax = fmaxf(amax, a);
            pic[y * S + x] = (uint32_t)(r + 0.5f) << 16 | (uint32_t)(g + 0.5f) << 8 | (uint32_t)(b + 0.5f);
        }
        free(in);
        /* (solid: its alpha against its most, a little more so that all of it short of its edge is whole) */
        for (int i = 0; i < S * S; i++) { al[i] = fminf(al[i] / amax * 1.25f, 1); pic[i] |= (uint32_t)(al[i] * 255 + 0.5f) << 24; }
        g_self++;
        g_ox[k][0] = ox_upload(pic, S);
        /* (the ring: the orb's alpha grown by OXR (of 32), less its own) */
        float R = OXR * S / OX; int Ri = (int)ceilf(R + 0.5f);
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            float m = 0;
            for (int dy = -Ri; dy <= Ri && m < 1; dy++) for (int dx = -Ri; dx <= Ri; dx++) {
                int xx = x + dx, yy = y + dy;
                if (xx < 0 || yy < 0 || xx >= S || yy >= S) continue;
                float wt = fminf(fmaxf(R + 0.5f - sqrtf((float)(dx * dx + dy * dy)), 0), 1);
                m = fmaxf(m, al[yy * S + xx] * wt);
            }
            float r = fminf(fmaxf(m - al[y * S + x], 0), 1);
            pic[y * S + x] = (uint32_t)(r * 255 + 0.5f) << 24;
        }
        g_ox[k][1] = ox_upload(pic, S);
        g_self--;
    }
    return (IDirect3DBaseTexture8 *)g_ox[k][ring ? 1 : 0];
}
/* my ball (the marker sheet's cell at 32,16, 16 texels of 64) in a picture of its own, with an empty margin an eighth
 * of it all round, as the dots' orbs (OX / OXI): the ball fills its cell to the edge, and drawn from the sheet, the
 * inset that kept the next cell out (cell_inset) cut its rim, flat at the sides (the game's ball worst: half a texel of
 * its 16). Its colours and alpha as the sheet's; made again when the sheet changes (hdui's HD one, or the game's) */
static IDirect3DTexture8 *g_ball; static IDirect3DBaseTexture8 *g_ball_src;
static float ball_margin(void) { return (float)OX / OXI; }   /* (the picture to the ball: its margin round it) */
static void ball_release(void) { if (g_ball) { IDirect3DTexture8_Release(g_ball); g_ball = NULL; } g_ball_src = NULL; }
static IDirect3DBaseTexture8 *ballx(void) {
    IDirect3DBaseTexture8 *src = tex_hd(T_MARKER);
    if (!src) return NULL;
    if (g_ball_src != src || !g_ball) {
        ball_release(); g_ball_src = src;
        int w, h; uint32_t *in = tex_rgba(src, &w, &h);
        if (!in) return NULL;
        int cx0 = w / 2, cy0 = h / 4, cw = w / 4, ch = h / 4;   /* (the cell, in the sheet's texels) */
        int S = 32; while (S < OXMAX && S * OXI / OX < (cw > ch ? cw : ch)) S *= 2;
        int P = S * (OX - OXI) / 2 / OX, I = S - 2 * P;
        static uint32_t pic[OXMAX * OXMAX];
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {   /* (bilinear, read only inside the cell) */
            if (x < P || y < P || x >= S - P || y >= S - P) { pic[y * S + x] = 0; continue; }
            float sx = (x - P + 0.5f) / I * cw - 0.5f, sy = (y - P + 0.5f) / I * ch - 0.5f, c[4] = { 0, 0, 0, 0 };
            int x0 = (int)floorf(sx), y0 = (int)floorf(sy); float fx = sx - x0, fy = sy - y0;
            for (int j = 0; j < 4; j++) {
                int xx = x0 + (j & 1), yy = y0 + (j >> 1); xx = xx < 0 ? 0 : xx >= cw ? cw - 1 : xx; yy = yy < 0 ? 0 : yy >= ch ? ch - 1 : yy;
                float wt = ((j & 1) ? fx : 1 - fx) * ((j >> 1) ? fy : 1 - fy); uint32_t p = in[(cy0 + yy) * w + cx0 + xx]; float a = (p >> 24) / 255.0f;
                c[0] += wt * a * (p >> 16 & 255); c[1] += wt * a * (p >> 8 & 255); c[2] += wt * a * (p & 255); c[3] += wt * a;
            }
            float a = c[3], r = a > 0 ? c[0] / a : 0, g = a > 0 ? c[1] / a : 0, b = a > 0 ? c[2] / a : 0;
            pic[y * S + x] = (uint32_t)(a * 255 + 0.5f) << 24 | (uint32_t)(r + 0.5f) << 16 | (uint32_t)(g + 0.5f) << 8 | (uint32_t)(b + 0.5f);
        }
        free(in);
        g_self++; g_ball = ox_upload(pic, S); g_self--;
    }
    return (IDirect3DBaseTexture8 *)g_ball;
}
/* the states for a dot's picture: tinted by the vertex colour (white: the orb as it is), clamped, smooth */
static void ox_states(IDirect3DBaseTexture8 *t) {
    IDirect3DDevice8 *d = g_dev;
    ui_states(0);
    IDirect3DDevice8_SetTexture(d, 0, t);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);   /* (its levels: an HD orb drawn small) */
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    IDirect3DDevice8_SetTextureStageState(d, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
}
static float g_mk_psize;                     /* (the plugin's map's size, its pixels: as draw_ours finds it) */
static int g_target_kind = -1, g_mk_mine = -1;   /* (the target's kind: 0..2, -1 none; the mark taken for mine, last frame) */
EXPORT void xm_target_kind(int k) { g_target_kind = k < 0 || k > 2 ? -1 : k; }
EXPORT int xm_marks_mine(void) { return g_mk_mine; }
EXPORT void xm_dot_kinds(int on, DWORD monsters, DWORD npcs, DWORD players) {
    g_orbs = on; g_kind_rgb[0] = monsters & 0xffffff; g_kind_rgb[1] = npcs & 0xffffff; g_kind_rgb[2] = players & 0xffffff;
}
static int dot_kind(DWORD c) {                   /* (0..2, or -1: none near enough, drawn as the plugin's) */
    int best = -1, bd = 3 * 48 * 48;
    for (int k = 0; k < 3; k++) {
        int dr = (int)(c >> 16 & 255) - (int)(g_kind_rgb[k] >> 16 & 255), dg = (int)(c >> 8 & 255) - (int)(g_kind_rgb[k] >> 8 & 255), db = (int)(c & 255) - (int)(g_kind_rgb[k] & 255);
        int d = dr * dr + dg * dg + db * db; if (d < bd) { bd = d; best = k; }
    }
    return best;
}
EXPORT void xm_marks(float dot, float outline, float arrow) {
    g_dot_k = dot < 0.25f ? 0.25f : dot > 4 ? 4 : dot; g_arrow_k = arrow < 0.25f ? 0.25f : arrow > 4 ? 4 : arrow;
    g_dot_ol = outline < 0 ? 0 : outline > 6 ? 6 : outline;
}
/* my arrow's facing, smoothed: from its picture's bottom to its top (the plugin draws it pointing up in its picture),
 * once a frame, eased toward the plugin's at a time constant of 35 ms; the turn to apply (radians) to the plugin's */
static float g_arw_raw, g_arw_s; static unsigned g_arw_at; static LONGLONG g_arw_t; static int g_arw_have;
static float arrow_smooth(const uint8_t *buf, UINT bytes, UINT stride) {
    if (stride < 28) return 0;
    float vmin = 1e9f, vmax = -1e9f, tx = 0, ty = 0, bx = 0, by = 0; int nt = 0, nb = 0;
    for (UINT o = 0; o < bytes; o += stride) { float v = ((const float *)(buf + o))[6]; vmin = fminf(vmin, v); vmax = fmaxf(vmax, v); }
    for (UINT o = 0; o < bytes; o += stride) {
        const float *q = (const float *)(buf + o);
        if (q[6] < (vmin + vmax) / 2) { tx += q[0]; ty += q[1]; nt++; } else { bx += q[0]; by += q[1]; nb++; }
    }
    if (!nt || !nb) return 0;
    float a = atan2f(ty / nt - by / nb, tx / nt - bx / nb);
    if (g_arw_at != g_presents) {                /* (once a frame: both maps draw the same arrow) */
        LARGE_INTEGER now, qf; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&qf);
        float dt = g_arw_have ? (float)(now.QuadPart - g_arw_t) / (float)qf.QuadPart : 1;
        g_arw_t = now.QuadPart; g_arw_at = g_presents;
        if (!g_arw_have || dt > 0.5f) { g_arw_s = a; g_arw_have = 1; }
        else {
            float d = a - g_arw_s;
            while (d > 3.14159265f) d -= 6.2831853f;
            while (d < -3.14159265f) d += 6.2831853f;
            g_arw_s += d * (1 - expf(-dt / 0.035f));
        }
        g_arw_raw = a;
    }
    float d = g_arw_s - g_arw_raw;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return d;
}
static int under_point(float x, float y, const maff_t *m, const place_t *p);
static void draw_marks(const frame_t *f, float sx, float sy, const place_t *p) {
    static uint8_t buf[4 * 64 * 40];
    /* (the empty map: no marks of the plugin's; me, as the map screen draws me, in the middle, turned as the marks are) */
    if (f == &g_efr) {
        /* (the entities' dots: each map point to the plugin's screen, as the tracked target's (see draw_track), then
         * turned and moved as the marks are; the game's orbs, or the grey orb in the kind's colour (the party's always);
         * their rings first, with the outline on; plain squares if the orbs could not be read) */
        maff_t m;
        if (g_ed_n && map_affine(f->v, sizeof(mvtx_t), sx, sy, &m)) {
            float a = m.g[0][1], b = m.g[0][2], c = m.g[1][1], d = m.g[1][2], det = a * d - b * c;
            int orbs = g_orbs && g_t[T_MRED] && g_t[T_MGREEN] && g_t[T_MBLUE];
            for (int pass = g_dot_ol > 0 ? 0 : 1; pass < 2 && fabsf(det) > 1e-12f; pass++) {
                int last = -1;
                for (int i = 0; i < g_ed_n; i++) {
                    int k = g_ed_kind[i];           /* (3: the party's, in its own colour) */
                    float ka = k < 3 ? g_ed_a[k] : g_trust_on ? g_trust_a : 0;
                    if (ka <= 0.004f) continue;
                    float du = g_ed_uv[2 * i] - m.g[0][0], dv = g_ed_uv[2 * i + 1] - m.g[1][0];
                    float x = m.px + (d * du - b * dv) / det, y = m.py + (-c * du + a * dv) / det;
                    float ox = (x - p->pcx) / p->k, oy = (y - p->pcy) / p->k;
                    float nx = p->cx + ox * p->c + oy * p->s, ny = p->cy - ox * p->s + oy * p->c;
                    if (crop_dist(nx, ny, p->cx, p->cy, p->hx, p->hy, p->rr) > 0) continue;
                    if (k == 1 && under_point(nx, ny, &m, p)) continue;   /* (an NPC under a map point's icon: the icon's) */
                    int pk = orbs && k < 3 ? k : 3;     /* (the picture: the kind's orb, or the grey one) */
                    IDirect3DBaseTexture8 *pic = orbx(pk, pass == 0);
                    if (!pic && pass == 0) continue;
                    float h = EMP_DOT / 2 * g_dot_k * p->mf * (pic ? (float)OX / OXI : 1);
                    DWORD al = (DWORD)(fminf(ka, 1) * g_marks_alpha * 255 + 0.5f) << 24;
                    DWORD cc = pass == 0 ? al : pk < 3 ? al | 0xffffff : al | g_kind_rgb[k];
                    int want = !pic ? 99 : pk + 10 * pass;
                    if (last != want) {                  /* (states only as they change) */
                        last = want;
                        if (!pic) flat_states(); else ox_states(pic);
                    }
                    cc = col(cc);
                    vtx_t q[4] = { { (nx - h) * g_okx, (ny - h) * g_oky, 0, 1, cc, 0, 0 }, { (nx + h) * g_okx, (ny - h) * g_oky, 0, 1, cc, 1, 0 },
                                   { (nx - h) * g_okx, (ny + h) * g_oky, 0, 1, cc, 0, 1 }, { (nx + h) * g_okx, (ny + h) * g_oky, 0, 1, cc, 1, 1 } };
                    IDirect3DDevice8_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(vtx_t));
                }
            }
            IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
            IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
            IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
        }
        if (!g_t[T_MARKER] || !g_t[T_ARROW]) return;
        float dx = g_emp_dir[0] * p->c + g_emp_dir[1] * p->s, dy = -g_emp_dir[0] * p->s + g_emp_dir[1] * p->c;
        /* (as long as the plugin's arrow is at its own size: about 14 canvas texels) */
        draw_player(p->cx * g_okx, p->cy * g_oky, dx, dy, (col(0xff000000u) >> 24) / 255.0f * g_marks_alpha * g_emp_arrow, 14 * g_arrow_k * g_okx);
        return;
    }
    static signed char dot[MAXREC];              /* (each mark a dot (its texture tiny) or not: the arrow) */
    for (int i = 0; i < f->n && i < MAXREC; i++) {
        D3DSURFACE_DESC d; IDirect3DBaseTexture8 *t = f->r[i].st.tex[0];
        dot[i] = t && IDirect3DBaseTexture8_GetType(t) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &d)) && d.Width <= 8;
    }
    /* Which mark is my arrow, and which are the target's. The plugin draws every entity as a dot (its entity picture,
     * a few texels), the one targeted as its target picture instead (a crosshair, larger), and me as its arrow (larger
     * still), turned about me: the map's middle. Mine is the largest picture near the middle, one only: a target
     * standing beside me is near the middle too (taken for mine, it was drawn as a second me and went from its place).
     * Any other larger mark is the target's: drawn as a dot of its kind, at a dot's size, so targeting changes nothing
     * on the map (the dot's picture borrowed from a dot drawn, the kind from its colour, else from the addon) */
    int mine = -1, dref = -1; float mine_area = -1, mine_d = 1e30f, dot_w = 0;
    /* (the plugin's frame: larger than half what this map shows of the plugin's, or than half the plugin's own map. The
     * first alone, the small map zoomed in far beyond the plugin's zoom (the big map open, zoomed out, the plugin at its
     * zoom), took my arrow for the frame: the small map showed none) */
    float frame_w = fmaxf(p->k * fmaxf(p->hx, p->hy), g_mk_psize / 2);
    for (int i = 0; i < f->n && i < MAXREC; i++) {
        const rec_t *r = &f->r[i];
        if (i == f->map_rec || r->bytes > sizeof buf || r->stride < 8) continue;
        const float *v = (const float *)(f->v + r->off);
        UINT nv = r->bytes / r->stride; float mx = 0, my = 0, x0 = 1e9f, x1 = -1e9f;
        for (UINT o = 0; o < nv; o++) { const float *q = (const float *)((const uint8_t *)v + o * r->stride);
            mx += q[0] / sx; my += q[1] / sy; x0 = fminf(x0, q[0] / sx); x1 = fmaxf(x1, q[0] / sx); }
        mx /= nv; my /= nv;
        if (x1 - x0 > frame_w) continue;
        if (dot[i]) { if (dref < 0 && r->pt == D3DPT_TRIANGLESTRIP && r->count == 2) { dref = i; dot_w = x1 - x0; } continue; }
        if (fabsf(mx - p->pcx) > x1 - x0 || fabsf(my - p->pcy) > x1 - x0) continue;
        D3DSURFACE_DESC d; IDirect3DBaseTexture8 *t = r->st.tex[0]; float area = 0;
        if (t && IDirect3DBaseTexture8_GetType(t) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &d))) area = (float)d.Width * d.Height;
        float dd = (mx - p->pcx) * (mx - p->pcx) + (my - p->pcy) * (my - p->pcy);
        if (area > mine_area || (area == mine_area && dd < mine_d)) { mine = i; mine_area = area; mine_d = dd; }
    }
    g_mk_mine = mine;
    /* (the map's mapping, for the trusts' places) */
    g_tm_ok = f->map_rec >= 0 && f->r[f->map_rec].stride == sizeof(mvtx_t) && map_affine(f->v + f->r[f->map_rec].off, f->r[f->map_rec].stride, sx, sy, &g_tm);
    for (int pass = g_dot_ol > 0 ? 0 : 1; pass < 2; pass++) {   /* (0: the dots' outlines, 1: the marks) */
    const states_t *last = NULL; int last_kind = -2;
    g_mk_n = 0;
    for (int i = 0; i < f->n; i++) {
        const rec_t *r = &f->r[i];
        if (i == f->map_rec || r->bytes > sizeof buf || r->stride < 8) continue;
        /* (the target's mark: as a dot, the dot's picture and states) */
        int as_dot = !dot[i] && i != mine && dref >= 0 && r->pt == D3DPT_TRIANGLESTRIP && r->count == 2;
        const states_t *st = as_dot ? &f->r[dref].st : &r->st;
        if (pass == 0 && (!(dot[i] || as_dot) || r->stride < 20)) continue;
        memcpy(buf, f->v + r->off, r->bytes);
        UINT nv = r->bytes / r->stride;
        float mx = 0, my = 0, x0 = 1e9f, x1 = -1e9f;
        for (UINT o = 0; o < r->bytes; o += r->stride) { float *q = (float *)(buf + o); q[0] /= sx; q[1] /= sy; mx += q[0]; my += q[1];
            x0 = fminf(x0, q[0]); x1 = fmaxf(x1, q[0]); }
        mx /= nv; my /= nv;
        if (x1 - x0 > frame_w) continue;                                  /* (larger than half the map: the plugin's frame, not a mark) */
        /* (my arrow: the plugin turns it about me, the plugin's middle, not about its picture's middle; that middle,
         * taken as a map place, went round me as I turned, the further the more our map is enlarged) */
        if (i == mine) {
            mx = p->pcx; my = p->pcy;
            /* (its turn smoothed: the plugin turns it as the game updates my facing, coarser than the frames and with
             * small corrections, which the big map, drawing it several times larger, showed as shaking; turned about
             * me by the smoothed angle less its own) */
            float da = arrow_smooth(buf, r->bytes, r->stride);
            if (fabsf(da) > 1e-5f) {
                float c = cosf(da), sn = sinf(da);
                for (UINT o = 0; o < r->bytes; o += r->stride) {
                    float *q = (float *)(buf + o), ux = q[0] - mx, uy = q[1] - my;
                    q[0] = mx + ux * c - uy * sn; q[1] = my + ux * sn + uy * c;
                }
            }
        }
        float ox = (mx - p->pcx) / p->k, oy = (my - p->pcy) / p->k;   /* (turned back: the map turns, so do they) */
        float nx = p->cx + ox * p->c + oy * p->s, ny = p->cy - ox * p->s + oy * p->c;
        if (crop_dist(nx, ny, p->cx, p->cy, p->hx, p->hy, p->rr) > 0) continue;
        /* (an NPC's dot under a map point's icon (the home point's crystal, a survival guide): the icon's, not drawn) */
        if (dot[i] && i != mine && g_tm_ok && dot_kind(*(const DWORD *)(f->v + r->off + 16)) == 1
            && !trust_at(mx, my, fmaxf(x1 - x0, dot_w)) && under_point(nx, ny, &g_tm, p)) continue;
        int quad = r->pt == D3DPT_TRIANGLESTRIP && r->count == 2;
        DWORD rc = *(const DWORD *)(f->v + r->off + 16);
        /* (a party member's dot (the plugin draws a trust's as an NPC's, a player's as a player's): the one where a
         * member stands, in the party's colour, or not drawn if hidden) */
        int trust = (dot[i] || as_dot) && trust_at(mx, my, fmaxf(x1 - x0, dot_w));
        if (trust && !g_trust_on) continue;
        int tk = -1;                             /* (the target's kind: by its colour, if one of the three, else the addon's) */
        if (as_dot) { tk = dot_kind(rc); if (tk < 0) tk = g_target_kind; if (tk >= 0) rc = (rc & 0xff000000u) | g_kind_rgb[tk]; }
        /* (the dot's picture: with the game's orbs, the kind's orb; the party's, the grey orb in its colour (see orbx);
         * its ring for the outline. Else the plugin's own dot, its outline drawn larger in black under it) */
        int kind = -1;
        if ((dot[i] || as_dot) && quad && r->stride >= 28) kind = trust ? 3 : g_orbs ? dot_kind(rc) : -1;
        IDirect3DBaseTexture8 *pic = kind >= 0 ? orbx(kind, pass == 0) : NULL;
        if (!pic) kind = -1;
        float k = (dot[i] || as_dot ? g_dot_k : g_arrow_k) * p->mf;   /* (each about its own middle; mf: the plugin's size to the small map's) */
        if (as_dot && x1 - x0 > 1e-4f) k *= dot_w / (x1 - x0);       /* (the target's: a dot's size) */
        if (kind >= 0) k *= (float)OX / OXI;                         /* (the picture's margin: the orb the dot's size) */
        else if (pass == 0) { float w = (x1 - x0) * k; k *= w > 0.01f ? (w + 2 * g_dot_ol) / w : 1; }
        /* (a dot's picture upright, however the map turns (as my ball): only its place turns with the map. Its quad made
         * again square about its middle, its side as the plugin's (from a corner's distance, however the plugin turned
         * it), its corners the strip's (0 top left, 1 top right, 2 bottom left, 3 bottom right)) */
        int upright = (dot[i] || as_dot) && quad && nv == 4 && r->stride >= 28;
        float hs = 0;
        if (upright) { const float *q0 = (const float *)(f->v + r->off); hs = hypotf(q0[0] / sx - mx, q0[1] / sy - my) / 1.41421356f * k; }
        for (UINT o = 0; o < r->bytes; o += r->stride) {
            float *q = (float *)(buf + o), dx = (q[0] - mx) * k, dy = (q[1] - my) * k;
            if (upright) { int j = o / r->stride; q[0] = (nx + ((j & 1) ? hs : -hs)) * g_okx; q[1] = (ny + ((j & 2) ? hs : -hs)) * g_oky; }
            else { q[0] = (nx + dx * p->c + dy * p->s) * g_okx; q[1] = (ny - dx * p->s + dy * p->c) * g_oky; }
            if (pass == 0) { DWORD *c = (DWORD *)(buf + o + 16); *c &= 0xff000000u; }   /* (black, as see-through as the dot) */
            if (g_marks_alpha < 0.999f && r->stride >= 20) { DWORD *c = (DWORD *)(buf + o + 16); *c = (*c & 0xffffff) | (DWORD)((*c >> 24) * g_marks_alpha + 0.5f) << 24; }
        }
        /* (my arrow as the map screen's: its facing from the plugin's arrow, which points up in its picture) */
        if (i == mine && g_game_arrow && r->stride >= 28 && g_t[T_MARKER] && g_t[T_ARROW]) {
            if (pass == 0) continue;
            float vmin = 1e9f, vmax = -1e9f, tx = 0, ty = 0, bx = 0, by = 0; int nt = 0, nb = 0;
            for (UINT o = 0; o < r->bytes; o += r->stride) { float v = ((float *)(buf + o))[6]; vmin = fminf(vmin, v); vmax = fmaxf(vmax, v); }
            for (UINT o = 0; o < r->bytes; o += r->stride) {
                float *q = (float *)(buf + o);
                if (q[6] < (vmin + vmax) / 2) { tx += q[0]; ty += q[1]; nt++; } else { bx += q[0]; by += q[1]; nb++; }
            }
            float dx = nt && nb ? tx / nt - bx / nb : 0, dy = nt && nb ? ty / nt - by / nb : -1, dl = sqrtf(dx * dx + dy * dy);
            if (dl < 1e-4f) { dx = 0; dy = -1; dl = 1; }
            float len = dl > 1 ? dl : 22 * g_arrow_k * g_okx;   /* (from its back to its tip: the picture's height) */
            marks_flush(); last = NULL; last_kind = -2;
            draw_player(nx * g_okx, ny * g_oky, dx / dl, dy / dl, ((*(const DWORD *)(f->v + r->off + 16)) >> 24) / 255.0f * g_marks_alpha, len);
            continue;
        }
        if (trust) {                             /* (the party's colour, at its opacity) */
            DWORD ta = (DWORD)(fminf(g_trust_a, 1) * 255 + 0.5f);
            for (UINT o = 0; o < r->bytes; o += r->stride) {
                DWORD *c = (DWORD *)(buf + o + 16), a = (DWORD)((*c >> 24) * ta / 255);
                *c = a << 24 | (pass == 0 ? 0 : g_kind_rgb[3]);
            }
        } else if (tk >= 0)
            for (UINT o = 0; o < r->bytes; o += r->stride) { DWORD *c = (DWORD *)(buf + o + 16); *c = (*c & 0xff000000u) | (pass == 0 ? 0 : g_kind_rgb[tk]); }
        if (kind >= 0) for (UINT o = 0; o < r->bytes; o += r->stride) {   /* (the picture over the whole quad; an orb white under it) */
            DWORD *c = (DWORD *)(buf + o + 16); float *q = (float *)(buf + o), *q0 = (float *)(f->v + r->off + o);
            if (pass == 1 && kind < 3) *c |= 0xffffff;
            int j = o / r->stride;               /* (upright: the corner by its place in the strip, as placed above) */
            q[5] = upright ? (float)(j & 1) : q0[0] / sx > mx ? 1.0f : 0.0f; q[6] = upright ? (float)((j >> 1) & 1) : q0[1] / sy > my ? 1.0f : 0.0f;
        }
        if (as_dot && kind < 0)                  /* (the plugin's own dot: its picture over the whole quad, as its dots) */
            for (UINT o = 0; o < r->bytes; o += r->stride) { float *q = (float *)(buf + o), *q0 = (float *)(f->v + r->off + o); int j = o / r->stride;
                q[5] = upright ? (float)(j & 1) : q0[0] / sx > mx ? 1.0f : 0.0f; q[6] = upright ? (float)((j >> 1) & 1) : q0[1] / sy > my ? 1.0f : 0.0f; }
        int same = last && !memcmp(st, last, sizeof *last) && kind == last_kind;
        if (!same || !quad || r->stride != g_mk_stride || (g_mk_n + 6) * r->stride > sizeof g_mk_list) marks_flush();
        if (!same) {
            states_set(st); last = st; last_kind = kind;
            if (kind >= 0) ox_states(pic);
        }
        if (quad) {                              /* (a strip's two triangles, 0 1 2 and 2 1 3, as a list) */
            static const int ix[6] = { 0, 1, 2, 2, 1, 3 };
            for (int q = 0; q < 6; q++) memcpy(g_mk_list + (g_mk_n + q) * r->stride, buf + ix[q] * r->stride, r->stride);
            g_mk_n += 6; g_mk_stride = r->stride;
        } else IDirect3DDevice8_DrawPrimitiveUP(g_dev, r->pt, r->count, buf, r->stride);
        g_stats[1]++;
    }
    marks_flush();
    }
}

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
    IDirect3DDevice8_SetTexture(g_dev, 0, tex_hd(ti));   /* (hdui's HD copy, if its pack has one: hdui swaps nothing on the screen) */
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
/* The game's map points (home points, survival guides, waypoints, ...) as its map screen shows them: each its icon
 * (the map screen's own: 0 maphp, 1 mapsg, 2 mapat, 3 sndgls), centred on its map point (u, v; from the addon, which
 * reads them from the game's list and places them as the tracked target), inside the crop (none past its edge) */
#define MAXPTS 64
static struct { int n; float uv[MAXPTS][2]; int icon[MAXPTS]; } g_pts;
static float g_pts_k = 1, g_pts_a = 1;
EXPORT void xm_points_alpha(float a) { g_pts_a = a < 0 ? 0 : a > 1 ? 1 : a; }
/* (a diagnosis) the last drawing of them: calls, drawn, past the crop, no icon; the first one's place (canvas texels),
 * the map's middle there, and the frame */
static struct { int calls, drawn, crop, notex; float tx, ty, cx, cy; unsigned at; } g_ptsd;
static void draw_points(const maff_t *m, const place_t *p) {
    g_ptsd.calls++; g_ptsd.at = g_presents;
    if (!g_pts.n) return;
    g_ptsd.drawn = g_ptsd.crop = g_ptsd.notex = 0;
    float a = m->g[0][1], b = m->g[0][2], c = m->g[1][1], d = m->g[1][2], det = a * d - b * c;
    if (fabsf(det) < 1e-12f) return;
    float s = 10 * g_pts_k;                     /* (its size: the game's 32-texel icon at about a third) */
    ui_states(0);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    for (int i = 0; i < g_pts.n; i++) {
        int ti = T_PHP + (g_pts.icon[i] & 3);
        if (!g_t[ti]) { g_ptsd.notex++; continue; }
        float du = g_pts.uv[i][0] - m->g[0][0], dv = g_pts.uv[i][1] - m->g[1][0];
        float x = m->px + (d * du - b * dv) / det, y = m->py + (-c * du + a * dv) / det;
        float ox = (x - p->pcx) / p->k, oy = (y - p->pcy) / p->k;
        float tx = p->cx + ox * p->c + oy * p->s, ty = p->cy - ox * p->s + oy * p->c;
        if (i == 0) { g_ptsd.tx = tx; g_ptsd.ty = ty; g_ptsd.cx = p->cx; g_ptsd.cy = p->cy; }
        if (crop_dist(tx, ty, p->cx, p->cy, p->hx, p->hy, p->rr) > 0) { g_ptsd.crop++; continue; }
        g_ptsd.drawn++;
        /* (the game's icons hold their alpha as it does, 8 of 15 for solid, doubled as drawn: solid at 0xff here (at
         * 0x80, the first version's, they were half see-through); hdui's HD copies keep the game's alpha too) */
        DWORD cc = col((DWORD)(g_pts_a * 255 + 0.5f) << 24 | 0x808080u);
        /* (the home point's crystal leans 45 degrees in its picture, top to the right: turned upright, a little smaller
         * so that its length is the icon's size) */
        float h = s / 2, c = 1, sn = 0;
        if ((g_pts.icon[i] & 3) == 0) { h = s * 0.38f; c = 0.70710678f; sn = -0.70710678f; }
        static const float CU[4][2] = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
        /* (sampled clear of its edge, not wrapped: the far edge's texels showed as a thin line along the near one,
         * beside the turned crystal, once no dot was under it) */
        IDirect3DBaseTexture8 *pt = tex_hd(ti);
        float e = cell_inset(pt, 1, 2 * h * g_okx);
        vtx_t q[4];
        for (int j = 0; j < 4; j++) {
            float ux = CU[j][0] * h, uy = CU[j][1] * h;
            q[j] = (vtx_t){ (tx + ux * c - uy * sn) * g_okx, (ty + ux * sn + uy * c) * g_oky, 0, 1, cc, CU[j][0] > 0 ? 1.0f - e : e, CU[j][1] > 0 ? 1.0f - e : e };
        }
        IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        IDirect3DDevice8_SetTexture(g_dev, 0, pt);
        strip(q, 4);
    }
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
    IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
}
/* the map points to show: n of them (no more than 64), their map points (u, v pairs) and icons; their size (1: the
 * game's map screen's, a little smaller) */
/* a dot at (x, y) (our canvas texels, placed and turned) under one of the map points' icons, shown: not drawn, the
 * icon is its place's (the home point's crystal, a survival guide's book: NPCs, the plugin draws them as dots too,
 * and the dot showed under the icon) */
static int under_point(float x, float y, const maff_t *m, const place_t *p) {
    if (!g_pts.n || g_pts_a <= 0.004f) return 0;
    float a = m->g[0][1], b = m->g[0][2], c = m->g[1][1], d = m->g[1][2], det = a * d - b * c, r = 10 * g_pts_k * 0.4f;
    if (fabsf(det) < 1e-12f) return 0;
    for (int i = 0; i < g_pts.n; i++) {
        if (!g_t[T_PHP + (g_pts.icon[i] & 3)]) continue;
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
/* (a diagnosis) the points held, times 16, plus which of their four icons are loaded (bits 0..3) */
EXPORT int xm_points_state(void) {
    int b = 0;
    for (int i = 0; i < 4; i++) if (g_t[T_PHP + i]) b |= 1 << i;
    return g_pts.n * 16 + b;
}
EXPORT void xm_points_debug(double *out) {
    out[0] = g_ptsd.calls; out[1] = g_ptsd.drawn; out[2] = g_ptsd.crop; out[3] = g_ptsd.notex;
    out[4] = g_ptsd.tx; out[5] = g_ptsd.ty; out[6] = g_ptsd.cx; out[7] = g_ptsd.cy; out[8] = (double)(g_presents - g_ptsd.at);
    out[9] = g_pts.n ? g_pts.uv[0][0] : 0; out[10] = g_pts.n ? g_pts.uv[0][1] : 0;
}
/* The compass's letters (its news sheet: N E / W S, 16x16 cells, drawn 16x16; N red c0804141, the others c0616161,
 * as the game draws them, measured from a capture), each astride the map's edge in its direction: north is where the
 * map's texture goes up (v less), east where it goes right, so they turn with the map. Drawn in the canvas over the
 * window's frame, as the game draws its compass: at the interface's resolution (HD with hdui, which replaces the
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
EXPORT void xm_big_grid(int on) { g_big.grid = on; }
/* (a diagnosis: each frame's plugin map as read, and the big map as placed, written to a file for some frames) */
static FILE *g_trace; static int g_trace_n;
EXPORT int xm_trace(const char *path, int frames) {
    if (g_trace) { fclose(g_trace); g_trace = NULL; }
    if (!path || frames <= 0) return 0;
    g_trace = fopen(path, "w"); g_trace_n = frames;
    if (g_trace) fprintf(g_trace, "frame ms pcx pcy psize span g00 g01 g02 g10 g11 g12 mp_u mp_v kz_small big_k big_turn\n");
    return g_trace != NULL;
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
    struct { float pos, off; int has; } div[4][16]; int nd[4] = { 0 };
    /* each edge on its own (top, bottom, left, right): along it, the map's u and v change evenly, at any turn; it is
     * split at the lines of whichever changes more along it (north up: the columns above and below, the rows beside),
     * each part a slanted cell that carries the map's line on across the band, at its angle */
    for (int e = 0; e < 4; e++) {
        int across = e < 2;                       /* (top and bottom run across) */
        float ex0 = e == 3 ? x1 : x0, ey0 = e == 1 ? y1 : y0, ex1 = e == 2 ? x0 : x1, ey1 = e == 0 ? y0 : y1;
        float uv0[2], uv1[2]; uv_at(m, p, ex0, ey0, uv0); uv_at(m, p, ex1, ey1, uv1);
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
        if (g_big.grid && (g_hr.f != &g_efr || g_gm_on)) draw_grid(&g_hr.m, &b);   /* (the grid alone: no squares to name; the game's map: its own, its texture its picture) */
        g_map_alpha = -1; g_marks_alpha = 1;
    }
    g_okx = g_oky = 1; g_alpha = a;
    states_set(&keep); states_release(&keep);
    g_self--;
}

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
static FILE *g_zt; static DWORD g_zt_from; static int g_zt_n;
EXPORT int xm_zonetrace(const char *path, int now) {
    if (g_zt) { fclose(g_zt); g_zt = NULL; }
    g_zt = path ? fopen(path, "w") : NULL; g_zt_from = 0; g_zt_n = 0;
    if (g_zt) { fprintf(g_zt, "ms frame bb zoning dial run plugin replace stride texw texh kind x0 y0 x1 y1 (canvas units) cmp_cx cmp_cy\n"); fflush(g_zt); }
    if (g_zt && now) g_zt_from = GetTickCount();   /* (now: from this moment, not the next zoning) */
    return g_zt != NULL;
}
static int zt_on(void) {
    if (!g_zt) return 0;
    if (!g_zt_from) return 0;
    if (GetTickCount() - g_zt_from > 40000 || g_zt_n > 20000) { fclose(g_zt); g_zt = NULL; return 0; }
    return 1;
}
/* 1: arriving, or (2) leaving, till the arrival: the compass is drawn for half a second more, and does not end it (it did: the line
 * then drawn without it showed on the black screen); 0: logged out */
EXPORT void xm_zoning(int on) { g_zoning = on; g_zoning_at = GetTickCount(); if (on && g_zt && !g_zt_from) g_zt_from = GetTickCount(); }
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
    /* (as see-through as nothing: not drawn at all; hdui, which draws the text again in its own font, showed it at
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
        quad(gx, gy, gx + w, gy + h, g->u0 / 256.0f, g->v0 / 256.0f, g->u1 / 256.0f, g->v1 / 256.0f, c, c, c, c);   /* (spaces too, as the game draws them: what reads its text, hdui, keeps the words) */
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

#include "soundwatch.h"
#include "gdiphook.h"
#include "buttons.h"
#define NAME_ROOM 14                         /* the row the tracked target's name takes below the buttons' */

/* --- the empty map --------------------------------------------------------------------------------------------------
 * Where the plugin draws no map (it hides itself in a zone whose map you have not found, with its "hide unknown maps"
 * on; or the zone has none), the addon says so, and a map of our own stands in for the plugin's: a quad as the
 * plugin's, in its place, of a parchment cell repeated, a square grid. Everything after it is as with the plugin's
 * map: the window and its rows stay (replacing the compass, it is the only compass there is), the letters on its
 * edge, my arrow in its middle (the plugin draws none: draw_marks draws it); the grid moves under me as I walk, turns
 * with me if the map does, and zooms with the map's zoom. EMP_CELL: a square's side (yalms), EMP_CELLS: how many
 * across the map at zoom 1: 100 yalms, as the plugin shows (its span at zoom 1, learned, is 100 yalms of its map in
 * every zone, whatever the map's scale: 0.039 of West Ronfaure's picture, scale 1; 0.156 of N. San d'Oria's, 4) */
#define EMP_CELL 20.0f
#define EMP_CELLS 5.0f
#define GT 64
static IDirect3DTexture8 *g_gtex;            /* (the parchment cell: a square, its edge the grid's line; all its levels) */
static float g_emp[4];                       /* my place (yalms: east, north), my facing (radians: 0 east, clockwise), turned with me */
/* the empty map's own opacity (the map opacity setting: the plugin applies it to its own map, ximap to this one) */
EXPORT void xm_empty_alpha(float a, float arrow) { g_emp_alpha = a < 0 ? 0 : a > 1 ? 1 : a; g_emp_arrow = arrow < 0 ? 0 : arrow > 1 ? 1 : arrow; }
/* on: the plugin draws no map; x, y: my place (yalms, x east, y north); heading: my facing (the game's: radians from
 * east, clockwise as seen from above); turn: the map turned with me (up my facing) */
EXPORT void xm_empty(int on, float x, float y, float heading, int turn) {
    g_empty = on; g_emp[0] = x; g_emp[1] = y; g_emp[2] = heading; g_emp[3] = (float)turn;
    g_emp_dir[0] = turn ? 0 : cosf(heading); g_emp_dir[1] = turn ? -1 : sinf(heading);
}
static uint32_t emp_texel(int x, int y, int n) {
    /* (parchment: a warm tan, a little uneven (two hashes, fine and coarse), the line along the cell's edge a darker brown) */
    float fx = (x + 0.5f) / n, fy = (y + 0.5f) / n;
    uint32_t hsh = (uint32_t)(x * 73856093u ^ y * 19349663u ^ n * 83492791u); hsh ^= hsh >> 13; hsh *= 0x5bd1e995u; hsh ^= hsh >> 15;
    /* (the paper the game's maps' own (their most common colours, F0E0B0 to E8D090), the line their grid's brown) */
    float grain = ((hsh & 255) / 255.0f - 0.5f) * 0.025f;
    float r = 0.94f + grain, g = 0.86f + grain, b = 0.65f + grain * 0.8f;
    float ex = fminf(fx, 1 - fx) * GT, ey = fminf(fy, 1 - fy) * GT;          /* (how far from the cell's edge, top level's texels) */
    float line = fminf(fmaxf(1.25f - fminf(ex, ey), 0), 1) * 0.5f;           /* (a line about two texels wide across the seam) */
    r += (0.55f - r) * line; g += (0.42f - g) * line; b += (0.22f - b) * line;
    int R = (int)(fminf(fmaxf(r, 0), 1) * 255 + 0.5f), G = (int)(fminf(fmaxf(g, 0), 1) * 255 + 0.5f), B = (int)(fminf(fmaxf(b, 0), 1) * 255 + 0.5f);
    return 0xff000000u | (uint32_t)R << 16 | (uint32_t)G << 8 | (uint32_t)B;
}
static int grid_make(void) {
    if (FAILED(IDirect3DDevice8_CreateTexture(g_dev, GT, GT, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_gtex))) { g_gtex = NULL; return 0; }
    static uint32_t px[GT * GT], half[GT * GT];
    for (int y = 0; y < GT; y++) for (int x = 0; x < GT; x++) px[y * GT + x] = emp_texel(x, y, GT);
    DWORD lv = IDirect3DTexture8_GetLevelCount(g_gtex);
    for (DWORD l = 0, n = GT; l < lv; l++, n /= 2) {
        if (l > 0) {                             /* (each level the one above it averaged, 2x2: the line fades as it thins) */
            for (DWORD y = 0; y < n; y++) for (DWORD x = 0; x < n; x++) {
                uint32_t s[4] = { px[(2 * y) * (2 * n) + 2 * x], px[(2 * y) * (2 * n) + 2 * x + 1], px[(2 * y + 1) * (2 * n) + 2 * x], px[(2 * y + 1) * (2 * n) + 2 * x + 1] };
                uint32_t o = 0xff000000u;
                for (int c = 0; c < 24; c += 8) o |= ((((s[0] >> c) & 255) + ((s[1] >> c) & 255) + ((s[2] >> c) & 255) + ((s[3] >> c) & 255) + 2) / 4) << c;
                half[y * n + x] = o;
            }
            memcpy(px, half, n * n * sizeof *px);
        }
        D3DLOCKED_RECT lr;
        if (FAILED(IDirect3DTexture8_LockRect(g_gtex, l, &lr, NULL, 0))) continue;
        for (DWORD y = 0; y < n; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, px + y * n, n * sizeof *px);
        IDirect3DTexture8_UnlockRect(g_gtex, l);
    }
    return 1;
}
/* the empty map's frame: its quad where the plugin would draw its map (the small map's place and square, screen
 * pixels), the mask over it 0..1, the map texture's place: my place in cells, EMP_CELLS / the zoom across, turned
 * so that my facing is up if the map turns with me (u east, v south); NULL: no place for it yet */
static const frame_t *empty_frame(void) {
    if (g_lsize <= 0 || !g_cw || !g_bbw || !g_dev) return NULL;
    if (!g_gtex && !grid_make()) return NULL;
    frame_t *f = &g_efr; rec_t *r = &f->r[0];
    if (f->n == 0) {                             /* (its states once: drawn as the plugin's map is, one texture) */
        IDirect3DDevice8 *d = g_dev;
        g_self++;
        states_t keep; states_get(&keep);
        ui_states(0);
        IDirect3DDevice8_SetTexture(d, 0, (IDirect3DBaseTexture8 *)(g_gm_on ? g_gm_tex : g_gtex)); IDirect3DDevice8_SetTexture(d, 1, NULL);
        DWORD ad = g_gm_on ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;   /* (the game's map: its edge, not repeated) */
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSU, ad);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSV, ad);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        IDirect3DDevice8_SetTextureStageState(d, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        IDirect3DDevice8_SetTextureStageState(d, 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        IDirect3DDevice8_SetTextureStageState(d, 2, D3DTSS_COLOROP, D3DTOP_DISABLE);
        IDirect3DDevice8_SetVertexShader(d, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2);
        states_get(&r->st);
        states_set(&keep); states_release(&keep);
        g_self--;
        r->pt = D3DPT_TRIANGLESTRIP; r->count = 2; r->stride = sizeof(mvtx_t); r->off = 0; r->bytes = 4 * sizeof(mvtx_t);
        f->n = 1; f->map_rec = 0; f->have_map = 1; f->used = r->bytes;
    }
    float sx = g_bbw / (float)g_cw, sy = g_bbh / (float)g_ch, S = fmaxf(g_lsize, g_lheight);
    float x0 = g_lx * sx, y0 = g_ly * sy, w = S * sx, h = S * sy;
    float hs = 0.5f * EMP_CELLS / (g_zp > 0.01f ? g_zp : 1), cu = g_emp[0] / EMP_CELL, cv = -g_emp[1] / EMP_CELL;
    if (g_gm_on) { hs *= EMP_CELL * g_gm_k; cu = g_gm_uv[0]; cv = g_gm_uv[1]; }   /* (the game's map: the same yalms across, in its texels) */
    float ph = g_emp[3] != 0 ? g_emp[2] + 1.5707963f : 0, c = cosf(ph), s = sinf(ph);
    uint32_t emp_c = (uint32_t)(g_emp_alpha * 255 + 0.5f) << 24 | 0xffffffu;   /* (its opacity: the map opacity set) */
    mvtx_t *v = (mvtx_t *)f->v;
    for (int i = 0; i < 4; i++) {
        float ex = (i & 1) ? 1.0f : -1.0f, ey = (i & 2) ? 1.0f : -1.0f;
        v[i] = (mvtx_t){ x0 + (ex + 1) / 2 * w, y0 + (ey + 1) / 2 * h, 0, 1, emp_c,
                         cu + hs * (ex * c - ey * s), cv + hs * (ex * s + ey * c), (ex + 1) / 2, (ey + 1) / 2 };
    }
    f->map[0] = x0; f->map[1] = y0; f->map[2] = x0 + w; f->map[3] = y0 + h;
    return f;
}
static void empty_release(void) {
    if (g_efr.n) { states_release(&g_efr.r[0].st); g_efr.n = 0; }
    if (g_gtex) { IDirect3DTexture8_Release(g_gtex); g_gtex = NULL; }
    gm_release();
    for (int k = 0; k < 4; k++) ox_release(k);   /* (the dots' pictures too, and my ball's) */
    ball_release();
}

/* our draws in the canvas: the window, the map in it, the window's lines and title over its edge */
static void draw_ours_(void);
static int g_hr_only;                        /* (draw_ours: the big map's data only) */
/* logged out, or on the loading screen, as the addon finds at the start of a frame: nothing of ours in it, whatever the opacity
 * last set (found at its end only, one frame of the map showed on the game's lost connection window) */
static int g_black;
EXPORT void xm_black(int on) { g_black = on; }
static void draw_ours(void) { if (g_black) { g_btn_shown = 0; return; } LONGLONG t0 = g_prof ? pf_now() : 0; draw_ours_(); if (t0) g_pf_ours += pf_now() - t0; }
static void draw_ours_(void) {
    const frame_t *f = &g_fr[g_cur ^ 1];
    if (g_on && g_empty && (g_own || !f->have_map || f->map_rec < 0) && !(f = empty_frame())) return;   /* (ours: chosen, or the plugin has none) */
    if (!g_on || !f->have_map || f->map_rec < 0 || !g_cw || !g_bbw) return;
    textures_make();                             /* (once, after the game's files are read) */
    float sx = g_bbw / (float)g_cw, sy = g_bbh / (float)g_ch;
    const rec_t *mr = &f->r[f->map_rec];
    const uint8_t *mv = f->v + mr->off;
    maff_t m; place_t p; float psize;
    if (mr->stride != sizeof(mvtx_t) || !map_affine(mv, mr->stride, sx, sy, &m) || !mask_place(&m, &p.pcx, &p.pcy, &psize) || psize < 1) return;
    /* (a rectangle: the plugin told the larger side, its square, so it draws all the rectangle shows) */
    float size = g_lsize > 0 ? g_lsize : psize, height = g_lsize > 0 && g_lheight > 0 ? g_lheight : size;
    p.cx = g_lsize > 0 ? g_lx + size / 2 : p.pcx; p.cy = g_lsize > 0 ? g_ly + height / 2 : p.pcy;
    float span = sqrtf(m.g[0][1] * m.g[0][1] + m.g[0][2] * m.g[0][2]) * psize;
    zoom_learn(span, mr->st.tex[0]); g_hr.span = span;
    p.hx = size / 2; p.hy = height / 2; p.k = psize / fmaxf(size, height) * zoom_k(g_zs, span, g_kz);   /* (its zoom against the plugin's) */
    /* (the marks as the plugin draws them for a map the small map's size, whatever size it draws at: while the big map
     * is open it draws at that one's, and its dots and arrow with it) */
    p.mf = fmaxf(size, height) / psize;
    g_hr.psize = psize; g_mk_psize = psize;
    /* the window as visible as the map: whoever fades the map (the addon's rules, the plugin, another addon), the
     * window fades with it */
    float keep_alpha = g_alpha;
    g_alpha *= (((const mvtx_t *)mv)->c >> 24) / 255.0f;
    float turn = g_turn ? atan2f(g_fwd[0], g_fwd[1]) : 0;      /* camera: its facing up (measured: +x east, +z north) */
    p.c = cosf(turn); p.s = sinf(turn);
    p.rr = fminf(fmaxf(g_radius, 0), fminf(p.hx, p.hy));
    g_mp_at = g_presents; g_mp[0] = 1; g_mp[1] = maff(&m, 0, p.pcx, p.pcy); g_mp[2] = maff(&m, 1, p.pcx, p.pcy); g_mp[3] = (double)(uintptr_t)mr->st.tex[0];
    /* (the big map's data only, the small map not drawn: replacing the compass, with no compass this frame) */
    if (g_hr_only) { g_hr.on = 1; g_hr.f = f; g_hr.mr = mr; g_hr.mv = mv; g_hr.m = m; g_hr.p = on_screen(p, sx, sy); g_hr.sx = sx; g_hr.sy = sy; g_hr.d = 0; g_alpha = keep_alpha; return; }
    g_self++;
    states_t keep; states_get(&keep);
    const recipe_t *rc = recipe();
    int win = g_alpha > 0.004f && rc != NULL;
    float mx0 = p.cx - p.hx, my0 = p.cy - p.hy, mx1 = p.cx + p.hx, my1 = p.cy + p.hy;
    float X0 = floorf(mx0 - pad_of(PAD_L)) + 0.5f, Y0 = floorf(my0 - pad_of(PAD_T)) + 0.5f, X1 = ceilf(mx1 + pad_of(PAD_R)) - 0.5f, Y1 = ceilf(my1 + pad_of(PAD_U)) - 0.5f;
    int btns = g_btn_on && g_t[T_ROUND] && g_t[T_FONT];
    /* the window's rows (it grows to hold them): below the map the zoom buttons at the right, beside the game's line
     * from under its compass, and below them, while a target is tracked, its name; above the map the zone's name */
    /* the line, as chosen: the day's orb and the time (what comes before the place's bracket), the place ("(K-7)") */
    char ltime[48] = "", lplace[24] = ""; int lorb = (g_label_on & 1) ? g_ldays : -1;
    {
        const char *b = strchr(g_ltext, '(');
        int tn = b ? (int)(b - g_ltext) : (int)strlen(g_ltext);
        while (tn > 0 && g_ltext[tn - 1] == ' ') tn--;
        if (g_label_on & 1) snprintf(ltime, sizeof ltime, "%.*s", tn, g_ltext);
        if ((g_label_on & 2) && b) snprintf(lplace, sizeof lplace, "%s", b);
    }
    char lmoon[8] = ""; if (g_moon_on) snprintf(lmoon, sizeof lmoon, "%d%%", g_moon_pct);
    int lab = win && (ltime[0] || lplace[0] || lorb >= 0 || lmoon[0]) && g_t[T_FONT];
    int name = g_track.on && g_name[0] && g_t[T_FONT] && win;
    /* the text's size: the game's own times the size chosen (tk), whatever the window's width: never larger with a
     * wider window. With the buttons: the whole line beside them if it fits there at that size (or nine tenths of
     * it); else the orb, time
     * and moon beside them and the place on a row of its own below (both smaller if they must be, alike); and if the
     * time and moon would be under three quarters of tk there, the whole line on a row of its own (smaller still only
     * if it must be). Without the buttons: the whole line in a row of its own, the time, the moon, then the place */
    int beside = btns;
    float bm = fmaxf(pad_of(PAD_B), 2);          /* (below the bottom rows: the bottom's padding) */
    float tk = g_text_k, tl = tk;
    float lx0 = X0 + 8, lx1 = beside ? X1 - 8 - BTN + 2 - BTN_STEP - 5 : X1 - 8;
    int lown = !beside, lsplit = 0;              /* (lsplit: the place on its own row, the rest beside the buttons) */
    if (lab) {
        float needa = (lorb >= 0 ? 12 : 0) + (ltime[0] ? text_width(ltime, 99) : 0) + (lmoon[0] ? ((ltime[0] || lorb >= 0) ? 4 : 0) + 12 + text_width(lmoon, 99) : 0);
        float needp = lplace[0] ? text_width(lplace, 99) : 0;
        float need = needa + (needa > 0 && lplace[0] ? 6 : 0) + needp;
        if (need * tl > lx1 - lx0) {
            /* (a little smaller to keep it on one row: nine tenths of tk; a font a few texels wider (hdui's) should not
             * move the place to a row of its own and the window with it) */
            if (beside && need * tk * 0.9f <= lx1 - lx0) tl = (lx1 - lx0) / need;
            else if (beside && needa > 0 && lplace[0] && needa * tk * 0.75f <= lx1 - lx0) {
                lsplit = 1; tl = fminf(tk, fminf((lx1 - lx0) / needa, ((X1 - 8) - lx0) / needp));
            } else {
                tl = (lx1 - lx0) / need;
                if (beside && tl < tk * 0.75f) { lown = 1; lx1 = X1 - 8; tl = fminf(tk, (lx1 - lx0) / need); }
            }
        }
    }
    float tn = lab ? tl : tk;                    /* (the name the line's size: all the window's text alike) */
    float labrow = lab && (lown || lsplit) ? ceilf(NAME_ROOM * tl) : 0, namerow = name ? ceilf(NAME_ROOM * tn) : 0;
    /* the zone's name above the map, in a row of its own: its padding (or the window's) above its text and below it
     * (at least 7 with a title, whose letters reach that far below the window's top) */
    int wx = g_wx_on && g_weather >= 0 && g_weather < 8 && g_elt[g_weather] && win;   /* (the weather's icon, left of the name) */
    int zon = (g_zname[0] || wx) && g_t[T_FONT] && win;
    float wxs = wx ? ceilf(11 * tn) : 0, wxw = wx ? wxs + ceilf(3 * tn) : 0;   /* (its size: the text's height; then a gap) */
    char zl[ZLINES][64]; int zn = 0;
    if (zon && g_zname[0]) { if (g_zwrap) zn = wrap_lines(g_zname, (X1 - 8) - (X0 + 8 + wxw), tn, zl); else { snprintf(zl[0], 64, "%s", g_zname); zn = 1; } }
    else if (zon) { zl[0][0] = 0; zn = 1; }
    float zstep = ceilf(12 * tn);                /* (from one of its lines to the next) */
    float zp = fmaxf(g_zpad >= 0 ? g_zpad : pad_of(PAD_T), g_title[0] && g_t[T_TITLE] ? 7 : 2), zrow = zon ? 2 * zp + ceilf(11 * tn) + (zn - 1) * zstep - pad_of(PAD_T) : 0;
    /* (the compass's letters astride the map's top edge reach half their size above it: the room above the map kept
     * clear of them, under the zone's name, or else under the title, whose letters reach 7 below the window's top;
     * at the default padding (8) the N, north up, covered the title) */
    float nt = g_news_on && g_t[T_NEWS] ? ceilf(8 * g_news_k) + 1 : 0;
    if (zon) zrow += fmaxf(0, nt - zp);
    else if (win && g_win_k > 0.004f && g_title[0] && g_t[T_TITLE] && nt > 0) Y0 -= fmaxf(0, ceilf(7 + nt - (my0 - Y0)));
    Y0 -= zrow;
    float rows = (beside ? BTN : 0) + labrow + namerow;
    if (rows > 0) Y1 += rows + bm;                  /* (the map, the padding under it, the rows, the bottom's padding) */
    else Y1 = ceilf(my1 + pad_of(PAD_B)) - 0.5f;    /* (no rows: the bottom's padding under the map) */
    float ax, ay; int covered = 0;
    /* (a frame with no compass seen while replacing it (a moment between its draws, as on Windower): where it was last,
     * not the place the window is set at (the top left by default), which jumped there for a frame) */
    static float last_ax, last_ay; static int have_anchor;
    int anchored = g_replace && compass_anchor(&ax, &ay);
    if (anchored) { last_ax = ax; last_ay = ay; have_anchor = 1; }
    else if (g_replace && have_anchor) { ax = last_ax; ay = last_ay; anchored = 1; }
    if (anchored) {                              /* (in the compass's place: the whole window moved there) */
        float dx = ax - X0, dy = floorf(ay - Y1);
        X0 += dx; X1 += dx; lx0 += dx; lx1 += dx; Y0 += dy; Y1 += dy; p.cx += dx; p.cy += dy;
        /* (a window of the game's over its place (the battle's commands, the cursor on the chat log): the game shows its
         * small compass beside it, but this window, larger, drawn where the compass is in the game's order, would be
         * over that window: not shown while one is there (last frame's windows; the chat log below it is not one) */
        const int o = g_cur ^ 1;
        for (int i = -1; i < g_nwins[o]; i++) {
            const float *w = i < 0 ? g_cover : g_wins[o][i];
            if (i < 0 && !(g_cover[2] > g_cover[0])) continue;
            if (w[0] < X1 - 2 && w[2] > X0 + 2 && w[1] < Y1 - 2 && w[3] > Y0 + 2) { g_alpha = 0; covered = 1; break; }
        }
    } else if (g_cw > 0 && g_ch > 0) {           /* (where it was set: kept inside the interface, whole (a place saved at
        * another UI scale, or the window grown by its rows, put it partly off its right edge); the title's letters
        * reach above its top) */
        float top = 0.5f + (g_title[0] && g_t[T_TITLE] ? 7 : 0), dx = 0, dy = 0;
        if (X1 > g_cw - 0.5f) dx = g_cw - 0.5f - X1;
        if (X0 + dx < 0.5f) dx = 0.5f - X0;
        if (Y1 > g_ch - 0.5f) dy = g_ch - 0.5f - Y1;
        if (Y0 + dy < top) dy = top - Y0;
        dx = roundf(dx); dy = roundf(dy);
        X0 += dx; X1 += dx; lx0 += dx; lx1 += dx; Y0 += dy; Y1 += dy; p.cx += dx; p.cy += dy;
    }
    snap(&p, sx, sy);
    g_placed[0] = p.cx - p.hx; g_placed[1] = p.cy - p.hy; g_placed[2] = 2 * p.hx; g_placed[3] = 2 * p.hy;
    g_winrect[0] = X0; g_winrect[1] = Y0; g_winrect[2] = X1; g_winrect[3] = Y1;
    if (covered) {                               /* (and the map with it: drawn at the plugin's opacity, not the window's, it
                                                  * stayed, without its window (0.26.17: the KO's "Return to Home Point?")) */
        g_btn_shown = 0;
        states_set(&keep); states_release(&keep);
        g_alpha = keep_alpha;
        g_self--;
        if (g_big.on) { g_hr.on = 1; g_hr.f = f; g_hr.mr = mr; g_hr.mv = mv; g_hr.m = m; g_hr.p = on_screen(p, sx, sy); g_hr.sx = sx; g_hr.sy = sy; g_hr.d = 0; }
        return;
    }
    float rowb = Y1 - namerow - labrow - bm;        /* (the buttons' row's bottom) */
    if (btns) {
        float bx = X1 - 8 - BTN, by = rowb - BTN;
        g_btn[1].x = bx + 2; g_btn[1].y = by + 2; g_btn[0].x = bx + 2 - BTN_STEP; g_btn[0].y = by + 2;
        g_btn_k[0] = sx; g_btn_k[1] = sy;
    }
    float a_all = g_alpha;                       /* (the window's own pieces at its own opacity: background, frame, title) */
    if (g_eff_on && (!g_eff_want || g_eff_n < 25)) {   /* (the Window Effect: the window growing or shrinking, empty) */
        float n = g_eff_n / 25, A = g_eff_want ? 1 : 0.5f;
        if (win && g_win_k > 0.004f && n > 0) {
            g_xf = 1; g_xcx = (X0 + X1) / 2; g_xcy = (Y0 + Y1) / 2;
            g_xs = n * n; g_alpha = a_all * g_win_k * A;
            window_square(rc, X0, Y0, X1, Y1); trim_square(rc, X0, Y0, X1, Y1);
            if (0.75f - n > 0) {                 /* (its copy, growing past it and fading, over it) */
                g_xs = 1.6f * n; g_alpha = a_all * g_win_k * A * (0.75f - n);
                window_square(rc, X0, Y0, X1, Y1); trim_square(rc, X0, Y0, X1, Y1);
            }
            g_xf = 0;
        }
        g_btn_shown = 0;
        states_set(&keep); states_release(&keep);
        g_alpha = keep_alpha;
        g_self--;
        /* (the big map shown all the same: the small map's sharp copy drawn see-through, the big one after it) */
        if (g_big.on) { g_hr.on = 1; g_hr.f = f; g_hr.mr = mr; g_hr.mv = mv; g_hr.m = m; g_hr.p = on_screen(p, sx, sy); g_hr.sx = sx; g_hr.sy = sy; g_hr.d = 0; }
        return;
    }
    g_alpha = a_all * g_win_k;
    if (win && g_win_k > 0.004f) window_square(rc, X0, Y0, X1, Y1);
    g_alpha = a_all;
    /* (the big map open: the plugin's map is kept at full for it; the small map's as see-through as its window) */
    if (g_big.on) { g_map_alpha = g_alpha; g_marks_alpha = g_alpha; }
    draw_map(mr, mv, &m, &p);
    /* (the vignette here too: the canvas is cleared to the crop's edge only, and its texels astride the edge, kept,
     * showed the map undarkened round the sharp one, most at the corners) */
    if (g_vignette > 0.004f) vignette(&p);
    if ((g_border >> 24) && g_border_w > 0) { flat_states(); border(&p); }
    draw_marks(f, sx, sy, &p);
    draw_points(&m, &p); draw_track(&m, &p, 0); draw_target(&m, &p, 0);
    g_map_alpha = -1; g_marks_alpha = 1;
    /* the map's place in the canvas cleared to alpha 0 (to the border's outer edge when it is opaque), for the sharp
     * map drawn on the screen before the canvas is copied over it; half a texel wider, the sharp map's map or border
     * solid as far: with xihdui the canvas is 4 times the game's, its pixels not the screen's, and where the edge fell
     * short the window's background stayed over the sharp map's edge, a dark line along part of it */
    int solid = (g_border >> 24) == 0xff && g_border_w > 0;   /* (fine: to the middle of the border, the same on both sides of it) */
    clear_alpha(&p, solid && fine(sx) ? -border_w() / 2 : (solid ? -g_border_w : 0) - GROW);
    g_hr.on = 1; g_hr.f = f; g_hr.mr = mr; g_hr.mv = mv; g_hr.m = m; g_hr.p = on_screen(p, sx, sy); g_hr.sx = sx; g_hr.sy = sy; g_hr.d = g_alpha;
    g_alpha = a_all * g_win_k;
    if (win && g_win_k > 0.004f) { trim_square(rc, X0, Y0, X1, Y1); g_stats[3]++; }
    g_alpha = a_all;
    if (g_alpha > 0.004f) draw_news(&m, &p);
    if (btns && win) draw_buttons(); else g_btn_shown = 0;
    if (lab) {                                   /* (the orb 10x10 at 61808080, then the text a texel after, as the game's) */
        float lx = lx0, ly = floorf(lown ? Y1 - namerow - bm - 11 * tl : rowb - BTN / 2.0f - 5.5f * tl) + 0.5f;
        if (lorb >= 0 && g_t[T_DAYS]) {
            float u = (lorb % 4) * 16 / 64.0f, v = (lorb / 4) * 16 / 64.0f, e = 1 / 64.0f;
            ui_states(0); IDirect3DDevice8_SetTexture(g_dev, 0, tex_hd(T_DAYS));   /* (hdui's HD balls, if its pack has them) */
            IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
            /* (hdui draws the time in its own font, its digits reaching 0.4 lower than the game's: the ball as much lower,
             * centred on them; measured, hdui 0.12.27) */
            float bo = g_hs_ok && g_hsc.live ? 0.4f * tl : 0;
            quad(lx, ly + tl + bo, lx + 10 * tl, ly + 11 * tl + bo, u, v + e, u + 14 * e, v + 15 * e, 0x61808080, 0x61808080, 0x61808080, 0x61808080);
            lx += 12 * tl;
        }
        /* the time after the orb; the place in the middle of what is left (up to the buttons, or the window's edge) */
        if (ltime[0]) { draw_text(lx, ly, ltime, lx1, 0xc0808080, tl); lx += text_width(ltime, 99) * tl; }
        if (lmoon[0]) {                          /* (the moon after the time: its disc, the orb's size, and how full) */
            if (ltime[0] || lorb >= 0) lx += 4 * tl;
            draw_moon(lx, ly + tl, 10 * tl, (float)g_moon_pct, g_moon_wax);
            lx += 12 * tl;
            draw_text(lx, ly, lmoon, lx1, 0xc0808080, tl); lx += text_width(lmoon, 99) * tl;
        }
        if (lplace[0] && lsplit)                 /* (on its own row below the buttons', at the left) */
            draw_text(lx0, floorf(Y1 - namerow - bm - 11 * tl) + 0.5f, lplace, X1 - 8, 0xc0808080, tl);
        else if (lplace[0]) {
            float pw = text_width(lplace, 99) * tl;
            float px = (ltime[0] || lorb >= 0 || lmoon[0]) ? floorf(lx + fmaxf((lx1 - lx - pw) / 2, 2 * tl)) + 0.5f : lx;
            draw_text(px, ly, lplace, lx1, 0xc0808080, tl);
        }
    }
    if (name) draw_text(X0 + 8, floorf(Y1 - bm - 11 * tn) + 0.5f, g_name, X1 - 8, 0xc0808080, tn);
    if (zon && wx) {                             /* (the weather's icon, as the game's: its 16-texel picture, the text's height) */
        float iy = floorf(Y0 + zp) + 0.5f;
        ui_states(0); IDirect3DDevice8_SetTexture(g_dev, 0, (IDirect3DBaseTexture8 *)g_elt[g_weather]);
        IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        quad(X0 + 8, iy, X0 + 8 + wxs, iy + wxs, 0, 0, 1, 1, 0x80808080, 0x80808080, 0x80808080, 0x80808080);
    }
    for (int i = 0; zon && i < zn; i++) if (zl[i][0]) draw_text(X0 + 8 + wxw, floorf(Y0 + zp + i * zstep) + 0.5f, zl[i], X1 - 8, 0xc0808080, tn);
    draw_btn_cursor();
    states_set(&keep); states_release(&keep);
    g_alpha = keep_alpha;
    g_stats[0]++;
    g_self--;
}

/* --- hooks ------------------------------------------------------------------------------------------------------ */
/* What the game has set, asked through the device's vtable (the top of the chain), not taken from the call that reached
 * us: a hook above ours (hdui) may have changed that call (its larger canvas, an HD texture), and answers Get* calls
 * with what the game set. So ximap sees the same above or below it. */
static IDirect3DBaseTexture8 *game_tex0(IDirect3DDevice8 *d) {
    IDirect3DBaseTexture8 *t = NULL;
    g_self++;
    if (SUCCEEDED(IDirect3DDevice8_GetTexture(d, 0, &t)) && t) IDirect3DBaseTexture8_Release(t);   /* (only compared: the game holds it) */
    g_self--;
    return t;
}
static void game_rt(IDirect3DDevice8 *d) {
    IDirect3DSurface8 *rt = NULL; D3DSURFACE_DESC sd;
    g_self++;
    if (SUCCEEDED(IDirect3DDevice8_GetRenderTarget(d, &rt)) && rt) {
        if (SUCCEEDED(IDirect3DSurface8_GetDesc(rt, &sd))) { g_rtw = sd.Width; g_rth = sd.Height; g_rt_bb = sd.Width == g_bbw && sd.Height == g_bbh; }
        IDirect3DSurface8_Release(rt);
    }
    g_self--;
}
/* the compass's run over (the canvas's next draw outside it, or the canvas left): the window in the compass's place,
 * now, as much as this frame's compass shows (its dial's area against its full area, its alpha against its own);
 * coming and going at once, it is there while the compass is whole or growing (coming), gone as soon as it shrinks or
 * fades (going) */
static void rep_end(void) {
    g_cmp_run = 0;
    if (g_rep_drawn) return;
    g_rep_drawn = 1;
    int qi = (g_dial_nq < NDQ ? g_dial_nq : NDQ) - 1;   /* (the whole compass as far as the quads drawn so far) */
    float full = qi >= 0 ? g_full_at[qi] : 0;
    float a = g_dial_area, vis = fminf(full > 0 ? a / full : 1, g_dial_alpha / 192.0f);
    /* (there: it comes when the compass grows or is whole, goes when it shrinks or fades; a frame where the compass
     * holds still keeps it as it was) */
    if (vis >= 0.98f || vis > g_rep_prev + 0.001f) g_rep_on = 1;
    else if (vis < g_rep_prev - 0.001f) g_rep_on = 0;
    g_rep_prev = vis;
    if (g_eff_on) { g_eff_want = g_rep_on; draw_ours(); }   /* (the Window Effect: opening or closing with the compass) */
    else if (!g_replace_snap || g_rep_on) draw_ours();
}
static HRESULT hk_SetRenderTarget_(int inst, IDirect3DDevice8 *self, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) {
    PASS(SetRT_t, H_SETRT, self, rt, z);
    if (!g_self && !g_rt_bb && g_cmp_run && g_dial_seen) rep_end();   /* (the canvas left with the compass its last) */
    /* (replacing the compass, the window not drawn this frame (no compass, or the compass going and the window with
     * it, at once): the big map shown all the same, the small one not; it flashed in the frames it was not taken) */
    if (!g_self && !g_rt_bb && g_drawn && g_replace && g_big.on && !g_hr.on) { g_hr_only = 1; draw_ours(); g_hr_only = 0; }
    HRESULT hr = NEXT(SetRT_t, H_SETRT, self, rt, z);
    if (!g_self && rt) {
        /* the back buffer is never replaced, and while a hook above is still setting it, it may yet answer with the
         * target before: so the back buffer is taken as given, anything else asked of the device at the next draw (by
         * then a hook above has set it) */
        D3DSURFACE_DESC d = { 0 };
        if (SUCCEEDED(IDirect3DSurface8_GetDesc(rt, &d)) && d.Width == g_bbw && d.Height == g_bbh) { g_rtw = d.Width; g_rth = d.Height; g_rt_bb = 1; g_call_w = 0; }
        else { g_rt_bb = 0; g_rt_ask = 1; g_call_w = d.Width; g_call_h = d.Height; }   /* (the one the call set: a hook above's, if it changed it) */
    }
    return hr;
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
    const void *vcall = v;                       /* (what is passed on: as it reached us) */
    if (g_self || !g_on) return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
    if (g_rt_ask) { g_rt_ask = 0; game_rt(self); }
    UINT nv = pt == D3DPT_TRIANGLESTRIP || pt == D3DPT_TRIANGLEFAN ? count + 2 : pt == D3DPT_TRIANGLELIST ? count * 3 : 0;
    /* a hook above ours (hdui) drawing the game's canvas larger has scaled the game's draws to it: what we read of them
     * (its windows, its compass and the line under it) is read in the game's own units, as the game drew them */
    static uint8_t scaled[64 * 64];
    if (!g_rt_bb && g_call_w && g_rtw && g_call_w != g_rtw && nv && stride >= 8 && stride <= 64 && nv * stride <= sizeof scaled) {
        float kx = g_rtw / (float)g_call_w, ky = g_rth / (float)g_call_h;
        memcpy(scaled, v, nv * stride);
        for (UINT k = 0; k < nv; k++) { float *q = (float *)(scaled + k * stride); q[0] *= kx; q[1] *= ky; }
        v = scaled;
    }
    if (zt_on() && nv && stride >= 16 && (g_cmp_c[0] != 0 || g_cmp_c[1] != 0) && g_cw && g_bbw) {
        float k = g_rt_bb ? g_cw / (float)g_bbw : 1, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (UINT i = 0; i < nv; i++) { const float *q = (const float *)((const uint8_t *)v + i * stride);
            x0 = fminf(x0, q[0] * k); y0 = fminf(y0, q[1] * k); x1 = fmaxf(x1, q[0] * k); y1 = fmaxf(y1, q[1] * k); }
        float cx = g_cmp_c[0], cy = g_cmp_c[1];
        if (x1 >= cx - 100 && x0 <= cx + 270 && y1 >= cy - 60 && y0 <= cy + 60) {
            IDirect3DBaseTexture8 *t = game_tex0(self); D3DSURFACE_DESC td; UINT tw = 0, th = 0;
            if (t && IDirect3DBaseTexture8_GetType(t) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &td))) { tw = td.Width; th = td.Height; }
            int kd = (!g_rt_bb && t && pt == D3DPT_TRIANGLESTRIP && count == 2) ? tex_kind(t) : -9;
            fprintf(g_zt, "%lu %u %d %d %d %d %d %d %u %u %u %d %.1f %.1f %.1f %.1f %.1f %.1f\n", (unsigned long)(GetTickCount() - g_zt_from), g_presents, g_rt_bb, g_zoning, g_dial_seen, g_cmp_run, g_plugin, g_replace,
                    stride, tw, th, kd, x0, y0, x1, y1, cx, cy);
            g_zt_n++;
        }
    }
    /* zoning, replacing the compass: the game draws its compass (its line: time, day, place, weather) while the zone
     * loads, without its dial in the canvas, or straight on the screen, where the compass's run is not seen; until it
     * draws it in the canvas again, nothing in the compass's area is drawn (the screen's pixels read as the canvas's
     * units) */
    if (g_replace && g_zoning && !g_dial_seen && g_cw && g_bbw && (g_cmp_c[0] != 0 || g_cmp_c[1] != 0) && nv && pt == D3DPT_TRIANGLESTRIP && count == 2 &&
        (g_rt_bb ? !g_plugin && stride == sizeof(vtx_t) : stride >= 20)) {   /* (on the screen: the game's interface, not the plugin's) */
        float k = g_rt_bb ? g_cw / (float)g_bbw : 1, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (UINT i = 0; i < nv; i++) { const float *q = (const float *)((const uint8_t *)v + i * stride);
            x0 = fminf(x0, q[0] * k); y0 = fminf(y0, q[1] * k); x1 = fmaxf(x1, q[0] * k); y1 = fmaxf(y1, q[1] * k); }
        float cx = g_cmp_c[0], cy = g_cmp_c[1];
        /* (never the dial itself: it is what ends the zoning (seen, the compass's own run hides the rest), and hidden
         * here it was never seen, the zoning not ending till its minute was up, the map's window not drawn meanwhile) */
        int dial = 0, line = 0;
        IDirect3DBaseTexture8 *t = game_tex0(self); D3DSURFACE_DESC td;
        if (!g_rt_bb) dial = t && tex_kind(t) == 102;
        /* (the line's own textures, its letters (256x256) and the day's orb (64x64): at zone-in the game slides the chat
         * log up into place and the line with it, from about 70 texels lower; the chat log's pieces there are others) */
        if (t && IDirect3DBaseTexture8_GetType(t) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &td)))
            line = (td.Width == 256 && td.Height == 256) || (td.Width == 64 && td.Height == 64);
        if (line && !g_rt_bb) { int kk = tex_kind(t); if (kk == 100 || kk == 101) line = 0; }   /* (the menu cursor: 64x64 too) */
        /* (the line followed by its row: the game slides it up with the chat log, which at zone-in can stand higher than
         * where the compass was last seen, and the line rose out of the area above (a trace: from 401 to 369, 70 above
         * the compass's middle, 2 to 8 a frame). Its day's orb (a 64x64 picture drawn about 10 across, left of the time)
         * marks the row; the orb comes after the letters, so they are matched with the row of a frame or two ago, a
         * step's slide (up to 12) above or below it; everything small on that row from the orb on is the line's) */
        static float zr_y0, zr_y1, zr_x0; static unsigned zr_at;
        float w = x1 - x0, h = y1 - y0;
        /* (the chat log never: at zone-in it stands where the compass was last seen (the compass's middle inside it), and
         * its top trim, its corner and the first letters of its rows went with the area below. Its top is known by its
         * background (a window's, wider than 300), drawn before its pieces and letters; and the line, above it, by the
         * frame before's: nothing starting at or below that top is hidden (the line, sliding up, crosses it: its top above) */
        static float zc_top; static unsigned zc_at;
        /* (not the ghost of the log closing, which the Window Effect grows past its place and the screen's left: the line was
         * below its top, and showed alone for a frame or two as the zone was left) */
        if (!g_rt_bb && t && w > 300 && x0 >= 10 && x0 <= cx && x1 >= cx && tex_kind(t) == 0) { zc_top = y0; zc_at = g_presents; }
        int chat = zc_at && g_presents - zc_at <= 2 && y0 >= zc_top - 1;
        int orb = !dial && !chat && line && td.Width == 64 && w >= 8 && w <= 14 && h >= 8 && h <= 14 && x0 >= cx - 90 && x0 <= cx + 90;
        if (orb) { zr_y0 = y0; zr_y1 = y1; zr_x0 = x0; zr_at = g_presents; }
        int onrow = !dial && !chat && zr_at && g_presents - zr_at <= 2 && h <= 16 && y0 >= zr_y0 - 12 && y1 <= zr_y1 + 6 && x0 >= zr_x0 - 2 && x1 <= cx + 260;
        if (orb || onrow || (!dial && !chat && x1 - x0 <= 130 && y1 - y0 <= 100 && x0 >= cx - 90 && y0 >= cy - 50 && y1 <= cy + (line ? 120 : 44) && (x1 <= cx + 90 || (y0 >= cy + 18 && x1 <= cx + 260)))) {
            if (zt_on()) { fprintf(g_zt, "  skip (zoning%s)\n", orb ? ", the line's orb" : onrow ? ", the line's row" : ""); }
            return D3D_OK;
        }
    }
    /* the canvas: our draws go in once, right after the game's copy of the scene (or before its first draw) */
    if (!g_rt_bb && !g_drawn && g_rtw >= 640 && g_rtw < g_bbw) {
        g_cw = g_rtw; g_ch = g_rth; g_drawn = 1;
        if (!g_replace) {                        /* (replacing the compass: drawn where its run ends, below) */
            if (covers(v, nv, stride) || tex_is_bb_sized(game_tex0(self))) { HRESULT r = NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride); draw_ours(); return r; }
            draw_ours();
            return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
        }
        /* (replacing the compass with the Window Effect, the compass gone: the window still closing, drawn here) */
        if (g_eff_on && !g_eff_want && g_eff_n > 0 && !g_cmp_last) {
            g_rep_drawn = 1;
            if (covers(v, nv, stride) || tex_is_bb_sized(game_tex0(self))) { HRESULT r = NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride); draw_ours(); return r; }
            draw_ours();
            return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
        }
    }
    /* the game's own windows: their background tells the window type it is set to */
    if (!g_rt_bb && pt == D3DPT_TRIANGLESTRIP && count == 2) {
        IDirect3DBaseTexture8 *t = game_tex0(self);
        int k = t ? tex_kind(t) : -1;
        if (k >= 100 && k < 102 && stride == sizeof(vtx_t)) anim_note(k - 100, (const vtx_t *)v);   /* (its cursor or arrow: the frame it shows) */
        if (k >= 0 && k < DAT_TYPES && stride == sizeof(vtx_t)) note_window((const vtx_t *)v);   /* (a window of the game's) */
        if (k == 102) g_cmp_run = g_replace;                             /* (the compass's run starts) */
        if (k >= 110 && k < 118 && g_dial_seen) g_wx_frame = k - 110;   /* (the weather's icon, in its run) */
        if (k == 102 && stride == sizeof(vtx_t)) {                       /* (the compass's dial: where it is) */
            const vtx_t *q = v;                                          /* (a tilted disc that turns: its middle stays) */
            if (!g_dial_seen) { g_dial[0] = g_dial[1] = g_dial[2] = 0; g_dial_area = 0; g_dial_alpha = 255; g_dial_seen = 1; g_dial_nq = 0; }
            for (int i = 0; i < 4; i++) { g_dial[0] += q[i].x; g_dial[1] += q[i].y; g_dial[2] += 1; g_dial_alpha = fminf(g_dial_alpha, (float)(q[i].c >> 24)); }
            /* (the quad's area: its strip's corners 0, 1, 3, 2 around it) */
            g_dial_area += 0.5f * fabsf((q[1].x - q[0].x) * (q[3].y - q[0].y) - (q[3].x - q[0].x) * (q[1].y - q[0].y)) +
                           0.5f * fabsf((q[3].x - q[0].x) * (q[2].y - q[0].y) - (q[2].x - q[0].x) * (q[3].y - q[0].y));
            if (g_dial_nq < NDQ) { g_dial_cum[g_dial_nq] = g_dial_area; if (g_dial_area > g_full_at[g_dial_nq]) g_full_at[g_dial_nq] = g_dial_area; }
            g_dial_nq++;
        }
    }
    /* the game's line under its compass: read (its glyphs and orb), to be shown in the map's window */
    if (!g_rt_bb && g_dial_seen && stride == sizeof(vtx_t) && pt == D3DPT_TRIANGLESTRIP && count == 2) {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (UINT i = 0; i < nv; i++) { const vtx_t *q = (const vtx_t *)((const uint8_t *)v + i * stride);
            x0 = fminf(x0, q->x); y0 = fminf(y0, q->y); x1 = fmaxf(x1, q->x); y1 = fmaxf(y1, q->y); }
        /* (the line: from 62 left of the dial's middle and 25.6 below it, as the game places it) */
        float cx = g_dial[0] / g_dial[2], cy = g_dial[1] / g_dial[2];
        if (x0 >= cx - 75 && x1 <= cx + 70 && y0 >= cy + 22 && y1 <= cy + 40) label_note((const vtx_t *)v);
    }
    /* the compass replaced: its run of draws not drawn */
    if (!g_rt_bb && g_cmp_run && g_dial_seen && nv && stride >= 16) {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (UINT i = 0; i < nv; i++) { const float *q = (const float *)((const uint8_t *)v + i * stride);
            x0 = fminf(x0, q[0]); y0 = fminf(y0, q[1]); x1 = fmaxf(x1, q[0]); y1 = fmaxf(y1, q[1]); }
        float cx = g_dial[0] / g_dial[2], cy = g_dial[1] / g_dial[2];
        int in = x0 >= cx - 90 && y0 >= cy - 50 && y1 <= cy + 44 && (x1 <= cx + 90 || (y0 >= cy + 20 && x1 <= cx + 260));
        /* (a window of the game's drawn there after the compass (the battle's commands, the cursor on the chat log): not
         * the compass's; its run ends there, and the window is drawn (it was skipped with the compass, the map's window
         * shown where the commands should be); the map's window then hides while that window is over its place) */
        if (in && pt == D3DPT_TRIANGLESTRIP && count == 2) {
            IDirect3DBaseTexture8 *t = game_tex0(self); int kk = t ? tex_kind(t) : -1;
            if (kk >= 0 && kk < DAT_TYPES) in = 0;
        }
        if (in) { if (zt_on()) fprintf(g_zt, "  skip (compass run)\n"); return D3D_OK; }
        rep_end();
    }
    /* the game's copy of the canvas onto the screen: the sharp map goes on the screen first */
    if (g_rt_bb && g_hr.on && covers(v, nv, stride)) {
        IDirect3DBaseTexture8 *t = game_tex0(self); D3DSURFACE_DESC td;
        if (t && IDirect3DBaseTexture8_GetType(t) == D3DRTYPE_TEXTURE && SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)t, 0, &td)) &&
            td.Width == g_cw && td.Height == g_ch) {
            draw_sharp();
            HRESULT r = NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
            draw_after();
            return r;
        }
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
        const float away = 96;                    /* (nowhere near the map: not the plugin's, someone else's; passed on) */
        if (x1 < f->map[0] - away || y1 < f->map[1] - away || x0 > f->map[2] + away || y0 > f->map[3] + away)
            return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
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
    return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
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
/* hooked above again: a hook put in after ours (hdui reloaded) sees the game's calls first and may change them before
 * us (hdui draws the game's text its own way: the line under the compass could not be read). Once one has been there
 * a while (done loading), ours goes in again above it, on the slots it covers; the instance below stays in the chain
 * passing calls through. Four times, and one more for each half minute since: so two hooks that each want the top do
 * not take turns all the time, and the reloads of a session are followed (up to MAXI) (it was four for good: after the
 * fifth reload the line was gone until ximap was loaded again). */
static int g_cover_frames, g_restacks, g_restack_left = 4; static DWORD g_restack_at;
static void put(int h, void *fn);
/* hops: an instance of ours left in a chain with something over it is made a jump to its next (5 bytes over its
 * function's start, put back when it is taken out); g_hop_due: made so at the next frame (restack runs inside the
 * instance it buries) */
static uint8_t g_orig[NH][MAXI][5];
static char g_hop[NH][MAXI], g_hop_due[NH];
static char g_out[NH][MAXI];               /* (an instance spliced out of its chain: nothing calls it) */
static void hop_make(int h, int n) {
    if (g_hop[h][n]) return;
    uint8_t *c = g_hookfn[h][n]; DWORD old;
    if (!VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(g_orig[h][n], c, 5);
    int32_t rel = (int32_t)((uint8_t *)g_stack[h][n] - (c + 5));
    c[0] = 0xE9; memcpy(c + 1, &rel, 4);
    VirtualProtect(c, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), c, 5);
    g_hop[h][n] = 1;
}
static void hop_undo(int h, int n) {
    if (!g_hop[h][n]) return;
    uint8_t *c = g_hookfn[h][n]; DWORD old;
    if (!VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(c, g_orig[h][n], 5);
    VirtualProtect(c, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), c, 5);
    g_hop[h][n] = 0;
}
/* --- the shared protocol: our addons' DLLs (hdui, ximap, xiperf) each answer for their own hook functions ----
 *   int xi_chain_next(void *hook, void **next)    1 and the function that hook calls next, or 0 (not one of ours)
 *   int xi_chain_relink(void *hook, void *next)   1 once that hook calls next instead, or 0
 *   int xi_chain_first(void *hook)                1 while that hook should be called before others: ours, working (it
 *                                                 reads the game's own draws). hdui 0.16.8+, loaded after ximap, goes in
 *                                                 under it, and nothing has to be written above it again
 * Each instance of ours is its own function, so a pointer is never ambiguous */
static int ours(void *hook, int *ph, int *pn) {
    for (int h = 0; h < NH; h++) for (int n = 0; n < g_top[h]; n++)
        if (g_hookfn[h][n] == hook && !g_out[h][n]) { *ph = h; *pn = n; return 1; }
    return 0;
}
EXPORT int xi_chain_next(void *hook, void **next) {
    int h, n; if (!next || !ours(hook, &h, &n)) return 0;
    *next = g_stack[h][n]; return 1;
}
EXPORT int xi_chain_relink(void *hook, void *next) {
    int h, n; if (!next || !ours(hook, &h, &n)) return 0;
    g_stack[h][n] = next;
    if (g_hop[h][n]) {                           /* (a hop: its jump retargeted) */
        uint8_t *c = g_hookfn[h][n]; DWORD old; int32_t rel = (int32_t)((uint8_t *)next - (c + 5));
        if (VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old)) { memcpy(c + 1, &rel, 4); VirtualProtect(c, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), c, 5); }
    }
    return 1;
}
EXPORT int xi_chain_first(void *hook) {
    int h, n; return g_active && ours(hook, &h, &n) && n == g_top[h] - 1 && !g_hop[h][n];
}
typedef int (*chain_next_t)(void *, void **);
typedef int (*chain_relink_t)(void *, void *);
/* instance n of slot h out of its chain: walking down from the vtable, each hook's DLL asked what it calls next; the
 * one that calls ours is told to call what ours calls. 0 where a hook does not answer (ours stays) */
static int splice_out(int h, int n) {
    void *mine = g_hookfn[h][n], *cur = g_vtbl[g_vi[h]];
    for (int step = 0; step < 32 && cur && cur != mine; step++) {
        HMODULE m = NULL;
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)cur, &m) || !m) return 0;
        chain_next_t nf = (chain_next_t)(void *)GetProcAddress(m, "xi_chain_next");
        chain_relink_t rf = (chain_relink_t)(void *)GetProcAddress(m, "xi_chain_relink");
        void *nx = NULL;
        if (!nf || !rf || !nf(cur, &nx) || !nx) return 0;
        if (nx == mine) return rf(cur, g_stack[h][n]);
        cur = nx;
    }
    return 0;
}
/* an instance no longer working (something over it): out of the chain if the hooks above let it, else a hop */
static void retire(int h, int n) {
    if (g_out[h][n]) return;
    if (splice_out(h, n)) { hop_undo(h, n); g_out[h][n] = 1; } else hop_make(h, n);
}
/* our instances on top of their slots, not working (uninstalled, or hops): taken out, each slot back to its next;
 * then what is left (something over it) spliced out or made hops. Returns how many instances are still in chains */
static int unwind(void) {
    int left = 0;
    for (int h = 0; h < NH; h++) {
        for (int again = 0; again < 2; again++) {
            while (g_top[h] > 0 && (g_out[h][g_top[h] - 1] || (g_vtbl[g_vi[h]] == g_hookfn[h][g_top[h] - 1] && (!g_active || g_hop[h][g_top[h] - 1])))) {
                g_top[h]--;
                if (!g_out[h][g_top[h]]) put(h, g_stack[h][g_top[h]]);
                hop_undo(h, g_top[h]); g_out[h][g_top[h]] = 0;
            }
            if (again) break;
            for (int n = g_top[h] - (g_active ? 2 : 1); n >= 0; n--) retire(h, n);
        }
        for (int n = 0; n < g_top[h]; n++) left += !g_out[h][n];
    }
    return left;
}
static void restack(void) {
    int covered = 0;
    for (int h = 0; h < NH; h++) covered |= g_vtbl[g_vi[h]] != g_hookfn[h][g_top[h] - 1];
    if (!covered) { g_cover_frames = 0; return; }
    DWORD now = GetTickCount();
    if (g_restack_left >= 4) g_restack_at = now;
    else if (now - g_restack_at >= 30000) { g_restack_left++; g_restack_at = now; }
    if (++g_cover_frames < 120 || g_restack_left <= 0) return;
    g_cover_frames = 0; g_restacks++; g_restack_left--;
    for (int h = 0; h < NH; h++)
        if (g_vtbl[g_vi[h]] != g_hookfn[h][g_top[h] - 1] && g_top[h] < MAXI) {
            g_stack[h][g_top[h]] = g_vtbl[g_vi[h]]; put(h, g_hookfn[h][g_top[h]]); g_top[h]++;
            g_hop_due[h] = 1;                    /* (the one below is a hop now: made one after this call is out of it) */
        }
}
EXPORT int xm_restacks(void) { return g_restacks; }
/* (for replay: as if covered a while already, so the next frame's Present goes above) */
EXPORT void xm_test_restack(void) { g_cover_frames = 1000; }
static HRESULT hk_Present_(int inst, IDirect3DDevice8 *self, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) {
    PASS(Present_t, H_PRESENT, self, a, b, w, r);
    for (int h = 0; h < NH; h++) if (g_hop_due[h]) { g_hop_due[h] = 0; for (int n = g_top[h] - 2; n >= 0; n--) retire(h, n); }
    if (g_prof) {                                /* (the frame's: ours since the last Present, the worst kept) */
        LONGLONG o = g_pf_total - g_pf_next; if (o - g_pf_mark > g_pf_max) g_pf_max = o - g_pf_mark; g_pf_mark = o; g_pf_frames++;
    }
    restack();
    {                                            /* (the Window Effect's step: toward open or closed, as the game's windows go) */
        LARGE_INTEGER now, qf; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&qf);
        float dt = g_eff_t ? fminf((float)(now.QuadPart - g_eff_t) / (float)qf.QuadPart, 0.1f) : 0; g_eff_t = now.QuadPart;
        effect_source();
        if (g_eff_on && !g_eff_frozen && g_eff_N > 0) {
            /* (steps of N this frame: by real time; the game's own pace is 60 a second (whole 60 Hz ticks an update, its
             * updates at 60 Hz or less however fast frames are drawn: with TrueFPS at 120, a step a frame was twice it) */
            float steps = dt * (g_eff_timed ? g_eff_rate : 60);
            g_eff_n = fmaxf(0, fminf(25, g_eff_n + (g_eff_want ? 25 : -25) * steps / g_eff_N));
        }
    }
    if ((g_presents & 255) == 0) gdip_check();   /* (the plugin loaded after us, or loaded again) */
    if (g_zt && g_zt_from) { fprintf(g_zt, "-- frame %u ends\n", g_presents); fflush(g_zt); }
    g_cur ^= 1; frame_clear(&g_fr[g_cur]);       /* this frame's held draws are drawn in the next */
    g_presents++;
    label_frame();
    g_drawn = 0; g_plugin = 0; g_view_seen = 0; g_hr.on = g_hr.after = 0;
    return NEXT(Present_t, H_PRESENT, self, a, b, w, r);
}
static void release_all(void) {
    frame_clear(&g_fr[0]); frame_clear(&g_fr[1]);
}
static HRESULT hk_Reset_(int inst, IDirect3DDevice8 *self, D3DPRESENT_PARAMETERS *pp) {
    PASS(Reset_t, H_RESET, self, pp);
    release_all(); g_cw = g_ch = 0; g_drawn = 0; g_plugin = 0; g_ntseen = 0; g_hr.on = g_hr.after = 0;
    HRESULT r = NEXT(Reset_t, H_RESET, self, pp);
    read_bb(); g_rt_bb = 1; g_rtw = g_bbw; g_rth = g_bbh;   /* (Reset leaves the back buffer the target) */
    return r;
}

/* the hooks' instances: hk_<name>_<n> is instance n */
#define INST(n)     static HRESULT __stdcall hk_SetRenderTarget_##n(IDirect3DDevice8 *d, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) { PF_IN; HRESULT r_ = hk_SetRenderTarget_(n, d, rt, z); PF_OUT; return r_; }     static HRESULT __stdcall hk_DrawPrimitiveUP_##n(IDirect3DDevice8 *d, D3DPRIMITIVETYPE pt, UINT c, const void *v, UINT st) { PF_IN; HRESULT r_ = hk_DrawPrimitiveUP_(n, d, pt, c, v, st); PF_OUT; return r_; }     static HRESULT __stdcall hk_SetTransform_##n(IDirect3DDevice8 *d, D3DTRANSFORMSTATETYPE st, const D3DMATRIX *m) { PF_IN; HRESULT r_ = hk_SetTransform_(n, d, st, m); PF_OUT; return r_; }     static HRESULT __stdcall hk_EndScene_##n(IDirect3DDevice8 *d) { PF_IN; HRESULT r_ = hk_EndScene_(n, d); PF_OUT; return r_; }     static HRESULT __stdcall hk_Present_##n(IDirect3DDevice8 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { PF_IN; HRESULT r_ = hk_Present_(n, d, a, b, w, r); PF_OUT; return r_; }     static HRESULT __stdcall hk_Reset_##n(IDirect3DDevice8 *d, D3DPRESENT_PARAMETERS *pp) { PF_IN; HRESULT r_ = hk_Reset_(n, d, pp); PF_OUT; return r_; }
INST(0) INST(1) INST(2) INST(3) INST(4) INST(5) INST(6) INST(7) INST(8) INST(9) INST(10) INST(11) INST(12) INST(13) INST(14) INST(15)
INST(16) INST(17) INST(18) INST(19) INST(20) INST(21) INST(22) INST(23) INST(24) INST(25) INST(26) INST(27) INST(28) INST(29) INST(30) INST(31)
#define FILL(h, name) do { void *f_[MAXI] = { name##_0, name##_1, name##_2, name##_3, name##_4, name##_5, name##_6, name##_7, name##_8, name##_9, name##_10, name##_11, name##_12, name##_13, name##_14, name##_15, name##_16, name##_17, name##_18, name##_19, name##_20, name##_21, name##_22, name##_23, name##_24, name##_25, name##_26, name##_27, name##_28, name##_29, name##_30, name##_31 }; memcpy(g_hookfn[h], f_, sizeof f_); } while (0)

/* --- install ---------------------------------------------------------------------------------------------------- */
static void put(int h, void *fn) {
    DWORD old; void **p = &g_vtbl[g_vi[h]];
    VirtualProtect(p, sizeof *p, PAGE_EXECUTE_READWRITE, &old); *p = fn; VirtualProtect(p, sizeof *p, old, &old);
}
/* asked by a newer copy (another ximap DLL loaded later): our hops out where they are on top; how many are left */
/* (for tests) out[0]: our instances in the chains, out[1]: of them hops (jumps) */
EXPORT void xm_hops(int *out) {
    out[0] = out[1] = 0;
    for (int h = 0; h < NH; h++) for (int n = 0; n < g_top[h]; n++) { out[0] += !g_out[h][n]; out[1] += g_hop[h][n]; }
}
EXPORT int xm_unwind(void) { return g_vtbl && !g_active ? unwind() : 0; }
/* the other ximap DLLs still loaded (older versions, pinned; minimapnative-*.dll before the rename): each asked to
 * take its hops out */
static void unwind_others(void) {
    BOOL(WINAPI *en)(HANDLE, HMODULE *, DWORD, LPDWORD) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32EnumProcessModules");
    HMODULE mods[1024], self = NULL; DWORD need = 0;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)unwind_others, &self);
    if (!en || !en(GetCurrentProcess(), mods, sizeof mods, &need)) return;
    for (DWORD i = 0; i < need / sizeof(HMODULE) && i < 1024; i++) {
        if (mods[i] == self) continue;
        char path[MAX_PATH]; if (!GetModuleFileNameA(mods[i], path, sizeof path)) continue;
        const char *b = strrchr(path, '\\'); b = b ? b + 1 : path;
        if (_strnicmp(b, "ximap", 5) && _strnicmp(b, "minimapnative", 13)) continue;   /* (its old name too) */
        int (*uw)(void) = (void *)GetProcAddress(mods[i], "xm_unwind");
        if (!uw) uw = (void *)GetProcAddress(mods[i], "mmn_unwind");   /* (a copy from before 0.30.8, its exports' old prefix) */
        if (uw) uw();
    }
}
EXPORT int xm_install(void *dev) {
    if (!dev) return 1;
    if (g_active) return 0;
    /* stay loaded for the life of the game: when something hooks the device after us, uninstalling leaves our hooks in
     * its chain as pass-throughs, so this code must outlive the addon (unloaded, the next frame calls freed memory) */
    HMODULE self;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCSTR)xm_install, &self);
    g_dev = dev; g_vtbl = *(void ***)dev;
    g_vi[H_RESET] = VSLOT(Reset); g_vi[H_PRESENT] = VSLOT(Present); g_vi[H_SETRT] = VSLOT(SetRenderTarget);
    g_vi[H_ENDSCENE] = VSLOT(EndScene); g_vi[H_DPUP] = VSLOT(DrawPrimitiveUP);
    g_vi[H_SETXF] = VSLOT(SetTransform);
    FILL(H_RESET, hk_Reset); FILL(H_PRESENT, hk_Present); FILL(H_SETRT, hk_SetRenderTarget); FILL(H_ENDSCENE, hk_EndScene);
    FILL(H_DPUP, hk_DrawPrimitiveUP); FILL(H_SETXF, hk_SetTransform);
    unwind_others();                             /* (older copies' hops, and ours, out of the chains where they can be) */
    unwind();
    for (int h = 0; h < NH; h++) if (g_top[h] >= MAXI) return 2;
    for (int h = 0; h < NH; h++) { g_stack[h][g_top[h]] = g_vtbl[g_vi[h]]; put(h, g_hookfn[h][g_top[h]]); g_top[h]++; }
    g_fr[0].map_rec = g_fr[1].map_rec = -1;
    g_restacks = g_cover_frames = 0; g_hr.on = g_hr.after = 0;   /* (the DLL stays loaded: a reload starts these again) */
    sound_hook(1);                               /* (the game's click known when it plays it) */
    gdip_hook();                                 /* (the plugin's map built faster: gdiphook.h) */
    g_active = 1;
    read_bb();
    return 0;
}
/* 1: removed; 0: something hooked over us, so we stay in its chain passing through */
EXPORT int xm_uninstall(void) {
    if (!g_active) return 1;
    sound_hook(0); sound_forget(); gdip_unhook();
    if (g_trace) { fclose(g_trace); g_trace = NULL; }   /* (the diagnoses' files, if one was still being written) */
    if (g_zt) { fclose(g_zt); g_zt = NULL; }
    g_active = 0;
    for (int h = 0; h < NH; h++) g_hop_due[h] = 0;
    int clean = unwind() == 0;
    release_all(); g_hr.on = g_hr.after = 0;
    /* (the textures and what was read from the game's files kept: the DLL stays loaded, and they are used again) */
    for (int i = 0; i < 2; i++) if (g_vtexs[i]) { IDirect3DTexture8_Release(g_vtexs[i]); g_vtexs[i] = NULL; }
    empty_release();
    return clean;
}
/* the Window Effect: on (else the window just as it is, shown or not by its alpha), and whether it is wanted shown (it
 * then opens, else closes, from where it is) */
/* a byte pattern ("F7 D8 ?? ..") in the game's code as it is in memory (FFXiMain.dll is decrypted when it loads: its
 * file does not have these), as hdui looks for it */
static const uint8_t *game_find(const char *pat) {
    HMODULE m = GetModuleHandleA("FFXiMain.dll");
    if (!m) return NULL;
    const IMAGE_NT_HEADERS *nt = (const void *)((const uint8_t *)m + ((const IMAGE_DOS_HEADER *)m)->e_lfanew);
    size_t size = nt->OptionalHeader.SizeOfImage;
    int16_t pv[64]; int n = 0;
    for (const char *c = pat; *c && n < 64; ) {
        while (*c == ' ') c++;
        if (!*c) break;
        if (c[0] == '?') pv[n++] = -1; else { unsigned v; sscanf(c, "%2x", &v); pv[n++] = (int16_t)v; }
        c += 2;
    }
    const uint8_t *b = (const uint8_t *)m;
    for (size_t i = 0x1000; i + n < size; i++) {
        int k = 0;
        while (k < n && (pv[k] < 0 || b[i + k] == pv[k])) k++;
        if (k == n) return b + i;
    }
    return NULL;
}
#include "gamemap.h"
#include "memread.h"
#include "gameconfig.h"
/* The game's map screen keeps the player's marker where the player was when it opened (it sets it only then). Kept
 * where the player is, each frame while it is open, as the game sets it: the code that does (found once: mov ecx,
 * <the actors>; call <the player's actor>; ...; and 0x48 on, the call to the player's map position) gives the calls;
 * the map position goes into the marker (+0x67A, +0x67C: map units, for the map +0xFC), the facing into +0x688 (from
 * the actor's vtable 0x1C0, its +4). Nothing else of the map screen's is touched (its cursor, its view). obj: the
 * map object (the addon's, from its global); want: the map the addon knows is the player's (the one the screen showed
 * as it opened from the menu, in this zone): nothing done unless the screen shows that one, and it is a sane index;
 * 1 when done. */
typedef void *(__fastcall *thiscall0_t)(void *self, void *edx);
typedef void (__cdecl *mappos_t)(int map, int16_t *x, int16_t *y);
static const uint8_t *g_mf_site; static int g_mf_looked;
EXPORT int xm_map_follow(uintptr_t obj, int want) {
    if (!g_mf_looked) { g_mf_looked = 1; g_mf_site = game_find("B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 66 C7 86 74 06 00 00 9F 00"); }
    const uint8_t *s = g_mf_site;
    if (!s || !obj || s[0x48] != 0xE8) return 0;
    uint8_t *o = (uint8_t *)obj;
    int map; memcpy(&map, o + 0xFC, 4);
    if (map < 0 || map > 0xFFFF || map != want) return 0;
    int32_t r1, r2; memcpy(&r1, s + 6, 4); memcpy(&r2, s + 0x49, 4);
    mappos_t mappos = (mappos_t)(s + 0x48 + 5 + r2);
    mappos(map, (int16_t *)(o + 0x67A), (int16_t *)(o + 0x67C));
    void *actors; memcpy(&actors, s + 1, 4);
    void *a = ((thiscall0_t)(s + 10 + r1))(actors, NULL);
    if (a) {
        void **vt = *(void ***)a;
        const uint8_t *f = ((thiscall0_t)vt[0x1C0 / 4])(a, NULL);
        if (f) memcpy(o + 0x688, f + 4, 4);
    }
    return 1;
}
/* N, as last read: 0 with the game's option off */
EXPORT int xm_effect_length(void) { return g_eff_N; }
/* hdui's state read (g_hs_ok: a whole, current copy in g_hsc); the block opened when hdui has made it */
static void hdui_state(void) {
    static DWORD tried;
    g_hs_ok = 0;
    if (!g_hs) {
        if (tried && GetTickCount() - tried < 2000) return;
        tried = GetTickCount() | 1;
        char name[64]; snprintf(name, sizeof name, "Local\\hdui_state_%lu", (unsigned long)GetCurrentProcessId());
        HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, name);
        if (!h) return;
        g_hs = MapViewOfFile(h, FILE_MAP_READ, 0, 0, 4096);
        CloseHandle(h);                          /* (the view keeps the mapping) */
        if (!g_hs) return;
    }
    for (int i = 0; i < 3 && !g_hs_ok; i++) {
        uint32_t s0 = *(const volatile uint32_t *)(g_hs + 8);
        MemoryBarrier();
        hdui_state_t c; memcpy(&c, (const void *)g_hs, sizeof c);
        MemoryBarrier();
        uint32_t s1 = *(const volatile uint32_t *)(g_hs + 8);
        if (s0 == s1 && !(s0 & 1) && c.abi == 1 && c.size >= sizeof c) { g_hsc = c; g_hs_ok = 1; }
    }
}
static int g_eff_game_n = -1;                 /* (the game's length as read: -1 not found) */
static void effect_source(void) {
    hdui_state();
    static DWORD tried; static int tries;       /* (looked for once, and again every few seconds until found: six times) */
    if ((!g_eff_np || !g_eff_site) && tries < 6 && (!tried || GetTickCount() - tried > 5000)) {
        tried = GetTickCount() | 1; tries++;
        const uint8_t *g = game_find("F7 D8 1B C0 24 E7 83 C0 19 A3");
        if (g) g_eff_np = *(const int *const *)(g + 10);
        if (!g_eff_site) g_eff_site = game_find("E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 66 29 46 26 66 39 6E 26 7D 04");
    }
    g_eff_game_n = -1;
    if (g_eff_np && !IsBadReadPtr((const void *)g_eff_np, 4)) { int n = *g_eff_np; g_eff_game_n = n < 0 ? 0 : n > 1000 ? 1000 : n; }
    /* (hdui live: it says whether it times the Window Effect, and its pace; the length the game's, which hdui writes
     * every frame, else its own. Not timed by hdui, the game's pace: a step a frame, whatever the length) */
    if (g_hs_ok && g_hsc.live && (g_eff_game_n >= 0 || g_hsc.wfx_n >= 0)) {
        g_eff_N = g_eff_game_n >= 0 ? g_eff_game_n : g_hsc.wfx_n > 1000 ? 1000 : g_hsc.wfx_n;
        g_eff_timed = g_hsc.wfx_hdui && g_hsc.wfx_steps_per_tick > 0;
        g_eff_rate = g_eff_timed ? 60.0f * g_hsc.wfx_steps_per_tick : 240;
        return;
    }
    g_eff_rate = 240;
    g_eff_N = g_eff_game_n >= 0 ? g_eff_game_n : 25; g_eff_timed = 0;
    if (g_eff_site && !IsBadReadPtr(g_eff_site, 5) && g_eff_site[0] == 0xE8) {   /* (the call's target outside the game's code: hdui's) */
        static uintptr_t lo, hi;
        if (!hi) {
            HMODULE g = GetModuleHandleA("FFXiMain.dll");
            if (g) { const IMAGE_NT_HEADERS *nt = (const void *)((const uint8_t *)g + ((const IMAGE_DOS_HEADER *)g)->e_lfanew);
                     lo = (uintptr_t)g; hi = lo + nt->OptionalHeader.SizeOfImage; }
        }
        int32_t rel; memcpy(&rel, g_eff_site + 1, 4);
        uintptr_t to = (uintptr_t)g_eff_site + 5 + rel;
        g_eff_timed = hi && (to < lo || to >= hi);
    }
    else if (g_eff_N > 0 && g_eff_N != 25) g_eff_timed = 1;   /* (the call unseen: a length not the game's 25 taken as hdui's) */
}
/* (for /xm status) [0] N, [1] timed (hdui's), [2] N's address found, [3] the opening's call found, [4] its target
 * outside the game's code, [5] hdui's shared state: -1 none, 0 not live, 1 live, 2 live and driving the Window
 * Effect (what is used then), [6] steps a second (timed), [7] the game's length as read (-1: not found), [8] hdui's
 * as it shares it, [9] hdui's frame count (moves while it is live) */
EXPORT int xm_effect_info(double *out, int n) {
    double o[10] = { g_eff_N, g_eff_timed, g_eff_np != NULL, g_eff_site != NULL, 0,
                     !g_hs_ok ? -1 : !g_hsc.live ? 0 : g_hsc.wfx_hdui ? 2 : 1, g_eff_rate, g_eff_game_n,
                     g_hs_ok ? g_hsc.wfx_n : -1, g_hs_ok ? g_hsc.frame : -1 };
    if (g_eff_site && !IsBadReadPtr(g_eff_site, 5) && g_eff_site[0] == 0xE8) {
        int32_t rel; memcpy(&rel, g_eff_site + 1, 4);
        HMODULE g = GetModuleHandleA("FFXiMain.dll"); uintptr_t to = (uintptr_t)g_eff_site + 5 + rel, lo = (uintptr_t)g;
        uintptr_t hi = g ? lo + ((const IMAGE_NT_HEADERS *)((const uint8_t *)g + ((const IMAGE_DOS_HEADER *)g)->e_lfanew))->OptionalHeader.SizeOfImage : 0;
        o[4] = g ? (to < lo || to >= hi) : -1;
    } else if (g_eff_site) o[4] = -2;           /* (not a call there) */
    for (int i = 0; i < n && i < 10; i++) out[i] = o[i];
    return 10;
}
/* hdui's version, from its shared state ('' when there is none) */
EXPORT int xm_hdui_version(char *out, int n) {
    if (!out || n <= 0) return 0;
    out[0] = 0;
    if (g_hs_ok) snprintf(out, n, "%.*s", (int)sizeof g_hsc.version, g_hsc.version);
    return (int)strlen(out);
}
EXPORT void xm_effect(int on, int want) {
    if (!on) g_eff_n = 25; else if (!g_eff_on) g_eff_n = want ? 25 : 0;   /* (switched on: where it is, not animated) */
    g_eff_on = on;
    if (!g_replace || !want) g_eff_want = want;   /* (replacing the compass: wanted as the compass shows, decided by it) */
}
/* the window opened again from nothing (the Window Effect on: its opening played; a new place or size, the big map) */
EXPORT void xm_effect_restart(void) { if (g_eff_on) g_eff_n = 0; }
/* how far open (0..25): while closing and above 0 the map must still be drawn by the plugin (it places the window) */
EXPORT float xm_effect_step(void) { return g_eff_n; }
/* (for replay: a step held still) */
EXPORT void xm_test_effect(float n) { g_eff_n = n; g_eff_frozen = 1; }
/* the profile: on (1) starts it afresh, off (0) stops it */
EXPORT void xm_prof(int on) { g_pf_total = g_pf_next = g_pf_ours = g_pf_mark = g_pf_max = g_pf_frames = g_pf_calls = 0; g_prof = on; }
/* [0] frames, [1] our time a frame (microseconds, average), [2] the worst frame's, [3] drawing the window and map a
 * frame (of [1]), [4] calls through our hooks a frame */
EXPORT int xm_prof_read(double *out, int n) {
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    double us = 1e6 / (double)f.QuadPart, fr = g_pf_frames > 0 ? (double)g_pf_frames : 1;
    double o[5] = { (double)g_pf_frames, (g_pf_total - g_pf_next) * us / fr, g_pf_max * us, g_pf_ours * us / fr, g_pf_calls / fr };
    for (int i = 0; i < n && i < 5; i++) out[i] = o[i];
    return 5;
}
/* the window's own opacity (0..1: its background, frame and title; 0 none), apart from the map, buttons and text */
EXPORT void xm_window_alpha(float a) { g_win_k = a < 0 ? 0 : a > 1 ? 1 : a; }
/* on: hold the plugin's draws and draw them (and the window) in the canvas; pad in canvas texels; alpha 0..1 (the
 * window's fade); title in the game's title letters ("" for none) */
EXPORT void xm_config(int on, float pad, float alpha, const char *title) {
    g_on = on; g_pad = pad < 0 ? 0 : pad; g_alpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    snprintf(g_title, sizeof g_title, "%s", title ? title : "");
}
/* where the map goes, in canvas texels (the game's interface units): its left, top and size (size 0: where and as
 * large as the plugin draws it) */
EXPORT void xm_layout(float x, float y, float size) { g_lx = x; g_ly = y; g_lsize = size; }
/* the map's height, apart from its width (size) (0: square) */
EXPORT void xm_layout_height(float h) { g_lheight = h < 0 ? 0 : h; }
/* turn: 0 as the plugin draws it (north up, or the plugin's own turn with the character), 1 to the camera's facing;
 * flip: the other way round */
EXPORT void xm_turn(int turn) { g_turn = turn; }
/* the map's look: corner radius (square; texels), a border (ARGB, alpha 0 for none; width in texels), and the
 * vignette's strength (0..1) */
EXPORT void xm_style(float radius, DWORD border, float border_w, float vignette) {
    g_radius = radius; g_border = border; g_border_w = border_w; g_vignette = vignette < 0 ? 0 : vignette > 1 ? 1 : vignette;
}
/* [0] the textures drawn with (bits: background, line, corner, side, title letters, round buttons, menu font, menu
 * cursor, tracking arrow, compass letters, dial, day orbs), [1..4]
 * the map on screen (x0, y0, x1, y1), [5..6] the canvas, [7] frames drawn, [8] draws replayed, [9] draws held, [10]
 * windows drawn, [11..12] the back buffer, [13] the window type drawn (1..8), [14] the window pieces read from the
 * game's files (bits: type t's piece i at t * 4 + i), [15] the sheets read (bits), [16..19] the window's last place
 * (canvas texels: x0, y0, x1, y1) */
/* out: n doubles, the caller's room (no more than n are written, whatever is added here); returns how many there are */
#define NSTATUS 20
/* the addon's heartbeat, each frame (see ORPHAN) */
EXPORT void xm_alive(void) { g_alive_at = g_presents; g_alive_seen = 1; }
EXPORT int xm_status(double *out, int n) {
    double o[NSTATUS];
    int bits = 0;
    for (int i = 0; i < NT; i++) if (g_t[i]) bits |= 1 << i;
    const frame_t *f = &g_fr[g_cur ^ 1];
    o[0] = bits;
    for (int i = 0; i < 4; i++) o[1 + i] = f->have_map ? f->map[i] : 0;
    o[5] = g_cw; o[6] = g_ch;
    for (int i = 0; i < 4; i++) o[7 + i] = g_stats[i];
    o[11] = g_bbw; o[12] = g_bbh;
    o[13] = g_type + 1; o[14] = g_dat_mask; o[15] = g_dat_sheets;
    for (int i = 0; i < 4; i++) o[16 + i] = g_winrect[i];
    for (int i = 0; i < n && i < NSTATUS; i++) out[i] = o[i];
    return NSTATUS;
}
