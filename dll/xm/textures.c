/* ximap: the window's textures from the game's files, and the window type the game is set to (a piece of ximap.c, included by it in order: one unit) */
/* --- the window's textures: made from the game's own DAT files (dat.h) --------------------------------------------
 * Each window type's background, line, corner and side, and the three sheets (title letters, round buttons, menu
 * font), made from the DAT's DXT blocks as they are: the same bytes the game uploads, so whatever knows the game's
 * textures by their bytes (xihdui's HD pack) knows these too. Where the device cannot make a DXT texture (the replay
 * tool under Windows' own d3d8 has no DXT3), the blocks are decoded to A8R8G8B8 instead. */
#include "../dat.h"
enum { T_BG, T_LINE, T_CORNER, T_SIDE, T_TITLE, T_ROUND, T_FONT, T_CURSOR, T_ARROW, T_NEWS, T_DIAL, T_DAYS, T_MRED, T_MGREEN, T_MBLUE, T_MARKER, T_PHP, T_PSG, T_PAT, T_PPHOTO, T_PSTATS, NT };
static IDirect3DBaseTexture8 *g_t[NT];       /* drawn with now: the window type's four, then the sheets (not held here) */
static IDirect3DTexture8 *g_wt[DAT_TYPES][4], *g_st[DAT_SHEETS];   /* made from the DAT (ours) */
static const int SH_DP[DAT_SHEETS] = { DP_TITLE, DP_ROUND, DP_FONT, DP_CURSOR, DP_ARROW, DP_NEWS, DP_DIAL, DP_DAYS, DP_MRED, DP_MGREEN, DP_MBLUE, DP_MARKER, DP_PHP, DP_PSG, DP_PAT, DP_PPHOTO, DP_PSTATS };
/* xihdui's HD pictures of the sheets drawn on the screen, outside the game's canvas, where xihdui does not swap them in
 * (it looks only at the canvas): read from its pack (xh_textures.bin: 'HDR1' or 'HDR2', u32 count; each entry the
 * game's texture's width, height, format and FNV-1a hash of its level 0 (the DAT's blocks: our datpiece hash), in
 * HDR2 a text set (int32, -1 none: not which copy it is), then the HD width, height, levels (0x100: one level of DXT5 blocks) and each level's BGRA
 * rows or blocks). The marker sheets, the orbs, the tracking arrow and the days' balls (xihdui's "parts": the window's
 * bottom row is in the canvas, but xihdui's own swap did not reach it); the same layout, larger */
static IDirect3DTexture8 *g_hdt[DAT_SHEETS];
/* (the tracking arrow's sheet holds my point too, in its bottom-left cell, tinted red; the arrow's frames are tinted blue.
 * xihdui's pack may follow the sheet's picture with an extra (text set 102), the same hash: the red point's own picture,
 * the rest clear, for that cell's draws; the primary then holds frames made for the blue tint) */
#define HD_EXTRA 102
static IDirect3DTexture8 *g_hd_point;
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
static void hd_release(void) {
    for (int i = 0; i < DAT_SHEETS; i++) if (g_hdt[i]) { IDirect3DTexture8_Release(g_hdt[i]); g_hdt[i] = NULL; }
    if (g_hd_point) { IDirect3DTexture8_Release(g_hd_point); g_hd_point = NULL; }
}
static void hd_load(void) {
    if (g_hd_read) return;
    g_hd_read = 1; hd_release(); hd_stamp(g_hd_stamp);
    static const int WANT[] = { 3, 4, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };   /* (sheets: the menu cursor (the target's), tracking arrow, the days' balls, the three orbs, the markers, the points' icons) */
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
        int s = -1, point = 0;
        /* (an entry's faded copy or extra comes after it, the same texture's: the first is the one, as xihdui reads the
         * pack; only the tracking arrow's extra is kept too, as my point's picture) */
        for (unsigned k = 0; k < sizeof WANT / sizeof *WANT; k++) {
            int i = WANT[k]; const datpiece_t *p = &g_sheet_dat[i];
            DWORD fmt = DP_SIZE[SH_DP[i]].dxt == 1 ? 0x31545844u : 0x33545844u;
            if (p->blocks && !g_hdt[i] && p->hash == h && a[0] == (uint32_t)DP_SIZE[SH_DP[i]].w && a[1] == (uint32_t)DP_SIZE[SH_DP[i]].h && a[2] == fmt) s = i;
        }
        {
            const int ai = T_ARROW - T_TITLE; const datpiece_t *p = &g_sheet_dat[ai];
            if (s < 0 && kind == HD_EXTRA && g_hdt[ai] && !g_hd_point && p->blocks && p->hash == h) { s = ai; point = 1; }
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
        if (point) g_hd_point = t; else g_hdt[s] = t;
    }
    fclose(f);
}
/* xihdui's pictures are its art: drawn only while it is live and its HD art is on (its shared state, read each frame:
 * xh_state); off, unloaded or not there, the game's own. The pack stays read, so either way is at once (2026-12-01:
 * with xihdui off, the map still showed its HD arrow, orbs and markers, read from its pack on disk) */
