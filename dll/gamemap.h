/* --- the game's own map (no plugin) ---------------------------------------------------------------------------------
 * What the game's map screen and its compass line use, found in its code by pattern and asked as the game asks it:
 *  - its map table: one 14-byte record a map (829 in 2026-11-12's FFXiMain.dll): +0 the zone, +2 the map's number in
 *    it, +4 its kind (low nibble: which set of files its picture is in; high: which set of key items owns it), +5 its
 *    scale, +6 the key item, +8 the picture, +0x0A and +0x0C the map's offsets (map pixels);
 *  - which map the player is on, from where the player is (the compass line's code: the zone's map regions decide it,
 *    floor by floor), and where on it, in map pixels (the game's own function: px = round(0.2 scale x + 0.5) - offx,
 *    py = -round(0.2 scale y + 0.5) - offy, x east and y north in yalms; a 512-pixel picture, its grid 32 pixels);
 *  - the picture: a file of the game's (FTABLE and VTABLE: file 5312, 53295 or 54295 plus the record's word, by its
 *    set), a 512 by 512 texture "menumap m_<zone>_<map>", DXT3 or 8-bit with a palette.
 * The addon asks (xm_gm_player) each frame, loads the picture when it changes (xm_gm_load), and the empty map's frame
 * (empty_frame) draws it in place of its grid (xm_gm): everything else on it is as on the plugin's map.
 * Found 2026-11-28 (TECHNICAL.md, "The game's own map"). */

static const uint8_t *g_gm_table;            /* the records (NULL: not found) */
static int g_gm_n;                           /* how many */
typedef void *(__fastcall *gm_get_t)(void *self, void *edx);
typedef int (__fastcall *gm_where_t)(void *self, void *edx, float x, float y, float z);
typedef char (__cdecl *gm_pix_t)(int zone, int map, int16_t *px, int16_t *py, float x, float z);
static void *g_gm_actors; static gm_get_t g_gm_player;   /* the actors' object; its "the player's actor" */
static void **g_gm_regions; static gm_where_t g_gm_where; /* the zone's map regions (a global's object); which map, from a place */
static int **g_gm_zone; static int g_gm_zone_off;        /* the zone the game is in: *(*g + off) */
static gm_pix_t g_gm_pix;                                /* the place on a map, in its pixels */
static int g_gm_looked, g_gm_found;

static void gm_find(void) {
    if (g_gm_looked) return;
    g_gm_looked = 1;
    /* (the table: the scale's lookup reads its +5, 14 bytes a record) */
    const uint8_t *t = game_find("8b 44 24 04 8d 0c c5 00 00 00 00 2b c8 0f be 04 4d ?? ?? ?? ?? 85 c0");
    /* (the compass line's code: which map the player is on, then where on it, then the grid square) */
    const uint8_t *c = game_find("8b 0d ?? ?? ?? ?? 56 50 57 e8 ?? ?? ?? ?? 56 8d 4c 24 0c 57 8d 54 24 12 51 52 50 a1 ?? ?? ?? ?? 8b 88 ?? ?? ?? ?? 51 e8");
    /* (the player's actor: as the map screen's follow code gets it, see xm_map_follow) */
    const uint8_t *a = game_find("B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 85 C0 66 C7 86 74 06 00 00 9F 00");
    if (!t || !c || !a) return;
    uint32_t tv; memcpy(&tv, t + 17, 4); g_gm_table = (const uint8_t *)(uintptr_t)(tv - 5);
    int32_t r;
    memcpy(&g_gm_regions, c + 2, 4);
    memcpy(&r, c + 10, 4); g_gm_where = (gm_where_t)(c + 14 + r);
    memcpy(&g_gm_zone, c + 28, 4); memcpy(&g_gm_zone_off, c + 34, 4);
    memcpy(&r, c + 40, 4); g_gm_pix = (gm_pix_t)(c + 44 + r);
    memcpy(&g_gm_actors, a + 1, 4); memcpy(&r, a + 6, 4); g_gm_player = (gm_get_t)(a + 10 + r);
    /* (the records: to the first with no zone, after the first few) */
    for (g_gm_n = 0; g_gm_n < 4096; g_gm_n++) {
        const uint8_t *e = g_gm_table + g_gm_n * 14;
        if (IsBadReadPtr(e, 14)) break;
        int16_t z; memcpy(&z, e, 2);
        if (z == 0 && g_gm_n > 5) break;
    }
    g_gm_found = g_gm_n > 100;
}
static int16_t gm_s16(const uint8_t *e, int at) { int16_t v; memcpy(&v, e + at, 2); return v; }
static int gm_record(int zone, int map) {
    static int last = -1;                        /* (the one found last: the same frame after frame) */
    if (last >= 0 && last < g_gm_n && gm_s16(g_gm_table + last * 14, 0) == zone && (int8_t)g_gm_table[last * 14 + 2] == map) return last;
    for (int i = 0; i < g_gm_n; i++) {
        const uint8_t *e = g_gm_table + i * 14;
        if (gm_s16(e, 0) == zone && (int8_t)e[2] == map) return last = i;
    }
    return -1;
}
/* a record's picture (a file id; 0: none) and the key item that owns its map (0: none needed) */
static int gm_file(const uint8_t *e) {
    static const int base[3] = { 0x14C0, 0xD02F, 0xD417 };
    int set = e[4] & 0x0F;
    return set < 3 ? base[set] + gm_s16(e, 8) : 0;
}
static int gm_key(const uint8_t *e) {
    int c = (int8_t)e[6];
    if (c <= 0) return 0;
    switch (e[4] & 0xF0) { case 0x00: return 0x180 + c; case 0x10: return 0x73F + c; case 0x20: return 0x8FD + c; }
    return 0;
}

