/* The Minimap plugin's map bitmap built through gdiphook.h against real GDI+: a 2048x2048 bitmap made as the plugin
 * makes it (GDI+'s own memory, then a pixel at a time) and one made through our create and set-pixel, read back
 * through GDI+ (LockBits) the same, pixel for pixel; and the time each took. Exits 1 on a difference. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#define EXPORT
#include "../dll/gdiphook.h"

typedef struct { UINT32 ver; void *cb; BOOL nothread, nocodecs; } gp_in_t;
typedef struct { UINT w, h; INT stride; INT fmt; void *scan0; UINT_PTR res; } gp_data_t;
typedef struct { INT x, y, w, h; } gp_rect_t;
typedef int(WINAPI *Startup_t)(ULONG_PTR *, const gp_in_t *, void *);
typedef int(WINAPI *Lock_t)(void *, const gp_rect_t *, UINT, INT, gp_data_t *);
typedef int(WINAPI *Unlock_t)(void *, gp_data_t *);

static DWORD colour(int x, int y) { return (DWORD)((x * 7 + y * 13) & 255) << 24 | (DWORD)(x & 255) << 16 | (DWORD)(y & 255) << 8 | (DWORD)((x ^ y) & 255); }
static double now(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (double)t.QuadPart / f.QuadPart; }

int main(void) {
    HMODULE g = LoadLibraryA("gdiplus.dll");
    if (!g) { printf("no gdiplus.dll\n"); return 1; }
    Startup_t startup = (Startup_t)GetProcAddress(g, "GdiplusStartup");
    Lock_t lock = (Lock_t)GetProcAddress(g, "GdipBitmapLockBits");
    Unlock_t unlock = (Unlock_t)GetProcAddress(g, "GdipBitmapUnlockBits");
    g_gp_create = (GdipCreateBitmapFromScan0_t)GetProcAddress(g, "GdipCreateBitmapFromScan0");
    g_gp_setpixel = (GdipBitmapSetPixel_t)GetProcAddress(g, "GdipBitmapSetPixel");
    g_gp_dispose = (GdipDisposeImage_t)GetProcAddress(g, "GdipDisposeImage");
    ULONG_PTR tok; gp_in_t in = { 1, NULL, FALSE, FALSE };
    if (startup(&tok, &in, NULL)) { printf("GdiplusStartup failed\n"); return 1; }
    const int W = 2048, H = 2048;
    int fails = 0;
    for (int fmt = 0; fmt < 2; fmt++) {
        int pf = fmt ? GP_RGB : GP_ARGB;
        void *a = NULL, *b = NULL;
        double t0 = now();
        if (g_gp_create(W, H, 0, pf, NULL, &a)) { printf("create (real) failed\n"); return 1; }
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) g_gp_setpixel(a, x, y, colour(x, y));
        double t1 = now();
        if (gp_create(W, H, 0, pf, NULL, &b)) { printf("create (ours) failed\n"); return 1; }
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) gp_setpixel(b, x, y, colour(x, y));
        double t2 = now();
        gp_rect_t r = { 0, 0, W, H }; gp_data_t da, db;
        if (lock(a, &r, 1, GP_ARGB, &da) || lock(b, &r, 1, GP_ARGB, &db)) { printf("LockBits failed\n"); return 1; }
        long diff = 0;
        for (int y = 0; y < H; y++) {
            const DWORD *pa = (const DWORD *)((BYTE *)da.scan0 + (ptrdiff_t)y * da.stride), *pb = (const DWORD *)((BYTE *)db.scan0 + (ptrdiff_t)y * db.stride);
            for (int x = 0; x < W; x++) if (pa[x] != pb[x]) { if (!diff) printf("  first difference at %d,%d: %08lx vs %08lx\n", x, y, (unsigned long)pa[x], (unsigned long)pb[x]); diff++; }
        }
        unlock(a, &da); unlock(b, &db);
        g_gp_dispose(a); gp_dispose(b);
        printf("%s %s: GDI+ a pixel at a time %.0f ms, ours %.1f ms; %ld pixels differ\n", diff ? "FAIL" : "ok  ", fmt ? "32bppRGB" : "32bppARGB", (t1 - t0) * 1000, (t2 - t1) * 1000, diff);
        if (diff) fails++;
    }
    /* a bitmap over a buffer of the caller's: noted, written into it */
    BYTE *buf = calloc(64 * 64, 4); void *c = NULL;
    gp_create(64, 64, 256, GP_ARGB, buf, &c); gp_setpixel(c, 5, 7, 0x80112233);
    int okbuf = *(DWORD *)(buf + 7 * 256 + 5 * 4) == 0x80112233;
    gp_dispose(c); free(buf);
    printf("%s a bitmap over the caller's buffer: the pixel in that buffer\n", okbuf ? "ok  " : "FAIL"); if (!okbuf) fails++;
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
