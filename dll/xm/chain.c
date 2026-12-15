/* ximap: the shared protocol between the suite's DLLs (a piece of ximap.c, included by it in order: one unit) */
/* --- the shared protocol: our addons' DLLs (xihdui, ximap, xiperf) each answer for their own hook functions ----
 *   int xi_chain_next(void *hook, void **next)    1 and the function that hook calls next, or 0 (not one of ours)
 *   int xi_chain_relink(void *hook, void *next)   1 once that hook calls next instead, or 0
 *   int xi_chain_first(void *hook)                1 while that hook should be called before others: ours, working (it
 *                                                 reads the game's own draws). xihdui 0.16.8+, loaded after ximap, goes in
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
/* walking down from next, each hook's DLL asked what it calls: hook is met, or a hook met twice (a relink to next
 * would make, or keep, a loop; a hook that only passes through then jumps round it for good, and the game stops
 * drawing) */
static int leads_to(void *next, void *hook) {
    void *seen[XI_CHAIN_STEPS]; int n = 0;
    for (void *cur = next; cur && n < XI_CHAIN_STEPS; ) {
        if (cur == hook) return 1;
        for (int i = 0; i < n; i++) if (seen[i] == cur) return 1;
        seen[n++] = cur;
        xi_chain_next_t nf = NULL; void *nx = NULL;
        if (!xi_chain_dll(cur, &nf, NULL, NULL) || !nf || !nf(cur, &nx)) return 0;
        cur = nx;
    }
    return 0;
}
EXPORT int xi_chain_relink(void *hook, void *next) {
    int h, n; if (!next || !ours(hook, &h, &n) || leads_to(next, hook)) return 0;   /* (refused: a loop) */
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
/* instance n of slot h out of its chain: walking down from the vtable, each hook's DLL asked what it calls next; the
 * one that calls ours is told to call what ours calls. 0 where a hook does not answer (ours stays) */
static int splice_out(int h, int n) {
    if (g_vtbl[g_vi[h]] == g_hookfn[h][n]) return 0;
    return xi_chain_unhook(g_vtbl, g_vi[h], g_hookfn[h][n], g_stack[h][n]);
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
    /* (the game's map's picture put into its texture here, a part a frame (gamemap.h): every frame, drawn or not, so one
     * put in while the map is hidden (the battle's commands over the compass, an event, the loading screen) is not left
     * half in, holding its data and every picture after it) */
    gm_upload();
    game_present();                              /* (and what calls the game's code for Windower's Lua: install.c) */
    diag_present();                              /* (the diagnoses' files opened or closed as asked: pins.c) */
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
    g_canvas_miss = g_not_canvas && !g_drawn ? g_canvas_miss + 1 : 0;
    if (g_canvas_miss >= 120) g_two_copies = g_canvas_miss = 0;
    g_copies = g_not_canvas = 0;
    g_drawn = 0; g_plugin = 0; g_view_seen = 0; g_hr.on = g_hr.after = 0;
    return NEXT(Present_t, H_PRESENT, self, a, b, w, r);
}
static void release_all(void) {
    frame_clear(&g_fr[0]); frame_clear(&g_fr[1]);
}
static HRESULT hk_Reset_(int inst, IDirect3DDevice8 *self, D3DPRESENT_PARAMETERS *pp) {
    PASS(Reset_t, H_RESET, self, pp);
    release_all(); g_cw = g_ch = 0; g_drawn = 0; g_copies = g_two_copies = g_not_canvas = g_canvas_miss = 0; g_plugin = 0; g_tex_forget = 1; g_hr.on = g_hr.after = 0;
    HRESULT r = NEXT(Reset_t, H_RESET, self, pp);
    read_bb(); g_rt_bb = 1; g_rtw = g_bbw; g_rth = g_bbh;   /* (Reset leaves the back buffer the target) */
    return r;
}

/* the hooks' instances: hk_<name>_<n> is instance n */
#define INST(n)     static HRESULT __stdcall hk_SetRenderTarget_##n(IDirect3DDevice8 *d, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) { PF_IN; HRESULT r_ = hk_SetRenderTarget_(n, d, rt, z); PF_OUT; return r_; }     static HRESULT __stdcall hk_DrawPrimitiveUP_##n(IDirect3DDevice8 *d, D3DPRIMITIVETYPE pt, UINT c, const void *v, UINT st) { PF_IN; HRESULT r_ = hk_DrawPrimitiveUP_(n, d, pt, c, v, st); PF_OUT; return r_; }     static HRESULT __stdcall hk_SetTransform_##n(IDirect3DDevice8 *d, D3DTRANSFORMSTATETYPE st, const D3DMATRIX *m) { PF_IN; HRESULT r_ = hk_SetTransform_(n, d, st, m); PF_OUT; return r_; }     static HRESULT __stdcall hk_EndScene_##n(IDirect3DDevice8 *d) { PF_IN; HRESULT r_ = hk_EndScene_(n, d); PF_OUT; return r_; }     static HRESULT __stdcall hk_Present_##n(IDirect3DDevice8 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { PF_IN; HRESULT r_ = hk_Present_(n, d, a, b, w, r); PF_OUT; return r_; }     static HRESULT __stdcall hk_Reset_##n(IDirect3DDevice8 *d, D3DPRESENT_PARAMETERS *pp) { PF_IN; HRESULT r_ = hk_Reset_(n, d, pp); PF_OUT; return r_; }
INST(0) INST(1) INST(2) INST(3) INST(4) INST(5) INST(6) INST(7) INST(8) INST(9) INST(10) INST(11) INST(12) INST(13) INST(14) INST(15)
INST(16) INST(17) INST(18) INST(19) INST(20) INST(21) INST(22) INST(23) INST(24) INST(25) INST(26) INST(27) INST(28) INST(29) INST(30) INST(31)
#define FILL(h, name) do { void *f_[MAXI] = { name##_0, name##_1, name##_2, name##_3, name##_4, name##_5, name##_6, name##_7, name##_8, name##_9, name##_10, name##_11, name##_12, name##_13, name##_14, name##_15, name##_16, name##_17, name##_18, name##_19, name##_20, name##_21, name##_22, name##_23, name##_24, name##_25, name##_26, name##_27, name##_28, name##_29, name##_30, name##_31 }; memcpy(g_hookfn[h], f_, sizeof f_); } while (0)
