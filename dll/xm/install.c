/* ximap: installing and uninstalling, and what the addon asks of the DLL (a piece of ximap.c, included by it in order: one unit) */
/* --- install ---------------------------------------------------------------------------------------------------- */
static void put(int h, void *fn) { xi_chain_write(g_vtbl, g_vi[h], fn); }
/* asked by a newer copy (another ximap DLL loaded later): our hops out where they are on top; how many are left */
/* (for tests) out[0]: our instances in the chains, out[1]: of them hops (jumps) */
EXPORT void xm_hops(int *out) {
    out[0] = out[1] = 0;
    for (int h = 0; h < NH; h++) for (int n = 0; n < g_top[h]; n++) { out[0] += !g_out[h][n]; out[1] += g_hop[h][n]; }
}
EXPORT int xm_unwind(void) { return g_vtbl && !g_active ? unwind() : 0; }
/* an uninstall still waiting for its frame (xm_uninstall_later) made now: asked at an install's first frame, of this
 * copy and the others loaded (a reload to another version loads another DLL); on the render thread. 1 if one was */
static void uninstall_run(void *ctx);
static rc_job_t g_unload_job = RC_JOB(uninstall_run, NULL);   /* (xm_uninstall_later's: below) */
EXPORT int xm_settle(void) { return render_settle(&g_unload_job); }
/* how many fresh boot hooks render_call.h has put in since the game started: each one a call whose hook was cut out of
 * the chain, or buried under a hook that stopped calling down (for /xm status: seen in game, not guessed) */
EXPORT int xm_render_fresh(void) { return render_fresh(); }
/* the other ximap DLLs still loaded (older versions, pinned): each asked to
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
        if (_strnicmp(b, "ximap", 5)) continue;
        int (*st)(void) = (void *)GetProcAddress(mods[i], "xm_settle");
        if (st) st();                            /* (its uninstall, if still waiting for a frame: made first) */
        int (*uw)(void) = (void *)GetProcAddress(mods[i], "xm_unwind");
        if (uw) uw();
    }
}
EXPORT int xm_install(void *dev) {
    if (!dev) return 1;
    render_settle(&g_unload_job);                /* (an uninstall still waiting for its frame: made first) */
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
    if (g_trace) { fclose(g_trace); g_trace = NULL; }   /* (the diagnoses' files, if one was still being written, and asks) */
    if (g_zt) { fclose(g_zt); g_zt = NULL; }
    g_trace_ask.asked = g_zt_ask.asked = 0;
    g_active = 0;
    for (int h = 0; h < NH; h++) g_hop_due[h] = 0;
    int clean = unwind() == 0;
    release_all(); g_hr.on = g_hr.after = 0;
    /* (the textures and what was read from the game's files kept: the DLL stays loaded, and they are used again) */
    for (int i = 0; i < 2; i++) if (g_vtexs[i]) { IDirect3DTexture8_Release(g_vtexs[i]); g_vtexs[i] = NULL; }
    empty_release();
    return clean;
}
/* The unload, on both loaders: xm_uninstall made at the next frame, on the render thread, by a Present hook of ours
 * (render_call.h), none waiting for it (Ashita runs the unload on another thread, and its Present runs the addon's
 * d3d_present on the Lua that thread holds: a wait would never end; Windower may hold the game while it unloads an
 * addon). The DLL is pinned, so it is there to make it. 1 once set (or nothing to do); 2 if it could not be set (every
 * slot taken, or our hook left in another device's chain): then not made at all, as it would run beside the game's
 * drawing, and ximap stays hooked until it is loaded again (its install settles nothing then: it is still active) */
static void uninstall_run(void *ctx) { (void)ctx; xm_uninstall(); }
EXPORT int xm_uninstall_later(void) {
    if (!g_active) return 1;
    return render_later(g_dev, &g_unload_job) ? 1 : 2;
}

/* the Window Effect: on (else the window just as it is, shown or not by its alpha), and whether it is wanted shown (it
 * then opens, else closes, from where it is) */
/* a byte pattern ("F7 D8 ?? ..") in the game's code as it is in memory (FFXiMain.dll is decrypted when it loads: its
 * file does not have these): xi_find's, there exactly once in its code, else NULL */
