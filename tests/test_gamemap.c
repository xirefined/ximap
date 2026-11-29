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
    /* (the texture's levels as our thread makes them: DXT kept DXT, opaque, every level down to 1 by 1; the levels
     * below, encoded again, near the picture averaged) */
    gm_job_t j; memset(&j, 0, sizeof j);
    if (gm_path(0x14C0, j.path, sizeof j.path) && gm_build(&j)) {
        int opaque = 1;
        for (size_t i = 0; i < j.pitch[0] * j.rows[0]; i += 16) for (int k = 0; k < 8; k++) if (j.data[i + k] != 0xFF) opaque = 0;
        int ok = j.fmt == 3 && j.levels == 10 && j.pitch[0] == 128 * 16 && j.rows[0] == 128 && j.rows[9] == 1 && opaque;
        /* level 1's block (10, 10) decoded against the picture averaged there */
        FILE *f = fopen(j.path, "rb"); fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc(len); size_t got = fread(d, 1, len, f); fclose(f);
        int w, h; uint32_t *px = got == (size_t)len ? gm_decode(d, len, &w, &h) : NULL; free(d);
        const uint8_t *b = j.data + j.off[1] + 10 * j.pitch[1] + 10 * 16 + 8;
        uint16_t c0, c1; uint32_t bits; memcpy(&c0, b, 2); memcpy(&c1, b + 2, 2); memcpy(&bits, b + 4, 4);
        uint32_t q[4] = { gm_565(c0), gm_565(c1), 0, 0 };
        for (int k = 0; k < 3; k++) { uint32_t a = (q[0] >> (8 * k)) & 255, z = (q[1] >> (8 * k)) & 255; q[2] |= ((2 * a + z) / 3) << (8 * k); q[3] |= ((a + 2 * z) / 3) << (8 * k); }
        int worst = 0;
        for (int k = 0; px && k < 16; k++) {
            int x = 40 + k % 4, y = 40 + k / 4;
            for (int ch = 0; ch < 24; ch += 8) {
                int avg = (int)(((px[(2 * y) * w + 2 * x] >> ch) & 255) + ((px[(2 * y) * w + 2 * x + 1] >> ch) & 255) + ((px[(2 * y + 1) * w + 2 * x] >> ch) & 255) + ((px[(2 * y + 1) * w + 2 * x + 1] >> ch) & 255) + 2) / 4;
                int e = abs(avg - (int)((q[(bits >> (2 * k)) & 3] >> ch) & 255)); if (e > worst) worst = e;
            }
        }
        free(px);
        printf("%s levels: DXT%d, %d of them, opaque %d, level 1 within %d of the picture averaged\n", ok && worst < 24 ? "ok  " : "FAIL", j.fmt, j.levels, opaque, worst);
        if (!ok || worst >= 24) fails++;
        free(j.data);
    } else { printf("FAIL levels: not made\n"); fails++; }
    /* (the heartbeat: unheard for ORPHAN frames, the hooks pass through; never before it is first heard) */
    {
        int before = ORPHANED();
        g_presents = 1000; mmn_alive(); int heard = ORPHANED();
        g_presents = 1000 + ORPHAN; int just = ORPHANED();
        g_presents = 1000 + ORPHAN + 1; int gone = ORPHANED();
        mmn_alive(); int back = ORPHANED();
        int ok = !before && !heard && !just && gone && !back;
        printf("%s heartbeat: passing through once its addon is unheard for %d frames, and back when heard\n", ok ? "ok  " : "FAIL", ORPHAN);
        if (!ok) fails++;
    }
    printf(fails ? "FAILED\n" : "all passed\n");
    return fails != 0;
}