/* The player's map, as the game's compass has it: out[0] 1 found (0: not, or not in a zone with maps), [1] the record,
 * [2] the map's number, [3] the zone, [4] the scale, [5], [6] the offsets, [7] the picture's file, [8] the key item
 * (0 none), [9], [10] the player's map pixel, [11], [12] the player's place (yalms: x east, y north). n: out's size.
 * It calls the game's code (the player's actor, the zone's map regions): on the game's thread only, gm_player. On
 * Ashita the addon asks on it (its d3d_present); Windower's Lua runs on a thread of its own, alongside the game's, so
 * there each Present asks the game (gm_present, while the addon has asked in the last two frames) and the addon reads that
 * answer, at most a frame old. */
static int gm_player(double *out, int n) {
    for (int i = 0; i < n; i++) out[i] = 0;
    gm_find();
    if (!g_gm_found || n < 13) return 0;
    void *actor = g_gm_player(g_gm_actors, NULL);
    if (!actor || !*g_gm_regions || !*g_gm_zone) return 0;
    void **vt = *(void ***)actor;
    const float *pos = ((const float *(__fastcall *)(void *, void *))vt[0x1BC / 4])(actor, NULL);
    if (!pos) return 0;
    int zone = *(int *)((uint8_t *)*g_gm_zone + g_gm_zone_off);
    int map = g_gm_where(*g_gm_regions, NULL, pos[0], pos[1], pos[2]);
    int i = gm_record(zone, map);
    if (i < 0) return 0;
    const uint8_t *e = g_gm_table + i * 14;
    int16_t px = 0, py = 0;
    if (!g_gm_pix(zone, map, &px, &py, pos[0], pos[2])) return 0;
    out[0] = 1; out[1] = i; out[2] = map; out[3] = zone; out[4] = abs((int8_t)e[5]);
    out[5] = gm_s16(e, 10); out[6] = gm_s16(e, 12); out[7] = gm_file(e); out[8] = gm_key(e);
    out[9] = px; out[10] = py; out[11] = pos[0]; out[12] = pos[2];
    return 1;
}
#ifdef XM_WINDOWER
static double g_gmp[13]; static int g_gmp_r; static SRWLOCK g_gmp_lock = SRWLOCK_INIT; static volatile unsigned g_gmp_asked;
EXPORT int xm_gm_player(double *out, int n) {
    g_gmp_asked = g_presents + 1;               /* (0: never) */
    for (int i = 0; i < n; i++) out[i] = 0;
    if (n < 13) return 0;
    AcquireSRWLockShared(&g_gmp_lock);
    int r = g_gmp_r;
    for (int i = 0; i < 13; i++) out[i] = g_gmp[i];
    ReleaseSRWLockShared(&g_gmp_lock);
    return r;
}
static void gm_present(void) {
    /* (only while the addon asks, frame after frame: it stops as you zone or log out, and the game is not asked then) */
    if (!g_gmp_asked || g_presents + 1 - g_gmp_asked > 2) return;
    double o[13]; int r = gm_player(o, 13);
    AcquireSRWLockExclusive(&g_gmp_lock);
    memcpy(g_gmp, o, sizeof o); g_gmp_r = r;
    ReleaseSRWLockExclusive(&g_gmp_lock);
}
#else
EXPORT int xm_gm_player(double *out, int n) { return gm_player(out, n); }
static void gm_present(void) {}
#endif

/* --- the picture */
/* (the pictures kept, g_gm_s, and g_gm_on, g_gm_uv, g_gm_k: with the empty map's, settings.c; the game's folder: dat.h's
 * g_dat_from, the one xm_dat_load read the window's pieces from) */
