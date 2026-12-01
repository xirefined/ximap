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
 * (0 none), [9], [10] the player's map pixel, [11], [12] the player's place (yalms: x east, y north). n: out's size. */
EXPORT int xm_gm_player(double *out, int n) {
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

/* --- the picture */
static int g_gm_tex_file;                    /* (g_gm_tex, g_gm_on, g_gm_uv, g_gm_k: with the empty map's, ximap.c) */
static char g_dat_from[MAX_PATH];            /* the game's folder (FINAL FANTASY XI) */
static char g_gm_over[4096];                 /* folders laid over it, as ROM...: each ends in a 0, the list in another */
/* the folders laid over the game's (Pivot's overlays: their ROM folders as the game's), first first; separated by '|' */
EXPORT void xm_gm_overlays(const char *list) {
    memset(g_gm_over, 0, sizeof g_gm_over);
    snprintf(g_gm_over, sizeof g_gm_over - 1, "%s", list ? list : "");
    for (char *c = g_gm_over; *c; c++) if (*c == '|') *c = 0;
    g_gm_tex_file = -1;                          /* (the picture read again, from where it is now) */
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
static uint32_t gm_565(uint16_t c) {
    uint32_t r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    return r << 16 | g << 8 | b;
}
/* the DAT's first image as 32-bit ARGB (w by h, top row first), or NULL (malloc'd) */
static uint32_t *gm_decode(const uint8_t *d, size_t len, int *w, int *h) {
    for (size_t o = 0; o + 16 <= len;) {
        uint32_t hdr; memcpy(&hdr, d + o + 4, 4);
        size_t size = ((hdr >> 7) & 0x7FFFF) * 16; int kind = hdr & 0x7F;
        if (!size || o + size > len) return NULL;
        if (kind == 0x20) {
            const uint8_t *b = d + o + 16;
            int32_t W, H; int16_t bpp; memcpy(&W, b + 21, 4); memcpy(&H, b + 25, 4); memcpy(&bpp, b + 31, 2);
            if (W <= 0 || H <= 0 || W > 2048 || H > 2048) return NULL;
            uint32_t *px = malloc((size_t)W * H * 4);
            if (!px) return NULL;
            if (!memcmp(b + 57, "3TXD", 4) || !memcmp(b + 57, "1TXD", 4)) {
                int dxt1 = b[57] == '1'; const uint8_t *p = b + 69;
                size_t need = (size_t)(W / 4) * (H / 4) * (dxt1 ? 8 : 16);
                if (p + need > d + o + size) { free(px); return NULL; }
                for (int by = 0; by < H / 4; by++) for (int bx = 0; bx < W / 4; bx++) {
                    const uint8_t *cb = dxt1 ? p : p + 8; p += dxt1 ? 8 : 16;
                    uint16_t c0, c1; uint32_t bits; memcpy(&c0, cb, 2); memcpy(&c1, cb + 2, 2); memcpy(&bits, cb + 4, 4);
                    uint32_t q[4] = { gm_565(c0), gm_565(c1), 0, 0 };
                    for (int k = 0; k < 3; k++) {
                        uint32_t a = (q[0] >> (8 * k)) & 255, z = (q[1] >> (8 * k)) & 255;
                        q[2] |= ((2 * a + z) / 3) << (8 * k); q[3] |= ((a + 2 * z) / 3) << (8 * k);
                    }
                    for (int k = 0; k < 16; k++) {
                        uint32_t A = 255;    /* (opaque, as the plugin draws it: its alpha is the game's half, 0x80 its full) */
                        px[(by * 4 + k / 4) * W + bx * 4 + k % 4] = A << 24 | q[(bits >> (2 * k)) & 3];
                    }
                }
            } else if (bpp == 8) {           /* (a BGRA palette, then the pixels, rows bottom up) */
                const uint8_t *pal = b + 57, *ix = pal + 1024;
                if (ix + (size_t)W * H > d + o + size) { free(px); return NULL; }
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                    const uint8_t *c = pal + 4 * ix[(size_t)(H - 1 - y) * W + x];
                    px[y * W + x] = 0xFF000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
                }
            } else { free(px); return NULL; }
            *w = W; *h = H;
            return px;
        }
        o += size;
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
typedef struct { int fid; char path[MAX_PATH]; volatile LONG state; int w, h, fmt, levels; uint8_t *data; size_t off[16], pitch[16], rows[16]; } gm_job_t;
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
        uint32_t q[4] = { gm_565(c0), gm_565(c1), 0, 0 };
        for (int k = 0; k < 3; k++) {
            uint32_t a = (q[0] >> (8 * k)) & 255, z = (q[1] >> (8 * k)) & 255;
            q[2] |= ((2 * a + z) / 3) << (8 * k); q[3] |= ((a + 2 * z) / 3) << (8 * k);
        }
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
/* the job's levels made (on our thread; also called straight by the tests): 1 made, 0 not */
static int gm_build(gm_job_t *j) {
    FILE *f = fopen(j->path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = len > 0 && len < (64 << 20) ? malloc(len) : NULL;
    int ok = d && fread(d, 1, len, f) == (size_t)len;
    fclose(f);
    int w = 0, h = 0;
    uint32_t *px = ok ? gm_decode(d, len, &w, &h) : NULL;
    /* (the picture's own blocks, where it is DXT: the image chunk as gm_decode found it) */
    const uint8_t *blk = NULL; int fmt = 0;
    for (size_t o = 0; px && o + 16 <= (size_t)len;) {
        uint32_t hdr; memcpy(&hdr, d + o + 4, 4);
        size_t size = ((hdr >> 7) & 0x7FFFF) * 16;
        if (!size) break;
        if ((hdr & 0x7F) == 0x20) {
            const uint8_t *b = d + o + 16;
            if (!memcmp(b + 57, "3TXD", 4)) { fmt = 3; blk = b + 69; } else if (!memcmp(b + 57, "1TXD", 4)) { fmt = 1; blk = b + 69; }
            break;
        }
        o += size;
    }
    if (!px || (w & (w - 1)) || (h & (h - 1)) || w < 4 || h < 4) { free(d); free(px); return 0; }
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
    if (!out) { free(d); free(px); return 0; }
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
        if (l == 0) memcpy(o, blk, j->pitch[0] * j->rows[0]);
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
    InterlockedExchange(&j->state, gm_build(j) ? GMJ_DONE : GMJ_FAIL);
    return 0;
}
static void gm_job_wait(void) {               /* (our thread done with, its levels freed) */
    if (g_gmj_th) { WaitForSingleObject(g_gmj_th, INFINITE); CloseHandle(g_gmj_th); g_gmj_th = NULL; }
    free(g_gmj.data); g_gmj.data = NULL; g_gmj.state = GMJ_IDLE; g_gmj.fid = 0;
}
/* the picture made (off the game's thread) put into its texture, and the frame's states let go when the picture or
 * its showing changed: on the thread that draws (gm_upload, from the drawing), as the addon's Lua may run on another
 * (Windower's) and the device is not made for two. A picture goes in over a few frames, g_gu_budget bytes a frame (a
 * 2048-texel DXT3 picture and its levels, 5.6 MB in one frame, held a frame 15 ms after a zone-in), after a frame that
 * only makes its texture (7.6 ms for West Ronfaure's, about 1.4 MB, on the test server: /xm status); it is drawn once
 * all of it is in. g_gm_lock keeps the picture's data from being let go (xm_gm_load, another picture asked, on
 * Windower's Lua thread) while a frame copies from it */
static size_t g_gu_budget = 512 << 10;        /* (bytes a frame; tests set it smaller: xm_test_gm_upload) */
static volatile int g_gm_up, g_gm_failed, g_efr_drop;
static SRWLOCK g_gm_lock = SRWLOCK_INIT;
static struct { IDirect3DTexture8 *t; int l; size_t y; } g_gu;   /* (the texture being filled: its level, its row) */
static LONGLONG g_pf_gu_max, g_pf_gu_last; static int g_pf_gu_n;   /* (since loaded: pictures put in, the longest frame of it, the last picture's) */
static LONGLONG g_gu_ph[3], g_pf_gu_ph[3];   /* (this frame's, and the longest frame's: making the texture, copying, swapping it in) */
static int gm_upload_(void);
static void gm_upload(void) {
    if (!g_gm_up && !g_gu.t) { gm_upload_(); return; }
    g_gu_ph[0] = g_gu_ph[1] = g_gu_ph[2] = 0;
    LONGLONG t0 = pf_now(); int done = gm_upload_(); LONGLONG d = pf_now() - t0;
    static LONGLONG worst;                       /* (this picture's longest frame) */
    if (d > worst) worst = d;
    if (d > g_pf_gu_max) { g_pf_gu_max = d; for (int i = 0; i < 3; i++) g_pf_gu_ph[i] = g_gu_ph[i]; }
    if (done) { g_pf_gu_n++; g_pf_gu_last = worst; worst = 0; }
}
/* 1 when a picture went in (all of it) this frame */
static int gm_upload_(void) {
    if (g_efr_drop) { g_efr_drop = 0; if (g_efr.n) { states_release(&g_efr.r[0].st); g_efr.n = 0; } }
    if (!g_gm_up && !g_gu.t) return 0;
    AcquireSRWLockExclusive(&g_gm_lock);
    int done = 0;
    gm_job_t *j = &g_gmj;
    if (!g_gu.t) {                               /* (a picture made: its texture) */
        g_gm_up = 0;
        static const D3DFORMAT F[4] = { D3DFMT_A8R8G8B8, D3DFMT_DXT1, 0, D3DFMT_DXT3 };
        if (g_gmj.state != GMJ_DONE) goto out;
        LONGLONG c0 = pf_now();
        HRESULT hr = IDirect3DDevice8_CreateTexture(g_dev, j->w, j->h, j->levels, 0, F[j->fmt], D3DPOOL_MANAGED, &g_gu.t);
        g_gu_ph[0] = pf_now() - c0;
        if (FAILED(hr)) { g_gu.t = NULL; g_gm_failed = j->fid; goto out; }   /* (the next ask says none, and lets go of it) */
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
        if (g_gm_tex) IDirect3DTexture8_Release(g_gm_tex);
        g_gm_tex = g_gu.t; g_gu.t = NULL; MemoryBarrier(); g_gm_tex_file = j->fid;
        if (g_efr.n) { states_release(&g_efr.r[0].st); g_efr.n = 0; }   /* (the frame's states again: its texture changed) */
        gm_job_wait();
        done = 1; g_gu_ph[2] = pf_now() - c2;
    }
out:
    ReleaseSRWLockExclusive(&g_gm_lock);
    return done;
}
/* the picture of file fid (ffxi: the game's folder) as the texture drawn, kept until another's asked: 1 ready, 0 being
 * made (ask again next frame), -1 none (no such file, or not a picture read here) */
static int xm_gm_load_(int fid);
EXPORT int xm_gm_load(const char *ffxi, int fid) {
    if (ffxi) snprintf(g_dat_from, sizeof g_dat_from, "%s", ffxi);
    if (fid == g_gm_tex_file && g_gm_tex) return 1;
    if (!g_dev) return 0;
    if (!TryAcquireSRWLockExclusive(&g_gm_lock)) return 0;   /* (a frame copying from the picture: ask again next frame) */
    int r = g_gu.t ? 0 : xm_gm_load_(fid);        /* (one going in: it goes in first) */
    ReleaseSRWLockExclusive(&g_gm_lock);
    return r;
}
static int xm_gm_load_(int fid) {
    if (g_gmj.state == GMJ_RUN) return 0;        /* (one at a time: another asked meanwhile waits for it) */
    if (g_gmj.fid == fid && g_gmj.state == GMJ_FAIL) { gm_job_wait(); return -1; }
    if (g_gm_failed == fid) { g_gm_failed = 0; gm_job_wait(); return -1; }
    if (g_gmj.fid == fid && g_gmj.state == GMJ_DONE) { g_gm_up = 1; return 0; }   /* (made into the texture as it is drawn: gm_upload) */
    gm_job_wait();                               /* (one made for another picture, not wanted now) */
    if (!gm_path(fid, g_gmj.path, sizeof g_gmj.path)) return -1;
    g_gmj.fid = fid; g_gmj.state = GMJ_RUN;
    g_gmj_th = CreateThread(NULL, 0, gm_thread, &g_gmj, 0, NULL);
    if (!g_gmj_th) { g_gmj.state = gm_build(&g_gmj) ? GMJ_DONE : GMJ_FAIL; }   /* (no thread: made here) */
    return 0;
}
/* drawn in place of the empty map's grid: on, the player's place on it (u, v: 0..1 of the picture), its texels a yalm
 * over the picture's width (k = 0.2 scale / 512) */
EXPORT void xm_gm(int on, float u, float v, float k) {
    if ((on && g_gm_tex) != g_gm_on && g_efr.n) g_efr_drop = 1;   /* (let go of as it is drawn: gm_upload) */
    g_gm_on = on && g_gm_tex; g_gm_uv[0] = u; g_gm_uv[1] = v; g_gm_k = k;
}
/* (for tests/test_gmupload.c) picture fid read from ffxi and put in, budget bytes a frame, on device dev: 1 when every
 * level of the texture holds the picture's bytes, *frames the frames it took; 0 a mismatch, -1 no picture */
EXPORT int xm_test_gm_upload(void *dev, const char *ffxi, int fid, int budget, int *frames) {
    g_dev = dev; g_gu_budget = budget > 0 ? (size_t)budget : 1; *frames = 0;
    int r;
    for (int i = 0; (r = xm_gm_load(ffxi, fid)) == 0 && g_gmj.state == GMJ_RUN && i < 3000; i++) Sleep(2);
    if (r < 0 || g_gmj.state != GMJ_DONE) return -1;
    gm_job_t *j = &g_gmj;
    size_t n = j->off[j->levels - 1] + j->rows[j->levels - 1] * j->pitch[j->levels - 1];
    uint8_t *want = malloc(n); if (!want) return -1;
    memcpy(want, j->data, n);
    int lv = j->levels, rows[16], pitch[16]; size_t off[16];
    for (int l = 0; l < lv && l < 16; l++) { rows[l] = (int)j->rows[l]; pitch[l] = (int)j->pitch[l]; off[l] = j->off[l]; }
    while (xm_gm_load(ffxi, fid) != 1 && *frames < 100000) { gm_upload(); (*frames)++; }
    int ok = g_gm_tex != NULL;
    for (int l = 0; ok && l < lv && l < 16; l++) {
        D3DLOCKED_RECT lr;
        if (FAILED(IDirect3DTexture8_LockRect(g_gm_tex, l, &lr, NULL, D3DLOCK_READONLY))) { ok = 0; break; }
        for (int y = 0; y < rows[l]; y++) if (memcmp((uint8_t *)lr.pBits + y * lr.Pitch, want + off[l] + (size_t)y * pitch[l], pitch[l])) { ok = 0; break; }
        IDirect3DTexture8_UnlockRect(g_gm_tex, l);
    }
    free(want); g_gu_budget = 512 << 10;
    gm_release(); g_dev = NULL;
    return ok;
}
static void gm_release(void) {
    AcquireSRWLockExclusive(&g_gm_lock);
    if (g_gu.t) { IDirect3DTexture8_Release(g_gu.t); g_gu.t = NULL; }
    gm_job_wait();
    ReleaseSRWLockExclusive(&g_gm_lock);
    if (g_gm_tex) { IDirect3DTexture8_Release(g_gm_tex); g_gm_tex = NULL; g_gm_tex_file = 0; }
    g_gm_on = 0;
}
