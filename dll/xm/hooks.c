/* ximap: the device's hooks (a piece of ximap.c, included by it in order: one unit) */
/* --- hooks ------------------------------------------------------------------------------------------------------ */
/* What the game has set, asked through the device's vtable (the top of the chain), not taken from the call that reached
 * us: a hook above ours (xihdui) may have changed that call (its larger canvas, an HD texture), and answers Get* calls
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
static int tex_is_target(IDirect3DBaseTexture8 *b) {
    if (!b || IDirect3DBaseTexture8_GetType(b) != D3DRTYPE_TEXTURE) return 0;
    D3DSURFACE_DESC d;
    return SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &d)) && (d.Usage & D3DUSAGE_RENDERTARGET);
}
/* the box round nv vertices (each its x and y first, stride bytes apart), times k */
static void bbox(const void *v, UINT nv, UINT stride, float k, float *x0, float *y0, float *x1, float *y1) {
    *x0 = *y0 = 1e9f; *x1 = *y1 = -1e9f;
    for (UINT i = 0; i < nv; i++) {
        const float *q = (const float *)((const uint8_t *)v + i * stride);
        float x = q[0] * k, y = q[1] * k;
        *x0 = fminf(*x0, x); *y0 = fminf(*y0, y); *x1 = fmaxf(*x1, x); *y1 = fmaxf(*y1, y);
    }
}
/* a screen-space draw over the whole render target (the game's copy of the scene into the canvas) */
static int covers(const void *v, UINT nv, UINT stride) {
    if (nv < 3 || stride < 16) return 0;
    float x0, y0, x1, y1; bbox(v, nv, stride, 1, &x0, &y0, &x1, &y1);
    return x0 <= 1 && y0 <= 1 && x1 >= g_rtw - 2 && y1 >= g_rth - 2;
}
static HRESULT hk_DrawPrimitiveUP_(int inst, IDirect3DDevice8 *self, D3DPRIMITIVETYPE pt, UINT count, const void *v, UINT stride) {
    PASS(DPUP_t, H_DPUP, self, pt, count, v, stride);
    const void *vcall = v;                       /* (what is passed on: as it reached us) */
    if (g_self) return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
    if (g_rt_ask) { g_rt_ask = 0; game_rt(self); }
    if (!g_on) {
        /* off: no map. The plugin's, loaded but not chosen (g_own), stays off the screen as it does while on: from its map's
         * strip to the scene's end, what it draws on and round its map is dropped (turned off, its map came back at the
         * plugin's own place, over the chat log). Chosen, it draws its map itself */
        static float om[4];
        if (!g_own || !g_rt_bb || !(stride == 28 || stride == 36)) return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
        UINT n0 = pt == D3DPT_TRIANGLESTRIP || pt == D3DPT_TRIANGLEFAN ? count + 2 : pt == D3DPT_TRIANGLELIST ? count * 3 : 0;
        if (!n0) return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
        float x0, y0, x1, y1; bbox(v, n0, stride, 1, &x0, &y0, &x1, &y1);
        if (!g_plugin && pt == D3DPT_TRIANGLESTRIP && count == 2 && stride == 36) {
            IDirect3DBaseTexture8 *t1 = NULL;
            g_self++; IDirect3DDevice8_GetTexture(self, 1, &t1); g_self--;
            if (t1) { IDirect3DBaseTexture8_Release(t1); g_plugin = 1; om[0] = x0; om[1] = y0; om[2] = x1; om[3] = y1; }
        }
        const float m = 24;
        if (g_plugin && x0 >= om[0] - m && y0 >= om[1] - m && x1 <= om[2] + m && y1 <= om[3] + m) return D3D_OK;
        return NEXT(DPUP_t, H_DPUP, self, pt, count, vcall, stride);
    }
    UINT nv = pt == D3DPT_TRIANGLESTRIP || pt == D3DPT_TRIANGLEFAN ? count + 2 : pt == D3DPT_TRIANGLELIST ? count * 3 : 0;
    /* a hook above ours (xihdui) drawing the game's canvas larger has scaled the game's draws to it: what we read of them
     * (its windows, its compass and the line under it) is read in the game's own units, as the game drew them */
    static uint8_t scaled[64 * 64];
    if (!g_rt_bb && g_call_w && g_rtw && g_call_w != g_rtw && nv && stride >= 8 && stride <= 64 && nv * stride <= sizeof scaled) {
        float kx = g_rtw / (float)g_call_w, ky = g_rth / (float)g_call_h;
        memcpy(scaled, v, nv * stride);
        for (UINT k = 0; k < nv; k++) { float *q = (float *)(scaled + k * stride); q[0] *= kx; q[1] *= ky; }
        v = scaled;
    }
    if (zt_on() && nv && stride >= 16 && (g_cmp_c[0] != 0 || g_cmp_c[1] != 0) && g_cw && g_bbw) {
        float k = g_rt_bb ? g_cw / (float)g_bbw : 1, x0, y0, x1, y1;
        bbox(v, nv, stride, k, &x0, &y0, &x1, &y1);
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
        float k = g_rt_bb ? g_cw / (float)g_bbw : 1, x0, y0, x1, y1;
        bbox(v, nv, stride, k, &x0, &y0, &x1, &y1);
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
    /* (the copies onto the screen counted: the scene's, then the canvas's: see g_copies) */
    if (g_rt_bb && g_copies < 2 && covers(v, nv, stride) && tex_is_target(game_tex0(self)) && ++g_copies == 2) g_two_copies = 1;
    /* the canvas: our draws go in once, right after the game's copy of the scene (or before its first draw) */
    if (!g_rt_bb && !g_drawn && g_rtw >= 640 && g_rtw < g_bbw && g_two_copies && !g_copies) g_not_canvas = 1;
    else if (!g_rt_bb && !g_drawn && g_rtw >= 640 && g_rtw < g_bbw) {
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
        float x0, y0, x1, y1; bbox(v, nv, stride, 1, &x0, &y0, &x1, &y1);
        /* (the line: from 62 left of the dial's middle and 25.6 below it, as the game places it) */
        float cx = g_dial[0] / g_dial[2], cy = g_dial[1] / g_dial[2];
        if (x0 >= cx - 75 && x1 <= cx + 70 && y0 >= cy + 22 && y1 <= cy + 40) label_note((const vtx_t *)v);
    }
    /* the compass replaced: its run of draws not drawn */
    if (!g_rt_bb && g_cmp_run && g_dial_seen && nv && stride >= 16) {
        float x0, y0, x1, y1; bbox(v, nv, stride, 1, &x0, &y0, &x1, &y1);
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
        float x0, y0, x1, y1; bbox(v, nv, stride, 1, &x0, &y0, &x1, &y1);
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
/* hooked above again: a hook put in after ours (xihdui reloaded) sees the game's calls first and may change them before
 * us (xihdui draws the game's text its own way: the line under the compass could not be read). Once one has been there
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
