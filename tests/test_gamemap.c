/* gamemap.h's picture reading against the game's own files: every picture of the three sets the map table's records
 * name (files 5312, 53295 and 54295 on, each a record's word past it) found through FTABLE/VTABLE and read, each file
 * there with a picture in it read, or it fails; one written as a BMP to look at. Then pictures made here (fake_dat.h):
 * a file cut short in its picture, and DXT1's 3-colour blocks.
 *   test_gamemap.exe <the game's folder> [out.bmp]
 * Built by dll/build.sh; run by tools/install.ps1 (it skips when the game's files are not there). */
#include "../dll/ximap.c"
#include "fake_dat.h"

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
    int fails = 0, wrote = 0;
    /* (every file from each set's first to its 450th: past the last record's word in each (set 1's 436, set 2's 363, set
     * 3's 148, 2026-12-01's files: 885 pictures, the 829 records' and some the game has there besides); a file there
     * with no picture in it is something else of the game's) */
    static const int BASE[3] = { 0x14C0, 0xD02F, 0xD417 }, LEAST[3] = { 300, 300, 100 };
    for (int s = 0; s < 3; s++) {
        int pics = 0, read = 0, at512 = 0;
        for (int fid = BASE[s]; fid < BASE[s] + 450; fid++) {
            char p[MAX_PATH]; DWORD len;
            uint8_t *d = gm_path(fid, p, sizeof p) ? read_file(p, &len) : NULL;
            if (!d) continue;
            size_t o = 0; datchunk_t c; int pic = 0;
            while (!pic && dat_next(d, len, &o, &c)) pic = c.kind == 0x20;
            int w = 0, h = 0;
            uint32_t *px = pic ? gm_decode(d, len, &w, &h, NULL) : NULL;
            free(d);
            if (!pic) continue;
            pics++;
            if (!px) { printf("FAIL %d: %s has a picture not read\n", fid, p); fails++; continue; }
            read++; at512 += w == 512 && h == 512;
            if (!wrote && argc > 2 && w == 512) { bmp(argv[2], px, w, h); wrote = 1; printf("wrote %d (%s) to %s\n", fid, p, argv[2]); }
            free(px);
        }
        int ok = pics == read && read >= LEAST[s];
        printf("%s set %d (file %d on): %d pictures, %d read (%d of them 512 by 512)\n", ok ? "ok  " : "FAIL", s + 1, BASE[s], pics, read, at512);
        if (!ok) fails++;
    }
    /* (the texture's levels as our thread makes them: DXT kept DXT, opaque, every level down to 1 by 1; the levels
     * below, encoded again, near the picture averaged) */
    gm_job_t j; memset(&j, 0, sizeof j);
    if (gm_path(0x14C0, j.path, sizeof j.path) && gm_build(&j) == 1) {
        int opaque = 1;
        for (size_t i = 0; i < j.pitch[0] * j.rows[0]; i += 16) for (int k = 0; k < 8; k++) if (j.data[i + k] != 0xFF) opaque = 0;
        int ok = j.fmt == 3 && j.levels == 10 && j.pitch[0] == 128 * 16 && j.rows[0] == 128 && j.rows[9] == 1 && opaque;
        /* level 1's block (10, 10) decoded against the picture averaged there */
        FILE *f = fopen(j.path, "rb"); fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc(len); size_t got = fread(d, 1, len, f); fclose(f);
        int w, h; uint32_t *px = got == (size_t)len ? gm_decode(d, len, &w, &h, NULL) : NULL; free(d);
        const uint8_t *b = j.data + j.off[1] + 10 * j.pitch[1] + 10 * 16 + 8;
        uint16_t c0, c1; uint32_t bits; memcpy(&c0, b, 2); memcpy(&c1, b + 2, 2); memcpy(&bits, b + 4, 4);
        uint32_t q[4] = { rgb565(c0), rgb565(c1), 0, 0 };
        q[2] = mix(q[0], q[1], 2, 1, 3); q[3] = mix(q[0], q[1], 1, 2, 3);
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
    /* (pictures made here, in a folder of their own: a file cut short in its picture's blocks is none, read no further than
     * it goes; DXT1's 3-colour blocks (c0 <= c1) read as such, their 4th (a hole) made opaque, and the texture's top level
     * holding no hole) */
    {
        char dir[MAX_PATH], p[MAX_PATH]; GetTempPathA(sizeof dir, dir); strncat(dir, "xm_test_gamemap", sizeof dir - strlen(dir) - 1);
        CreateDirectoryA(dir, NULL);
        size_t n; uint8_t *bl = fake_blocks(8, 8, 1, 12345, &n);
        /* (block 0 in 3-colour mode: c0 (blue) below c1 (white); its texels 0 to 3: index 0, 1, 2 (the middle) and 3 (the hole)) */
        uint16_t c0 = 0x001F, c1 = 0xFFFF; uint32_t bits = 0 | 1 << 2 | 2 << 4 | 3 << 6;
        memcpy(bl, &c0, 2); memcpy(bl + 2, &c1, 2); memcpy(bl + 4, &bits, 4);
        snprintf(p, sizeof p, "%s\\dxt1.DAT", dir);
        int made = fake_dat(p, "m_test", 8, 8, 1, bl, n, 0);
        DWORD len; uint8_t *d = made ? read_file(p, &len) : NULL;
        int w = 0, h = 0; uint32_t *px = d ? gm_decode(d, len, &w, &h, NULL) : NULL;
        int ok = px && w == 8 && h == 8 && px[0] == 0xFF0000FFu && px[1] == 0xFFFFFFFFu && px[2] == (0xFF000000u | mix(0xFF, 0xFFFFFF, 1, 1, 2)) && px[3] == 0xFF000000u;
        free(px); free(d);
        gm_job_t j; memset(&j, 0, sizeof j); snprintf(j.path, sizeof j.path, "%s", p);
        int built = made && gm_build(&j) == 1, hole = 0;
        if (built) {
            uint16_t a0, a1; uint32_t bb; memcpy(&a0, j.data, 2); memcpy(&a1, j.data + 2, 2); memcpy(&bb, j.data + 4, 4);
            for (int k = 0; k < 16; k++) hole |= a0 <= a1 && ((bb >> (2 * k)) & 3) == 3;
            ok &= j.fmt == 1 && !hole && !memcmp(j.data + 8, bl + 8, n - 8);   /* (the other blocks as they were) */
        } else ok = 0;
        printf("%s DXT1: its 3-colour blocks read as such (the middle, the hole opaque), and none left with a hole in the texture\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
        free(j.data); DeleteFileA(p);
        /* (cut short: the picture's chunk says more than the file has; and cut inside its blocks) */
        snprintf(p, sizeof p, "%s\\cut.DAT", dir);
        int none = 1;
        for (int cut = 16; cut <= 64; cut += 48) {
            fake_dat(p, "m_test", 8, 8, 1, bl, n, (size_t)cut);
            d = read_file(p, &len);
            px = d ? gm_decode(d, len, &w, &h, NULL) : NULL;
            none &= d && !px; free(px); free(d);
        }
        /* (a short chunk: its size 32 bytes, the picture's header past its end) */
        uint8_t shortc[32] = { 'p', 'i', 'c', 't' }; uint32_t v = 0x20 | 2 << 7; memcpy(shortc + 4, &v, 4); shortc[16] = 0xA1;
        uint8_t *sc = malloc(32); memcpy(sc, shortc, 32);
        px = gm_decode(sc, 32, &w, &h, NULL); none &= !px; free(px); free(sc);
        printf("%s a file cut short, or a chunk too short for a picture: none read, nothing past its end\n", none ? "ok  " : "FAIL");
        if (!none) fails++;
        free(bl); DeleteFileA(p); RemoveDirectoryA(dir);
    }
    /* (Remapster's see-through specks (gm_flatten): a dark texel of alpha 0 on the paper becomes the paper, one of half
     * the paper's alpha halfway to it, a wide see-through part (no opaque texel within 3) keeps its own colour; all of
     * it opaque after, and the lowest opaque alpha a step under the paper's) */
    {
        enum { W = 16 }; static uint32_t px[W * W];
        const uint32_t paper = 0x80E2C385u;
        for (int i = 0; i < W * W; i++) px[i] = (i % W) < 6 ? 0x00000000u : paper;   /* (columns 0-5: see-through, black) */
        px[12 * W + 12] = 0x00000000u; px[4 * W + 12] = 0x40141414u;
        int lo = gm_flatten(px, W, W), opaque = 1;
        for (int i = 0; i < W * W; i++) opaque &= px[i] >> 24 == 0xFF;
        uint32_t half = 0xFF000000u | (0x14 + 0xE2 + 1) / 2 << 16 | (0x14 + 0xC3 + 1) / 2 << 8 | (0x14 + 0x85 + 1) / 2;
        int ok = lo == 0x80 - 17 && opaque && px[12 * W + 12] == (paper | 0xFF000000u) && px[4 * W + 12] == half
              && px[5 * W + 0] == 0xFF000000u && px[5 * W + 5] != 0xFF000000u;
        printf("%s see-through texels mixed with the paper round them (alpha 0: the paper; half: halfway; a wide part: its own)\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
    }
    /* (the dither taken out of an overlay's 8-bit picture (gm_median3): on a made-up 37 by 29 picture each texel the
     * true median of its 3 by 3 (edges repeated), channel by channel; a lone dark texel on the paper gone, a line 3
     * texels wide kept) */
    {
        enum { W = 37, H = 29 }; static uint32_t px[W * H], was[W * H];
        uint32_t r = 12345;
        for (int i = 0; i < W * H; i++) { r = r * 1103515245u + 12345u; px[i] = was[i] = 0xFF000000u | (r >> 8 & 0xFFFFFF); }
        int ok = gm_median3(px, W, H);
        for (int y = 0; y < H && ok; y++) for (int x = 0; x < W && ok; x++) for (int ch = 0; ch < 24 && ok; ch += 8) {
            int v[9], k = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                int u = x + dx < 0 ? 0 : x + dx >= W ? W - 1 : x + dx, w = y + dy < 0 ? 0 : y + dy >= H ? H - 1 : y + dy;
                v[k++] = (int)(was[w * W + u] >> ch) & 255;
            }
            for (int i = 1; i < 9; i++) for (int m = i; m > 0 && v[m - 1] > v[m]; m--) { int t = v[m]; v[m] = v[m - 1]; v[m - 1] = t; }
            ok = (int)(px[y * W + x] >> ch & 255) == v[4] && px[y * W + x] >> 24 == 0xFF;
        }
        static uint32_t q[16 * 16];
        for (int i = 0; i < 16 * 16; i++) q[i] = (i / 16) >= 6 && (i / 16) <= 8 ? 0xFF202020u : 0xFFE2C385u;   /* (rows 6-8: a line) */
        q[2 * 16 + 5] = 0xFF101010u;
        ok &= gm_median3(q, 16, 16) && q[2 * 16 + 5] == 0xFFE2C385u && q[7 * 16 + 3] == 0xFF202020u && q[6 * 16] == 0xFF202020u
              && q[5 * 16 + 9] == 0xFFE2C385u;
        printf("%s the dither taken out: each texel the median of its 3 by 3, a lone dark texel gone, a line three texels wide kept\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
    }
    /* (the heartbeat: unheard for ORPHAN frames, the hooks pass through; never before it is first heard) */
    {
        int before = ORPHANED();
        g_presents = 1000; xm_alive(); int heard = ORPHANED();
        g_presents = 1000 + ORPHAN; int just = ORPHANED();
        g_presents = 1000 + ORPHAN + 1; int gone = ORPHANED();
        xm_alive(); int back = ORPHANED();
        int ok = !before && !heard && !just && gone && !back;
        printf("%s heartbeat: passing through once its addon is unheard for %d frames, and back when heard\n", ok ? "ok  " : "FAIL", ORPHAN);
        if (!ok) fails++;
    }
    printf(fails ? "FAILED\n" : "all passed\n");
    return fails != 0;
}