static int hd_on(void) { return g_hs_ok && g_hsc.live && g_hsc.hdart; }
/* a sheet's picture to draw on the screen: xihdui's HD one if its pack has it and its art is on, else ours (T_ index) */
static IDirect3DBaseTexture8 *tex_hd(int ti) {
    int i = ti - T_TITLE;
    return hd_on() && i >= 0 && i < DAT_SHEETS && g_hdt[i] ? (IDirect3DBaseTexture8 *)g_hdt[i] : g_t[ti];
}
/* (for the tests) how many of xihdui's HD pictures were read: bits by sheet */
EXPORT int xm_hd_read(void) { int m = 0; for (int i = 0; i < DAT_SHEETS; i++) if (g_hdt[i]) m |= 1 << i; return m | (g_hd_point ? 1 << 30 : 0); }
/* my point's picture: xihdui's extra for it if its pack has one, else the tracking arrow's sheet as drawn */
static IDirect3DBaseTexture8 *tex_point(void) { return hd_on() && g_hd_point ? (IDirect3DBaseTexture8 *)g_hd_point : tex_hd(T_ARROW); }
static int g_type;                           /* the window type drawn (0..7: types 1..8) */
static int g_made;                           /* the textures are made (or were tried) */
static uint32_t *g_bgpx[DAT_TYPES];          /* the eight backgrounds, decoded (A8R8G8B8) */
static uint32_t *g_anpx[2];                  /* the menu cursor's and the tracking arrow's sheets, decoded */
static uint32_t *g_dialpx;                   /* the compass's dial, decoded */
#define NTSEEN 128
/* (by the texture and its shape: a texture freed and another made at its address (the game's, or xiperf's reusing
 * them) is looked at again unless it is the same size, format and levels) */
typedef struct { void *t; UINT w, h, levels; D3DFORMAT fmt; } texkey_t;
static struct { texkey_t k; int type; DWORD at; } g_tseen[NTSEEN]; static int g_ntseen, g_tseen_next;   /* (at: when last read; next: the oldest, once full) */
/* One of the same size, format and levels made at a freed one's address passes for it, so what is known is read again:
 * all of it after a zone change (the game frees and loads most then) or a change of the window type (the new background
 * takes the old one's place), else one texture at a time, in use and last read TEX_OLD ago, TEX_GAP apart. A read locks the texture: with VanaCore's renderer on a thread of its own it waits for all
 * that thread has to do (the whole list was forgotten every 15000 looks, meant as some seconds: every 9 to 15 frames,
 * 6 to 20 textures read again in one) */