static volatile int g_gm_gen = 1;          /* (the overlays' generation: a picture read under others is not used) */
static char g_gm_over[4096];                 /* folders laid over it, as ROM...: each ends in a 0, the list in another */
/* the folders laid over the game's (Pivot's overlays: their ROM folders as the game's), first first; separated by '|' */
EXPORT void xm_gm_overlays(const char *list) {
    memset(g_gm_over, 0, sizeof g_gm_over);
    snprintf(g_gm_over, sizeof g_gm_over - 1, "%s", list ? list : "");
    for (char *c = g_gm_over; *c; c++) if (*c == '|') *c = 0;
    InterlockedIncrement((volatile LONG *)&g_gm_gen);   /* (the pictures read again, from where they are now) */
}
/* the file's path: the game's tables say which ROM folder and file (the main ones, else ROM2..ROM9's own) */
static int gm_path(int fid, char *out, int n) {
    if (!g_dat_from[0] || fid <= 0) return 0;
    for (int t = 1; t <= 9; t++) {
        char vp[MAX_PATH], fp[MAX_PATH];
        if (t == 1) { snprintf(vp, sizeof vp, "%s\\VTABLE.DAT", g_dat_from); snprintf(fp, sizeof fp, "%s\\FTABLE.DAT", g_dat_from); }
        else { snprintf(vp, sizeof vp, "%s\\ROM%d\\VTABLE%d.DAT", g_dat_from, t, t); snprintf(fp, sizeof fp, "%s\\ROM%d\\FTABLE%d.DAT", g_dat_from, t, t); }
        FILE *v = fopen(vp, "rb"); if (!v) continue;
        uint8_t rom = 0;
        int ok = fseek(v, fid, SEEK_SET) == 0 && fread(&rom, 1, 1, v) == 1;
        fclose(v);
        if (!ok || !rom) continue;
        FILE *f = fopen(fp, "rb"); if (!f) continue;
        uint16_t w = 0;
        ok = fseek(f, fid * 2, SEEK_SET) == 0 && fread(&w, 2, 1, f) == 1;
        fclose(f);
        if (!ok) continue;
        char rel[64];
        if (rom == 1) snprintf(rel, sizeof rel, "ROM\\%d\\%d.DAT", w >> 7, w & 0x7F);
        else snprintf(rel, sizeof rel, "ROM%d\\%d\\%d.DAT", rom, w >> 7, w & 0x7F);
        /* (an overlay's copy first, in the overlays' order (Pivot's: the Remapster maps, 2048 pixels), else the game's) */
        for (const char *o = g_gm_over; *o; o += strlen(o) + 1) {
            snprintf(out, n, "%s\\%s", o, rel);
            if (GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES) return 1;
        }
        snprintf(out, n, "%s\\%s", g_dat_from, rel);
        return 1;
    }
    return 0;
}
/* the picture's see-through texels as the paper seen through them, then all of it opaque: Remapster's maps (every
 * 8-bit one, some DXT3 ones) have about 2% of their texels dark and see-through (alpha 0 to 0x6E against the paper's
 * 0x80: measured on its files), dirt meant to show faintly over the paper. Drawn opaque as they were, they were dark
 * specks all over the map. Each one is mixed with the opaque texels round it (7 by 7), by its alpha; one with none
 * round it (a wide see-through part) keeps its own colour. "Opaque" is the picture's most common alpha and a step under
 * it (DXT3's 0x77 and 0x88 are both the game's 0x80). Returns that lowest opaque alpha (texels under it were mixed) */
static int gm_flatten(uint32_t *px, int W, int H) {
    size_t n = (size_t)W * H, hist[256] = { 0 };
    for (size_t i = 0; i < n; i++) hist[px[i] >> 24]++;
    int full = 1;
    for (int a = 2; a < 256; a++) if (hist[a] > hist[full]) full = a;
    int lo = full > 17 ? full - 17 : full;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        uint32_t c = px[(size_t)y * W + x]; int a = (int)(c >> 24);
        if (a >= lo) continue;
        int s[3] = { 0, 0, 0 }, k = 0;
        for (int v = y - 3; v <= y + 3; v++) for (int u = x - 3; u <= x + 3; u++) {
            if (v < 0 || v >= H || u < 0 || u >= W) continue;
            uint32_t o = px[(size_t)v * W + u];
            if ((int)(o >> 24) < lo) continue;   /* (the opaque ones only: those mixed here keep their alpha till the end) */
            s[0] += (o >> 16) & 255; s[1] += (o >> 8) & 255; s[2] += o & 255; k++;
        }
        if (!k) continue;
        uint32_t r = 0;
        for (int ch = 0; ch < 3; ch++) {
            int own = (int)(c >> (16 - 8 * ch)) & 255, paper = (s[ch] + k / 2) / k;
            r |= (uint32_t)((own * a + paper * (full - a) + full / 2) / full) << (16 - 8 * ch);
        }
        px[(size_t)y * W + x] = (c & 0xFF000000u) | r;
    }
    for (size_t i = 0; i < n; i++) px[i] |= 0xFF000000u;
    return lo;
}
/* an 8-bit picture bigger than the game's own (Remapster's 2048 ones, through Pivot) with its dither taken out: each
 * channel the median of its 3 by 3 (edges repeated). Their 256 colours were reached by dithering the paper, light and
 * dark texels side by side (Bastok Markets: three times the texel-to-texel noise of Remapster's DXT3 maps, measured);
 * shown larger than the game's map screen shows them they were a grain all over the map. The Minimap plugin drew them
 * shrunk smoothly, so they never showed it. A median keeps the lines and the letters (wider than a texel) where a blur
 * would soften them; the maintainer chose it from a sheet of four (none, half size, median, blur). 0: memory not had */
