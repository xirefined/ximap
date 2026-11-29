/* The game's own window pieces, read from its DAT files (read-only; nothing copied or written beside them): the eight
 * window types' background, lines, corners and sides (ROM\0\14 to ROM\0\21, type 1 to 8), and from the menu sheets
 * (ROM\119\51, or another language's copy) the title letters (menu2fon), the round buttons (buttonto), the menu
 * font (font), the menu cursor (anc: its arrow, six frames), the compass's tracking arrow (btwait: six frames) and
 * its letters (news: N E / W S) and dial (compass), the days' orbs (colorbal), and the map screen's markers (markred,
 * markgree, markblue: its monsters', NPCs' and players' orbs; marker: its orbs, the player's red one among them; and its
 * points' icons: maphp (home points), mapsg (survival guides), mapat, sndgls). Each is found by its name in the DAT's chunks, so a game update that moves them still works. The DXT
 * blocks are kept as they are in the file: the same bytes the game uploads (and xihdui's pack knows them by).
 *
 * A DAT is a list of chunks: 16 bytes (a 4-byte name, then a dword: the type in its low 7 bits, the size in 16-byte
 * units above them), then the chunk. A texture chunk (type 0x20): a flag (0xA1: DXT), an 8-byte category, an 8-byte
 * name, a BITMAPINFOHEADER, the fourcc (reversed), its size and pitch, then the blocks. */

enum { DP_BG, DP_LINE, DP_CORNER, DP_SIDE, DP_TITLE, DP_ROUND, DP_FONT, DP_CURSOR, DP_ARROW, DP_NEWS, DP_DIAL, DP_DAYS, DP_MRED, DP_MGREEN, DP_MBLUE, DP_MARKER,
       DP_PHP, DP_PSG, DP_PAT, DP_PSAND,
       DP_EL0, DP_N = DP_EL0 + 8 };
static const char *const DP_NAME[DP_N] = { "newtex", "hfr1", "corner", "vfr1", "menu2fon", "buttonto", "font", "anc", "btwait", "news", "compass", "colorbal", "markred", "markgree", "markblue", "marker",
                                             "maphp", "mapsg", "mapat", "sndgls",
                                             "elfire", "elice", "elwind", "elearth", "elthunde", "elwater", "elholy", "eldark" };
static const struct { int w, h, dxt; } DP_SIZE[DP_N] = { { 128, 128, 1 }, { 32, 32, 1 }, { 32, 32, 1 }, { 32, 32, 1 },
                                                          { 256, 256, 3 }, { 64, 64, 1 }, { 256, 256, 3 }, { 64, 64, 3 }, { 64, 64, 3 }, { 32, 32, 3 }, { 32, 32, 3 }, { 64, 64, 1 }, { 8, 8, 3 }, { 8, 8, 3 }, { 8, 8, 3 }, { 64, 64, 1 },
                                                          { 32, 32, 3 }, { 32, 32, 3 }, { 32, 32, 3 }, { 32, 32, 3 },
                                                          { 16, 16, 3 }, { 16, 16, 3 }, { 16, 16, 3 }, { 16, 16, 3 }, { 16, 16, 3 }, { 16, 16, 3 }, { 16, 16, 3 }, { 16, 16, 3 } };
#define DAT_TYPES 8
typedef struct { uint8_t *blocks; uint64_t hash; } datpiece_t;
static datpiece_t g_win_dat[DAT_TYPES][4];      /* each window type's background, line, corner, side */
#define DAT_SHEETS 16                           /* (the first 12 the window's; the last 4 the map points' icons) */
static datpiece_t g_sheet_dat[DAT_SHEETS];
static datpiece_t g_el_dat[8];                /* the weather's icons (the elements': fire, ice, wind, earth, thunder, water, light, dark) */      /* title letters, round buttons, menu font, menu cursor, tracking arrow, compass letters, compass dial, days' orbs, the map's markers */
static unsigned g_dat_mask; static int g_dat_sheets, g_dat_read;   /* what was read; read at all */