#define TEX_OLD 5000
#define TEX_GAP 500
#define TEX_QUICK 250                        /* (while a zone change goes on, or for TEX_CHANGE after the type's, the new ones still coming: each read again this often) */
#define TEX_CHANGE 2000
static int g_zoning;                         /* (compass.c: till the game's compass is drawn again) */
static volatile int g_tex_forget;            /* (a zone change: the list emptied at the next look) */
static DWORD g_tex_read_at, g_tex_clock; static int g_tex_own; static unsigned g_tex_reads;   /* (the last reading again; the tests' clock, theirs alone; the reads) */
static DWORD tex_now(void) { return g_tex_own ? g_tex_clock : GetTickCount(); }
static DWORD g_tex_change; static int g_tex_changed;   /* (when the window type changed, and that it has) */
static void tex_again(void) { g_tex_forget = 1; g_tex_change = tex_now(); g_tex_changed = 1; }
EXPORT void xm_test_tex_again(void) { tex_again(); }
EXPORT unsigned xm_tex_reads(void) { return g_tex_reads; }
/* (for replay: a clock of its own, moved on by ms (not the PC's: its frames take as long as it is busy); every texture known taken for nothing, as if each address held another) */
EXPORT void xm_test_tex_clock(int ms) { g_tex_own = 1; g_tex_clock += ms; }
EXPORT void xm_test_tex_wrong(void) { for (int i = 0; i < g_ntseen; i++) g_tseen[i].type = -1; }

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
    g_tex_forget = 1; g_made = 0;
}
/* (from the first frame after the DAT is read: the device is ready then) */
static void textures_make(void) {
    if (g_made) { if (!g_hd_read) hd_load(); return; }
    if (!g_dat_read) return;
    static const int WIN[4] = { DP_BG, DP_LINE, DP_CORNER, DP_SIDE }, SH[DAT_SHEETS] = { DP_TITLE, DP_ROUND, DP_FONT, DP_CURSOR, DP_ARROW, DP_NEWS, DP_DIAL, DP_DAYS, DP_MRED, DP_MGREEN, DP_MBLUE, DP_MARKER, DP_PHP, DP_PSG, DP_PAT, DP_PPHOTO, DP_PSTATS };
    for (int t = 0; t < DAT_TYPES; t++) for (int i = 0; i < 4; i++) g_wt[t][i] = make_tex(&g_win_dat[t][i], WIN[i]);
    for (int i = 0; i < DAT_SHEETS; i++) g_st[i] = make_tex(&g_sheet_dat[i], SH[i]);
    for (int t = 0; t < DAT_TYPES; t++) if (g_win_dat[t][0].blocks && (g_bgpx[t] = malloc(128 * 128 * 4)) != NULL)
        dxt_decode(g_win_dat[t][0].blocks, 128, 128, 1, g_bgpx[t]);
    for (int a = 0; a < 2; a++) if (g_sheet_dat[3 + a].blocks && (g_anpx[a] = malloc(64 * 64 * 4)) != NULL)
        dxt_decode(g_sheet_dat[3 + a].blocks, 64, 64, 3, g_anpx[a]);
    if (g_sheet_dat[6].blocks && (g_dialpx = malloc(32 * 32 * 4)) != NULL) dxt_decode(g_sheet_dat[6].blocks, 32, 32, 3, g_dialpx);
    for (int i = 0; i < 8; i++) g_elt[i] = make_tex(&g_el_dat[i], DP_EL0 + i);
    g_made = 1; g_hd_read = 0;   /* (xihdui's HD pictures read again for the new ones) */
    use_type(g_type);
}
/* the window type drawn (1..8), until the game draws a window of its own (the replay tool) */
EXPORT void xm_window_type(int type) { use_type(type - 1); }

