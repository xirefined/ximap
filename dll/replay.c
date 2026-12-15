/* replay: a captured game frame (xihdui's "/xh capture": every device call of one frame, and the textures it bound,
 * saved beside it in tex\) made again on a 4K back buffer through ximap, and saved as a BMP: the game's
 * screen as ximap would draw it, without the game. Optionally xihdui is installed first, as in game.
 *   replay.exe capture.txt out.bmp <ximap.dll|-> [options]
 * orbs=<monsters' RGB>,<NPCs'>,<players'> (hex): the dots as the game's map orbs; gamearrow: my arrow as its map screen's
 * point=<du>,<dv>,<icon>: a map point (icon 0-3) that far from the map point under the player (up to 8)
 * screen=<width>x<height>: the screen's size (3840x2160 else): the one the capture was made on
 * zoning=<cx>,<cy>: as just after a zone change (the compass last seen there, the zoning's hide on)
 * xihdui:      xihdui=<dll>,<sheet>,<glyphs>,<textures> (installed first, as loaded in order), xihduiafter (after: xihdui
 *            reloaded), restack (ximap back above it), reload (ximap unloaded and loaded again),
 *            churn=<n> (n times: a hook put over ximap's DrawPrimitiveUP, ximap unloaded, that hook
 *            gone, loaded again), churnstay=<n> (the same, the hook over it staying: one more each time),
 *            churnproto=<n> (staying, and speaking the shared protocol: ours leaves the chains under them)
 * the files: dat=<the game's folder>, type=<1..8> with nofind (that window type, not the capture's)
 * the look:  pad=, title=<word|->, alpha=<0..1>, x= y= size= height= (canvas texels), pads=<l>,<t>,<r>,<b>,<under> (-1: pad's), radius=, border=<AARRGGBB>, bw=,
 *            at=<n> (the capture's frames played on to its n-th: one of a many-frame capture, as it went),
 *            vignette=<0..1>, frame=<0..1> (the window's opacity), text=<0.4..2>, nobuttons,
 *            nolabel, camera (the map turned to the camera), turn=<degrees> (the plugin's map turned)
 * the state: forcemap (the plugin's draws opaque), squaremask, hover=<0|1>, press=<0|1>, cursor=<0|1>,
 *            label=<text>,<orb> (_ for spaces), name=<text>, track=<du>,<dv>, target=<du>,<dv>[,<size>], replace, compass=<x>,<y>,
 * timing:    bench=<n> (the frame played n times), prof (ximap's own time a frame, from the third),
 *            texclock=<ms> (its clock for the textures it knows the replay's, that much a pass), texwrong=<n> (at pass n each
 *            taken for nothing, as if its address held another by now), texagain=<n> (at pass n, the window type changed): "READS n most m passes p", the textures read
 *            from the third pass on, the most in one
 * xihdui:      xihduistate=<n>,<steps a tick>[,<hdart>] (xihdui's shared state, live and timing the Window Effect;
 *              with hdart, the block as xihdui's with that field: 1 its HD art on, 0 off)
 *            marks=<dots' size>,<outline>,<arrow's size>, moon=<0..100>,<waxing>, bigview=<x>,<y>,<size>,<zoom ratio>,<opacity> (bigturn: with the camera), effect=<step>,<opening> (the Window Effect held at a step), zone=<text> (the zone's name above the map), zonepad=, zonewrap,
 *            letters=<0 none|1 all|2 north>,<size> (the compass's letters on the map's edge)
 *            empty=<x>,<y>,<facing>[,turn] (the plugin's map not drawn, as where you have not found it: ximap's empty
 *            map, me at x, y yalms facing that many degrees from east, clockwise; turn: the map turned with me),
 *            edot=<x>,<y>,<kind> (an entity on it: yalms, 0 monster, 1 NPC, 2 player),
 *            squares=<a>,<b>,<c>,<d> (its grid the squares of a map you lack: u = a x + b, v = c y + d in squares),
 *            off (ximap turned off), own (the plugin loaded, its map not chosen: ximap draws the game's),
 *            cover=<x0>,<y0>,<x1>,<y1> (a game's window there, canvas texels: over the compass's place, the map not shown)
 * The frame is played three times (the map is held from one frame and drawn in the next); the third is saved. A line
 * "LAYOUT window ... map ... buttons ..." reports where things went (tests\test_layout.py reads it). */
#define COBJMACROS
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int g_bw = 3840, g_bh = 2160;             /* the screen (screen=) */
#define BW g_bw
#define BH g_bh
#define MAXTEX 768

static struct { char id[24]; IDirect3DTexture8 *t; } g_tex[MAXTEX];
static int g_ntex;
static char g_texdir[MAX_PATH];

/* a DXT3 texture as A8R8G8B8 (Windows' own d3d8 may not create DXT3; the game's, through DXVK, does) */
static IDirect3DTexture8 *dxt3_as_argb(IDirect3DDevice8 *dev, const uint8_t *data, uint32_t w, uint32_t h, uint32_t pitch) {
    IDirect3DTexture8 *t = NULL; D3DLOCKED_RECT lr;
    if (FAILED(IDirect3DDevice8_CreateTexture(dev, w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t))) return NULL;
    if (FAILED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) return t;
    for (uint32_t by = 0; by < h / 4; by++) for (uint32_t bx = 0; bx < w / 4; bx++) {
        const uint8_t *b = data + by * pitch + bx * 16;
        uint16_t c0 = b[8] | b[9] << 8, c1 = b[10] | b[11] << 8;
        uint32_t c[4], bits = b[12] | b[13] << 8 | b[14] << 16 | (uint32_t)b[15] << 24;
        int r0 = (c0 >> 11) * 255 / 31, g0 = ((c0 >> 5) & 63) * 255 / 63, b0 = (c0 & 31) * 255 / 31;
        int r1 = (c1 >> 11) * 255 / 31, g1 = ((c1 >> 5) & 63) * 255 / 63, b1 = (c1 & 31) * 255 / 31;
        c[0] = r0 << 16 | g0 << 8 | b0; c[1] = r1 << 16 | g1 << 8 | b1;
        c[2] = (2 * r0 + r1) / 3 << 16 | (2 * g0 + g1) / 3 << 8 | (2 * b0 + b1) / 3;
        c[3] = (r0 + 2 * r1) / 3 << 16 | (g0 + 2 * g1) / 3 << 8 | (b0 + 2 * b1) / 3;
        for (int i = 0; i < 16; i++) {
            uint32_t a = ((b[i / 2] >> ((i & 1) * 4)) & 15) * 17;
            ((uint32_t *)((uint8_t *)lr.pBits + (by * 4 + i / 4) * lr.Pitch))[bx * 4 + i % 4] = a << 24 | c[(bits >> (2 * i)) & 3];
        }
    }
    IDirect3DTexture8_UnlockRect(t, 0);
    return t;
}
static IDirect3DTexture8 *saved_tex(IDirect3DDevice8 *dev, const char *id) {
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\%s.tex", g_texdir, id);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char magic[4]; uint32_t h[5]; IDirect3DTexture8 *t = NULL;
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "HDTX", 4) || fread(h, 4, 5, f) != 5) { fclose(f); return NULL; }
    HRESULT hr_ = IDirect3DDevice8_CreateTexture(dev, h[0], h[1], 1, 0, (D3DFORMAT)h[2], D3DPOOL_MANAGED, &t);
    if (FAILED(hr_)) {
        t = NULL;
        if (h[2] == (uint32_t)D3DFMT_DXT3) {
            uint8_t *data = malloc(h[3] * h[4]);
            if (fread(data, 1, h[3] * h[4], f) == h[3] * h[4]) {
                t = dxt3_as_argb(dev, data, h[0], h[1], h[3]);
            }
            free(data);
        }
    } else {
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) {
            uint8_t *row = malloc(h[3]);
            for (uint32_t y = 0; y < h[4] && fread(row, 1, h[3], f) == h[3]; y++)
                memcpy((uint8_t *)lr.pBits + y * lr.Pitch, row, h[3] < (uint32_t)lr.Pitch ? h[3] : (uint32_t)lr.Pitch);
            free(row);
            IDirect3DTexture8_UnlockRect(t, 0);
        }
    }
    fclose(f);
    return t;
}
/* the capture's texture, or a flat stand-in of its size */
static IDirect3DTexture8 *texture(IDirect3DDevice8 *dev, const char *id, UINT w, UINT h) {
    for (int i = 0; i < g_ntex; i++) if (!strcmp(g_tex[i].id, id)) return g_tex[i].t;
    if (g_ntex == MAXTEX) return NULL;
    IDirect3DTexture8 *t = saved_tex(dev, id);
    if (!t && w && h) {
        if (w > 512) w = 512;
        if (h > 512) h = 512;
        if (SUCCEEDED(IDirect3DDevice8_CreateTexture(dev, w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t))) {
            D3DLOCKED_RECT lr;
            if (SUCCEEDED(IDirect3DTexture8_LockRect(t, 0, &lr, NULL, 0))) {
                for (UINT y = 0; y < h; y++) for (UINT x = 0; x < w; x++) ((uint32_t *)((uint8_t *)lr.pBits + y * lr.Pitch))[x] = 0x60383850;
                IDirect3DTexture8_UnlockRect(t, 0);
            }
        }
    }
    snprintf(g_tex[g_ntex].id, sizeof g_tex[g_ntex].id, "%s", id);
    g_tex[g_ntex++].t = t;
    return t;
}

