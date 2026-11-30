/* The render calls (dll/render_call.h: Windower's render_call, Ashita's render_later) on a vtable of its own, no game: the order that crashed Windower at
 * boot in 0.31.0.1. A render call puts boot_present on top of Present; before the frame comes, another addon's hook
 * (portfix's: it keeps the slot it found and calls it) goes over it; the call runs (it installs ximap's hooks: one more
 * on top), boot_present cannot come out. The next render call then put boot_present on top again, over the chain it was
 * still in, and Present called round that chain for ever.
 * Checked: each Present reaches the device's own once, nothing loops, every call is run (on the render thread: here the
 * main thread), and a call with no frame drawn gives up in its time.
 *   test_render_call.exe    (built by dll/build.sh; run by tools/install.ps1)
 * Prints "PASS ..." lines and returns 0, or "FAIL ..." and 1. */
#define COBJMACROS
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#include "../dll/render_call.h"

static void *g_vt[128];                       /* the device's vtable (writable, as the game's is made writable) */
static struct { void **vt; } g_dev = { g_vt };
static IDirect3DDevice8 *dev(void) { return (IDirect3DDevice8 *)&g_dev; }

static int g_bottom, g_loop;                  /* the device's own Present: calls; a loop seen */
static HRESULT __stdcall bottom(IDirect3DDevice8 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { g_bottom++; return D3D_OK; }
/* portfix's way: the slot's function kept once, called after its work (a hook that does not speak the suite's protocol) */
static void *g_pf_next; static int g_pf_depth;
static HRESULT __stdcall pf(IDirect3DDevice8 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) {
    if (g_pf_depth >= 8) { g_loop = 1; return D3D_OK; }   /* (the loop cut here, so the test reports instead of crashing) */
    g_pf_depth++; HRESULT hr = ((boot_present_t)g_pf_next)(d, a, b, w, r); g_pf_depth--;
    return hr;
}
/* ximap's install, as the render call runs it: a hook of its own on top */
static void *g_xm_next;
static HRESULT __stdcall xm(IDirect3DDevice8 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { return ((boot_present_t)g_xm_next)(d, a, b, w, r); }
static int g_ran[4];
static void job_install(void *p) { g_ran[(int)(INT_PTR)p]++; g_xm_next = g_vt[V_PRESENT]; g_vt[V_PRESENT] = (void *)xm; }
static void job_nothing(void *p) { g_ran[(int)(INT_PTR)p]++; }

/* the Lua thread: one render call */
typedef struct { void (*run)(void *); int n, timeout, r; volatile LONG done; } call_t;
static DWORD WINAPI lua_thread(LPVOID p) {
    call_t *c = p;
    c->r = render_call(dev(), c->run, (void *)(INT_PTR)c->n, c->timeout);
    InterlockedExchange(&c->done, 1);
    return 0;
}
static HANDLE start(call_t *c) { return CreateThread(NULL, 0, lua_thread, c, 0, NULL); }
static void present(void) { ((boot_present_t)g_vt[V_PRESENT])(dev(), NULL, NULL, NULL, NULL); }
static int fails;
#define CHECK(c, ...) do { if (c) printf("PASS " __VA_ARGS__); else { printf("FAIL " __VA_ARGS__); fails++; } printf("\n"); } while (0)

int main(void) {
    g_vt[V_PRESENT] = (void *)bottom;

    /* 1. alone: in for one frame, run there, out again */
    call_t c1 = { job_nothing, 0, 2000 }; HANDLE t = start(&c1);
    while (g_vt[V_PRESENT] != (void *)boot_present && !c1.done) Sleep(1);
    int frames = 0;
    while (!c1.done && frames < 500) { present(); frames++; Sleep(1); }
    WaitForSingleObject(t, 5000); CloseHandle(t);
    CHECK(c1.r == 1 && g_ran[0] == 1 && g_vt[V_PRESENT] == (void *)bottom && g_bottom == frames,
          "alone: run on the render thread, the slot back to the device's own (%d frames)", frames);

    /* 2. the boot: portfix goes over boot_present before its frame; the call installs ximap's hook on top */
    call_t c2 = { job_install, 1, 2000 }; t = start(&c2);
    while (g_vt[V_PRESENT] != (void *)boot_present && !c2.done) Sleep(1);
    g_pf_next = g_vt[V_PRESENT]; g_vt[V_PRESENT] = (void *)pf;   /* (portfix's start: once, what it found kept) */
    g_bottom = 0; frames = 0;
    while (!c2.done && frames < 500) { present(); frames++; Sleep(1); }
    WaitForSingleObject(t, 5000); CloseHandle(t);
    CHECK(c2.r == 1 && g_ran[1] == 1 && g_vt[V_PRESENT] == (void *)xm && g_bottom == frames && !g_loop,
          "under portfix: run, ximap's hook on top, each frame the device's own once (%d frames)", frames);

    /* 3. the next call (the one that crashed): boot_present is still in the chain, under portfix */
    call_t c3 = { job_nothing, 2, 2000 }; t = start(&c3);
    g_bottom = 0; frames = 0;
    while (!c3.done && frames < 500 && !g_loop) { present(); frames++; Sleep(1); }
    WaitForSingleObject(t, 5000); CloseHandle(t);
    CHECK(c3.r == 1 && g_ran[2] == 1 && !g_loop && !g_boot_loops && g_bottom == frames && g_vt[V_PRESENT] == (void *)xm,
          "the next call: run from inside the chain, no loop (%d frames, the device's own %d times%s)", frames, g_bottom, g_loop ? ", LOOPED" : "");
    for (int i = 0; i < 50 && !g_loop; i++) present();
    CHECK(!g_loop && !g_boot_loops, "50 more frames: no loop");

    /* 4. no frame drawn: the call gives up in its time, and is not run */
    call_t c4 = { job_nothing, 3, 300 }; DWORD t0 = GetTickCount(); t = start(&c4);
    WaitForSingleObject(t, 5000); CloseHandle(t);
    DWORD took = GetTickCount() - t0;
    CHECK(c4.done && c4.r == 0 && g_ran[3] == 0 && took >= 250 && took < 2000, "no frame: given up after %lu ms, not run", (unsigned long)took);
    for (int i = 0; i < 5 && !g_loop; i++) present();
    CHECK(!g_loop && g_ran[3] == 0, "its job not run later");

    /* Ashita's unload: render_later, none waiting (as a fresh DLL: the slot the device's own, ours in no chain) */
    g_vt[V_PRESENT] = (void *)bottom; g_boot_in = 0; g_loop = 0; g_pf_depth = 0;
    int was = g_ran[0];
    CHECK(render_later(dev(), job_nothing, (void *)0) == 1 && g_vt[V_PRESENT] == (void *)boot_present && g_ran[0] == was,
          "later: set at once, nothing run yet");
    CHECK(render_later(dev(), job_nothing, (void *)0) == 1, "later: asked twice before its frame");
    g_bottom = 0; present();
    CHECK(g_ran[0] == was + 1 && g_vt[V_PRESENT] == (void *)bottom && g_bottom == 1, "later: run once at the next frame, the slot back");
    present();
    CHECK(g_ran[0] == was + 1, "later: not again");
    /* a load at its first frame settles one still waiting */
    render_later(dev(), job_nothing, (void *)0);
    CHECK(render_settle() == 1 && g_ran[0] == was + 2, "settle: the waiting call run now");
    present();
    CHECK(g_ran[0] == was + 2 && g_vt[V_PRESENT] == (void *)bottom, "settle: not run again at the frame, the hook out");
    CHECK(render_settle() == 0, "settle: nothing waiting, nothing run");
    /* under another hook: left in, and never put in twice */
    render_later(dev(), job_nothing, (void *)0);
    g_pf_next = g_vt[V_PRESENT]; g_vt[V_PRESENT] = (void *)pf;
    present();
    CHECK(g_ran[0] == was + 3 && g_vt[V_PRESENT] == (void *)pf, "later under portfix: run, left in");
    render_later(dev(), job_nothing, (void *)0);
    CHECK(g_vt[V_PRESENT] == (void *)pf, "later again: not put in a second time");
    for (int i = 0; i < 20 && !g_loop; i++) present();
    CHECK(g_ran[0] == was + 4 && !g_loop && !g_boot_loops, "later again: run from inside the chain, no loop");

    return fails ? 1 : 0;
}