/* --- the window type the game is set to: its windows' background, against the eight read from its files ----------
 * When the game draws in its interface with a 128x128 texture, that texture's pixels (whatever its format: the game
 * keeps it as DXT1, 16-bit, or uncompressed after xiperf) are compared with the eight types' backgrounds; one that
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
/* only textures of these shapes can be anything to us: no other is ever read */
static int tex_shape(const texkey_t *k) {
    return k->w == k->h && (k->w == 128 || k->w == 64 || k->w == 32 || (k->w == 16 && k->fmt == D3DFMT_DXT3));
}
/* what it is, read from its pixels */
static int tex_look(IDirect3DBaseTexture8 *b, const texkey_t *k) {
    int kind = -1;
    if (!tex_shape(k) || IDirect3DBaseTexture8_GetType(b) != D3DRTYPE_TEXTURE) return -1;
    g_tex_reads++;
    if (k->w == 16) {                            /* (a weather icon: its blocks the DAT's) */
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(IDirect3DTexture8_LockRect((IDirect3DTexture8 *)b, 0, &lr, NULL, D3DLOCK_READONLY))) {
            uint8_t bl[256];
            for (int r = 0; r < 4; r++) memcpy(bl + r * 64, (const uint8_t *)lr.pBits + r * lr.Pitch, 64);
            IDirect3DTexture8_UnlockRect((IDirect3DTexture8 *)b, 0);
            for (int i = 0; i < 8; i++) if (g_el_dat[i].blocks && !memcmp(bl, g_el_dat[i].blocks, 256)) kind = 110 + i;
        }
        return kind;
    }
    uint32_t *px = malloc(k->w * k->w * 4);
    if (px && tex_pixels((IDirect3DTexture8 *)b, k->fmt, k->w, px)) {
        if (k->w == 128) kind = bg_type(px);
        else if (k->w == 64) { int a = anim_sheet(px); if (a >= 0) kind = 100 + a; }
        else if (is_dial(px)) kind = 102;
    }
    free(px);
    return kind;
}
/* what a texture the game draws its interface with is to us: a window type's background (0..7: that type is the one
 * in use), the menu cursor's sheet (100), the tracking arrow's (101), the compass's dial (102), a weather icon (110 to
 * 117), or nothing (-1); kept, and read again now and then (see g_tseen) */
static texkey_t g_tk_last; static int g_tk_last_kind; static unsigned g_tk_last_at;   /* (the last one asked about, this frame: the game draws runs) */
static int tex_kind(IDirect3DBaseTexture8 *b) {
    if (!g_find_type) return -1;
    textures_make();                             /* (the sheets decoded once the game's files are read) */
    if (!g_made) return -1;
    if (g_tex_forget) { g_tex_forget = 0; g_ntseen = g_tseen_next = 0; g_tk_last.t = NULL; }
    texkey_t key = { b, 0, 0, 0, D3DFMT_UNKNOWN };
    /* (its type not asked here, only below, the first time it is seen: this runs at nearly every draw of the interface,
     * and with VanaCore's renderer on a thread of its own each GetType waits for that thread. The level's size is at the
     * same place in a cube's and a volume's methods, and their answers as long: a key as good) */
    D3DSURFACE_DESC kd;
    if (SUCCEEDED(IDirect3DTexture8_GetLevelDesc((IDirect3DTexture8 *)b, 0, &kd))) { key.w = kd.Width; key.h = kd.Height; key.fmt = kd.Format; }
    key.levels = IDirect3DBaseTexture8_GetLevelCount(b);
    if (g_tk_last_at == g_presents && !memcmp(&key, &g_tk_last, sizeof key)) { if (g_tk_last_kind >= 0 && g_tk_last_kind < DAT_TYPES && g_tk_last_kind != g_type) use_type(g_tk_last_kind); return g_tk_last_kind; }
    DWORD now = tex_now();
    if (g_tex_changed && now - g_tex_change > TEX_CHANGE) g_tex_changed = 0;
    int i = 0, kind;
    while (i < g_ntseen && memcmp(&g_tseen[i].k, &key, sizeof key)) i++;
    if (i == g_ntseen) {
        if (g_ntseen < NTSEEN) g_ntseen++;       /* (full: the oldest's place) */
        else { i = g_tseen_next; g_tseen_next = (g_tseen_next + 1) % NTSEEN; }
        g_tseen[i].k = key; g_tseen[i].type = tex_look(b, &key); g_tseen[i].at = now;
    } else if (tex_shape(&key) && (g_zoning || g_tex_changed ? now - g_tseen[i].at >= TEX_QUICK : now - g_tseen[i].at >= TEX_OLD && now - g_tex_read_at >= TEX_GAP)) {
        g_tseen[i].type = tex_look(b, &key); g_tseen[i].at = g_tex_read_at = now;
    }
    kind = g_tseen[i].type;
    if (kind >= 0 && kind < DAT_TYPES) { if (kind != g_type) use_type(kind); }
    g_tk_last = key; g_tk_last_kind = kind; g_tk_last_at = g_presents;
    return kind;
}
