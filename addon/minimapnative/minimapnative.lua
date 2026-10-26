--[[
* minimapnative - Ashita's Minimap plugin (atom0s) drawn as part of FINAL FANTASY XI's own interface: the map sits
* in a window of the game's own kind (window type 1: its stripes, silver lines and title letters), drawn into the
* game's interface layer with the game's own textures, under every game window, in whichever window type the game is
* set to (learned from the game's own windows as it draws them, so it changes when the game's does). A larger map makes a larger window;
* its lines and title stay the size of the game's interface. With hdui loaded, the window and the map are drawn in
* HD by hdui like the rest of the interface; without it, as the game draws its windows.
* Also does what the minimapcontrol addon (onimitch, MIT) does: hides the map in menus, fights, cutscenes... and
* remembers its zoom in each zone (use one or the other).
*
*   /mmn                       opens the settings window
*   /mmn status                what minimapnative is doing
*   /mmn shape square|circle   the window's shape
*   /mmn size <n> | pad <n>    the map's size and the room around it, in the game's interface units
*   /mmn title <word>          the window's title ("none" for none)
*   /mmn radius <n> | vignette <0..1> | border <RRGGBB | off>   the map's corners, darkening and border
*   /mmn turn north | me | camera   the map north up, turned with the character, or with the camera
*   /mmn on | off              minimapnative on or off (off: the plugin draws its map itself again)
*
* Files: minimapnative-<version>.dll, mmn_*.lua; window*.bin are the game's window pieces and the way it draws its
* windows in the window type it is set to, kept once the game has drawn one, so the window is drawn at once after a
* reload (the game's own pictures: they stay on this PC).
--]]

addon.name      = 'minimapnative';
addon.author    = 'petreman';
addon.version   = '0.7.0';
addon.desc      = 'The Minimap plugin drawn as part of the game\'s interface, in a window of the game\'s own kind.';
addon.link      = '';

require 'common';
local chat     = require 'chat';
local ffi      = require 'ffi';
local struct   = require 'struct';
local settings = require 'settings';
local control  = require 'mmn_control';
local plugin   = require 'mmn_plugin';
local ui       = require 'mmn_ui';
local buttons  = require 'mmn_buttons';

ffi.cdef[[
    int mmn_install(void* dev);
    int mmn_uninstall(void);
    void mmn_config(int on, int shape, float pad, float alpha, const char* title);
    int mmn_status(double* out, int n);
    int mmn_debug_watch_files(const char* path);
    int mmn_debug_watch_sounds(const char* dir);
    void mmn_buttons(int on, int hover, int press);
    int mmn_button_rects(double* out, int n);
    int mmn_make_wav(const char* spw, const char* wav, int rate);
    int mmn_sound_click(const char* path);
    int mmn_sound_volume(int set);
    int mmn_play_sound(const char* path, float gain);
    void mmn_layout(float x, float y, float size);
    void mmn_cache(const char* dir);
    void mmn_turn(int turn, int flip);
    void mmn_style(float radius, uint32_t border, float border_w, float vignette);
]]

local defaults = T{
    on = true,
    shape = 'square',
    size = 95,                                -- the map, in the game's interface units (about 360 px at 4K)
    pad = 8,
    title = 'Map',
    radius = 0,                               -- the square map's corners (interface units)
    border = false, border_color = 'E8DCC0', border_width = 1,
    vignette = 0,                             -- darker toward the map's edge (0..1)
    turn = '',                                -- 'north', 'me' (the plugin turns it), 'camera'; '': as the plugin is set
    buttons = true,                           -- the zoom buttons under the map
    zoom_step = 0.25,                         -- how much one press zooms
    click = '',                               -- the sound a press makes: a WAV in the addon's folder ('' for none)
    hover = '',                               -- the sound when the mouse comes onto one
    sound_gain = 1,                           -- the buttons' sounds, of the game's sound-effect volume (0..1)
    sound_vol = 1,                            -- the game's volume on its click, last seen (hundredths of a dB; 1: not seen)
    x = -1, y = -1,                           -- where the map is (interface units); -1: where the plugin has it
    opacity = T{ map = 1, arrow = 1, monsters = 1, npcs = 1, players = 1 },
    show_when = T{ moving = true, during_events = false, in_combat = false, any_menu_open = false, window_open = false,
        command_menu_open = false, main_menu_open = false, map_open = false, auction_open = false, chat_expanded = false },
    default_zoom = 1,
    zoom = T{},
    imported = false,                         -- minimapcontrol's settings read once
};

local s = nil;
local lib = nil;
local dir = addon.path:gsub('[\\/]$', '');
local dllname = ('minimapnative-%s.dll'):fmt(addon.version);
local zone = nil;
local st = { cw = 0, ch = 0, bw = 0, bh = 0, found = 0, map = false, frames = 0 };
local sent = { scale = nil, x = nil, y = nil };   -- what the plugin was last told

local function say(m) print(chat.header(addon.name):append(chat.message(m))); end
local function warn(m) print(chat.header(addon.name):append(chat.error(m))); end
local function save() settings.save(); end

local function remove_old_dlls()
    local major, minor = addon.version:match('^(%d+)%.(%d+)');
    major, minor = tonumber(major) or 0, tonumber(minor) or 0;
    for mi = 0, minor do
        for pa = 0, 199 do
            local v = ('%d.%d.%d'):fmt(major, mi, pa);
            if (v ~= addon.version) then os.remove(('%s\\minimapnative-%s.dll'):fmt(dir, v)); end
        end
    end
end

local function read_status()
    if (lib == nil) then return; end
    local o = ffi.new('double[16]');
    lib.mmn_status(o, 16);                       -- (it writes no more than the room it is given)
    st.found, st.map, st.cw, st.ch, st.frames, st.bw, st.bh = o[0], o[3] > o[1], o[5], o[6], o[7], o[11], o[12];
end
local function k() return (st.cw > 0 and st.bw > 0) and st.bw / st.cw or 3.8; end

-- 'RRGGBB' or 'AARRGGBB' as ARGB (opaque when no alpha is given), or nil
local function hex_color(h)
    h = tostring(h or ''):gsub('^#', '');
    if (not h:match('^%x+$') or (#h ~= 6 and #h ~= 8)) then return nil; end
    local v = tonumber(h, 16);
    return #h == 6 and v + 0xFF000000 or v;
end

local function apply_config(alpha)
    if (lib == nil) then return; end
    lib.mmn_config(s.on and 1 or 0, s.shape == 'circle' and 1 or 0, s.pad, alpha, s.title);
    lib.mmn_layout(s.x >= 0 and s.x or 0, s.y >= 0 and s.y or 0, (s.x >= 0 and s.y >= 0) and s.size or 0);
    local bc = s.border and hex_color(s.border_color) or 0;
    lib.mmn_style(s.radius, bc or 0, s.border_width, s.vignette);
    lib.mmn_turn(s.turn == 'camera' and 1 or 0, 0);
end

-- the plugin told where the map is and how large (in screen pixels), when that changed
local function place()
    if (st.cw == 0 or not plugin.loaded()) then return; end
    if (s.turn == '') then                      -- first run: as the plugin was set
        local t = plugin.read_ini();
        s.turn = (t and t.main and tonumber(t.main.rotate_map) == 1) and 'me' or 'north'; save();
    end
    local rot = s.turn == 'me' and 1 or 0;
    if (sent.rot ~= rot) then plugin.command(('/minimap rotatemap %d'):fmt(rot)); sent.rot = rot; end
    local kk = k();
    if (s.x < 0 or s.y < 0) then                -- first run: keep the map where the plugin has it
        local t = plugin.read_ini();
        local px, py = t and t.main and tonumber(t.main.x) or 25, t and t.main and tonumber(t.main.y) or 25;
        s.x, s.y = math.floor(px / kk + 0.5), math.floor(py / kk + 0.5);
        save();
    end
    local scale = s.size * kk / plugin.MASK;
    local px, py = math.floor(s.x * kk + 0.5), math.floor(s.y * kk + 0.5);
    if (sent.scale == nil or math.abs(sent.scale - scale) > 1e-4) then
        plugin.command(('/minimap scale %.4f %.4f'):fmt(scale, scale)); sent.scale = scale;
    end
    if (sent.x ~= px or sent.y ~= py) then
        plugin.command(('/minimap pos %d %d'):fmt(px, py)); sent.x, sent.y = px, py;
    end
end

local SHAPE_BITS = { 'background', 'lines', 'corners', 'sides', 'title letters' };
local function status_lines()
    local out = {};
    if (lib == nil) then return { 'minimapnative is not running.' }; end
    if (not s.on) then out[#out + 1] = 'Off: the Minimap plugin draws its map itself.'; end
    if (not plugin.loaded()) then out[#out + 1] = 'The Minimap plugin is not loaded.'; end
    local missing = {};
    for i, n in ipairs(SHAPE_BITS) do if (bit.band(st.found, bit.lshift(1, i - 1)) == 0) then missing[#missing + 1] = n; end end
    if (#missing > 0) then
        out[#out + 1] = ('The game\'s window pieces not seen yet: %s. Open any window once (the menu, the chat log) and the map gets its window.'):fmt(table.concat(missing, ', '));
    end
    out[#out + 1] = st.map and ('The map is in the game\'s interface (%dx%d interface units, %d x %d on screen).'):fmt(st.cw, st.ch, st.bw, st.bh)
        or 'No map drawn by the plugin yet (hidden, loading, or the plugin is off).';
    out[#out + 1] = s.sound_vol <= 0 and ('The buttons\' sounds follow the game\'s sound-effect volume (%.1f dB).'):fmt(s.sound_vol / 100)
        or 'The buttons\' sounds will follow the game\'s sound-effect volume once the game plays its button click.';
    return out;
end

-- the game's folder (for its sound effects): from Ashita, or beside Ashita's own folder
local function game_dir()
    for lang = 0, 4 do
        local ok, d = pcall(ashita.fs.get_install_directory, lang, 1);
        if (ok and d ~= nil and ashita.fs.exists(d .. 'sound')) then return d:gsub('[\\/]$', ''); end
    end
    local base = AshitaCore:GetInstallPath():gsub('[\\/]$', ''):gsub('[\\/][^\\/]+$', '');
    return base .. '\\SquareEnix\\FINAL FANTASY XI';
end
-- the buttons' sounds, made once on this PC: the hover is the game's se000001 at 48 kHz (as the game plays it for
-- its round buttons); the click, if not yet chosen, the one caught earlier (sounds\\sound001.wav)
local function make_sounds()
    if (s.hover == '' and not ashita.fs.exists(dir .. '\\hover.wav')) then
        local spw = game_dir() .. '\\sound\\win\\se\\se000\\se000001.spw';
        if (ashita.fs.exists(spw) and lib.mmn_make_wav(spw, dir .. '\\hover.wav', 48000) == 0) then s.hover = 'hover.wav'; save(); end
    elseif (s.hover == '' and ashita.fs.exists(dir .. '\\hover.wav')) then s.hover = 'hover.wav'; save(); end
    if (s.click == '' and ashita.fs.exists(dir .. '\\sounds\\sound001.wav')) then
        local fi = io.open(dir .. '\\sounds\\sound001.wav', 'rb');
        local fo = fi and io.open(dir .. '\\click.wav', 'wb');
        if (fo ~= nil) then fo:write(fi:read('*a')); fo:close(); s.click = 'click.wav'; save(); end
        if (fi ~= nil) then fi:close(); end
    end
end

ashita.events.register('load', 'mmn_load', function ()
    s = settings.load(defaults);
    settings.register('settings', 'mmn_settings_update', function (n) if (n ~= nil) then s = n; sent = {}; control.resend(); end end);
    if (not s.imported) then                    -- minimapcontrol's settings for this character, if it had any
        local name = AshitaCore:GetMemoryManager():GetParty():GetMemberName(0);
        local id = AshitaCore:GetMemoryManager():GetParty():GetMemberServerId(0);
        local m = control.import(('%s\\config\\addons\\minimapcontrol\\%s_%d\\settings.lua'):fmt(AshitaCore:GetInstallPath():gsub('[\\/]$', ''), tostring(name), id or 0));
        if (m ~= nil) then
            for kk, v in pairs(m.show_when) do if (s.show_when[kk] ~= nil) then s.show_when[kk] = v; end end
            for kk, v in pairs(m.zoom) do s.zoom[kk] = v; end
            if (m.default_zoom) then s.default_zoom = m.default_zoom; end
            for _, kk in ipairs({ 'map', 'arrow', 'monsters', 'npcs', 'players' }) do if (m.opacity[kk] ~= nil) then s.opacity[kk] = m.opacity[kk]; end end
            say('Read minimapcontrol\'s settings (when the map shows, its zoom in each zone).');
        end
        s.imported = true; save();
    end
    remove_old_dlls();
    local ok, l = pcall(ffi.load, dir .. '\\' .. dllname);
    if (not ok) then warn(('minimapnative could not start: %s could not be loaded (%s).'):fmt(dllname, tostring(l))); return; end
    local r = l.mmn_install(ffi.cast('void*', AshitaCore:GetDirect3DDevice()));
    if (r ~= 0) then warn(('minimapnative could not start (error %d).'):fmt(r)); return; end
    lib = l;
    lib.mmn_cache(dir);                         -- the game's window pieces, kept from before (drawn at once)
    make_sounds();
    -- the game's sound-effect volume: read from its own plays of the click (and kept, for before it plays one)
    if (s.click ~= '') then lib.mmn_sound_click(dir .. '\\' .. s.click); end
    if (s.sound_vol <= 0) then lib.mmn_sound_volume(s.sound_vol); end
    apply_config(1);
    zone = AshitaCore:GetMemoryManager():GetParty():GetMemberZone(0);
    if (zone ~= nil and zone ~= 0) then control.zone_in(s, zone, plugin.command); end
    local mc = false;
    pcall(function () mc = AddonManager ~= nil and AddonManager:IsLoaded('minimapcontrol'); end);
    if (mc) then warn('minimapcontrol is loaded too: both would hide and show the map. Unload it (/addon unload minimapcontrol); minimapnative does what it did.'); end
    say(('minimapnative %s is on. Type /mmn for its settings.'):fmt(addon.version));
end);

ashita.events.register('unload', 'mmn_unload', function ()
    if (lib == nil) then return; end
    if (lib.mmn_uninstall() == 0) then
        say('minimapnative is off. Another addon hooked the game\'s graphics after it, so it stays in place doing nothing until it is loaded again.');
    end
    lib = nil;
    -- the plugin's own opacities back (minimapnative may have faded it out)
    local o = s.opacity;
    AshitaCore:GetPluginManager():RaiseEvent('minimap', struct.pack('Lffffff', 0x01, o.map, 0, o.arrow, o.monsters, o.npcs, o.players):totable());
end);

ashita.events.register('packet_in', 'mmn_packet_in', function (e)
    if (s == nil) then return; end
    if (e.id == control.ZONE_OUT) then
        if (control.zone_out(s, zone, plugin.read_ini)) then save(); end
    elseif (e.id == control.ZONE_IN) then
        zone = struct.unpack('H', e.data, 0x30 + 1);
        control.zone_in(s, zone, plugin.command);
    end
end);

ashita.events.register('d3d_present', 'mmn_present', function ()
    if (lib == nil or s == nil) then return; end
    read_status();
    place();
    local fade = control.update(s, ui.open[1]);
    apply_config(fade);
    buttons.update(lib, s);
    local gv = lib.mmn_sound_volume(1);
    if (gv <= 0 and gv ~= s.sound_vol) then s.sound_vol = gv; save(); end
    ui.draw({ s = s, save = save, status = st, k = k(), zone = zone, plugin = plugin, version = addon.version,
              rules = control.RULES, resend = control.resend, status_lines = status_lines, hex_color = hex_color });
end);

-- the buttons' sounds: the game's own, caught as it played them (see /mmn soundcatch), from the addon's folder
local function sound(which)
    local f = s[which];
    if (f == nil or f == '') then return; end
    local p = dir .. '\\' .. f;
    if (ashita.fs.exists(p) and lib ~= nil) then lib.mmn_play_sound(p, s.sound_gain); end   -- (at the game's volume)
end

ashita.events.register('mouse', 'mmn_mouse', function (e)
    if (lib == nil or s == nil) then return; end
    local env = { s = s, zone = zone, ini = plugin.read_ini, command = plugin.command, save = save, sound = sound };
    if (buttons.mouse(e, env)) then e.blocked = true; end
end);

ashita.events.register('command', 'mmn_command', function (e)
    local args = e.command:args();
    if (#args == 0 or (args[1]:lower() ~= '/mmn' and args[1]:lower() ~= '/minimapnative')) then return; end
    e.blocked = true;
    local c, v = (args[2] or ''):lower(), args[3];
    if (c == '') then ui.open[1] = not ui.open[1];
    elseif (c == 'status') then for _, l in ipairs(status_lines()) do say(l); end
    elseif (c == 'on' or c == 'off') then s.on = c == 'on'; save(); say(s.on and 'On.' or 'Off: the plugin draws its map itself.');
    elseif (c == 'shape' and (v == 'square' or v == 'circle')) then s.shape = v; save();
    elseif ((c == 'size' or c == 'pad') and tonumber(v)) then s[c] = math.max(c == 'size' and 40 or 0, math.floor(tonumber(v))); save();
    elseif (c == 'radius' and tonumber(v)) then s.radius = math.max(0, tonumber(v)); save();
    elseif (c == 'vignette' and tonumber(v)) then s.vignette = math.max(0, math.min(1, tonumber(v))); save();
    elseif (c == 'border' and v ~= nil) then
        if (v == 'off') then s.border = false; elseif (hex_color(v)) then s.border = true; s.border_color = v:gsub('^#', ''):upper(); end
        save();
    elseif (c == 'turn' and (v == 'north' or v == 'me' or v == 'camera')) then s.turn = v; save();
    elseif (c == 'soundlog' and lib == nil) then say('minimapnative is not running.');
    elseif (c == 'soundlog' and (v == 'on' or v == 'off')) then
        -- research: which of the game's sound files it opens (to find the sound its buttons make)
        if (v == 'on') then
            local n = lib.mmn_debug_watch_files(dir .. '\\sounds.log');
            say(('Logging the sound files the game opens to %s\\sounds.log (%d hooks). /mmn soundlog off to stop.'):fmt(dir, n));
        else lib.mmn_debug_watch_files(nil); say('Sound log off.'); end
    elseif (c == 'soundcatch' and lib == nil) then say('minimapnative is not running.');
    elseif (c == 'soundcatch' and (v == 'on' or v == 'off')) then
        -- research: every sound the game plays is written once as a WAV (to find its buttons' click)
        if (v == 'on') then
            ashita.fs.create_directory(dir .. '\\sounds');
            local r = lib.mmn_debug_watch_sounds(dir .. '\\sounds');
            say(r == 0 and ('Writing each sound the game plays to %s\\sounds (sounds.log has the times). Click one of the game\'s buttons, then /mmn soundcatch off.'):fmt(dir)
                or ('The sounds could not be watched (%d).'):fmt(r));
        else lib.mmn_debug_watch_sounds(nil); say('Sound catching off.'); end
    elseif ((c == 'click' or c == 'hover') and v ~= nil) then
        if (v == 'none') then s[c] = ''; save(); say(('No %s sound.'):fmt(c));
        else
            local from = ('%s\\sounds\\%s.wav'):fmt(dir, v:gsub('%.wav$', ''));
            local fi = io.open(from, 'rb');
            if (fi == nil) then say(('No %s.'):fmt(from));
            else
                local data = fi:read('*a'); fi:close();
                local fo = io.open(('%s\\%s.wav'):fmt(dir, c), 'wb');
                if (fo ~= nil) then fo:write(data); fo:close(); s[c] = c .. '.wav'; save();
                    if (c == 'click') then lib.mmn_sound_click(dir .. '\\click.wav'); end
                    sound(c); say(('The buttons\' %s sound is that one.'):fmt(c)); end
            end
        end
    elseif (c == 'buttons' and (v == 'on' or v == 'off')) then s.buttons = v == 'on'; save();
    elseif (c == 'title' and v ~= nil) then s.title = v == 'none' and '' or table.concat(args, ' ', 3):gsub('[^%a ]', ''); save();
    else say('/mmn, /mmn status, /mmn on | off, /mmn shape square | circle, /mmn size <n>, /mmn pad <n>, /mmn title <word> | none, /mmn radius <n>, /mmn vignette <0..1>, /mmn border <RRGGBB> | off, /mmn turn north | me | camera, /mmn buttons on | off, /mmn click <soundNNN> | none, /mmn hover <soundNNN> | none, /mmn soundcatch on | off'); end
end);
