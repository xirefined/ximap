/* --- the game's memory, read for the addon -------------------------------------------------------------------------
 * The addon's Lua finds a few things in the game's code and reads them (which window of the game's is in front, the
 * map screen's map points, ...). Ashita lets an addon do that (ashita.memory); Windower does not, so the DLL does it
 * for both, one way (addon/ximap/mmn_mem.lua):
 *   mmn_mem_find(pat, off)    the address of the first match of pat in FFXiMain.dll's image (hex bytes, ?? any; spaces
 *                             or none, as Ashita's patterns), plus off; 0 none
 *   mmn_mem_read(addr, out, n) n bytes at addr into out (any buffer) (1 read, 0 not readable: out left as it was) */
EXPORT unsigned mmn_mem_find(const char *pat, int off) {
    if (!pat) return 0;
    char sp[256]; int k = 0;                     /* (spaced as game_find reads it: two characters a byte) */
    for (const char *c = pat; *c && k < (int)sizeof sp - 4; ) {
        if (*c == ' ') { c++; continue; }
        if (!c[1]) break;
        sp[k++] = c[0]; sp[k++] = c[1]; sp[k++] = ' '; c += 2;
    }
    sp[k] = 0;
    const uint8_t *at = game_find(sp);
    return at ? (unsigned)(uintptr_t)(at + off) : 0;
}
EXPORT int mmn_mem_read(unsigned addr, void *out, int n) {
    const void *p = (const void *)(uintptr_t)addr;
    if (!addr || !out || n <= 0 || IsBadReadPtr(p, (UINT_PTR)n)) return 0;
    memcpy(out, p, (size_t)n);
    return 1;
}
