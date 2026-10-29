/* The Minimap plugin's map built faster (minimap.dll, atom0s; closed source). At each zone-in it builds the zone's map
 * bitmap one pixel at a time with GDI+'s GdipBitmapSetPixel: with the Remapster maps (2048x2048, through Pivot) some
 * 4.2 million calls, about 350 ms on the game's thread (measured by xiperf). Only the plugin's own imports are patched:
 *   GdipCreateBitmapFromScan0: a 32-bit bitmap the plugin lets GDI+ allocate is given memory of ours instead (GDI+
 *     then reads and writes that memory, as for any bitmap made over a caller's buffer); one made over the plugin's
 *     own buffer is noted with it;
 *   GdipBitmapSetPixel: on such a bitmap, the pixel written straight into its memory (32-bit ARGB or RGB: the colour
 *     as it is); anything else, the real call;
 *   GdipDisposeImage: the real call, then our memory freed.
 * Put back at uninstall where the plugin's table still points here; a bitmap made with our memory and still alive
 * then keeps it (never freed under it). Where something patched the entry over ours (it calls ours, which passes on),
 * the originals are kept, and installing again leaves that entry as it is (ours still in its chain), so ours never
 * takes the hook over it for the original and calls itself round. The plugin unloaded and loaded again (its table
 * the loader's again): patched afresh. */
typedef int(WINAPI *GdipCreateBitmapFromScan0_t)(int, int, int, int, BYTE *, void **);
typedef int(WINAPI *GdipBitmapSetPixel_t)(void *, int, int, DWORD);
typedef int(WINAPI *GdipDisposeImage_t)(void *);
static GdipCreateBitmapFromScan0_t g_gp_create; static GdipBitmapSetPixel_t g_gp_setpixel; static GdipDisposeImage_t g_gp_dispose;
static void **g_gp_slot[3];                      /* (the plugin's import entries, while patched) */
static HMODULE g_gp_mod;
static int g_gp_cov[3];                          /* (an entry left covered at uninstall: something over ours calls ours) */
#define GP_ARGB 0x26200A                         /* PixelFormat32bppARGB */
#define GP_RGB 0x22009                           /* PixelFormat32bppRGB */
#define GP_MAXB 32
static struct { void *bm; BYTE *scan0; int stride, w, h, ours; } g_gp_bm[GP_MAXB];
static int g_gp_last = -1;
static unsigned long long g_gp_fast, g_gp_slow; /* (pixels written here; passed on) */

