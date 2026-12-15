/* --- the game's own options (its Config menu), read through its function for them, as Ashita's config addon does
 * (found by its code: mov ecx, [the config object]; test ecx, ecx; ...; call <get>; ret): 164 is Windows > Shared >
 * Window Effect (0 on, the game's default; 1 off); 18 is Window Type (0 to 7: the type less one). The game's code, so called on the game's thread only: on Ashita the
 * addon asks on it; on Windower (its Lua on a thread of its own) each id asked is read at a Present, once a second, and
 * the addon gets the value last read (-1 until the first).
 *   xm_game_config(id)  the option's value; -1 when the function is not found or the game has no config yet */
typedef int32_t(__cdecl *gc_get_t)(int32_t);
static int gc_get(int id) {
    static gc_get_t get; static int looked;
    if (!looked) {
        looked = 1;
        /* (the same function is there twice, calling another: this one, the first, is followed by its twin) */
        const uint8_t *p = game_find("8B 0D ?? ?? ?? ?? 85 C9 74 ?? 8B 44 24 04 50 E8 ?? ?? ?? ?? C3 83 C8 FF C3 90 90 90 90 90 90 90 8B 0D");
        get = p ? (gc_get_t)p : NULL;
    }
    return get ? get(id) : -1;
}
#ifdef XM_WINDOWER
#define GC_IDS 8
static volatile int g_gc_id[GC_IDS], g_gc_val[GC_IDS], g_gc_new;   /* (the ids asked (0 none), their values as last read) */
EXPORT int xm_game_config(int id) {
    for (int i = 0; i < GC_IDS; i++) if (g_gc_id[i] == id) return g_gc_val[i];
    for (int i = 0; i < GC_IDS; i++) if (!g_gc_id[i]) { g_gc_val[i] = -1; MemoryBarrier(); g_gc_id[i] = id; g_gc_new = 1; break; }
    return -1;
}
static void gc_present(void) {
    static DWORD at;
    if (!g_gc_new && GetTickCount() - at < 1000) return;
    at = GetTickCount(); g_gc_new = 0;
    for (int i = 0; i < GC_IDS && g_gc_id[i]; i++) g_gc_val[i] = gc_get(g_gc_id[i]);
}
#else
EXPORT int xm_game_config(int id) { return gc_get(id); }
static void gc_present(void) {}
#endif
