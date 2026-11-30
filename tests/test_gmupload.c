/* The game's map's picture put into its texture over several frames (dll/gamemap.h's gm_upload: a budget of bytes a
 * frame), on a real Direct3D 8 device: every level's bytes as the picture's, a small budget taking many frames and the
 * default few. Run: test_gmupload.exe <ximap.dll> <the game's folder (where ROM is)>; exits 1 on a mismatch. */
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc < 3) { printf("test_gmupload.exe <ximap.dll> <game folder>\n"); return 2; }
    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) { printf("no %s\n", argv[1]); return 2; }
    int (*up)(void *, const char *, int, int, int *) = (void *)GetProcAddress(m, "xm_test_gm_upload");
    if (!up) { printf("the DLL has no xm_test_gm_upload\n"); return 2; }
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
    /* (pictures the game has: Southern San d'Oria's (5477 + its word: the map table's), West Ronfaure's; each file as
     * ximap asks for it) */
    static const int FID[] = { 5477, 5313 };
    static const struct { int budget; const char *what; } B[] = { { 4096, "4 KB a frame" }, { 512 << 10, "the default, 512 KB a frame" } };
    int fails = 0, tried = 0;
    for (int f = 0; f < 2; f++) for (int b = 0; b < 2; b++) {
        int frames = 0, r = up(dev, argv[2], FID[f], B[b].budget, &frames);
        if (r < 0) { printf("file %d: no picture\n", FID[f]); continue; }
        tried++;
        printf("file %d, %s: %s in %d frames\n", FID[f], B[b].what, r ? "the same bytes" : "DIFFERENT", frames);
        if (!r || (b == 0 && frames < 2)) fails++;   /* (a small budget must spread it out) */
    }
    if (!tried) { printf("no picture read: is %s the game's folder?\n", argv[2]); fails++; }
    printf(fails ? "FAILED\n" : "all passed\n");
    return fails ? 1 : 0;
}