#define MED_SORT(a, b) do { if ((a) > (b)) { int t_ = (a); (a) = (b); (b) = t_; } } while (0)
static int gm_median3(uint32_t *px, int W, int H) {
    /* (the usual quick way, the same answer: each column's three texels sorted once (low, middle, high) for the three
     * texels that share them; a 3 by 3's median is then the median of the largest low, the median middle and the
     * smallest high of its three columns) */
    uint8_t *col = malloc((size_t)W * 9);
    uint32_t *keep = malloc((size_t)W * 4 * 2);   /* (the two rows above as they were, the picture being written over) */
    if (!col || !keep) { free(col); free(keep); return 0; }
    for (int y = 0; y < H; y++) {
        uint32_t *up = y > 0 ? keep + (size_t)((y - 1) & 1) * W : px, *me = px + (size_t)y * W, *dn = px + (size_t)(y + 1 < H ? y + 1 : y) * W;
        for (int x = 0; x < W; x++) for (int ch = 0; ch < 3; ch++) {
            int a = (int)(up[x] >> (8 * ch)) & 255, b = (int)(me[x] >> (8 * ch)) & 255, c = (int)(dn[x] >> (8 * ch)) & 255;
            MED_SORT(a, b); MED_SORT(b, c); MED_SORT(a, b);
            col[(size_t)x * 9 + ch * 3] = (uint8_t)a; col[(size_t)x * 9 + ch * 3 + 1] = (uint8_t)b; col[(size_t)x * 9 + ch * 3 + 2] = (uint8_t)c;
        }
        memcpy(keep + (size_t)(y & 1) * W, me, (size_t)W * 4);
        for (int x = 0; x < W; x++) {
            const uint8_t *l = col + (size_t)(x > 0 ? x - 1 : 0) * 9, *m = col + (size_t)x * 9, *r = col + (size_t)(x + 1 < W ? x + 1 : x) * 9;
            uint32_t o = me[x] & 0xFF000000u;
            for (int ch = 0; ch < 3; ch++) {
                int k = ch * 3;
                int lo = l[k] > m[k] ? l[k] : m[k]; lo = lo > r[k] ? lo : r[k];
                int hi = l[k + 2] < m[k + 2] ? l[k + 2] : m[k + 2]; hi = hi < r[k + 2] ? hi : r[k + 2];
                int a = l[k + 1], b = m[k + 1], c = r[k + 1];
                MED_SORT(a, b); MED_SORT(b, c); MED_SORT(a, b);
                int x0 = lo, x1 = b, x2 = hi;
                MED_SORT(x0, x1); MED_SORT(x1, x2); MED_SORT(x0, x1);
                o |= (uint32_t)x1 << (8 * ch);
            }
            me[x] = o;
        }
    }
    free(col); free(keep);
    return 1;
}
/* the DAT's first picture (dat.h's chunks) as 32-bit ARGB, opaque (w by h, top row first; malloc'd), and *im its
 * chunk's (where its DXT blocks are: gm_build keeps them); NULL when it is not one read here, or the file is cut short
 * (*w -1: the memory for it not had). *lo (if given): gm_flatten's lowest opaque alpha, 0 where nothing was mixed */
static uint32_t *gm_decode_(const uint8_t *d, size_t len, int *w, int *h, datimg_t *im, int *lo);
#define gm_decode(d, len, w, h, im) gm_decode_(d, len, w, h, im, NULL)
static uint32_t *gm_decode_(const uint8_t *d, size_t len, int *w, int *h, datimg_t *im, int *lo) {
    if (lo) *lo = 0;
    size_t o = 0; datchunk_t c; datimg_t m;
    while (dat_next(d, len, &o, &c)) {
        if (c.kind != 0x20) continue;
        if (!dat_image(&c, &m) || m.h <= 0 || m.w > 2048 || m.h > 2048 || (m.dxt && ((m.w | m.h) & 3))) return NULL;
        int W = m.w, H = m.h;
        uint32_t *px = malloc((size_t)W * H * 4);
        if (!px) { *w = -1; return NULL; }
        if (m.dxt) {                             /* (textures.c's decoder: DXT1's 3-colour blocks too) */
            dxt_decode(m.data, W, H, m.dxt, px);
            /* (opaque, as the plugin draws it: DXT3's alpha is the game's half, 0x80 its full, its see-through texels
             * mixed with the paper; a DXT1 hole black) */
            if (m.dxt == 3) { int l = gm_flatten(px, W, H); if (lo) *lo = l; }
            else for (size_t i = 0; i < (size_t)W * H; i++) px[i] |= 0xFF000000u;
        } else {                                 /* (a BGRA palette, then the pixels, rows bottom up; its alpha kept for gm_flatten) */
            const uint8_t *pal = m.data, *ix = pal + 1024;
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                const uint8_t *q = pal + 4 * ix[(size_t)(H - 1 - y) * W + x];
                px[y * W + x] = (uint32_t)q[3] << 24 | (uint32_t)q[2] << 16 | (uint32_t)q[1] << 8 | q[0];
            }
            int l = gm_flatten(px, W, H); if (lo) *lo = l;
            if (W > 512 && !gm_median3(px, W, H)) { free(px); *w = -1; return NULL; }   /* (an overlay's: its dither out) */
        }
        *w = W; *h = H; if (im) *im = m;
        return px;
    }
    return NULL;
}
/* --- the picture made ready off the game's thread: a Remapster map is 2048 by 2048, its read, decode and levels about
 * 20 ms, which on the game's thread was a hitch at each zone-in and each change of floor. A thread of ours reads it
 * and makes every level in the texture's own format; the game's thread then only copies them in (xm_gm_load).
 * A DXT picture stays DXT (a quarter of the memory of 32-bit: 5.6 MB for 2048 with its levels): its own blocks for the
 * top level, made opaque (DXT3's alpha is the game's half, 0x80 its full), the levels below averaged and encoded
 * again (simply: each block's colours between its darkest and brightest, enough for a map seen smaller). An 8-bit one
 * is 32-bit. */
