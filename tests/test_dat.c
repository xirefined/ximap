/* The DAT reader against the game's own files: every window type's four pieces and the eight sheets are found, and
 * the pieces the game uploads (their hashes taken from the textures it binds) are the same bytes.
 * Run: test_dat.exe <ximap.dll> <the game's folder (where ROM is)>; prints each piece, exits 1 on a mismatch. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

static const uint64_t TYPE1[4] = { 0x3d6023f3590f0383ULL, 0xd29b906f305dbe53ULL, 0xea0286fcad53b5afULL, 0x457956d323db6a23ULL };
static const uint64_t SHEETS[8] = { 0xc01d4de925c57886ULL, 0x70c3d41a703b40c4ULL, 0x82458ab4778b3364ULL, 0xf8be380a962979c4ULL, 0xe5c2855d2e825748ULL, 0x267cd15cae5ff0d5ULL, 0xb87911a65d3005bdULL, 0x11b41d8b0536a095ULL };
static const char *const PIECE[4] = { "background", "line", "corner", "side" };
static const char *const SHEET[8] = { "title letters", "round buttons", "menu font", "menu cursor", "tracking arrow", "compass letters", "compass dial", "days' orbs" };

int main(int argc, char **argv) {
    if (argc < 3) { printf("test_dat.exe <ximap.dll> <game folder>\n"); return 2; }
    HMODULE m = LoadLibraryA(argv[1]);
    if (!m) { printf("no %s\n", argv[1]); return 2; }
    unsigned (*load)(const char *, int *) = (void *)GetProcAddress(m, "xm_dat_load");
    uint64_t (*hash)(int, int) = (void *)GetProcAddress(m, "xm_dat_hash");
    if (!load || !hash) { printf("the DLL has no DAT reader\n"); return 2; }
    int sheets = 0, fails = 0;
    unsigned mask = load(argv[2], &sheets);
    printf("pieces found %08x, sheets %x\n", mask, sheets);
    if (mask != 0xffffffffu || sheets != 0x1ffff) fails++;  /* (the window's 12 sheets, the points' 5: maphp, mapsg, mapat,
                                                               photobut, ustats from ROM\0\13) */
    for (int t = 0; t < 8; t++) {
        printf("type %d:", t + 1);
        for (int i = 0; i < 4; i++) printf(" %s %016llx", PIECE[i], (unsigned long long)hash(t, i));
        printf("\n");
    }
    for (int i = 0; i < 4; i++) if (hash(0, i) != TYPE1[i]) { printf("FAIL type 1 %s is not the game's\n", PIECE[i]); fails++; }
    for (int i = 0; i < 8; i++) {
        int ok = hash(-1, i) == SHEETS[i];
        printf("%s %016llx%s\n", SHEET[i], (unsigned long long)hash(-1, i), ok ? "" : "  FAIL: not the game's");
        fails += !ok;
    }
    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
