/* gamemap.h's picture reading against the game's own files: the map pictures of the first set (file 5312 on) found
 * through FTABLE/VTABLE and decoded, each 512 by 512; one written as a BMP to look at.
 *   test_gamemap.exe <the game's folder> [out.bmp]
 * Built by dll/build.sh; run by tools/install.ps1 (it skips when the game's files are not there). */
#include "../dll/ximap.c"

static void bmp(const char *path, const uint32_t *px, int w, int h) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    uint32_t sz = 54 + w * h * 4;
    uint8_t hd[54] = { 'B', 'M' };
    memcpy(hd + 2, &sz, 4); hd[10] = 54; hd[14] = 40;
    memcpy(hd + 18, &w, 4); int nh = -h; memcpy(hd + 22, &nh, 4); hd[26] = 1; hd[28] = 32;
    fwrite(hd, 1, 54, f); fwrite(px, 4, (size_t)w * h, f); fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: test_gamemap <ffxi folder> [out.bmp]\n"); return 2; }
    snprintf(g_dat_from, sizeof g_dat_from, "%s", argv[1]);
    int found = 0, decoded = 0, fails = 0, wrote = 0;
    for (int fid = 0x14C0; fid < 0x14C0 + 120; fid++) {
        char p[MAX_PATH];
        if (!gm_path(fid, p, sizeof p)) continue;
        found++;
        FILE *f = fopen(p, "rb"); if (!f) { printf("FAIL %d: %s not opened\n", fid, p); fails++; continue; }
        fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc(len); size_t got = fread(d, 1, len, f); fclose(f);
        int w = 0, h = 0;
        uint32_t *px = got == (size_t)len ? gm_decode(d, len, &w, &h) : NULL;
        free(d);
        if (!px) { printf("     %d: %s not a picture we read\n", fid, p); continue; }
        if (w != 512 || h != 512) { printf("FAIL %d: %dx%d\n", fid, w, h); fails++; }
        else decoded++;
        if (!wrote && argc > 2 && w == 512) { bmp(argv[2], px, w, h); wrote = 1; printf("wrote %d (%s) to %s\n", fid, p, argv[2]); }
        free(px);
    }
    printf("%d map files found, %d decoded 512x512\n", found, decoded);
    if (found < 20 || decoded < found * 3 / 4) fails++;
    printf(fails ? "FAILED\n" : "all passed\n");
    return fails != 0;
}