/* (why: a failure's answer, as xm_gm_load's; gen: the overlays' generation it was read under) */
typedef struct { int fid, gen, why; char path[MAX_PATH]; volatile LONG state; int w, h, fmt, levels; uint8_t *data; size_t off[16], pitch[16], rows[16]; } gm_job_t;
enum { GMJ_IDLE, GMJ_RUN, GMJ_DONE, GMJ_FAIL };
static gm_job_t g_gmj; static HANDLE g_gmj_th;
/* a 4x4 block of the ARGB level px (W by H; a level under 4 repeats its edge) encoded DXT1-style into out (8 bytes) */
static void gm_block(const uint32_t *px, int W, int H, int bx, int by, uint8_t *out) {
    uint32_t c[16]; int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
    for (int k = 0; k < 16; k++) {
        int x = bx * 4 + k % 4, y = by * 4 + k / 4;
        c[k] = px[(y < H ? y : H - 1) * W + (x < W ? x : W - 1)];
        for (int ch = 0; ch < 3; ch++) { int v = (c[k] >> (16 - 8 * ch)) & 255; if (v < lo[ch]) lo[ch] = v; if (v > hi[ch]) hi[ch] = v; }
    }
    uint16_t c0 = (uint16_t)((hi[0] >> 3) << 11 | (hi[1] >> 2) << 5 | hi[2] >> 3), c1 = (uint16_t)((lo[0] >> 3) << 11 | (lo[1] >> 2) << 5 | lo[2] >> 3);
    uint32_t bits = 0;
    if (c0 != c1) {                              /* (c0 > c1: four colours, two between) */
        if (c0 < c1) { uint16_t t = c0; c0 = c1; c1 = t; }
        uint32_t q[4] = { rgb565(c0), rgb565(c1), 0, 0 };   /* (the colours as textures.c's dxt_decode has them) */
        q[2] = mix(q[0], q[1], 2, 1, 3); q[3] = mix(q[0], q[1], 1, 2, 3);
        for (int k = 0; k < 16; k++) {
            int best = 0, bd = 1 << 30;
            for (int i = 0; i < 4; i++) {
                int d = 0;
                for (int ch = 0; ch < 24; ch += 8) { int e = (int)((c[k] >> ch) & 255) - (int)((q[i] >> ch) & 255); d += e * e; }
                if (d < bd) { bd = d; best = i; }
            }
            bits |= (uint32_t)best << (2 * k);
        }
    }
    memcpy(out, &c0, 2); memcpy(out + 2, &c1, 2); memcpy(out + 4, &bits, 4);
}
/* the job's levels made (on our thread; also called straight by the tests): 1 made, 0 not a picture read here, -2 not
 * now (the file not opened or read: locked while an updater writes it, say; or the memory not had) */
