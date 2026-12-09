/* ximap: the empty map (ximap's own and the game's own maps) (a piece of ximap.c, included by it in order: one unit) */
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
/* the grid's place (see g_ef): map 0, ximap's own squares (EMP_CELL yalms); 1, the game's map's squares, u = a x + b,
 * v = c y + d in squares (a 512-texel map's 32 texels, its lines where the map's are) */
EXPORT void xm_empty_fit(int map, float a, float b, float c, float d) {
    if (!map || !(fabsf(a) > 1e-6f) || !(fabsf(c) > 1e-6f)) { g_ef[0] = 1 / EMP_CELL; g_ef[1] = 0; g_ef[2] = -1 / EMP_CELL; g_ef[3] = 0; g_ef_map = 0; return; }
    g_ef[0] = a; g_ef[1] = b; g_ef[2] = c; g_ef[3] = d; g_ef_map = 1;
}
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
    /* (the game's map's picture the addon's place is for, of the two kept (gamemap.h: put in at each Present); else the
     * grid. Its states made again when that changes: they hold the texture they were made with) */
    IDirect3DTexture8 *gt = g_gm_on ? gm_pick() : NULL;
    g_gm_drawn = gt != NULL;
    if (f->n && r->st.tex[0] != (IDirect3DBaseTexture8 *)(gt ? gt : g_gtex)) { states_release(&r->st); f->n = 0; }
    if (f->n == 0) {                             /* (its states once: drawn as the plugin's map is, one texture) */
        IDirect3DDevice8 *d = g_dev;
        g_self++;
        states_t keep; states_get(&keep);
        ui_states(0);
        IDirect3DDevice8_SetTexture(d, 0, (IDirect3DBaseTexture8 *)(gt ? gt : g_gtex)); IDirect3DDevice8_SetTexture(d, 1, NULL);
        /* (the game's map: black past its edge, not repeated, and not its edge's texels stretched out to the window's; the
         * grid repeated) */
        DWORD ad = gt ? D3DTADDRESS_BORDER : D3DTADDRESS_WRAP;
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSU, ad);
        IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_ADDRESSV, ad);
        if (gt) IDirect3DDevice8_SetTextureStageState(d, 0, D3DTSS_BORDERCOLOR, 0xFF000000);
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
    /* (the same yalms across whatever is drawn, EMP_CELLS squares of EMP_CELL at zoom 1: in the game's map's texels, or
     * in the grid's squares) */
    float hs = 0.5f * EMP_CELLS * EMP_CELL / (g_zp > 0.01f ? g_zp : 1), cu = g_ef[0] * g_emp[0] + g_ef[1], cv = g_ef[2] * g_emp[1] + g_ef[3];
    if (gt) { hs *= g_gm_k; cu = g_gm_uv[0]; cv = g_gm_uv[1]; } else hs *= fabsf(g_ef[0]);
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
/* the big map's data, kept from the small map's drawing (pins.c draws it): its frame, the map's draw, its fit, its place */
static void hr_keep(const frame_t *f, const rec_t *mr, const uint8_t *mv, const maff_t *m, const place_t *p, float sx, float sy, float d) {
    g_hr.on = 1; g_hr.f = f; g_hr.mr = mr; g_hr.mv = mv; g_hr.m = *m; g_hr.p = on_screen(*p, sx, sy); g_hr.sx = sx; g_hr.sy = sy; g_hr.d = d;
}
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
    if (g_hr_only) { hr_keep(f, mr, mv, &m, &p, sx, sy, 0); g_alpha = keep_alpha; return; }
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
            /* (a little smaller to keep it on one row: nine tenths of tk; a font a few texels wider (xihdui's) should not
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
    } else if (g_replace) {                      /* (replacing the compass, none seen since loading: not shown till it is,
        * rather than at the place set (the right side by default) first, then jumping to the compass's) */
        g_alpha = 0; covered = 1;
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
        if (g_big.on) { hr_keep(f, mr, mv, &m, &p, sx, sy, 0); }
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
        if (g_big.on) { hr_keep(f, mr, mv, &m, &p, sx, sy, 0); }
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
    hr_keep(f, mr, mv, &m, &p, sx, sy, g_alpha);
    g_alpha = a_all * g_win_k;
    if (win && g_win_k > 0.004f) { trim_square(rc, X0, Y0, X1, Y1); g_stats[3]++; }
    g_alpha = a_all;
    if (g_alpha > 0.004f) draw_news(&m, &p);
    if (btns && win) draw_buttons(); else g_btn_shown = 0;
    if (lab) {                                   /* (the orb 10x10 at 61808080, then the text a texel after, as the game's) */
        float lx = lx0, ly = floorf(lown ? Y1 - namerow - bm - 11 * tl : rowb - BTN / 2.0f - 5.5f * tl) + 0.5f;
        if (lorb >= 0 && g_t[T_DAYS]) {
            float u = (lorb % 4) * 16 / 64.0f, v = (lorb / 4) * 16 / 64.0f, e = 1 / 64.0f;
            ui_states(0); IDirect3DDevice8_SetTexture(g_dev, 0, tex_hd(T_DAYS));   /* (xihdui's HD balls, if its pack has them) */
            IDirect3DDevice8_SetTextureStageState(g_dev, 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
            /* (xihdui draws the time in its own font, its digits reaching 0.4 lower than the game's: the ball as much lower,
             * centred on them; measured, xihdui 0.12.27) */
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
