/* ximap: the settings from the addon, the plugin's draws held, and what is kept per frame (a piece of ximap.c, included by it in order: one unit) */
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
/* (the game's own length of it, N steps: 25, or what xihdui sets for its speed; 0 with the option off. With xihdui's step
 * function in the game's place it runs at xihdui's pace, 240 steps a second; else at the game's, 60 a second. Only read: the game's int and the call at the opening's site, found by the addon) */
static const volatile int *g_eff_np; static const uint8_t *g_eff_site; static int g_eff_N = 25, g_eff_timed;
static float g_eff_rate = 240;               /* (steps a second, timed) */
/* (a length this long is of finer steps, 320 to the game's one, whoever set it: xihdui's and VanaCore's alike (8000 at
 * the game's speed; VanaCore's windowfx fine_steps, read in its 0.9.57). At a step a tick it would take seconds: under
 * VanaCore, whose steps xihdui leaves to it, the window opened empty over 17 seconds, then held its map) */
#define EFF_FINE 200
#define EFF_FINE_RATE (60.0f * 320)
#define EFF_MAX 32767                        /* (the game's count is 16-bit) */
/* xihdui's state, as xihdui shares it ("Local\xh_state_<pid>", read only; a seqlock: seq odd while it writes) */
/* (hdart, at 52: 1 while xihdui is live with its HD art on; a block of 52 bytes, an older xihdui's, has none) */
typedef struct { uint32_t abi, size, seq, live, frame; float winspeed; int32_t wfx_xihdui, wfx_n, wfx_steps_per_tick; char version[16]; uint32_t hdart; } xh_state_t;
#define XH_STATE_V1 52                       /* (the block's size before hdart) */
static const volatile uint8_t *g_hs; static xh_state_t g_hsc; static int g_hs_ok;   /* (the block; its last good copy; that copy is) */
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
/* the game's own map drawn in the empty map's place (gamemap.h): the two pictures kept (each its texture, its file, the
 * overlays' generation it was read in, the frame it was last drawn), on, the picture the addon's place is for, my place
 * on it (0..1), a yalm in it; drawn this frame (the picture found in a slot) */
typedef struct { IDirect3DTexture8 *t; volatile int fid, gen; unsigned used; } gm_slot_t;
static gm_slot_t g_gm_s[2]; static int g_gm_on, g_gm_pic, g_gm_drawn; static float g_gm_uv[2], g_gm_k;
static IDirect3DTexture8 *gm_pick(void);
/* the empty map's own opacity and my arrow's on it (the map and arrow opacity settings: the plugin applies them to its own) */
static float g_emp_alpha = 1, g_emp_arrow = 1;
/* the empty map's grid: u = a x + b, v = c y + d, a line at every whole u and v (20 yalms, EMP_CELL, by default, a line
 * through 0); g_ef_map: the squares of the game's map for the zone, one you lack (its record's fit: the squares the game names) */
static float g_ef[4] = { 1 / 20.0f, 0, -1 / 20.0f, 0 }; static int g_ef_map;
static void gm_release(void); static void gm_upload(void);
static void game_present(void);             /* (the game's code asked at each Present: install.c) */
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
/* The scene's own targets are no canvas. The game draws the scene into one (its background resolution's size), copies
 * that onto the screen, copies it into the canvas, draws its interface there and copies the canvas onto the screen. A
 * background smaller than the screen (1024x1024, say) passes for a canvas by its size, and its draws (the snow's, a
 * surface's) come first: the window went into the scene, stretched, or into a target then drawn over, and was gone while
 * it snowed. So where a frame has both copies onto the screen, the canvas is only looked for after the first. */
static int g_copies;                         /* this frame's copies of a render target over the whole screen so far */
static int g_two_copies;                     /* frames come with both (a frame had; 120 without our draws: no more) */
static int g_not_canvas, g_canvas_miss;      /* a target passed over this frame; frames in a row with one and no canvas */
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