static int gm_build(gm_job_t *j) {
    FILE *f = fopen(j->path, "rb"); if (!f) return -2;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = len > 0 && len < (64 << 20) ? malloc(len) : NULL;
    int ok = d && fread(d, 1, len, f) == (size_t)len;
    fclose(f);
    if (!ok) { free(d); return len > 0 && len < (64 << 20) ? -2 : 0; }
    int w = 0, h = 0, lo = 0; datimg_t im;
    uint32_t *px = gm_decode_(d, len, &w, &h, &im, &lo);
    /* (the picture's own blocks, where it is DXT: the image chunk as gm_decode found it) */
    const uint8_t *blk = px && im.dxt ? im.data : NULL; int fmt = px ? im.dxt : 0;
    if (!px || (w & (w - 1)) || (h & (h - 1)) || w < 4 || h < 4) { free(d); free(px); return w < 0 ? -2 : 0; }
    int bs = fmt == 3 ? 16 : 8, levels = 0;
    size_t total = 0;
    for (int W = w, H = h; ; W = W > 1 ? W / 2 : 1, H = H > 1 ? H / 2 : 1) {
        j->off[levels] = total;
        if (fmt) { j->pitch[levels] = (size_t)((W + 3) / 4) * bs; j->rows[levels] = (H + 3) / 4; }
        else { j->pitch[levels] = (size_t)W * 4; j->rows[levels] = H; }
        total += j->pitch[levels] * j->rows[levels];
        levels++;
        if ((W == 1 && H == 1) || levels == 16) break;
    }
    uint8_t *out = malloc(total);
    if (!out) { free(d); free(px); return -2; }
    for (int l = 0, W = w, H = h, PW = w, PH = h; l < levels; l++, PW = W, PH = H, W = W > 1 ? W / 2 : 1, H = H > 1 ? H / 2 : 1) {
        if (l > 0) {                             /* (each level the one above (PW by PH) averaged, 2x2) */
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                int x1 = PW > W ? 1 : 0, y1 = PH > H ? 1 : 0, sx = x * (PW / W), sy = y * (PH / H);
                uint32_t a = px[sy * PW + sx], b = px[sy * PW + sx + x1], c = px[(sy + y1) * PW + sx], e = px[(sy + y1) * PW + sx + x1], o = 0;
                for (int k = 0; k < 32; k += 8) o |= ((((a >> k) & 255) + ((b >> k) & 255) + ((c >> k) & 255) + ((e >> k) & 255) + 2) / 4) << k;
                px[y * W + x] = o;
            }
        }
        uint8_t *o = out + j->off[l];
        if (!fmt) { memcpy(o, px, (size_t)W * H * 4); continue; }
        if (l == 0) {
            memcpy(o, blk, j->pitch[0] * j->rows[0]);
            /* (DXT1's 3-colour blocks (c0 <= c1) using their 4th, a hole: made again opaque, as the levels below are) */
            for (size_t by = 0; fmt == 1 && by < j->rows[0]; by++) for (int bx = 0; bx < W / 4; bx++) {
                uint8_t *q = o + by * j->pitch[0] + (size_t)bx * 8;
                uint16_t c0, c1; uint32_t bits; memcpy(&c0, q, 2); memcpy(&c1, q + 2, 2); memcpy(&bits, q + 4, 4);
                int hole = 0;
                for (int k = 0; k < 16; k++) hole |= ((bits >> (2 * k)) & 3) == 3;
                if (c0 <= c1 && hole) gm_block(px, W, H, bx, (int)by, q);
            }
            /* (DXT3's blocks holding a see-through texel: encoded again from the picture as gm_flatten mixed it, else
             * their dark specks stayed in the top level, the one seen when the map is zoomed in) */
            for (size_t by = 0; fmt == 3 && lo && by < j->rows[0]; by++) for (int bx = 0; bx < W / 4; bx++) {
                uint8_t *q = o + by * j->pitch[0] + (size_t)bx * 16;
                int thin = 0;
                for (int k = 0; k < 8 && !thin; k++) thin = (q[k] & 15) * 17 < lo || (q[k] >> 4) * 17 < lo;
                if (thin) gm_block(px, W, H, bx, (int)by, q + 8);
            }
        }
        else for (size_t by = 0; by < j->rows[l]; by++) for (int bx = 0; bx < (W + 3) / 4; bx++) {
            uint8_t *q = o + by * j->pitch[l] + (size_t)bx * bs;
            gm_block(px, W, H, bx, (int)by, q + (bs - 8));
        }
        if (fmt == 3) for (size_t i = 0; i < j->pitch[l] * j->rows[l]; i += 16) memset(o + i, 0xFF, 8);   /* (opaque) */
    }
    free(d); free(px);
    j->w = w; j->h = h; j->fmt = fmt; j->levels = levels; j->data = out;
    return 1;
}
static DWORD WINAPI gm_thread(void *arg) {
    gm_job_t *j = arg;
    int r = gm_build(j);
    j->why = r == 0 ? -1 : -2;
    InterlockedExchange(&j->state, r == 1 ? GMJ_DONE : GMJ_FAIL);
    return 0;
}
static void gm_job_wait(void) {               /* (our thread done with, its levels freed) */
    if (g_gmj_th) { WaitForSingleObject(g_gmj_th, INFINITE); CloseHandle(g_gmj_th); g_gmj_th = NULL; }
    free(g_gmj.data); g_gmj.data = NULL; g_gmj.state = GMJ_IDLE; g_gmj.fid = 0;
}
/* the picture made (off the game's thread) put into its texture: on the thread that draws, at each Present (gm_upload,
 * hk_Present; drawn or not), as the addon's Lua may run on another (Windower's) and the device is not made for two. A
 * picture goes in over a few frames, g_gu_budget bytes a frame (a 2048-texel DXT3 picture and its levels, 5.6 MB in one
 * frame, held a frame 15 ms after a zone-in), after a frame that only makes its texture (7.6 ms for West Ronfaure's,
 * about 1.4 MB, on the test server: /xm status); it is drawn once all of it is in. One the addon no longer asks for
 * (another asked meanwhile: a floor crossed, a zone left) is dropped, not finished first.
 * Two pictures are kept (g_gm_s): the one drawn and the one before it, so walking back and forth over a floor's edge,
 * or a zone's and back, reads and puts in nothing again. The cost: a second texture, up to 5.6 MB (a 2048-texel
 * Remapster picture with its levels; 512-texel ones 350 KB), in system memory and in the video card's (managed).
 * g_gm_lock keeps the picture's data from being let go (xm_gm_load, another picture asked, on Windower's Lua thread)
 * while a frame copies from it */
