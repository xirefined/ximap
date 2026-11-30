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
 * textures or canvas (xihdui) sees these draws as the game's own: xihdui draws the window in HD, and the map at its
 * canvas' resolution.
 *
 * Chaining: each slot keeps the pointer that was in it (another hook, or d3d8's own) and calls it, once, at install.
 * Uninstall puts it back only while the slot still points here; otherwise this stays in that chain as a hop: its
 * function's first bytes become a jump straight to the next (no work of ours a call). A hop of ours that is on top
 * again (what was over it gone) is taken out whenever we install or uninstall, and a newly loaded copy asks the older
 * copies still loaded to take theirs out the same way (xm_unwind), so reloads do not pile up in the draw path.
 * Under hooks that speak our addons' shared protocol (xihdui 0.12.8+, xiperf, and ours: xi_chain_next, xi_chain_relink)
 * we leave the chain altogether: the hook that calls ours is told to call what ours calls. Only where the walk down
 * the chain meets a hook without it does ours stay, as a hop. Our own draws go through the device's vtable (the top of the chain) like any other call, and pass our
 * hooks by g_self; what the game set is asked of the device the same way (game_rt, game_tex0). So whatever is hooked
 * above or below (xihdui, in either order) sees the same, and the load order does not matter.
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

/* the suite's shared code (xihdui's, copied by its tools/suite.py sync: docs/PROTOCOL.md there) */
#include "xi_find.h"
#include "xi_chain.c"

/* the rest in pieces, in this order (one unit: their statics are shared) */
#include "xm/settings.c"
#include "xm/textures.c"
#include "xm/window.c"
#include "xm/map.c"
#include "xm/marks.c"
#include "xm/pins.c"
#include "xm/compass.c"
#include "xm/text.c"
#include "xm/empty.c"
#include "xm/hooks.c"
#include "xm/chain.c"
#include "render_call.h"                /* (calls made on the render thread: Windower's, and Ashita's unload) */
#include "xm/install.c"