static const uint8_t *game_find(const char *pat) { return xi_find((uint8_t *)GetModuleHandleA("FFXiMain.dll"), pat); }
#include "../gamemap.h"
#include "../memread.h"
#include "../gameconfig.h"
/* The game's map screen keeps the player's marker where the player was when it opened (it sets it only then). Kept
 * where the player is, each frame while it is open, as the game sets it: the code that does (found once: mov ecx,
 * <the actors>; call <the player's actor>; ...; and 0x48 on, the call to the player's map position) gives the calls;
 * the map position goes into the marker (+0x67A, +0x67C: map units, for the map +0xFC), the facing into +0x688 (from
 * the actor's vtable 0x1C0, its +4). Nothing else of the map screen's is touched (its cursor, its view). obj: the
 * map object (the addon's, from its global at: nothing done unless the global still holds it); want: the map the addon
 * knows is the player's (the one the screen showed as it opened from the menu, in this zone): nothing done unless the
 * screen shows that one, and it is a sane index; 1 when done.
 * It writes the screen's memory and calls the game's code, so on the game's thread only: on Ashita the addon asks on it;
 * on Windower (its Lua on a thread of its own, alongside the game's) the ask is kept, and the next Present does it
 * (mf_present), the global looked at again then: the screen may have closed since (1 there: asked). */