static size_t g_gu_budget = 512 << 10;        /* (bytes a frame; tests set it smaller: xm_test_gm_setup) */
static volatile int g_gm_want;                /* (the picture the addon asked for last) */
static volatile int g_gm_failed, g_gm_failed_why;   /* (a picture whose texture could not be made: said once, at its next ask) */
static SRWLOCK g_gm_lock = SRWLOCK_INIT;
static struct { IDirect3DTexture8 *t; int l; size_t y; } g_gu;   /* (the texture being filled: its level, its row) */
static LONGLONG g_pf_gu_max, g_pf_gu_last; static int g_pf_gu_n;   /* (since loaded: pictures put in, the longest frame of it, the last picture's) */
static LONGLONG g_gu_ph[3], g_pf_gu_ph[3];   /* (this frame's, and the longest frame's: making the texture, copying, swapping it in) */
/* the slot holding picture fid (read under the overlays now), or -1 */
static int gm_slot(int fid) {
    for (int i = 0; i < 2; i++) if (g_gm_s[i].t && g_gm_s[i].fid == fid && g_gm_s[i].gen == g_gm_gen) return i;
    return -1;
}
/* the texture of the picture the addon's place is for (xm_gm), or NULL: on the thread that draws */
static IDirect3DTexture8 *gm_pick(void) {
    int i = gm_slot(g_gm_pic);
    if (i < 0) return NULL;
    g_gm_s[i].used = g_presents;
    return g_gm_s[i].t;
}
static int gm_upload_(void);
static void gm_upload(void) {
    if (!g_gu.t && g_gmj.state != GMJ_DONE) return;   /* (nothing to put in) */
    g_gu_ph[0] = g_gu_ph[1] = g_gu_ph[2] = 0;
    LONGLONG t0 = pf_now(); int done = gm_upload_(); LONGLONG d = pf_now() - t0;
    static LONGLONG worst;                       /* (this picture's longest frame) */
    if (d > worst) worst = d;
    if (d > g_pf_gu_max) { g_pf_gu_max = d; for (int i = 0; i < 3; i++) g_pf_gu_ph[i] = g_gu_ph[i]; }
    if (done) { g_pf_gu_n++; g_pf_gu_last = worst; worst = 0; }
}
/* 1 when a picture went in (all of it) this frame */
static int gm_upload_(void) {
    AcquireSRWLockExclusive(&g_gm_lock);
    int done = 0;
    gm_job_t *j = &g_gmj;
    if (j->state == GMJ_DONE && (j->fid != g_gm_want || j->gen != g_gm_gen)) {   /* (no longer asked for: dropped) */
        if (g_gu.t) { IDirect3DTexture8_Release(g_gu.t); g_gu.t = NULL; }
        gm_job_wait();
        goto out;
    }
    if (!g_gu.t) {                               /* (a picture made: its texture) */
        static const D3DFORMAT F[4] = { D3DFMT_A8R8G8B8, D3DFMT_DXT1, 0, D3DFMT_DXT3 };
        if (j->state != GMJ_DONE || !g_dev) goto out;
        LONGLONG c0 = pf_now();
        HRESULT hr = IDirect3DDevice8_CreateTexture(g_dev, j->w, j->h, j->levels, 0, F[j->fmt], D3DPOOL_MANAGED, &g_gu.t);
        g_gu_ph[0] = pf_now() - c0;
        if (FAILED(hr)) {                        /* (the next ask says so, and tries again later: memory may come back) */
            g_gu.t = NULL; g_gm_failed_why = -2; g_gm_failed = j->fid; gm_job_wait();
            goto out;
        }
        g_gu.l = 0; g_gu.y = 0;
        goto out;                                /* (making it is the costly part: copying starts next frame) */
    }
    LONGLONG c1 = pf_now();
    for (size_t left = g_gu_budget; g_gu.l < j->levels && left > 0; ) {   /* (this frame's rows: as many as the budget takes) */
        int l = g_gu.l; D3DLOCKED_RECT lr;
        if (FAILED(IDirect3DTexture8_LockRect(g_gu.t, l, &lr, NULL, 0))) { g_gu.l++; g_gu.y = 0; continue; }
        for (; g_gu.y < j->rows[l] && left > 0; g_gu.y++) {
            memcpy((uint8_t *)lr.pBits + g_gu.y * lr.Pitch, j->data + j->off[l] + g_gu.y * j->pitch[l], j->pitch[l]);
            left = left > j->pitch[l] ? left - j->pitch[l] : 0;
        }
        IDirect3DTexture8_UnlockRect(g_gu.t, l);
        if (g_gu.y >= j->rows[l]) { g_gu.l++; g_gu.y = 0; }
    }
    LONGLONG c2 = pf_now(); g_gu_ph[1] = c2 - c1;
    if (g_gu.l >= j->levels) {                   /* (all of it in: drawn from now) */
        /* (into an empty slot, else one read under other overlays, else the one drawn less lately: the picture drawn
         * till now stays, kept for coming back to it) */
        int k = !g_gm_s[0].t ? 0 : !g_gm_s[1].t ? 1 : g_gm_s[0].gen != g_gm_gen ? 0 : g_gm_s[1].gen != g_gm_gen ? 1
              : (int)(g_presents - g_gm_s[0].used) < (int)(g_presents - g_gm_s[1].used) ? 1 : 0;
        gm_slot_t *s = &g_gm_s[k];
        s->fid = 0; MemoryBarrier();             /* (no answer from it while it changes: xm_gm_load may ask meanwhile) */
        if (s->t) IDirect3DTexture8_Release(s->t);   /* (the frame's states hold their own, if they drew it) */
        s->t = g_gu.t; g_gu.t = NULL; s->gen = j->gen; s->used = g_presents; MemoryBarrier(); s->fid = j->fid;
        gm_job_wait();
        done = 1; g_gu_ph[2] = pf_now() - c2;
    }
out:
    ReleaseSRWLockExclusive(&g_gm_lock);
    return done;
}
/* the picture of file fid (ffxi: the game's folder, before xm_dat_load has it) as a texture to draw: 1 ready (kept, with
 * the one before it, until others are asked), 0 being made (ask again next frame), -1 none (no such picture, or not one
 * read here), -2 not now (the file could not be read, or memory or its texture not had: ask again later). Asking is
 * also what keeps it wanted: a picture no longer asked for is dropped as it goes in */
