--[[
* ximap - the DLL's exports the addon calls, declared once for both loaders. Ashita: ffi.cdef(cdef.text), then ffi.load.
* Windower (plain Lua 5.1, no ffi): cdef.signatures() makes each declaration a signature for the DLL's Lua module, whose
* one caller calls any of them (dll/windower/lua_module.c). Every argument is four bytes and every result an int, an
* unsigned, a float or nothing (the module needs that; tests/test_native.lua checks each declaration against the C).
* Plain Lua 5.1.
--]]

local cdef = {};

cdef.text = [[
    int mmn_install(void* dev);
    int mmn_uninstall(void);
    void mmn_config(int on, float pad, float alpha, const char* title);
    int mmn_status(double* out, int n);
    void mmn_buttons(int on, int hover, int press);
    int mmn_button_rects(double* out, int n);
    int mmn_make_wav(const char* spw, const char* wav, int rate);
    int mmn_sound_volume(int set);
    int mmn_play_sound(const char* path, float gain, int click);
    int mmn_sound_last(double* out, int n);
    int mmn_restacks(void);
    void mmn_zone_name(const char* s);
    void mmn_zone_pad(float p);
    void mmn_zone_wrap(int on);
    void mmn_marks(float dot, float outline, float arrow);
    void mmn_dot_kinds(int on, uint32_t monsters, uint32_t npcs, uint32_t players);
    void mmn_target_kind(int k);
    int mmn_marks_mine(void);
    void mmn_player_arrow(int game);
    void mmn_hd_pack(const char* path);
    void mmn_weather(int on);
    int mmn_weather_now(void);
    void mmn_label_forget(void);
    void mmn_zoning(int on);
    void mmn_black(int on);
    int mmn_trace(const char* path, int frames);
    int mmn_zonetrace(const char* path, int now);
    void mmn_gdip_stats(double* out);
    int mmn_hd_read(void);
    void mmn_effect_restart(void);
    void mmn_view_zoom(float kz);
    void mmn_zooms(float zs, float zb, float zp);
    void mmn_big(int on, float x, float y, float size, float kz, float alpha, float radius);
    void mmn_big_grid(int on);
    void mmn_big_turn(int camera);
    void mmn_big_style(int band, int border, float vignette);
    void mmn_big_marks(float dot, float outline, float arrow);
    void mmn_moon(int on, int pct, int waxing);
    void mmn_prof(int on);
    int mmn_effect_length(void);
    int mmn_effect_info(double* out, int n);
    int mmn_hdui_version(char* out, int n);
    int mmn_prof_read(double* out, int n);
    void mmn_effect(int on, int want);
    float mmn_effect_step(void);
    void mmn_layout(float x, float y, float size);
    void mmn_layout_height(float h);
    void mmn_pads(float l, float t, float r, float b, float under);
    unsigned mmn_dat_load(const char* ffxi, int* sheets);
    void mmn_button_cursor(int which);
    void mmn_compass(int on, float letters, float tracker);
    void mmn_label(int on);
    void mmn_text_size(float k);
    void mmn_window_alpha(float a);
    void mmn_replace(int on, int snap);
    float mmn_compass_seen(void);
    int mmn_placed(double* out, int n);
    void mmn_track_name(const char* name);
    void mmn_track(int on, float u, float v, uint32_t colour);
    void mmn_target(int on, float u, float v, float size);
    void mmn_points(int n, const float* uv, const int* icon, float k);
    void mmn_big_points(float k);
    int mmn_points_state(void);
    void mmn_points_alpha(float a);
    void mmn_points_debug(double* out);
    int mmn_map_follow(uintptr_t obj, int map);
    int mmn_map_point(double* out, int n);
    void mmn_empty(int on, float x, float y, float heading, int turn);
    void mmn_empty_dots(int n, const float* uv, const int* kind, float am, float an, float ap);
    void mmn_empty_alpha(float a, float arrow);
    int mmn_gm_player(double* out, int n);
    int mmn_gm_load(const char* ffxi, int fid);
    void mmn_gm(int on, float u, float v, float k);
    void mmn_gm_overlays(const char* list);
    float mmn_zoom_c(void);
    unsigned mmn_mem_find(const char* pat, int off);
    int mmn_mem_read(unsigned addr, void* out, int n);
    int mmn_game_config(int id);
    void mmn_alive(void);
    void mmn_own(int on);
    int mmn_click_save(const char* path);
    void mmn_trusts(int on, uint32_t rgb, float alpha, int n, const float* uv);
    void mmn_turn(int turn);
    void mmn_style(float radius, uint32_t border, float border_w, float vignette);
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