static int gp_find(void *bm) {
    if (g_gp_last >= 0 && g_gp_bm[g_gp_last].bm == bm) return g_gp_last;
    for (int i = 0; i < GP_MAXB; i++) if (g_gp_bm[i].bm == bm) return g_gp_last = i;
    return -1;
}
static int WINAPI gp_create(int w, int h, int stride, int fmt, BYTE *scan0, void **out) {
    BYTE *mem = NULL;
    if (!scan0 && (fmt == GP_ARGB || fmt == GP_RGB) && w > 0 && h > 0 && w <= 16384 && h <= 16384) {
        stride = w * 4; mem = calloc((size_t)h, (size_t)stride); scan0 = mem;
    }
    int r = g_gp_create(w, h, stride, fmt, scan0, out);
    if (r == 0 && out && *out && scan0 && (fmt == GP_ARGB || fmt == GP_RGB)) {
        int i = 0; while (i < GP_MAXB && g_gp_bm[i].bm) i++;
        if (i < GP_MAXB) { g_gp_bm[i].bm = *out; g_gp_bm[i].scan0 = scan0; g_gp_bm[i].stride = stride; g_gp_bm[i].w = w; g_gp_bm[i].h = h; g_gp_bm[i].ours = mem != NULL; return r; }
    }
    if (r != 0 || !out || !*out) free(mem);      /* (made: no room to note it, our memory kept for its life, never freed) */
    return r;
}
static int WINAPI gp_setpixel(void *bm, int x, int y, DWORD c) {
    int i = gp_find(bm);
    if (i >= 0 && x >= 0 && y >= 0 && x < g_gp_bm[i].w && y < g_gp_bm[i].h) {
        *(DWORD *)(g_gp_bm[i].scan0 + (ptrdiff_t)y * g_gp_bm[i].stride + (ptrdiff_t)x * 4) = c;
        g_gp_fast++;
        return 0;                                /* (Ok) */
    }
    g_gp_slow++;
    return g_gp_setpixel(bm, x, y, c);
}
static int WINAPI gp_dispose(void *img) {
    int i = gp_find(img);
    int r = g_gp_dispose(img);
    if (i >= 0) {
        if (g_gp_bm[i].ours) free(g_gp_bm[i].scan0);
        g_gp_bm[i].bm = NULL; if (g_gp_last == i) g_gp_last = -1;
    }
    return r;
}
static void gp_put(void **slot, void *fn) {
    DWORD old;
    if (VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) { *slot = fn; VirtualProtect(slot, sizeof(void *), old, &old); }
}
/* p is in gdiplus.dll itself (an entry as the loader set it, not a hook's) */
static int gp_in_gdiplus(void *p) {
    HMODULE g = GetModuleHandleA("gdiplus.dll"), m = NULL;
    return g && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &m) && m == g;
}
/* the plugin's import table: its gdiplus.dll entries by name; 1 once patched (the plugin loaded), else 0 */
static int gdip_hook(void) {
    if (g_gp_slot[0]) return 1;
    HMODULE m = GetModuleHandleA("minimap.dll");
    if (!m) return 0;
    BYTE *base = (BYTE *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dd.VirtualAddress) return 0;
    void **slot[3] = { NULL, NULL, NULL };
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dd.VirtualAddress); d->Name; d++) {
        if (_stricmp((const char *)(base + d->Name), "gdiplus.dll") || !d->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk), *addrs = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const char *nm = (const char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name;
            if (!strcmp(nm, "GdipCreateBitmapFromScan0")) slot[0] = (void **)&addrs->u1.Function;
            else if (!strcmp(nm, "GdipBitmapSetPixel")) slot[1] = (void **)&addrs->u1.Function;
            else if (!strcmp(nm, "GdipDisposeImage")) slot[2] = (void **)&addrs->u1.Function;
        }
    }
    if (!slot[0] || !slot[1] || !slot[2]) return 0;   /* (not the plugin as known: left as it is) */
    void *ours[3] = { (void *)gp_create, (void *)gp_setpixel, (void *)gp_dispose };
    void **orig[3] = { (void **)&g_gp_create, (void **)&g_gp_setpixel, (void **)&g_gp_dispose };
    if (m != g_gp_mod) for (int i = 0; i < 3; i++) g_gp_cov[i] = 0;   /* (another load of the plugin: nothing of ours in it) */
    for (int i = 0; i < 3; i++) {
        void *cur = *slot[i];
        if (cur == ours[i] && *orig[i]) {}       /* (still ours: its original kept) */
        else if (g_gp_cov[i] && *orig[i] && !gp_in_gdiplus(cur)) {}   /* (the hook over ours still: it calls ours) */
        else { *orig[i] = cur; gp_put(slot[i], ours[i]); }
        g_gp_cov[i] = 0;
    }
    for (int i = 0; i < 3; i++) g_gp_slot[i] = slot[i];
    g_gp_mod = m;
    return 1;
}
/* the patch forgotten (the plugin gone, or loaded again: its entries not ours to touch) */
static void gdip_forget(void) {
    for (int i = 0; i < 3; i++) { g_gp_slot[i] = NULL; g_gp_cov[i] = 0; }
    for (int i = 0; i < GP_MAXB; i++) g_gp_bm[i].bm = NULL;   /* (our memory under live bitmaps kept, never freed) */
    g_gp_last = -1;
}
static void gdip_unhook(void) {
    if (!g_gp_slot[0]) return;
    if (GetModuleHandleA("minimap.dll") == g_gp_mod) {   /* (the plugin still loaded: its entries back where still ours) */
        void *ours[3] = { (void *)gp_create, (void *)gp_setpixel, (void *)gp_dispose };
        void *orig[3] = { (void *)g_gp_create, (void *)g_gp_setpixel, (void *)g_gp_dispose };
        int cov[3];
        for (int i = 0; i < 3; i++) { cov[i] = *g_gp_slot[i] != ours[i]; if (!cov[i]) gp_put(g_gp_slot[i], orig[i]); }
        gdip_forget();
        for (int i = 0; i < 3; i++) g_gp_cov[i] = cov[i];
        return;
    }
    gdip_forget();
}
/* now and then while installed: patched once the plugin is loaded, and again when it was unloaded and loaded again
 * (another module, or the same place with the loader's entries back) */
static void gdip_check(void) {
    if (g_gp_slot[0]) {
        HMODULE m = GetModuleHandleA("minimap.dll");
        if (m == g_gp_mod && !gp_in_gdiplus(*g_gp_slot[0])) return;   /* (as patched) */
        gdip_forget();
    }
    gdip_hook();
}
/* (for /xm status and the tests) out[0]: patched, [1] pixels written here, [2] passed on */
EXPORT void mmn_gdip_stats(double *out) { out[0] = g_gp_slot[0] != NULL; out[1] = (double)g_gp_fast; out[2] = (double)g_gp_slow; }
