/* The game's map's picture put into its texture over several frames (dll/gamemap.h's gm_upload: a budget of bytes a
 * frame), on a real Direct3D 8 device, through the DLL's own exports: xm_gm_load as the addon asks, and the drawing
 * thread's side (xm_test_gm_frame) as each Present does it.
 *  - The game's pictures (with its folder): every level's bytes as the picture's, a small budget taking many frames.
 *  - Pictures made here (fake_dat.h; no game file needed): a 2048-texel one from an overlay (Remapster's size: 12
 *    levels, 5.6 MB); asked from another thread while this one draws (Windower's), switched mid-upload and back, both
 *    kept; let go of mid-upload; a missing file, one not a picture, and the missing one asked again once it is there.
 * Run: test_gmupload.exe <ximap.dll> [the game's folder (where ROM is)]; exits 1 on a failure. */
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#include "fake_dat.h"

static int (*load)(const char *, int);
static void (*overlays)(const char *);
static void (*setup)(void *, const char *, int);
static int (*frame)(void);
static int (*check)(int, int *);
static void (*release_all)(void);
static int fails;
static void ok(int c, const char *what) { printf("%s %s\n", c ? "ok  " : "FAIL", what); if (!c) fails++; }

/* picture fid asked for each frame until it is in: the frames it took, or its answer (below 0) */
static int put_in(int fid) {
    for (int i = 0; i < 200000; i++) {
        int r = load(NULL, fid);
        if (r == 1) return i;
        if (r < 0) return r;
        frame();
        if (i % 64 == 63) Sleep(1);          /* (our thread reading the picture meanwhile) */
    }
    return -100;
}

