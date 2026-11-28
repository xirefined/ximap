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
 * The addon asks (mmn_gm_player) each frame, loads the picture when it changes (mmn_gm_load), and the empty map's frame
 * (empty_frame) draws it in place of its grid (mmn_gm): everything else on it is as on the plugin's map.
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
    /* (the player's actor: as the map screen's follow code gets it, see mmn_map_follow) */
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
    for (int i = 0; i < g_gm_n; i++) {
        const uint8_t *e = g_gm_table + i * 14;
        if (gm_s16(e, 0) == zone && (int8_t)e[2] == map) return i;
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
EXPORT int mmn_gm_player(double *out, int n) {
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
EXPORT void mmn_gm_overlays(const char *list) {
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
/* the picture of file fid (ffxi: the game's folder) made a texture (all its levels, each the one above averaged), kept until another's asked */
EXPORT int mmn_gm_load(const char *ffxi, int fid) {
    if (ffxi) snprintf(g_dat_from, sizeof g_dat_from, "%s", ffxi);
    if (fid == g_gm_tex_file && g_gm_tex) return 1;
    if (!g_dev) return 0;
    char p[MAX_PATH];
    if (!gm_path(fid, p, sizeof p)) return 0;
    FILE *f = fopen(p, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = len > 0 && len < (64 << 20) ? malloc(len) : NULL;
    int ok = d && fread(d, 1, len, f) == (size_t)len;
    fclose(f);
    int w = 0, h = 0;
    uint32_t *px = ok ? gm_decode(d, len, &w, &h) : NULL;
    free(d);
    if (!px) return 0;
    IDirect3DTexture8 *t = NULL;
    if (FAILED(IDirect3DDevice8_CreateTexture(g_dev, w, h, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t))) { free(px); return 0; }
    DWORD lv = IDirect3DTexture8_GetLevelCount(t);
    for (DWORD l = 0, W = w, H = h; l < lv; l++, W = W > 1 ? W / 2 : 1, H = H > 1 ? H / 2 : 1) {
        if (l > 0) {
            for (DWORD y = 0; y < H; y++) for (DWORD x = 0; x < W; x++) {
                const uint32_t *s = px + (2 * y) * (2 * W);
                uint32_t a = s[2 * x], b = s[2 * x + 1], c = s[2 * W + 2 * x], e = s[2 * W + 2 * x + 1], o = 0;
                for (int k = 0; k < 32; k += 8) o |= ((((a >> k) & 255) + ((b >> k) & 255) + ((c >> k) & 255) + ((e >> k) & 255) + 2) / 4) << k;
                px[y * W + x] = o;
            }
        }
        D3DLOCKED_RECT lr;
        if (FAILED(IDirect3DTexture8_LockRect(t, l, &lr, NULL, 0))) continue;
        for (DWORD y = 0; y < H; y++) memcpy((uint8_t *)lr.pBits + y * lr.Pitch, px + y * W, W * 4);
        IDirect3DTexture8_UnlockRect(t, l);
    }
    free(px);
    if (g_gm_tex) IDirect3DTexture8_Release(g_gm_tex);
    g_gm_tex = t; g_gm_tex_file = fid;
    if (g_efr.n) { states_release(&g_efr.r[0].st); g_efr.n = 0; }   /* (the frame's states again: its texture changed) */
    return 1;
}
/* drawn in place of the empty map's grid: on, the player's place on it (u, v: 0..1 of the picture), its texels a yalm
 * over the picture's width (k = 0.2 scale / 512) */
EXPORT void mmn_gm(int on, float u, float v, float k) {
    if ((on && g_gm_tex) != g_gm_on && g_efr.n) { states_release(&g_efr.r[0].st); g_efr.n = 0; }
    g_gm_on = on && g_gm_tex; g_gm_uv[0] = u; g_gm_uv[1] = v; g_gm_k = k;
}
static void gm_release(void) {
    if (g_gm_tex) { IDirect3DTexture8_Release(g_gm_tex); g_gm_tex = NULL; g_gm_tex_file = 0; }
    g_gm_on = 0;
}
