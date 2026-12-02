/* For the tests: map pictures made here, so no game file is needed (and none is shared): a DAT with one picture chunk
 * laid out as the game's are (dll/dat.h), and a game folder of its own whose VTABLE.DAT and FTABLE.DAT say where each
 * file is (ROM\<a>\<b>.DAT), as gamemap.h's gm_path reads them. Include after <windows.h> and <stdio.h>. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* a DXT picture's blocks, made up from seed but each block its own (c0 above c1: four colours), DXT3's alpha the game's half */
static uint8_t *fake_blocks(int w, int h, int dxt, uint32_t seed, size_t *n) {
    size_t bs = dxt == 1 ? 8 : 16, nb = (size_t)(w / 4) * (h / 4);
    uint8_t *b = malloc(nb * bs);
    if (!b) return NULL;
    uint32_t r = seed;
    for (size_t i = 0; i < nb; i++) {
        uint8_t *q = b + i * bs;
        if (dxt == 3) { memset(q, 0x88, 8); q += 8; }
        r = r * 1103515245u + 12345u;
        uint16_t c0 = (uint16_t)(0x8000 | (r >> 16)), c1 = (uint16_t)(c0 & 0x7BEF);   /* (c0 > c1) */
        r = r * 1103515245u + 12345u;
        memcpy(q, &c0, 2); memcpy(q + 2, &c1, 2); memcpy(q + 4, &r, 4);
    }
    *n = nb * bs;
    return b;
}
/* the DAT at path: one picture chunk, name (8 letters at most), w by h, DXT1 or 3 (data: its blocks, bytes of them), then
 * cut bytes cut off the end (a file cut short, or being written); 1 written */
static int fake_dat(const char *path, const char *name, int w, int h, int dxt, const uint8_t *data, size_t bytes, size_t cut) {
    size_t body = 17 + 40 + 12 + bytes, size = (16 + body + 15) / 16 * 16;
    uint8_t *d = calloc(1, size);
    if (!d) return 0;
    uint32_t v = 0x20 | (uint32_t)(size / 16) << 7;
    memcpy(d, "pict", 4); memcpy(d + 4, &v, 4);
    uint8_t *p = d + 16;
    p[0] = 0xA1; memcpy(p + 1, "menumap ", 8);
    memset(p + 9, ' ', 8); memcpy(p + 9, name, strlen(name) < 8 ? strlen(name) : 8);
    uint32_t bi = 40; int16_t planes = 1, bpp = 32;
    memcpy(p + 17, &bi, 4); memcpy(p + 21, &w, 4); memcpy(p + 25, &h, 4); memcpy(p + 29, &planes, 2); memcpy(p + 31, &bpp, 2);
    uint8_t *q = p + 57;
    memcpy(q, dxt == 1 ? "1TXD" : "3TXD", 4);
    uint32_t stated = (uint32_t)bytes; memcpy(q + 4, &stated, 4);
    memcpy(q + 12, data, bytes);
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(d, 1, size - (cut < size ? cut : size), f) == size - (cut < size ? cut : size);
    if (f) fclose(f);
    free(d);
    return ok;
}
/* a game folder at root: file fid[i] at ROM\<a[i]>\<b[i]>.DAT (its folders made; the DAT is the caller's) */
static int fake_folder(const char *root, const int *fid, const int *a, const int *b, int n) {
    int top = 0;
    for (int i = 0; i < n; i++) if (fid[i] > top) top = fid[i];
    uint8_t *vt = calloc(1, top + 1); uint16_t *ft = calloc(2, top + 1);
    if (!vt || !ft) { free(vt); free(ft); return 0; }
    char p[MAX_PATH];
    CreateDirectoryA(root, NULL);
    snprintf(p, sizeof p, "%s\\ROM", root); CreateDirectoryA(p, NULL);
    for (int i = 0; i < n; i++) {
        vt[fid[i]] = 1; ft[fid[i]] = (uint16_t)(a[i] << 7 | b[i]);
        snprintf(p, sizeof p, "%s\\ROM\\%d", root, a[i]); CreateDirectoryA(p, NULL);
    }
    int ok = 1;
    snprintf(p, sizeof p, "%s\\VTABLE.DAT", root);
    FILE *f = fopen(p, "wb"); ok &= f && fwrite(vt, 1, top + 1, f) == (size_t)top + 1; if (f) fclose(f);
    snprintf(p, sizeof p, "%s\\FTABLE.DAT", root);
    f = fopen(p, "wb"); ok &= f && fwrite(ft, 2, top + 1, f) == (size_t)top + 1; if (f) fclose(f);
    free(vt); free(ft);
    return ok;
}