static int save_bmp(IDirect3DSurface8 *bb, const char *path) {
    D3DLOCKED_RECT lr;
    if (FAILED(IDirect3DSurface8_LockRect(bb, &lr, NULL, D3DLOCK_READONLY))) { printf("lock failed\n"); return 2; }
    FILE *f = fopen(path, "wb");
    if (!f) { IDirect3DSurface8_UnlockRect(bb); printf("cannot write %s\n", path); return 2; }
    uint32_t rowb = BW * 3, fsize = 54 + rowb * BH, off = 54, dib = 40, wd = BW, ht = BH; uint16_t planes = 1, bpp = 24;
    uint8_t hdr[54] = { 'B', 'M' };
    memcpy(hdr + 2, &fsize, 4); memcpy(hdr + 10, &off, 4); memcpy(hdr + 14, &dib, 4); memcpy(hdr + 18, &wd, 4);
    memcpy(hdr + 22, &ht, 4); memcpy(hdr + 26, &planes, 2); memcpy(hdr + 28, &bpp, 2);
    fwrite(hdr, 1, 54, f);
    static uint8_t row[7680 * 3];
    for (int y = BH - 1; y >= 0; y--) {
        const uint32_t *px = (const uint32_t *)((uint8_t *)lr.pBits + y * lr.Pitch);
        for (int x = 0; x < BW; x++) { row[x * 3] = px[x] & 255; row[x * 3 + 1] = (px[x] >> 8) & 255; row[x * 3 + 2] = (px[x] >> 16) & 255; }
        fwrite(row, 1, rowb, f);
    }
    fclose(f);
    IDirect3DSurface8_UnlockRect(bb);
    return 0;
}

/* xihdui, installed as in game */
static int install_xihdui(IDirect3DDevice8 *dev, int argc, char **argv) {
    for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "xihdui=", 7)) {
        char dll[MAX_PATH], sheet[MAX_PATH], glyphs[MAX_PATH], texs[MAX_PATH];
        if (sscanf(argv[a] + 7, "%259[^,],%259[^,],%259[^,],%259s", dll, sheet, glyphs, texs) != 4) { printf("xihdui=dll,sheet,glyphs,textures\n"); return 1; }
        HMODULE m = LoadLibraryA(dll);
        int (*install)(void *, const char *, const char *) = m ? (void *)GetProcAddress(m, "xh_install") : NULL;
        int (*textures)(const char *) = m ? (void *)GetProcAddress(m, "xh_textures") : NULL;
        if (!install || install(dev, sheet, glyphs) != 0) { printf("xihdui did not install\n"); return 1; }
        if (textures) printf("xihdui: %d replacements\n", textures(texs));
    }
    return 0;
}

