/* ximap: the dots' pictures and the plugin's marks: dots, arrow, target (a piece of ximap.c, included by it in order: one unit) */
/* --- the dots' pictures, made from the game's orbs ------------------------------------------------------------------
 * Each orb (xihdui's HD one where xihdui is loaded) put in the middle of a square with an empty margin an eighth of it all
 * round: drawn OX / OXI (4/3) times the dot's size so the orb itself is the dot's size. The square is as large as the
 * orb needs (32 texels for the game's 8, 128 for xihdui's 64; 256 at most), with all its smaller levels, so an HD orb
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
    /* (the grey one from an orb xihdui has in HD, the blue one first: only its shading is kept; xihdui's pack has the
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
 * its 16). Its colours and alpha as the sheet's; made again when the sheet changes (xihdui's HD one, or the game's) */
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
