/* --- the game's own options (its Config menu), read through its function for them, as Ashita's config addon does
 * (found by its code: mov ecx, [the config object]; test ecx, ecx; ...; call <get>; ret): 164 is Windows > Shared >
 * Window Effect (0 on, the game's default; 1 off). The same on both loaders (Windower's addons cannot call the game).
 *   xm_game_config(id)  the option's value; -1 when the function is not found or the game has no config yet */
typedef int32_t(__cdecl *gc_get_t)(int32_t);
EXPORT int xm_game_config(int id) {
    static gc_get_t get; static int looked;
    if (!looked) {
        looked = 1;
        /* (the same function is there twice, calling another: this one, the first, is followed by its twin) */
        const uint8_t *p = game_find("8B 0D ?? ?? ?? ?? 85 C9 74 ?? 8B 44 24 04 50 E8 ?? ?? ?? ?? C3 83 C8 FF C3 90 90 90 90 90 90 90 8B 0D");
        get = p ? (gc_get_t)p : NULL;
    }
    return get ? get(id) : -1;
}