/* (churn: other hooks over ours, passing calls on) */
typedef HRESULT(__stdcall *fDPUP_t)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
static void *g_fake_next[32];
static HRESULT __stdcall fake_0(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[0])(d, p, c, v, st); }
static HRESULT __stdcall fake_1(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[1])(d, p, c, v, st); }
static HRESULT __stdcall fake_2(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[2])(d, p, c, v, st); }
static HRESULT __stdcall fake_3(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[3])(d, p, c, v, st); }
static HRESULT __stdcall fake_4(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[4])(d, p, c, v, st); }
static HRESULT __stdcall fake_5(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[5])(d, p, c, v, st); }
static HRESULT __stdcall fake_6(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[6])(d, p, c, v, st); }
static HRESULT __stdcall fake_7(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[7])(d, p, c, v, st); }
static HRESULT __stdcall fake_8(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[8])(d, p, c, v, st); }
static HRESULT __stdcall fake_9(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[9])(d, p, c, v, st); }
static HRESULT __stdcall fake_10(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[10])(d, p, c, v, st); }
static HRESULT __stdcall fake_11(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[11])(d, p, c, v, st); }
static HRESULT __stdcall fake_12(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[12])(d, p, c, v, st); }
static HRESULT __stdcall fake_13(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[13])(d, p, c, v, st); }
static HRESULT __stdcall fake_14(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[14])(d, p, c, v, st); }
static HRESULT __stdcall fake_15(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[15])(d, p, c, v, st); }
static HRESULT __stdcall fake_16(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[16])(d, p, c, v, st); }
static HRESULT __stdcall fake_17(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[17])(d, p, c, v, st); }
static HRESULT __stdcall fake_18(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[18])(d, p, c, v, st); }
static HRESULT __stdcall fake_19(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[19])(d, p, c, v, st); }
static HRESULT __stdcall fake_20(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[20])(d, p, c, v, st); }
static HRESULT __stdcall fake_21(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[21])(d, p, c, v, st); }
static HRESULT __stdcall fake_22(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[22])(d, p, c, v, st); }
static HRESULT __stdcall fake_23(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[23])(d, p, c, v, st); }
static HRESULT __stdcall fake_24(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[24])(d, p, c, v, st); }
static HRESULT __stdcall fake_25(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[25])(d, p, c, v, st); }
static HRESULT __stdcall fake_26(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[26])(d, p, c, v, st); }
static HRESULT __stdcall fake_27(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[27])(d, p, c, v, st); }
static HRESULT __stdcall fake_28(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[28])(d, p, c, v, st); }
static HRESULT __stdcall fake_29(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[29])(d, p, c, v, st); }
static HRESULT __stdcall fake_30(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[30])(d, p, c, v, st); }
static HRESULT __stdcall fake_31(IDirect3DDevice8 *d, D3DPRIMITIVETYPE p, UINT c, const void *v, UINT st) { return ((fDPUP_t)g_fake_next[31])(d, p, c, v, st); }
static void *g_fake[32] = { fake_0, fake_1, fake_2, fake_3, fake_4, fake_5, fake_6, fake_7, fake_8, fake_9, fake_10, fake_11, fake_12, fake_13, fake_14, fake_15, fake_16, fake_17, fake_18, fake_19, fake_20, fake_21, fake_22, fake_23, fake_24, fake_25, fake_26, fake_27, fake_28, fake_29, fake_30, fake_31 };
/* the shared protocol (xi_chain_next, xi_chain_relink), for the fake hooks while churnproto has them speak it */
static int g_fake_proto;
__declspec(dllexport) int xi_chain_next(void *hook, void **next) {
    for (int k = 0; k < 32 && g_fake_proto; k++) if (g_fake[k] == hook) { *next = g_fake_next[k]; return 1; }
    return 0;
}
__declspec(dllexport) int xi_chain_relink(void *hook, void *next) {
    for (int k = 0; k < 32 && g_fake_proto; k++) if (g_fake[k] == hook) { g_fake_next[k] = next; return 1; }
    return 0;
}
int main(int argc, char **argv) {
    if (argc < 4) { printf("usage: replay capture.txt out.bmp <ximap.dll|-> [options] (the options: at the top of replay.c)\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("no capture\n"); return 2; }
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    char *text = malloc(size + 1); fread(text, 1, size, f); text[size] = 0; fclose(f);
    snprintf(g_texdir, sizeof g_texdir, "%s", argv[1]);
    { char *sl = strrchr(g_texdir, '\\'), *s2 = strrchr(g_texdir, '/'); if (s2 > sl) sl = s2;
      if (sl) snprintf(sl, sizeof g_texdir - (sl - g_texdir), "\\tex"); else snprintf(g_texdir, sizeof g_texdir, "tex"); }

    for (int a = 4; a < argc; a++) { int bw, bh; if (sscanf(argv[a], "screen=%dx%d", &bw, &bh) == 2 && bw > 0 && bw <= 7680 && bh > 0) { g_bw = bw; g_bh = bh; } }
    WNDCLASSA wc = { 0 }; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "ximap_replay";
    RegisterClassA(&wc);
    HWND w = CreateWindowA("ximap_replay", "ximap_replay", WS_OVERLAPPEDWINDOW, 0, 0, 640, 360, NULL, NULL, wc.hInstance, NULL);
    IDirect3D8 *d3d = Direct3DCreate8(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS pp = { 0 };
    pp.BackBufferWidth = BW; pp.BackBufferHeight = BH; pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.Windowed = TRUE; pp.hDeviceWindow = w; pp.EnableAutoDepthStencil = TRUE; pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    IDirect3DDevice8 *dev = NULL;
    HRESULT hr = IDirect3D8_CreateDevice(d3d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev);
    if (FAILED(hr)) { pp.AutoDepthStencilFormat = D3DFMT_D16; hr = IDirect3D8_CreateDevice(d3d, 0, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev); }
    if (FAILED(hr)) { printf("CreateDevice failed %#lx\n", hr); return 2; }
    {   /* (which Direct3D 8 this is: the d3d8.dll loaded, and the APIs it brought in (a wrapper beside the program wins
         * the DLL search: tools\wrappers.py)) */
        char p[MAX_PATH] = "?"; GetModuleFileNameA(GetModuleHandleA("d3d8.dll"), p, sizeof p);
        printf("d3d8: %s; loaded:", p);
        static const char *apis[] = { "d3d9.dll", "d3d11.dll", "d3d12.dll", "dxgi.dll", "vulkan-1.dll" };
        for (int i = 0; i < 5; i++) if (GetModuleHandleA(apis[i])) printf(" %s", apis[i]);
        printf("\n");
    }

    /* xihdui first (as in game, where ximap loads after it); "xihduiafter": after it, as when xihdui is reloaded
     * while ximap is loaded */
    int xh_after = 0;
    for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "xihduiafter")) xh_after = 1;
    if (!xh_after && install_xihdui(dev, argc, argv)) return 2;
    int (*status)(double *, int) = NULL;
    if (strcmp(argv[3], "-")) {
        HMODULE m = LoadLibraryA(argv[3]);
        int (*install)(void *) = m ? (void *)GetProcAddress(m, "xm_install") : NULL;
        void (*config)(int, float, float, const char *) = m ? (void *)GetProcAddress(m, "xm_config") : NULL;
        status = m ? (void *)GetProcAddress(m, "xm_status") : NULL;
        if (!install || install(dev) != 0) { printf("ximap did not install\n"); return 2; }
        float pad = 8, alpha = 1; char title[32] = "Map";
        for (int a = 4; a < argc; a++) {
            char k[32], v[64];
            if (sscanf(argv[a], "%31[^=]=%63s", k, v) != 2) continue;
            if (!strcmp(k, "pad")) pad = (float)atof(v);
            float pp[5]; void (*pads)(float, float, float, float, float) = (void *)GetProcAddress(m, "xm_pads");   /* pads=l,t,r,b,under */
            if (!strcmp(k, "pads") && pads && sscanf(v, "%f,%f,%f,%f,%f", &pp[0], &pp[1], &pp[2], &pp[3], &pp[4]) == 5) pads(pp[0], pp[1], pp[2], pp[3], pp[4]);
            if (!strcmp(k, "alpha")) alpha = (float)atof(v);
            if (!strcmp(k, "title")) snprintf(title, sizeof title, "%s", strcmp(v, "-") ? v : "");
        }
        int off = 0, own = 0;                     /* off: ximap turned off (/xm off); own: the plugin loaded, its map not chosen */
        for (int a = 4; a < argc; a++) { if (!strcmp(argv[a], "off")) off = 1; if (!strcmp(argv[a], "own")) own = 1; }
        void (*ownf)(int) = (void *)GetProcAddress(m, "xm_own");
        if (ownf) ownf(own);
        config(!off, pad, alpha, title);
        void (*layout)(float, float, float) = (void *)GetProcAddress(m, "xm_layout");
        void (*style)(float, DWORD, float, float) = (void *)GetProcAddress(m, "xm_style");
        float lx = 0, ly = 0, ls = 0, lh = 0, rad = 0, bw = 1, vig = 0; DWORD bc = 0;
        for (int a = 4; a < argc; a++) {
            char k[32], v[64];
            if (sscanf(argv[a], "%31[^=]=%63s", k, v) != 2) continue;
            if (!strcmp(k, "x")) lx = (float)atof(v);
            if (!strcmp(k, "y")) ly = (float)atof(v);
            if (!strcmp(k, "size")) ls = (float)atof(v);
            if (!strcmp(k, "height")) lh = (float)atof(v);                     /* (the map's height, apart from its width) */
            if (!strcmp(k, "radius")) rad = (float)atof(v);
            if (!strcmp(k, "border")) bc = strtoul(v, NULL, 16);
            if (!strcmp(k, "bw")) bw = (float)atof(v);
            if (!strcmp(k, "vignette")) vig = (float)atof(v);
        }
        /* the window pieces from the game's files: dat=<the game's folder> (where ROM is); type=1..8 the window type */
        unsigned (*datload)(const char *, int *) = (void *)GetProcAddress(m, "xm_dat_load");
        void (*wtype)(int) = (void *)GetProcAddress(m, "xm_window_type");
        const char *ffxi = getenv("XM_FFXI") ? getenv("XM_FFXI") : "";   /* (the game's folder: XM_FFXI, or dat=) */
        for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "dat=", 4)) ffxi = argv[a] + 4;
        if (datload) { int sh = 0; unsigned mask = datload(ffxi, &sh); printf("game files: window pieces %08x, sheets %x\n", mask, sh); }
        for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "type=", 5) && wtype) wtype(atoi(argv[a] + 5));
        void (*findtype)(int) = (void *)GetProcAddress(m, "xm_test_find_type");
        for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "nofind") && findtype) findtype(0);   /* the type= one, whatever the capture's */
        void (*turnf)(int) = (void *)GetProcAddress(m, "xm_turn");
        for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "camera") && turnf) turnf(1);   /* the map turned to the camera */
        void (*buttons)(int, int, int) = (void *)GetProcAddress(m, "xm_buttons");
        for (int a = 4; a < argc; a++) {                  /* the zoom buttons: off, or one hovered or pressed */
            if (!strcmp(argv[a], "nobuttons") && buttons) buttons(0, -1, -1);
            void (*repl)(int, int) = (void *)GetProcAddress(m, "xm_replace");
            if (!strcmp(argv[a], "replace") && repl) repl(1, 1);              /* the game's compass replaced */
            void (*effect)(int, int) = (void *)GetProcAddress(m, "xm_effect");
            void (*teffect)(float) = (void *)GetProcAddress(m, "xm_test_effect");
            float en; int ew;                                                 /* the Window Effect at step n, opening (1) or closing (0) */
            if (sscanf(argv[a], "effect=%f,%d", &en, &ew) == 2 && effect && teffect) { effect(1, ew); teffect(en); }
            void (*zname)(const char *) = (void *)GetProcAddress(m, "xm_zone_name");
            if (!strncmp(argv[a], "zone=", 5) && zname) {                     /* the zone's name above the map (_ for spaces) */
                static char zn[64]; snprintf(zn, sizeof zn, "%s", argv[a] + 5);
                for (char *c = zn; *c; c++) if (*c == '_') *c = ' ';
                zname(zn);
            }
            void (*zpad)(float) = (void *)GetProcAddress(m, "xm_zone_pad");
            if (!strncmp(argv[a], "zonepad=", 8) && zpad) zpad((float)atof(argv[a] + 8));   /* the zone's name's padding */
            void (*newsf)(int, float, float) = (void *)GetProcAddress(m, "xm_compass");
            int lon; float lk; if (newsf && sscanf(argv[a], "letters=%d,%f", &lon, &lk) == 2) newsf(lon, lk, 1);   /* the compass's letters */
            void (*bigf)(int, float, float, float, float, float, float) = (void *)GetProcAddress(m, "xm_big");
            float bv[5]; if (bigf && sscanf(argv[a], "bigview=%f,%f,%f,%f,%f", &bv[0], &bv[1], &bv[2], &bv[3], &bv[4]) == 5) {
                bigf(1, bv[0], bv[1], bv[2], bv[3], bv[4], 0);
                void (*gridf)(int) = (void *)GetProcAddress(m, "xm_big_grid"); if (gridf) gridf(3);   /* (with its grid, round a map's squares too) */
                void (*turnf)(int) = (void *)GetProcAddress(m, "xm_big_turn");
                for (int b = 4; b < argc; b++) if (!strcmp(argv[b], "bigturn") && turnf) turnf(1);   /* (turned with the camera) */
                void (*stf)(int, int, float) = (void *)GetProcAddress(m, "xm_big_style");
                for (int b = 4; b < argc; b++) { int bs, bb; float bv; if (stf && sscanf(argv[b], "bigstyle=%d,%d,%f", &bs, &bb, &bv) == 3) stf(bs, bb, bv); }   /* (band: 0 dark, 1 parchment; border; vignette) */
                void (*camf)(float) = (void *)GetProcAddress(m, "xm_test_camera");
                for (int b = 4; b < argc; b++) if (!strncmp(argv[b], "camera=", 7) && camf) camf((float)atof(argv[b] + 7));   /* (its facing, degrees) */
            }
            void (*wxf)(int) = (void *)GetProcAddress(m, "xm_test_weather"); int wxn;
            if (wxf && sscanf(argv[a], "weather=%d", &wxn) == 1) wxf(wxn);   /* the weather's icon as if read (0-7) */
            void (*zf)(float, float, float) = (void *)GetProcAddress(m, "xm_zooms"); float zz[3];   /* zooms=<small>,<big>,<the plugin's> */
            if (zf && sscanf(argv[a], "zooms=%f,%f,%f", &zz[0], &zz[1], &zz[2]) == 3) zf(zz[0], zz[1], zz[2]);
            void (*hdpf)(const char *) = (void *)GetProcAddress(m, "xm_hd_pack");
            if (hdpf && !strncmp(argv[a], "hdpack=", 7)) hdpf(argv[a] + 7);   /* xihdui's pack, for the HD markers on the screen */
            void (*paf)(int) = (void *)GetProcAddress(m, "xm_player_arrow");
            if (paf && !strcmp(argv[a], "gamearrow")) paf(1);   /* my arrow as the game's map screen's */
            void (*kindf)(int, DWORD, DWORD, DWORD) = (void *)GetProcAddress(m, "xm_dot_kinds");
            unsigned km, kn, kp; if (kindf && sscanf(argv[a], "orbs=%x,%x,%x", &km, &kn, &kp) == 3) kindf(1, km, kn, kp);   /* the game's orbs for the dots */
            void (*moonf)(int, int, int) = (void *)GetProcAddress(m, "xm_moon");
            int mp, mw; if (moonf && sscanf(argv[a], "moon=%d,%d", &mp, &mw) == 2) moonf(1, mp, mw);   /* the moon: how full, waxing */
            void (*marks)(float, float, float) = (void *)GetProcAddress(m, "xm_marks");
            float mk[3]; if (marks && sscanf(argv[a], "marks=%f,%f,%f", &mk[0], &mk[1], &mk[2]) == 3) marks(mk[0], mk[1], mk[2]);   /* dots' size, outline, arrow's size */
            void (*zwrap)(int) = (void *)GetProcAddress(m, "xm_zone_wrap");
            if (!strcmp(argv[a], "zonewrap") && zwrap) zwrap(1);                 /* the zone's name wrapped when too long */
            void (*labelon)(int) = (void *)GetProcAddress(m, "xm_label");
            if (!strcmp(argv[a], "nolabel") && labelon) labelon(0);           /* no time or place in the window */
            void (*tsize)(float) = (void *)GetProcAddress(m, "xm_text_size");
            if (!strncmp(argv[a], "text=", 5) && tsize) tsize((float)atof(argv[a] + 5));   /* the window's text size */
            void (*walpha)(float) = (void *)GetProcAddress(m, "xm_window_alpha");
            if (!strncmp(argv[a], "frame=", 6) && walpha) walpha((float)atof(argv[a] + 6));   /* the window's own opacity */
            void (*tcmp)(float, float) = (void *)GetProcAddress(m, "xm_test_compass");
            float ccx, ccy; if (sscanf(argv[a], "compass=%f,%f", &ccx, &ccy) == 2 && tcmp) tcmp(ccx, ccy);   /* (as if seen there) */
            if (!strncmp(argv[a], "hover=", 6) && buttons) buttons(1, atoi(argv[a] + 6), -1);
            if (!strncmp(argv[a], "press=", 6) && buttons) buttons(1, -1, atoi(argv[a] + 6));
            void (*cursor)(int) = (void *)GetProcAddress(m, "xm_button_cursor");
            if (!strncmp(argv[a], "cursor=", 7) && cursor) { cursor(atoi(argv[a] + 7)); if (buttons) buttons(1, atoi(argv[a] + 7), -1); }   /* (the controller's) */
        }
        if (layout) layout(lx, ly, ls);
        void (*lheight)(float) = (void *)GetProcAddress(m, "xm_layout_height");
        if (lheight) lheight(lh);
        if (style) style(rad, bc, bw, vig);
    }

    if (xh_after && install_xihdui(dev, argc, argv)) return 2;
    /* "xihduistate=<n>,<steps a tick>": xihdui's shared state as xihdui 0.12.3 makes it, live and timing the Window Effect */
    for (int a = 4; a < argc; a++) { int hn, hs, ha = -1; if (sscanf(argv[a], "xihduistate=%d,%d,%d", &hn, &hs, &ha) >= 2) {
        char nm[64]; snprintf(nm, sizeof nm, "Local\\xh_state_%lu", (unsigned long)GetCurrentProcessId());
        HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, nm);
        uint32_t *b = h ? MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, 4096) : NULL;
        if (b) { b[0] = 1; b[1] = 52; b[2] = 2; b[3] = 1; b[4] = 1; float k = 1; memcpy(&b[5], &k, 4); b[6] = hs > 0; b[7] = hn; b[8] = hs; memcpy(&b[9], "test", 5); if (ha >= 0) { b[1] = 56; b[13] = ha; } }
    } }
    /* "restack": as if xihdui had been above a while, so ximap goes above it again at the first frame's end */
    for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "restack") && strcmp(argv[3], "-")) {
        void (*trs)(void) = (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_test_restack");
        if (trs) trs();
    }
    /* "reload": ximap unloaded and loaded again, as the addon does (after xihdui with xihduiafter: it stays in
     * xihdui's chain passing through, and installs once more on top) */
    for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "reload") && strcmp(argv[3], "-")) {
        HMODULE m = LoadLibraryA(argv[3]);
        int (*uninstall)(void) = (void *)GetProcAddress(m, "xm_uninstall");
        int (*install)(void *) = (void *)GetProcAddress(m, "xm_install");
        unsigned (*datload)(const char *, int *) = (void *)GetProcAddress(m, "xm_dat_load");
        int u = uninstall(), i = install(dev);
        const char *ffxi = getenv("XM_FFXI") ? getenv("XM_FFXI") : "";   /* (the game's folder: XM_FFXI, or dat=) */
        for (int b = 4; b < argc; b++) if (!strncmp(argv[b], "dat=", 4)) ffxi = argv[b] + 4;
        datload(ffxi, NULL);
        printf("reloaded: uninstall %d (0: stays passing through), install %d\n", u, i);
    }
    /* "zoomlag": the plugin told a new zoom as the big map opens, drawing at its old one a few frames: the ratios by
     * what it draws */
    for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "zoomlag") && strcmp(argv[3], "-")) {
        void (*tz)(float, float, float, float, float *) = (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_test_zooms");
        float o[2], k1[2], k2[2], k3[2];
        for (int i = 0; i < 3; i++) tz(0.4f, 2, 1, 2, o);         /* (closed: the plugin at the small map's zoom, 2) */
        tz(0.4f, 2, 1, 1, k1); tz(0.4f, 2, 1, 1, k2);             /* (opened: told 1, still drawing at 2) */
        tz(0.8f, 2, 1, 1, k3);                                    /* (taken: twice the span) */
        printf("ZOOMLAG closed %.3f; told, not taken %.3f %.3f / %.3f %.3f; taken %.3f %.3f\n", o[0], k1[0], k1[1], k2[0], k2[1], k3[0], k3[1]);
    }
    /* "zoning=<cx>,<cy>": just after a zone change, the compass last seen with its dial's middle there, the zoning's
     * hide on */
    for (int a = 4; a < argc; a++) { float zx, zy; if (sscanf(argv[a], "zoning=%f,%f", &zx, &zy) == 2 && strcmp(argv[3], "-")) {
        HMODULE m = GetModuleHandleA(argv[3]);
        void (*tc)(float, float) = (void *)GetProcAddress(m, "xm_test_compass"); void (*zo)(int) = (void *)GetProcAddress(m, "xm_zoning");
        if (tc && zo) { tc(zx, zy); zo(1); }
    } }
    /* "churn=<n>" / "churnstay=<n>": reloads with a hook over ours, gone again or staying (it passes calls on) */
    for (int a = 4; a < argc; a++) { int n = 0, stay = 0;
        if (sscanf(argv[a], "churnproto=%d", &n) == 1) { stay = 1; g_fake_proto = 1; }
        else if (sscanf(argv[a], "churn=%d", &n) != 1 && (stay = sscanf(argv[a], "churnstay=%d", &n) == 1) == 0) continue;
        HMODULE m = LoadLibraryA(argv[3]);
        int (*uninstall)(void) = (void *)GetProcAddress(m, "xm_uninstall");
        int (*install)(void *) = (void *)GetProcAddress(m, "xm_install");
        void (*hops)(int *) = (void *)GetProcAddress(m, "xm_hops");
        void **vt = *(void ***)dev; DWORD old;
        int slot = offsetof(IDirect3DDevice8Vtbl, DrawPrimitiveUP) / sizeof(void *);
        int u = 0, i = 0;
        for (int k = 0; k < n; k++) {
            if (k >= 32) break;
            g_fake_next[k] = vt[slot];
            VirtualProtect(&vt[slot], 4, PAGE_EXECUTE_READWRITE, &old); vt[slot] = g_fake[k]; VirtualProtect(&vt[slot], 4, old, &old);
            u += uninstall() == 0;
            if (!stay) { VirtualProtect(&vt[slot], 4, PAGE_EXECUTE_READWRITE, &old); vt[slot] = g_fake_next[k]; VirtualProtect(&vt[slot], 4, old, &old); }
            i += install(dev) != 0;
        }
        if (g_fake_proto) {                      /* (then the fakes, now under ours, leave as xihdui does: through our exports) */
            int gone = 0, len = 0;
            for (int k = n - 1; k >= 0 && k < 32; k--) {
                void *cur = vt[slot];
                for (int step = 0; step < 64 && cur && cur != g_fake[k]; step++) {
                    HMODULE cm = NULL; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)cur, &cm);
                    int (*nf)(void *, void **) = cm ? (void *)GetProcAddress(cm, "xi_chain_next") : NULL;
                    int (*rf)(void *, void *) = cm ? (void *)GetProcAddress(cm, "xi_chain_relink") : NULL;
                    void *nx = NULL; if (!nf || !rf || !nf(cur, &nx)) break;
                    if (nx == g_fake[k]) { gone += rf(cur, g_fake_next[k]); break; }
                    cur = nx;
                }
            }
            for (void *cur = vt[slot]; cur && len < 64; len++) {   /* (the chain's hooks that answer, from the top) */
                HMODULE cm = NULL; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)cur, &cm);
                int (*nf)(void *, void **) = cm ? (void *)GetProcAddress(cm, "xi_chain_next") : NULL;
                void *nx = NULL; if (!nf || !nf(cur, &nx)) break;
                cur = nx;
            }
            printf("PROTO the fakes under ours spliced out: %d, hooks answering in DrawPrimitiveUP's chain: %d\n", gone, len);
        }
        int hc[2] = { -1, -1 }; if (hops) hops(hc);
        printf("CHURN %d%s: left hops %d times, install failed %d, ours in the chains %d, of them hops %d\n", n, g_fake_proto ? " (the hooks stay, speaking the protocol)" : stay ? " (the hooks stay)" : "", u, i, hc[0], hc[1]);
    }
    IDirect3DSurface8 *bb = NULL, *zs = NULL;
    IDirect3DDevice8_GetRenderTarget(dev, &bb); IDirect3DDevice8_GetDepthStencilSurface(dev, &zs);
    struct { UINT w, h; IDirect3DTexture8 *t; IDirect3DSurface8 *s; } rts[8]; int nrt = 0;
    static uint8_t vbuf[1 << 20];
    int shader = 0, plugin = 0, forcemap = 0; float turn = 0;
    for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "turn=", 5)) turn = (float)atof(argv[a] + 5);   /* the plugin's map turned (degrees) */
    for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "forcemap")) forcemap = 1;
    int squaremask = 0; IDirect3DTexture8 *white = NULL;
    for (int a = 4; a < argc; a++) if (!strcmp(argv[a], "squaremask")) squaremask = 1;   /* the plugin's mask made square */
    if (squaremask && SUCCEEDED(IDirect3DDevice8_CreateTexture(dev, 4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &white))) {
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(IDirect3DTexture8_LockRect(white, 0, &lr, NULL, 0))) {
            for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) ((uint32_t *)((uint8_t *)lr.pBits + y * lr.Pitch))[x] = 0xffffffff;
            IDirect3DTexture8_UnlockRect(white, 0);
        }
    }   /* the plugin's draws made opaque (a capture taken with the map faded out) */
    /* track=<du>,<dv>: a tracked target that far (in map texture units) from the map point under the player */
    float tdu = 0, tdv = 0; int track = 0;
    for (int a = 4; a < argc; a++) if (sscanf(argv[a], "track=%f,%f", &tdu, &tdv) == 2) track = 1;
    /* target=<du>,<dv>[,<size>]: the current target that far from it (the game's field cursor over it) */
    float gdu = 0, gdv = 0, gk = 1; int tgt = 0;
    for (int a = 4; a < argc; a++) if (sscanf(argv[a], "target=%f,%f,%f", &gdu, &gdv, &gk) >= 2) tgt = 1;
    HMODULE mm = strcmp(argv[3], "-") ? GetModuleHandleA(argv[3]) : NULL;
    if (mm == NULL && strcmp(argv[3], "-")) mm = LoadLibraryA(argv[3]);
    void (*trackf)(int, float, float, DWORD) = mm ? (void *)GetProcAddress(mm, "xm_track") : NULL;
    void (*targetf)(int, float, float, float) = mm ? (void *)GetProcAddress(mm, "xm_target") : NULL;
    int (*mapptf)(double *, int) = mm ? (void *)GetProcAddress(mm, "xm_map_point") : NULL;
    void (*namef)(const char *) = mm ? (void *)GetProcAddress(mm, "xm_track_name") : NULL;
    int empty = 0;
    void (*coverf)(float, float, float, float) = mm ? (void *)GetProcAddress(mm, "xm_test_cover") : NULL;
    for (int a = 4; a < argc; a++) { float c[4];
        if (sscanf(argv[a], "cover=%f,%f,%f,%f", &c[0], &c[1], &c[2], &c[3]) == 4 && coverf) coverf(c[0], c[1], c[2], c[3]); }
    void (*emptyf)(int, float, float, float, int) = mm ? (void *)GetProcAddress(mm, "xm_empty") : NULL;
    for (int a = 4; a < argc; a++) { float ex, ey, eh; char et[8] = "";
        if (sscanf(argv[a], "empty=%f,%f,%f,%7s", &ex, &ey, &eh, et) >= 3) { empty = 1; if (emptyf) emptyf(1, ex, ey, eh * 0.01745329f, !strcmp(et, "turn")); } }
    /* squares=<a>,<b>,<c>,<d>: the empty map's grid the squares of a map you lack (u = a x + b, v = c y + d, in squares) */
    void (*fitf)(int, float, float, float, float) = mm ? (void *)GetProcAddress(mm, "xm_empty_fit") : NULL;
    for (int a = 4; a < argc; a++) { float f[4];
        if (sscanf(argv[a], "squares=%f,%f,%f,%f", &f[0], &f[1], &f[2], &f[3]) == 4 && fitf) fitf(1, f[0], f[1], f[2], f[3]); }
    /* edot=<x>,<y>,<kind>: an entity on the empty map at x, y yalms (kind 0 monster, 1 NPC, 2 player); up to 16 (its map
     * point as the addon gives it: x / 20, -y / 20, the DLL's EMP_CELL) */
    void (*edotsf)(int, const float *, const int *, float, float, float) = mm ? (void *)GetProcAddress(mm, "xm_empty_dots") : NULL;
    { float euv[32]; int ek[16], ne = 0;
      for (int a = 4; a < argc && ne < 16; a++) { float x, y; int k;
          if (sscanf(argv[a], "edot=%f,%f,%d", &x, &y, &k) == 3) { euv[2 * ne] = x / 20; euv[2 * ne + 1] = -y / 20; ek[ne++] = k; } }
      if (ne && edotsf) edotsf(ne, euv, ek, 1, 1, 1); }
    /* point=<du>,<dv>,<icon>: one of the game's map points that far from the map point under the player; up to 8. icon:
     * the game's number (0x0C home point, 0x0D survival guide, 0x0E zone change, 0x0F Atmos, 0x10 beginners' point,
     * 0x11 up, 0x12 down, 0x13 waypoint; given in decimal, 12 to 19), or 0 to 7 for the same in that order */
    float pdu[8], pdv[8]; int picon[8], npt = 0;
    for (int a = 4; a < argc && npt < 8; a++) if (sscanf(argv[a], "point=%f,%f,%d", &pdu[npt], &pdv[npt], &picon[npt]) == 3) {
        if (picon[npt] >= 0 && picon[npt] < 8) picon[npt] += 0x0C;
        npt++;
    }
    void (*ptsf)(int, const float *, const int *, float) = mm ? (void *)GetProcAddress(mm, "xm_points") : NULL;
    for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "name=", 5) && namef) {   /* the tracked target's name (_ for spaces) */
        static char nm[64]; snprintf(nm, sizeof nm, "%s", argv[a] + 5);
        for (char *c = nm; *c; c++) if (*c == '_') *c = ' ';
        namef(nm);
    }
    /* label=<text>,<orb>: a line as if read from under the game's compass (_ for spaces) */
    void (*labelf)(const char *, int) = mm ? (void *)GetProcAddress(mm, "xm_test_label") : NULL;
    for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "label=", 6) && labelf) {
        static char lt[64]; int orb = -1; snprintf(lt, sizeof lt, "%s", argv[a] + 6);
        char *c = strrchr(lt, ','); if (c) { orb = atoi(c + 1); *c = 0; }
        for (char *q = lt; *q; q++) if (*q == '_') *q = ' ';
        labelf(lt, orb);
    }
    int passes = 3, prof = 0;                    /* bench=<n>: the frame played n times; prof: ximap's time on it */
    for (int a = 4; a < argc; a++) { if (!strncmp(argv[a], "bench=", 6)) passes = atoi(argv[a] + 6); if (!strcmp(argv[a], "prof")) prof = 1; }
    if (passes < 3) passes = 3;
    int at = 0;                                  /* at=<n>: the last pass plays on through the capture's frames to its n-th */
    for (int a = 4; a < argc; a++) if (!strncmp(argv[a], "at=", 3)) at = atoi(argv[a] + 3);
    void (*proff)(int) = strcmp(argv[3], "-") ? (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_prof") : NULL;
    int (*profr)(double *, int) = strcmp(argv[3], "-") ? (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_prof_read") : NULL;
    LARGE_INTEGER qf, q0, q1; QueryPerformanceFrequency(&qf);
    /* texclock=<ms>: ximap's clock for its known textures moved on that much a pass; texwrong=<n>: at pass n, every one
     * taken for nothing. The textures read are counted from the third pass (READS) */
    void (*tclock)(int) = strcmp(argv[3], "-") ? (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_test_tex_clock") : NULL;
    void (*twrong)(void) = strcmp(argv[3], "-") ? (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_test_tex_wrong") : NULL;
    unsigned (*treads)(void) = strcmp(argv[3], "-") ? (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_tex_reads") : NULL;
    void (*tagain)(void) = strcmp(argv[3], "-") ? (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_test_tex_again") : NULL;
    int tms = 0, twr = -1, tag = -1; unsigned tr0 = 0, trl = 0, trm = 0;
    for (int a = 4; a < argc; a++) { if (!strncmp(argv[a], "texclock=", 9)) tms = atoi(argv[a] + 9); if (!strncmp(argv[a], "texwrong=", 9)) twr = atoi(argv[a] + 9); if (!strncmp(argv[a], "texagain=", 9)) tag = atoi(argv[a] + 9); }
    for (int pass = 0; pass < passes; pass++) {
        if (tms && tclock) tclock(tms);
        if (pass == tag && tagain) tagain();
        if (pass == twr && twrong) twrong();
        if (treads) { unsigned n = treads(); if (pass == 2) tr0 = n; if (pass > 2 && n - trl > trm) trm = n - trl; trl = n; }
        if (pass == 2) { QueryPerformanceCounter(&q0); if (prof && proff) proff(1); }   /* (from the third: textures made, the map held) */
        if (track && trackf && mapptf) { double mp[4]; mapptf(mp, 4); if (mp[0]) trackf(1, (float)mp[1] + tdu, (float)mp[2] + tdv, 0xc02080f0); }
        if (tgt && targetf && mapptf) { double mp[4]; mapptf(mp, 4); if (mp[0]) targetf(1, (float)mp[1] + gdu, (float)mp[2] + gdv, gk); }
        if (npt && ptsf && mapptf) {             /* (the map points, that far from the map point under the player) */
            double mp[4]; mapptf(mp, 4);
            if (mp[0]) { float uv[16]; for (int i = 0; i < npt; i++) { uv[2 * i] = (float)mp[1] + pdu[i]; uv[2 * i + 1] = (float)mp[2] + pdv[i]; } ptsf(npt, uv, picon, 1); }
        }
        IDirect3DDevice8_BeginScene(dev);
        char *p = text; int fr = 0;
        while (*p) {
            char *e = strchr(p, '\n'); if (e) *e = 0;
            char c = p[0];
            if (c == 'T') {
                unsigned long st, fmt; char id[24]; unsigned tw, th; int sheet;
                if (sscanf(p + 2, "%lu %23s %u %u %lu %d", &st, id, &tw, &th, &fmt, &sheet) == 6) {
                    IDirect3DBaseTexture8 *t = NULL;
                    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\%s.tex", g_texdir, id);   /* (a texture the capture saved is that texture) */
                    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
                        for (int r = 0; r < nrt && !t; r++) if (rts[r].w == tw && rts[r].h == th) t = (IDirect3DBaseTexture8 *)rts[r].t;
                    if (!t && strcmp(id, "00000000") && strcmp(id, "(nil)") && tw) t = (IDirect3DBaseTexture8 *)texture(dev, id, tw, th);
                    if (squaremask && st == 1 && tw == 200 && th == 200) t = (IDirect3DBaseTexture8 *)white;   /* (the plugin's mask, square) */
                    IDirect3DDevice8_SetTexture(dev, st, t);
                }
            } else if (c == 'R') {
                int st; unsigned long v; if (sscanf(p + 2, "%d %lu", &st, &v) == 2) IDirect3DDevice8_SetRenderState(dev, st, v);
            } else if (c == 'S') {
                unsigned long sg, v; int t; if (sscanf(p + 2, "%lu %d %lu", &sg, &t, &v) == 3) IDirect3DDevice8_SetTextureStageState(dev, sg, t, v);
            } else if (c == 'V') {
                unsigned long v; if (sscanf(p + 2, "%lu", &v) == 1) { shader = v & 1; if (!shader) IDirect3DDevice8_SetVertexShader(dev, v); }
            } else if (c == 'P') {
                IDirect3DDevice8_SetPixelShader(dev, 0);
            } else if (c == 'X') {
                int t; float mm[16];
                if (sscanf(p + 2, "%d %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", &t, &mm[0], &mm[1], &mm[2], &mm[3], &mm[4], &mm[5], &mm[6], &mm[7],
                           &mm[8], &mm[9], &mm[10], &mm[11], &mm[12], &mm[13], &mm[14], &mm[15]) == 17)
                    IDirect3DDevice8_SetTransform(dev, t, (const D3DMATRIX *)mm);
            } else if (c == 'W') {
                D3DVIEWPORT8 vp; if (sscanf(p + 2, "%lu %lu %lu %lu %f %f", &vp.X, &vp.Y, &vp.Width, &vp.Height, &vp.MinZ, &vp.MaxZ) == 6) IDirect3DDevice8_SetViewport(dev, &vp);
            } else if (c == 'C') {
                unsigned long n, fl, col, sten; float z;
                if (sscanf(p + 2, "%lu %lu %lx %f %lu", &n, &fl, &col, &z, &sten) == 5) IDirect3DDevice8_Clear(dev, 0, NULL, fl, col, z, sten);
            } else if (c == 'G') {
                unsigned rw, rh; int z;
                if (sscanf(p + 2, "%u %u %d", &rw, &rh, &z) == 3) {
                    if (rw >= BW || rw == 0) IDirect3DDevice8_SetRenderTarget(dev, bb, zs);
                    else {
                        int r = 0;
                        while (r < nrt && (rts[r].w != rw || rts[r].h != rh)) r++;
                        if (r == nrt && nrt < 8) {
                            rts[r].w = rw; rts[r].h = rh; rts[r].t = NULL; rts[r].s = NULL;
                            IDirect3DDevice8_CreateTexture(dev, rw, rh, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &rts[r].t);
                            if (rts[r].t) IDirect3DTexture8_GetSurfaceLevel(rts[r].t, 0, &rts[r].s);
                            nrt++;
                        }
                        if (r < nrt && rts[r].s) IDirect3DDevice8_SetRenderTarget(dev, rts[r].s, NULL);
                    }
                }
            } else if (c == 'U') {
                int pt; unsigned cnt, stride, nv; unsigned long fvf; int used = 0;
                if (sscanf(p + 2, "%d %u %u %lu %u%n", &pt, &cnt, &stride, &fvf, &nv, &used) == 5 && (size_t)nv * stride <= sizeof vbuf) {
                    char *q = p + 2 + used;
                    DWORD *wds = (DWORD *)vbuf;
                    for (unsigned i = 0; i < nv * stride / 4; i++) wds[i] = strtoul(q, &q, 16);
                    if (stride == 36 && cnt == 2) {                 /* the plugin's map, then its dots and arrow */
                        plugin = 1;
                        if (turn != 0) {                             /* turned about its middle, as the plugin turns it */
                            float *v = (float *)vbuf, cx = 0, cy = 0, a = turn * 0.01745329f;
                            for (unsigned i = 0; i < nv; i++) { cx += v[i * 9] / nv; cy += v[i * 9 + 1] / nv; }
                            for (unsigned i = 0; i < nv; i++) { float dx = v[i * 9] - cx, dy = v[i * 9 + 1] - cy;
                                v[i * 9] = cx + dx * cosf(a) - dy * sinf(a); v[i * 9 + 1] = cy + dx * sinf(a) + dy * cosf(a); }
                        }
                    }
                    if (forcemap && plugin && stride >= 20) for (unsigned i = 0; i < nv; i++) wds[i * stride / 4 + 4] |= 0xff000000;
                    if (empty && plugin) nv = 0;                     /* (the plugin hid itself: none of its draws) */
                    if (!shader && !(fvf & 1) && (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW && nv) IDirect3DDevice8_DrawPrimitiveUP(dev, pt, cnt, vbuf, stride);
                }
            } else if (c == 'E') {
                plugin = 0;
                IDirect3DDevice8_EndScene(dev);
                IDirect3DDevice8_BeginScene(dev);
            } else if (c == 'F') {
                IDirect3DDevice8_EndScene(dev);
                if (pass == passes - 1 && fr < at && e) {   /* (on to the next frame: this one shown, as the game would) */
                    IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL);
                    fr++; IDirect3DDevice8_BeginScene(dev);
                    *e = '\n'; p = e + 1; continue;
                }
                if (pass < passes - 1) IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL);
                if (e) *e = '\n';
                break;
            }
            if (!e) break;
            *e = '\n'; p = e + 1;
        }
    }
    QueryPerformanceCounter(&q1);
    if (treads) printf("READS %u most %u passes %d\n", trl - tr0, trm, passes - 3);
    if (passes > 3) printf("BENCH %.3f ms/frame\n", (q1.QuadPart - q0.QuadPart) * 1000.0 / qf.QuadPart / (passes - 2));
    if (prof && profr) {
        double pr[5]; profr(pr, 5);
        printf("PROF frames %g ours %.1f us/frame (worst %.1f, drawing %.1f), %.0f hook calls/frame; replay %.2f ms/frame\n",
               pr[0], pr[1], pr[2], pr[3], pr[4], (q1.QuadPart - q0.QuadPart) * 1000.0 / qf.QuadPart / (passes - 2));
    }
    if (status) {
        double c[3] = { 0, 0, -12345 };                  /* (room for 2: the third must be left alone) */
        status(c, 2);
        if (c[2] != -12345) { printf("FAIL: xm_status wrote past the room it was given\n"); return 3; }
        double s[20]; status(s, 20);
        printf("textures found %#x (all: 0xffff), map %g,%g..%g,%g, canvas %gx%g, frames %g, replayed %g, held %g, windows %g\n",
               (int)s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8], s[9], s[10]);
        printf("window: type %d, pieces read %08lx, sheets %#x\n", (int)s[13], (unsigned long)s[14], (int)s[15]);
        /* (one line for tests/test_layout.py: the window, the map, the buttons, all in canvas texels) */
        HMODULE mm2 = GetModuleHandleA(argv[3]);
        int (*placed)(double *, int) = (void *)GetProcAddress(mm2, "xm_placed");
        int (*brects)(double *, int) = (void *)GetProcAddress(mm2, "xm_button_rects");
        float (*cseen)(void) = (void *)GetProcAddress(mm2, "xm_compass_seen");
        if (cseen) printf("compass seen %.3f\n", cseen());
        void (*cat)(float *) = (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_compass_at");
        if (cat) { float c[2]; cat(c); printf("compass at %.2f %.2f\n", c[0], c[1]); }
        int (*einfo)(double *, int) = (void *)GetProcAddress(mm2, "xm_effect_info");
        if (einfo) { double e[7] = { 0 }; einfo(e, 7); printf("EFFECT n %g timed %g xihdui %g rate %g\n", e[0], e[1], e[5], e[6]); }
        double pl[4] = { 0 }, br[9] = { 0 };
        if (placed) placed(pl, 4);
        if (brects) brects(br, 9);
        double kx = s[11] > 0 && s[5] > 0 ? s[11] / s[5] : 1, ky = s[12] > 0 && s[6] > 0 ? s[12] / s[6] : 1;
        printf("LAYOUT window %.2f %.2f %.2f %.2f map %.2f %.2f %.2f buttons %.2f %.2f %.2f %.2f shown %d windows %g mapheight %.2f\n",
               s[16], s[17], s[18], s[19], pl[0], pl[1], pl[2], br[0] / kx, br[1] / ky, br[6] / kx, br[7] / ky, (int)br[8], s[10], pl[3]);
        int (*lread)(char *, int) = (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_label_read");
        if (lread) { char lt[64]; int orb = lread(lt, sizeof lt); printf("the line under the compass: \"%s\", orb %d\n", lt, orb); }
        int (*minef)(void) = (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_marks_mine");
        if (minef) printf("MINE %d\n", minef());   /* (the mark taken for my arrow, the last map drawn; -1 none) */
        int (*hdr)(void) = (void *)GetProcAddress(GetModuleHandleA(argv[3]), "xm_hd_read");
        if (hdr) printf("HDREAD %x\n", hdr());
        if (mapptf) { double mp[4] = { 0 }; mapptf(mp, 4); printf("MAPPOINT %d %.5f %.5f\n", (int)mp[0], mp[1], mp[2]); }
    }
    return save_bmp(bb, argv[2]);
}
