/* render_call.h: calls made on the game's render thread (ximap.c includes it; so does tests/test_render_call.c, on a
 * vtable of its own). The game's device is not made for two threads, and the loaders run an addon's Lua elsewhere:
 * Windower all of it, on a thread of its own; Ashita its load, unload and commands, on the thread the command came on.
 * A Present hook of ours (boot_present) goes on top of the device's Present, runs the call at the next frame, and takes
 * itself out again while it is still on top.
 *   render_call   Windower's: the call made at the next frame, the caller waiting for it
 *   render_later  Ashita's unload: the call made at the next frame, no one waiting (Ashita's Present runs the addon's
 *                 d3d_present on the same Lua the waiting thread would hold: it would wait for ever)
 *   render_settle a call still waiting for its frame made now (on the render thread: a load at its first frame)
 *
 * When another hook went over it meanwhile (an addon loaded at the same time: portfix), it cannot come out: that hook
 * calls it. It then stays in that chain for good, passing calls through and running the next calls from there, and is
 * never put on top again: it has one place to keep what it calls, so put in a second time it would overwrite that with
 * the top of the chain it is already in, and call round that chain for ever (0.31.0.3: Windower crashed at boot,
 * boot_present -> ximap -> portfix -> boot_present -> ..., a stack overflow).
 * The slot is changed by compare-and-swap, as another addon's thread may write it at the same time.
 * Needs <windows.h> and <d3d8.h> first. */
#ifndef XM_RENDER_CALL_H
#define XM_RENDER_CALL_H
#include <stddef.h>

typedef struct { void (*run)(void *); void *ctx; volatile LONG state; } rjob_t;   /* state: 0 waiting, 1 running, 2 done, 3 taken back */
typedef HRESULT(__stdcall *boot_present_t)(IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static rjob_t *volatile g_rjob;
static void **g_boot_vtbl; static void *volatile g_boot_orig;
static volatile LONG g_boot_in;               /* 1 while boot_present is in the chain: on top, or left under a hook */
static volatile LONG g_boot_depth;            /* (calls of it under way: more than one is a loop) */
static unsigned g_boot_loops;                 /* (for the test: loops found) */
#define V_PRESENT (offsetof(IDirect3DDevice8Vtbl, Present) / sizeof(void *))

/* the slot from expect to val, if it still holds expect */
static int boot_swap(void **vt, void *expect, void *val) {
    DWORD old;
    if (!VirtualProtect(&vt[V_PRESENT], sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) return 0;
    int ok = InterlockedCompareExchangePointer(&vt[V_PRESENT], val, expect) == expect;
    VirtualProtect(&vt[V_PRESENT], sizeof(void *), old, &old);
    return ok;
}
static HRESULT __stdcall boot_present(IDirect3DDevice8 *self, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) {
    boot_present_t orig = (boot_present_t)g_boot_orig;
    /* (entered again inside itself: the chain under it leads back to it. Never made by this code; if another hook made it,
     * nothing is run and the frame is not shown, rather than a stack overflow) */
    if (InterlockedIncrement(&g_boot_depth) > 1) { InterlockedDecrement(&g_boot_depth); g_boot_loops++; return D3D_OK; }
    if (boot_swap(g_boot_vtbl, (void *)boot_present, (void *)orig)) InterlockedExchange(&g_boot_in, 0);   /* (on top: out) */
    rjob_t *j = (rjob_t *)InterlockedExchangePointer((PVOID volatile *)&g_rjob, NULL);
    if (j && InterlockedCompareExchange(&j->state, 1, 0) == 0) { j->run(j->ctx); InterlockedExchange(&j->state, 2); }
    HRESULT hr = orig(self, a, b, w, r);
    InterlockedDecrement(&g_boot_depth);
    return hr;
}
/* 1 if run on the render thread, 0 if the game drew no frame in timeout_ms (then not run) */
static __attribute__((unused)) int render_call(void *dev, void (*run)(void *), void *ctx, int timeout_ms) {
    if (!dev) return 0;
    void **vt = *(void ***)dev;
    if (g_boot_in && g_boot_vtbl != vt) return 0;   /* (left in another device's chain: not called by this one's frames) */
    rjob_t j = { run, ctx, 0 };
    InterlockedExchangePointer((PVOID volatile *)&g_rjob, &j);   /* (before it goes in: it is taken at its first call) */
    if (!g_boot_in) {                            /* (put in only when in no chain: see above) */
        for (int tries = 0; tries < 100 && !g_boot_in; tries++) {
            void *top = vt[V_PRESENT];
            g_boot_vtbl = vt; g_boot_orig = top;
            if (boot_swap(vt, top, (void *)boot_present)) InterlockedExchange(&g_boot_in, 1);
        }
        if (!g_boot_in) { InterlockedCompareExchangePointer((PVOID volatile *)&g_rjob, NULL, &j); return 0; }
    }
    DWORD t0 = GetTickCount();
    while (j.state != 2) {
        if (GetTickCount() - t0 > (DWORD)timeout_ms && InterlockedCompareExchange(&j.state, 3, 0) == 0) {
            InterlockedCompareExchangePointer((PVOID volatile *)&g_rjob, NULL, &j);
            /* (out if still on top; under another hook it stays, as above) */
            if (boot_swap(g_boot_vtbl, (void *)boot_present, g_boot_orig)) InterlockedExchange(&g_boot_in, 0);
            return 0;
        }
        Sleep(1);
    }
    return 1;
}
static rjob_t g_later;
/* 1 once the call is set to be made at the next frame (none waiting for it), 0 if it could not be */
static int render_later(void *dev, void (*run)(void *), void *ctx) {
    if (!dev) return 0;
    void **vt = *(void ***)dev;
    if (g_boot_in && g_boot_vtbl != vt) return 0;
    if (g_rjob == &g_later) return 1;            /* (one already waiting: made once) */
    g_later.run = run; g_later.ctx = ctx; g_later.state = 0;
    InterlockedExchangePointer((PVOID volatile *)&g_rjob, &g_later);
    if (!g_boot_in) {
        for (int tries = 0; tries < 100 && !g_boot_in; tries++) {
            void *top = vt[V_PRESENT];
            g_boot_vtbl = vt; g_boot_orig = top;
            if (boot_swap(vt, top, (void *)boot_present)) InterlockedExchange(&g_boot_in, 1);
        }
        if (!g_boot_in) { InterlockedCompareExchangePointer((PVOID volatile *)&g_rjob, NULL, &g_later); return 0; }
    }
    return 1;
}
/* the call render_later set, if still waiting, made now (on the render thread); 1 if it was */
static int render_settle(void) {
    if (InterlockedCompareExchangePointer((PVOID volatile *)&g_rjob, NULL, &g_later) != &g_later) return 0;
    if (InterlockedCompareExchange(&g_later.state, 1, 0) != 0) return 0;
    g_later.run(g_later.ctx); InterlockedExchange(&g_later.state, 2);
    return 1;
}
#endif