/* the addon's side on a thread of its own (Windower's): asks for want every millisecond, keeps the last answer */
static volatile LONG want, answer, stop;
static DWORD WINAPI asker(void *arg) {
    (void)arg;
    while (!stop) { int w = want; int r = load(NULL, w); if (w == want) InterlockedExchange(&answer, r * 100000 + w); Sleep(1); }
    return 0;
}
static int frames_until(int fid, int limit) {   /* (frames drawn here until the asker has fid in) */
    for (int i = 0; i < limit; i++) { if (answer == 100000 + fid) return i; frame(); Sleep(1); }
    return -1;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("test_gmupload.exe <ximap.dll> [game folder]\n"); return 2; }
    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) { printf("no %s\n", argv[1]); return 2; }
    load = (void *)GetProcAddress(m, "xm_gm_load"); overlays = (void *)GetProcAddress(m, "xm_gm_overlays");
    setup = (void *)GetProcAddress(m, "xm_test_gm_setup"); frame = (void *)GetProcAddress(m, "xm_test_gm_frame");
    check = (void *)GetProcAddress(m, "xm_test_gm_check"); release_all = (void *)GetProcAddress(m, "xm_test_gm_release");
    if (!load || !overlays || !setup || !frame || !check || !release_all) { printf("the DLL has no xm_test_gm_* exports\n"); return 2; }
    WNDCLASSA wc = { 0 }; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "xm_gmupload";
    RegisterClassA(&wc);
    HWND w = CreateWindowA("xm_gmupload", "xm_gmupload", WS_OVERLAPPEDWINDOW, 0, 0, 320, 200, NULL, NULL, wc.hInstance, NULL);
    IDirect3D8 *d3d = Direct3DCreate8(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp = { 0 };
    pp.BackBufferWidth = 320; pp.BackBufferHeight = 200; pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.Windowed = TRUE; pp.hDeviceWindow = w;
    IDirect3DDevice8 *dev = NULL;
    if (!d3d || FAILED(IDirect3D8_CreateDevice(d3d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev))) {
        printf("no Direct3D 8 device\n"); return 2;
    }
    int width = 0;
    char what[200];

    /* --- the game's pictures: Southern San d'Oria's (5477 + its word: the map table's), West Ronfaure's */
    if (argc > 2) {
        static const int FID[] = { 5477, 5313 };
        static const struct { int budget; const char *what; } B[] = { { 4096, "4 KB a frame" }, { 512 << 10, "the default, 512 KB a frame" } };
        int tried = 0;
        for (int f = 0; f < 2; f++) for (int b = 0; b < 2; b++) {
            release_all(); setup(dev, argv[2], B[b].budget); overlays("");
            int n = put_in(FID[f]);
            if (n < 0) { printf("     file %d: no picture (%d)\n", FID[f], n); continue; }
            tried++;
            snprintf(what, sizeof what, "file %d, %s: the same bytes in %d frames", FID[f], B[b].what, n);
            ok(check(FID[f], NULL) == 1 && (b == 1 || n >= 2), what);   /* (a small budget must spread it out) */
        }
        ok(tried > 0, "the game's pictures read (is the second argument the game's folder?)");
    }

    /* --- pictures made here: a game folder of our own (files 100, 101, 102 (missing), 103 (not a picture)), and an
     * overlay over it with a 2048-texel file 100 */
    char tmp[MAX_PATH], game[MAX_PATH], over[MAX_PATH], p[MAX_PATH];
    GetTempPathA(sizeof tmp, tmp); strncat(tmp, "xm_test_gmupload", sizeof tmp - strlen(tmp) - 1);
    CreateDirectoryA(tmp, NULL);
    snprintf(game, sizeof game, "%s\\game", tmp); snprintf(over, sizeof over, "%s\\over", tmp);
    static const int FIDS[] = { 100, 101, 102, 103 }, A[] = { 1, 1, 1, 1 }, Bn[] = { 0, 1, 2, 3 };
    int made = fake_folder(game, FIDS, A, Bn, 4) && fake_folder(over, FIDS, A, Bn, 1);
    size_t n512, n2048; uint8_t *b100 = fake_blocks(512, 512, 3, 1, &n512), *b101 = fake_blocks(512, 512, 3, 2, &n512);
    uint8_t *big = fake_blocks(2048, 2048, 3, 3, &n2048);
    snprintf(p, sizeof p, "%s\\ROM\\1\\0.DAT", game); made &= fake_dat(p, "m_100", 512, 512, 3, b100, n512, 0);
    snprintf(p, sizeof p, "%s\\ROM\\1\\1.DAT", game); made &= fake_dat(p, "m_101", 512, 512, 3, b101, n512, 0);
    snprintf(p, sizeof p, "%s\\ROM\\1\\3.DAT", game);
    FILE *g = fopen(p, "wb"); if (g) { fputs("not a picture at all, nor chunks", g); fclose(g); } else made = 0;
    snprintf(p, sizeof p, "%s\\ROM\\1\\0.DAT", over); made &= fake_dat(p, "m_100", 2048, 2048, 3, big, n2048, 0);
    ok(made, "pictures made in a folder of our own");

    release_all(); setup(dev, game, 0); overlays("");
    int f1 = put_in(100);
    ok(f1 >= 0 && check(100, &width) == 1 && width == 512, "file 100 from the game's folder: 512 texels, the same bytes");
    overlays(over);
    ok(load(NULL, 100) != 1, "... an overlay added: the picture read again, not the one kept");
    int f2 = put_in(100);
    snprintf(what, sizeof what, "... from the overlay: 2048 texels, every level the same bytes, over %d frames at 512 KB a frame", f2);
    ok(f2 >= 10 && check(100, &width) == 1 && width == 2048, what);

    /* (Windower's: the addon asks on its thread while this one draws; switched to 101 mid-upload, then back) */
    release_all(); setup(dev, game, 64 << 10); overlays(over);
    want = 100; answer = 0; stop = 0;
    HANDLE th = CreateThread(NULL, 0, asker, NULL, 0, NULL);
    for (int i = 0; i < 40; i++) { frame(); Sleep(1); }   /* (100 made and partly put in: 5.6 MB at 64 KB a frame) */
    int mid = check(100, NULL) == -1;
    want = 101;
    int s1 = frames_until(101, 20000);
    want = 100;
    int s2 = frames_until(100, 20000);
    want = 101; Sleep(30);
    int kept = answer == 100000 + 101;            /* (no frame drawn: the one before it kept) */
    stop = 1; WaitForSingleObject(th, INFINITE); CloseHandle(th);
    ok(mid && s1 >= 0 && s2 >= 0 && check(101, NULL) == 1 && check(100, &width) == 1 && width == 2048,
       "asked from another thread: 100, switched to 101 mid-upload, then back: each put in, the same bytes");
    ok(kept, "... 101 again: ready at once (the two last pictures kept)");

    /* (let go of mid-upload, as an uninstall does; then asked again) */
    release_all(); setup(dev, game, 4096); overlays(over);
    for (int i = 0; i < 2000 && load(NULL, 100) == 0; i++) { frame(); if (i > 30 && i % 8 == 0) break; Sleep(1); }
    release_all();
    ok(check(100, NULL) == -1, "let go of mid-upload: nothing kept");
    setup(dev, game, 0); overlays(over);
    ok(put_in(100) >= 0 && check(100, NULL) == 1, "... asked again: put in");

    /* (failures: a file the tables name but not there is "not now" (-2), asked again later; one not a picture none (-1)) */
    ok(put_in(102) == -2, "a file not there (or locked): not now (-2)");
    ok(put_in(103) == -1, "a file not a picture: none (-1)");
    ok(put_in(999) == -1, "a file the tables do not name: none (-1)");
    snprintf(p, sizeof p, "%s\\ROM\\1\\2.DAT", game); fake_dat(p, "m_102", 512, 512, 3, b100, n512, 0);
    ok(put_in(102) >= 0 && check(102, NULL) == 1, "... the missing file there now: asked again, put in");

    release_all(); setup(NULL, "", 0);
    free(b100); free(b101); free(big);
    for (int i = 0; i < 4; i++) { snprintf(p, sizeof p, "%s\\ROM\\1\\%d.DAT", game, i); DeleteFileA(p); }
    snprintf(p, sizeof p, "%s\\ROM\\1\\0.DAT", over); DeleteFileA(p);
    const char *ROOTS[2] = { game, over };
    for (int i = 0; i < 2; i++) {
        snprintf(p, sizeof p, "%s\\ROM\\1", ROOTS[i]); RemoveDirectoryA(p);
        snprintf(p, sizeof p, "%s\\ROM", ROOTS[i]); RemoveDirectoryA(p);
        snprintf(p, sizeof p, "%s\\VTABLE.DAT", ROOTS[i]); DeleteFileA(p);
        snprintf(p, sizeof p, "%s\\FTABLE.DAT", ROOTS[i]); DeleteFileA(p);
        RemoveDirectoryA(ROOTS[i]);
    }
    RemoveDirectoryA(tmp);
    printf(fails ? "FAILED\n" : "all passed\n");
    return fails ? 1 : 0;
}
