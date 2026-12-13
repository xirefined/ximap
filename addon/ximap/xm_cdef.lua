--[[
* ximap - the DLL's exports the addon calls, declared once for both loaders. Ashita: ffi.cdef(cdef.text), then ffi.load.
* Windower (plain Lua 5.1, no ffi): cdef.signatures() makes each declaration a signature for the DLL's Lua module, whose
* one caller calls any of them (dll/windower/lua_module.c). Every argument is four bytes and every result an int, an
* unsigned, a float or nothing (the module needs that; tests/test_native.lua checks each declaration against the C).
* Plain Lua 5.1.
--]]

local cdef = {};

cdef.text = [[
    int xm_install(void* dev);
    int xm_uninstall(void);
    int xm_uninstall_later(void);
    void xm_config(int on, float pad, float alpha, const char* title);
    int xm_status(double* out, int n);
    void xm_buttons(int on, int hover, int press);
    int xm_button_rects(double* out, int n);
    int xm_make_wav(const char* spw, const char* wav, int rate);
    int xm_sound_volume(int set);
    int xm_game_registry(const char* name);
    int xm_play_sound(const char* path, float gain, int click);
    int xm_sound_last(double* out, int n);
    int xm_restacks(void);
    void xm_zone_name(const char* s);
    void xm_zone_pad(float p);
    void xm_zone_wrap(int on);
    void xm_marks(float dot, float outline, float arrow);
    void xm_dot_kinds(int on, uint32_t monsters, uint32_t npcs, uint32_t players);
    void xm_target_kind(int k);
    int xm_marks_mine(void);
    void xm_player_arrow(int game);
    void xm_hd_pack(const char* path);
    void xm_weather(int on);
    int xm_weather_now(void);
    void xm_label_forget(void);
    void xm_zoning(int on);
    void xm_black(int on);
    int xm_trace(const char* path, int frames);
    int xm_zonetrace(const char* path, int now);
    void xm_gdip_stats(double* out);
    int xm_hd_read(void);
    int xm_anim_read(int a, double* out, int n);
    void xm_effect_restart(void);
    void xm_view_zoom(float kz);
    void xm_zooms(float zs, float zb, float zp);
    void xm_big(int on, float x, float y, float size, float kz, float alpha, float radius);
    void xm_big_grid(int on);
    void xm_big_turn(int camera);
    void xm_big_style(int band, int border, float vignette);
    void xm_big_marks(float dot, float outline, float arrow);
    void xm_moon(int on, int pct, int waxing);
    void xm_prof(int on);
    int xm_effect_length(void);
    int xm_effect_info(double* out, int n);
    int xm_xh_version(char* out, int n);
    int xm_prof_read(double* out, int n);
    int xm_render_fresh(void);
    void xm_effect(int on, int want);
    float xm_effect_step(void);
    void xm_layout(float x, float y, float size);
    void xm_layout_height(float h);
    void xm_pads(float l, float t, float r, float b, float under);
    unsigned xm_dat_load(const char* ffxi, int* sheets);
    void xm_button_cursor(int which);
    void xm_compass(int on, float letters, float tracker);
    void xm_label(int on);
    void xm_text_size(float k);
    void xm_window_alpha(float a);
    void xm_replace(int on, int snap);
    float xm_compass_seen(void);
    int xm_placed(double* out, int n);
    void xm_track_name(const char* name);
    void xm_track(int on, float u, float v, uint32_t colour);
    void xm_target(int on, float u, float v, float size);
    void xm_points(int n, const float* uv, const int* icon, float k);
    int xm_points_words(uint32_t* out, int n, int from);
    void xm_big_points(float k);
    int xm_points_state(void);
    void xm_points_alpha(float a);
    void xm_points_debug(double* out);
    int xm_map_follow(uintptr_t obj, int map, uintptr_t at);
    int xm_map_point(double* out, int n);
    void xm_empty(int on, float x, float y, float heading, int turn);
    void xm_empty_dots(int n, const float* uv, const int* kind, float am, float an, float ap);
    void xm_empty_alpha(float a, float arrow);
    void xm_empty_fit(int map, float a, float b, float c, float d);
    int xm_gm_player(double* out, int n);
    int xm_gm_load(const char* ffxi, int fid);
    void xm_gm(int on, float u, float v, float k, int fid);
    void xm_gm_overlays(const char* list);
    float xm_zoom_c(void);
    unsigned xm_mem_find(const char* pat, int off);
    int xm_mem_read(unsigned addr, void* out, int n);
    int xm_game_config(int id);
    void xm_alive(void);
    void xm_own(int on);
    int xm_click_save(const char* path);
    void xm_trusts(int on, uint32_t rgb, float alpha, int n, const float* uv);
    void xm_turn(int turn);
    void xm_style(float radius, uint32_t border, float border_w, float vignette);
]];

-- a C type as the module takes it: i an integer, f a float, s a string, b a buffer (any array), p a pointer; nil not
-- one it can take
local function arg_kind(t)
    t = t:gsub('^%s+', ''):gsub('%s+$', ''):gsub('^const%s+', ''):gsub('%s+', ' '):gsub(' %*', '*');
    if (t == 'int' or t == 'unsigned' or t == 'unsigned int' or t == 'uint32_t' or t == 'int32_t' or t == 'uintptr_t' or t == 'short'
        or t == 'DWORD' or t == 'BOOL') then return 'i'; end
    if (t == 'float') then return 'f'; end
    if (t == 'char*') then return 's'; end   -- (const char*: a string in; char*: a buffer out, told apart below)
    if (t == 'void*') then return 'p'; end
    if (t:match('^%a[%w_]*%*$')) then return 'b'; end
    return nil;
end
local RESULT = { void = 'v', int = 'i', unsigned = 'u', float = 'f', short = 'i', DWORD = 'u', BOOL = 'i' };

-- { name = signature } for every declaration (Windower's module: bind(name, signature)); error names the one it cannot
function cdef.signatures(text)
    local out = {};
    for line in (text or cdef.text):gmatch('[^\n]+') do
        local ret, name, args = line:match('^%s*([%w_]+)%s+([%w_]+)%((.-)%);%s*$');
        if (name ~= nil) then
            local sig = RESULT[ret];
            if (sig == nil) then error(('cdef: %s returns %s'):format(name, ret)); end
            if (args ~= 'void' and args ~= '') then
                for a in (args .. ','):gmatch('([^,]+),') do
                    local ty = a:gsub('[%w_]+%s*$', '');   -- (its name dropped)
                    local k = arg_kind(ty);
                    if (k == 's' and not ty:match('const')) then k = 'b'; end
                    if (k == nil) then error(('cdef: %s takes %s'):format(name, a)); end
                    sig = sig .. k;
                end
            end
            out[name] = sig;
        end
    end
    return out;
end

return cdef;