static int xm_gm_load_(int fid);
EXPORT int xm_gm_load(const char *ffxi, int fid) {
    if (ffxi && !g_dat_from[0]) snprintf(g_dat_from, sizeof g_dat_from, "%s", ffxi);   /* (only before xm_dat_load: the tests) */
    g_gm_want = fid;
    if (gm_slot(fid) >= 0) return 1;
    if (!g_dev) return 0;
    if (!TryAcquireSRWLockExclusive(&g_gm_lock)) return 0;   /* (a frame copying from the picture: ask again next frame) */
    int r = g_gu.t ? 0 : xm_gm_load_(fid);        /* (one going in: dropped at the next frame if not this one) */
    ReleaseSRWLockExclusive(&g_gm_lock);
    return r;
}
static int xm_gm_load_(int fid) {
    if (g_gm_failed && g_gm_failed != fid) g_gm_failed = 0;   /* (another asked: that one's failure forgotten) */
    if (g_gm_failed == fid) { g_gm_failed = 0; return g_gm_failed_why; }
    if (g_gmj.state == GMJ_RUN) return 0;        /* (one at a time: another asked meanwhile waits for it) */
    if (g_gmj.fid == fid && g_gmj.state == GMJ_FAIL) { int why = g_gmj.why; gm_job_wait(); return why; }
    if (g_gmj.fid == fid && g_gmj.gen == g_gm_gen && g_gmj.state == GMJ_DONE) return 0;   /* (put in at the next frames: gm_upload) */
    gm_job_wait();                               /* (one made for another picture, not wanted now) */
    if (!gm_path(fid, g_gmj.path, sizeof g_gmj.path)) return -1;
    g_gmj.fid = fid; g_gmj.gen = g_gm_gen; g_gmj.state = GMJ_RUN;
    g_gmj_th = CreateThread(NULL, 0, gm_thread, &g_gmj, 0, NULL);
    if (!g_gmj_th) gm_thread(&g_gmj);            /* (no thread: made here) */
    return 0;
}
/* drawn in place of the empty map's grid: on, the player's place on it (u, v: 0..1 of the picture), its texels a yalm
 * over the picture's width (k = 0.2 scale / 512), fid the picture that place is on (one of the two kept: drawn only if
 * it is there, else the grid) */
EXPORT void xm_gm(int on, float u, float v, float k, int fid) {
    g_gm_uv[0] = u; g_gm_uv[1] = v; g_gm_k = k; g_gm_pic = fid; MemoryBarrier(); g_gm_on = on;
}
/* --- for tests/test_gmupload.c: the drawing thread's side, as each Present does it. Nothing done while installed in the
 * game (another addon calling them by mistake would set the device and let go of the live pictures) */
/* the device, the game's folder and the budget (bytes a frame) */
EXPORT void xm_test_gm_setup(void *dev, const char *ffxi, int budget) {
    if (g_active) return;
    g_dev = dev; snprintf(g_dat_from, sizeof g_dat_from, "%s", ffxi ? ffxi : ""); g_gu_budget = budget > 0 ? (size_t)budget : 512 << 10;
}
/* a frame: 1 when a picture went in (all of it) */
EXPORT int xm_test_gm_frame(void) {
    if (g_active) return 0;
    int before = g_pf_gu_n; gm_upload(); g_presents++;
    return g_pf_gu_n != before;
}
/* picture fid as kept: 1 when a slot holds it and every level of its texture holds the bytes the picture's levels are
 * made of (made again here), *w its width; 0 a mismatch; -1 not kept */
EXPORT int xm_test_gm_check(int fid, int *w) {
    int k = gm_slot(fid);
    if (k < 0) return -1;
    gm_job_t *j = calloc(1, sizeof *j);
    if (!j || !gm_path(fid, j->path, sizeof j->path) || gm_build(j) != 1) { free(j); return 0; }
    IDirect3DTexture8 *t = g_gm_s[k].t;
    int ok = (int)IDirect3DTexture8_GetLevelCount(t) == j->levels;
    for (int l = 0; ok && l < j->levels; l++) {
        D3DLOCKED_RECT lr;
        if (FAILED(IDirect3DTexture8_LockRect(t, l, &lr, NULL, D3DLOCK_READONLY))) { ok = 0; break; }
        for (size_t y = 0; y < j->rows[l]; y++) if (memcmp((uint8_t *)lr.pBits + y * lr.Pitch, j->data + j->off[l] + y * j->pitch[l], j->pitch[l])) { ok = 0; break; }
        IDirect3DTexture8_UnlockRect(t, l);
    }
    if (w) *w = j->w;
    free(j->data); free(j);
    return ok;
}
/* everything let go of, as an uninstall does (mid-upload too) */
EXPORT void xm_test_gm_release(void) { if (g_active) return; gm_release(); g_gm_want = 0; g_gu_budget = 512 << 10; }
static void gm_release(void) {
    AcquireSRWLockExclusive(&g_gm_lock);
    if (g_gu.t) { IDirect3DTexture8_Release(g_gu.t); g_gu.t = NULL; }
    gm_job_wait();
    for (int i = 0; i < 2; i++) { g_gm_s[i].fid = 0; if (g_gm_s[i].t) { IDirect3DTexture8_Release(g_gm_s[i].t); g_gm_s[i].t = NULL; } }
    g_gm_failed = 0;
    ReleaseSRWLockExclusive(&g_gm_lock);
    g_gm_on = 0;
}