static uint64_t dat_fnv(const uint8_t *p, DWORD n) { uint64_t h = 1469598103934665603ULL; for (DWORD i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h; }

static uint8_t *read_file(const char *path, DWORD *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = len > 0 && len < (64 << 20) ? malloc(len) : NULL;
    if (d && fread(d, 1, len, f) != (size_t)len) { free(d); d = NULL; }
    fclose(f);
    *n = d ? (DWORD)len : 0;
    return d;
}
/* the pieces named in want[] (DP_ indexes, -1 for none) found in a DAT, into out[] (by want's order); how many */
static int dat_find(const char *path, const int *want, int nwant, datpiece_t *out) {
    DWORD n; uint8_t *d = read_file(path, &n);
    if (!d) return 0;
    int found = 0;
    for (DWORD o = 0; o + 16 <= n;) {
        uint32_t v; memcpy(&v, d + o + 4, 4);
        DWORD size = (v >> 7) * 16;
        if (size < 16 || o + size > n) break;
        const uint8_t *p = d + o + 16;
        if ((v & 0x7f) == 0x20 && size >= 16 + 17 + 40 + 12 && p[0] == 0xA1) {
            char nm[9]; memcpy(nm, p + 9, 8); nm[8] = 0;
            for (int k = 7; k >= 0 && nm[k] == ' '; k--) nm[k] = 0;
            int32_t w, h; memcpy(&w, p + 21, 4); memcpy(&h, p + 25, 4);
            const uint8_t *q = p + 17 + 40;
            uint32_t bytes; memcpy(&bytes, q + 4, 4);
            for (int i = 0; i < nwant; i++) {
                int dp = want[i];
                if (dp < 0 || out[i].blocks || strcmp(nm, DP_NAME[dp]) || w != DP_SIZE[dp].w || abs(h) != DP_SIZE[dp].h) continue;
                if (q[0] != '0' + DP_SIZE[dp].dxt || memcmp(q + 1, "TXD", 3)) continue;   /* ("DXTn" reversed) */
                DWORD need = (DWORD)(w / 4) * (abs(h) / 4) * (DP_SIZE[dp].dxt == 1 ? 8 : 16);
                if (bytes != need || q + 12 + need > d + o + size) continue;
                out[i].blocks = malloc(need);
                if (!out[i].blocks) continue;
                memcpy(out[i].blocks, q + 12, need);
                out[i].hash = dat_fnv(out[i].blocks, need);
                found++;
            }
        }
        o += size;
    }
    free(d);
    return found;
}
static void dat_free(void) {
    for (int t = 0; t < DAT_TYPES; t++) for (int i = 0; i < 4; i++) { free(g_win_dat[t][i].blocks); g_win_dat[t][i].blocks = NULL; }
    for (int i = 0; i < DAT_SHEETS; i++) { free(g_sheet_dat[i].blocks); g_sheet_dat[i].blocks = NULL; }
    for (int i = 0; i < 8; i++) { free(g_el_dat[i].blocks); g_el_dat[i].blocks = NULL; }
    g_dat_mask = 0; g_dat_sheets = 0; g_dat_read = 0;
}
static void textures_release(void);
/* the game's folder (where ROM is): reads every piece; a mask of what was found (bits 0-31: type t's piece i at
 * t * 4 + i), and the sheets in *sheets (bits 0-11) */
static char g_dat_from[MAX_PATH];             /* (the folder they were read from) */
EXPORT unsigned xm_dat_load(const char *ffxi, int *sheets) {
    /* (the same folder again, the addon reloaded: what was read, and the textures made from it, kept: the DLL stays
     * loaded, and a texture made again is a new one to xihdui, which knows its textures by where they are) */
    if (g_dat_read && ffxi && !strcmp(ffxi, g_dat_from)) { if (sheets) *sheets = g_dat_sheets; return g_dat_mask; }
    textures_release(); dat_free();
    snprintf(g_dat_from, sizeof g_dat_from, "%s", ffxi ? ffxi : "");
    unsigned mask = 0;
    char path[MAX_PATH];
    static const int WIN[4] = { DP_BG, DP_LINE, DP_CORNER, DP_SIDE };
    for (int t = 0; t < DAT_TYPES; t++) {
        snprintf(path, sizeof path, "%s\\ROM\\0\\%d.DAT", ffxi, 14 + t);
        dat_find(path, WIN, 4, g_win_dat[t]);
        for (int i = 0; i < 4; i++) if (g_win_dat[t][i].blocks) mask |= 1u << (t * 4 + i);
    }
    /* the menu sheets: the Western set, then the other languages' copies of it */
    static const char *const SETS[] = { "119\\51", "176\\75", "178\\14", "91\\15" };
    static const int SH[DAT_SHEETS] = { DP_TITLE, DP_ROUND, DP_FONT, DP_CURSOR, DP_ARROW, DP_NEWS, DP_DIAL, DP_DAYS, DP_MRED, DP_MGREEN, DP_MBLUE, DP_MARKER, DP_PHP, DP_PSG, DP_PAT, DP_PSAND };
    for (int s = 0; s < 4; s++) {
        int want[DAT_SHEETS], need = 0;
        for (int i = 0; i < DAT_SHEETS; i++) { want[i] = g_sheet_dat[i].blocks ? -1 : SH[i]; need += want[i] >= 0; }
        if (!need) break;
        snprintf(path, sizeof path, "%s\\ROM\\%s.DAT", ffxi, SETS[s]);
        dat_find(path, want, DAT_SHEETS, g_sheet_dat);
    }
    for (int s = 0; s < 4; s++) {                /* (the weather's icons, from the same sets) */
        int want[8], need = 0;
        for (int i = 0; i < 8; i++) { want[i] = g_el_dat[i].blocks ? -1 : DP_EL0 + i; need += want[i] >= 0; }
        if (!need) break;
        snprintf(path, sizeof path, "%s\\ROM\\%s.DAT", ffxi, SETS[s]);
        dat_find(path, want, 8, g_el_dat);
    }
    int sm = 0;
    for (int i = 0; i < DAT_SHEETS; i++) if (g_sheet_dat[i].blocks) sm |= 1 << i;
    if (sheets) *sheets = sm;
    g_dat_mask = mask; g_dat_sheets = sm; g_dat_read = 1;   /* (the textures are made at the next frame) */
    return mask;
}
/* (for the tests) a piece's hash: type 0-7 and piece 0-3, or type -1 and sheet 0-7; 0 when not read */
EXPORT uint64_t xm_dat_hash(int type, int piece) {
    const datpiece_t *p = type < 0 ? (piece >= 0 && piece < DAT_SHEETS ? &g_sheet_dat[piece] : NULL)
                                   : (type < DAT_TYPES && piece >= 0 && piece < 4 ? &g_win_dat[type][piece] : NULL);
    return p && p->blocks ? p->hash : 0;
}