typedef void *(__fastcall *thiscall0_t)(void *self, void *edx);
typedef void (__cdecl *mappos_t)(int map, int16_t *x, int16_t *y);
static const uint8_t *g_mf_site; static int g_mf_looked;
static int map_follow(uintptr_t obj, int want, uintptr_t at) {
    if (!g_mf_looked) { g_mf_looked = 1; g_mf_site = game_find("B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 66 C7 86 74 06 00 00 9F 00"); }
    const uint8_t *s = g_mf_site;
    if (!s || !obj || !at || s[0x48] != 0xE8) return 0;
    if (IsBadReadPtr((const void *)at, 4) || *(const uintptr_t *)at != obj) return 0;   /* (the screen closed, or another) */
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
#ifdef XM_WINDOWER
static struct { uintptr_t obj, at; int want; volatile LONG asked; } g_mf;
static SRWLOCK g_mf_lock = SRWLOCK_INIT;
EXPORT int xm_map_follow(uintptr_t obj, int want, uintptr_t at) {
    AcquireSRWLockExclusive(&g_mf_lock);
    g_mf.obj = obj; g_mf.want = want; g_mf.at = at; g_mf.asked = 1;
    ReleaseSRWLockExclusive(&g_mf_lock);
    return 1;
}
static void mf_present(void) {
    if (!g_mf.asked) return;
    AcquireSRWLockExclusive(&g_mf_lock);
    uintptr_t obj = g_mf.obj, at = g_mf.at; int want = g_mf.want; g_mf.asked = 0;
    ReleaseSRWLockExclusive(&g_mf_lock);
    map_follow(obj, want, at);
}
#else
EXPORT int xm_map_follow(uintptr_t obj, int want, uintptr_t at) { return map_follow(obj, want, at); }
static void mf_present(void) {}
#endif
/* the game's code asked at each Present, on the game's thread (Windower's: see each) */
/* the game's window type, its option 18 (the type less one; found by changing it in Config, every option read before and
 * after): when it changes, the textures known are looked at afresh */
static void type_present(void) { static int last = -1; int v = gc_get(18); if (v != last) { last = v; tex_again(); } }
static void game_present(void) { gm_present(); gc_present(); mf_present(); type_present(); }
/* N, as last read: 0 with the game's option off */
EXPORT int xm_effect_length(void) { return g_eff_N; }
/* xihdui's state read (g_hs_ok: a whole, current copy in g_hsc); the block opened when xihdui has made it */
static void xh_state(void) {
    static DWORD tried;
    g_hs_ok = 0;
    if (!g_hs) {
        if (tried && GetTickCount() - tried < 2000) return;
        tried = GetTickCount() | 1;
        char name[64]; snprintf(name, sizeof name, "Local\\xh_state_%lu", (unsigned long)GetCurrentProcessId());
        HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, name);
        if (!h) return;
        g_hs = MapViewOfFile(h, FILE_MAP_READ, 0, 0, 4096);
        CloseHandle(h);                          /* (the view keeps the mapping) */
        if (!g_hs) return;
    }
    for (int i = 0; i < 3 && !g_hs_ok; i++) {
        uint32_t s0 = *(const volatile uint32_t *)(g_hs + 8);
        MemoryBarrier();
        xh_state_t c; memcpy(&c, (const void *)g_hs, sizeof c);
        MemoryBarrier();
        uint32_t s1 = *(const volatile uint32_t *)(g_hs + 8);
        if (s0 == s1 && !(s0 & 1) && c.abi == 1 && c.size >= XH_STATE_V1) { if (c.size < sizeof c) c.hdart = 1; g_hsc = c; g_hs_ok = 1; }   /* (no hdart: live alone says) */
    }
}
static int g_eff_game_n = -1;                 /* (the game's length as read: -1 not found) */
static void effect_source(void) {
    xh_state();
    static DWORD tried; static int tries;       /* (looked for once, and again every few seconds until found: six times) */
    if ((!g_eff_np || !g_eff_site) && tries < 6 && (!tried || GetTickCount() - tried > 5000)) {
        tried = GetTickCount() | 1; tries++;
        const uint8_t *g = game_find("F7 D8 1B C0 24 E7 83 C0 19 A3");
        if (g) g_eff_np = *(const int *const *)(g + 10);
        if (!g_eff_site) g_eff_site = game_find("E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 66 29 46 26 66 39 6E 26 7D 04");
    }
    g_eff_game_n = -1;
    if (g_eff_np && !IsBadReadPtr((const void *)g_eff_np, 4)) { int n = *g_eff_np; g_eff_game_n = n < 0 ? 0 : n > EFF_MAX ? EFF_MAX : n; }
    /* (xihdui live: it says whether it times the Window Effect, and its pace; the length the game's, which xihdui writes
     * every frame, else its own. Not timed by xihdui, the game's pace: a step a frame, whatever the length) */
    if (g_hs_ok && g_hsc.live && (g_eff_game_n >= 0 || g_hsc.wfx_n >= 0)) {
        g_eff_N = g_eff_game_n >= 0 ? g_eff_game_n : g_hsc.wfx_n > EFF_MAX ? EFF_MAX : g_hsc.wfx_n;
        g_eff_timed = g_hsc.wfx_xihdui && g_hsc.wfx_steps_per_tick > 0;
        g_eff_rate = g_eff_timed ? 60.0f * g_hsc.wfx_steps_per_tick : 240;
        if (!g_eff_timed && g_eff_N > EFF_FINE) { g_eff_timed = 1; g_eff_rate = EFF_FINE_RATE; }
        return;
    }
    g_eff_rate = 240;
    g_eff_N = g_eff_game_n >= 0 ? g_eff_game_n : 25; g_eff_timed = 0;
    if (g_eff_site && !IsBadReadPtr(g_eff_site, 5) && g_eff_site[0] == 0xE8) {   /* (the call's target outside the game's code: xihdui's) */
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
    else if (g_eff_N > 0 && g_eff_N != 25) g_eff_timed = 1;   /* (the call unseen: a length not the game's 25 taken as xihdui's) */
    if (g_eff_N > EFF_FINE) { g_eff_timed = 1; g_eff_rate = EFF_FINE_RATE; }
}
/* (for /xm status) [0] N, [1] timed (xihdui's), [2] N's address found, [3] the opening's call found, [4] its target
 * outside the game's code, [5] xihdui's shared state: -1 none, 0 not live, 1 live, 2 live and driving the Window
 * Effect (what is used then), [6] steps a second (timed), [7] the game's length as read (-1: not found), [8] xihdui's
 * as it shares it, [9] xihdui's frame count (moves while it is live) */
EXPORT int xm_effect_info(double *out, int n) {
    double o[10] = { g_eff_N, g_eff_timed, g_eff_np != NULL, g_eff_site != NULL, 0,
                     !g_hs_ok ? -1 : !g_hsc.live ? 0 : g_hsc.wfx_xihdui ? 2 : 1, g_eff_rate, g_eff_game_n,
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
/* xihdui's version, from its shared state ('' when there is none) */
EXPORT int xm_xh_version(char *out, int n) {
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
 * frame (of [1]), [4] calls through our hooks a frame; since loaded (profile or not): [5] the game's map's pictures made into
 * textures (each over a few frames: gamemap.h's gm_upload), [6] the longest of those frames, [7] the last picture's longest
 * (microseconds); [8] to [10] the longest frame's parts: making the texture, copying into it, swapping it in */
EXPORT int xm_prof_read(double *out, int n) {
    LARGE_INTEGER f; QueryPerformanceFrequency(&f);
    double us = 1e6 / (double)f.QuadPart, fr = g_pf_frames > 0 ? (double)g_pf_frames : 1;
    double o[11] = { (double)g_pf_frames, (g_pf_total - g_pf_next) * us / fr, g_pf_max * us, g_pf_ours * us / fr, g_pf_calls / fr,
                    (double)g_pf_gu_n, g_pf_gu_max * us, g_pf_gu_last * us, g_pf_gu_ph[0] * us, g_pf_gu_ph[1] * us, g_pf_gu_ph[2] * us };
    for (int i = 0; i < n && i < 11; i++) out[i] = o[i];
    return 11;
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
