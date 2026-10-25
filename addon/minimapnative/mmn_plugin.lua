--[[
* minimapnative - the Minimap plugin (atom0s): its settings file, its themes, and the commands that change it.
* The plugin keeps drawing the map; minimapnative tells it where and how large, through its own commands.
--]]

require 'common';

local plugin = T{};

local install = AshitaCore:GetInstallPath():gsub('[\\/]$', '');
plugin.ini = install .. '\\config\\minimap\\minimap.ini';
plugin.themes = install .. '\\config\\minimap\\themes\\';
plugin.MASK = 200;                           -- the masks' size (themes\mask_*.png): the map is MASK * scale pixels

local MARK = '.minimapnative';               -- in each theme folder minimapnative writes

function plugin.loaded()
    local ok, r = pcall(function () return AshitaCore:GetPluginManager():IsLoaded('minimap'); end);
    return ok and r == true;
end

function plugin.command(s)
    AshitaCore:GetChatManager():QueueCommand(1, s);
end

-- minimap.ini as { section = { key = value } } (strings), or nil
function plugin.read_ini()
    local f = io.open(plugin.ini, 'r');
    if (f == nil) then return nil; end
    local t, sec = T{}, nil;
    for line in f:lines() do
        local s = line:match('^%s*%[([^%]]+)%]');
        if (s ~= nil) then sec = s:lower(); t[sec] = t[sec] or T{};
        elseif (sec ~= nil and not line:match('^%s*;')) then
            local k, v = line:match('^%s*([%w_%.]+)%s*=%s*(.-)%s*$');
            if (k ~= nil) then t[sec][k:lower()] = v; end
        end
    end
    f:close();
    return t;
end

function plugin.theme()
    local t = plugin.read_ini();
    return t and t.theme and t.theme.name or nil;
end

local function copy(from, to)
    local f = io.open(from, 'rb');
    if (f == nil) then return false; end
    local data = f:read('*a'); f:close();
    local g = io.open(to, 'wb');
    if (g == nil) then return false; end
    g:write(data); g:close();
    return true;
end

local INI = [[
;---------------------------------------------------------------------------------------------------
; minimapnative_%s: written by the minimapnative addon. The map shows through the mask; the frame is
; empty (minimapnative draws the game's own kind of window around the map). The arrow and dots are
; the plugin's own, copied from its 'circle' theme.
;---------------------------------------------------------------------------------------------------

[arrow]
w = %.1f
h = %.1f

[entity]
w = %.1f
h = %.1f

[entity.target]
w = %.1f
h = %.1f

[frame]
w = %d.0
h = %d.0
p = 0.0

[mask]
w = %d.0
h = %d.0
]];

-- PNG width and height, from its header
local function png_size(path)
    local f = io.open(path, 'rb');
    if (f == nil) then return nil; end
    local h = f:read(24); f:close();
    if (h == nil or #h < 24) then return nil; end
    local function be(i) return h:byte(i) * 16777216 + h:byte(i + 1) * 65536 + h:byte(i + 2) * 256 + h:byte(i + 3); end
    return be(17), be(21);
end

-- the two themes (minimapnative_square, minimapnative_circle): written when missing or when they are ours. Returns
-- nil, or why they could not be.
function plugin.install_themes(addon_dir)
    local stock = plugin.themes .. 'circle\\';
    for _, shape in ipairs({ 'square', 'circle' }) do
        local dir = plugin.themes .. 'minimapnative_' .. shape;
        if (ashita.fs.exists(dir) and not ashita.fs.exists(dir .. '\\' .. MARK)) then
            return ('%s is not minimapnative\'s; it was left alone.'):fmt(dir);
        end
        if (not ashita.fs.exists(dir)) then ashita.fs.create_directory(dir); end
        local ok = copy(addon_dir .. '\\themes\\mask_' .. shape .. '.png', dir .. '\\mask.png')
               and copy(addon_dir .. '\\themes\\frame.png', dir .. '\\frame.png');
        for _, n in ipairs({ 'arrow', 'entity', 'target' }) do ok = ok and copy(stock .. n .. '.png', dir .. '\\' .. n .. '.png'); end
        if (not ok) then return ('the files for %s could not be written (is the plugin\'s own circle theme there?).'):fmt(dir); end
        local aw, ah = png_size(dir .. '\\arrow.png');
        local ew, eh = png_size(dir .. '\\entity.png');
        local tw, th = png_size(dir .. '\\target.png');
        local f = io.open(dir .. '\\theme.ini', 'w');
        if (f == nil) then return 'theme.ini could not be written.'; end
        f:write(INI:fmt(shape, aw or 18, ah or 22, ew or 4, eh or 4, tw or 12, th or 12, plugin.MASK, plugin.MASK, plugin.MASK, plugin.MASK));
        f:close();
        local m = io.open(dir .. '\\' .. MARK, 'w');
        if (m ~= nil) then m:write('written by the minimapnative addon; rewritten by it\n'); m:close(); end
    end
    return nil;
end

-- Switching the plugin's theme: it reads its theme when it loads and writes its settings when it unloads, so it is
-- unloaded first, its settings file changed, then loaded again (only when asked, from the settings window).
plugin.switching = nil;                      -- { name = theme, step = 'unload' | 'load', t = os.clock() }

function plugin.switch_theme(name)
    if (plugin.switching ~= nil) then return; end
    plugin.switching = { name = name, step = 'unload', t = os.clock() };
    plugin.command('/unload minimap');
end

local function set_theme_in_ini(name)
    local f = io.open(plugin.ini, 'r');
    if (f == nil) then return false; end
    local lines, sec, done = {}, nil, false;
    for line in f:lines() do
        local s = line:match('^%s*%[([^%]]+)%]');
        if (s ~= nil) then sec = s:lower(); end
        if (sec == 'theme' and not done and line:match('^%s*name%s*=')) then line = 'name =' .. name; done = true; end
        lines[#lines + 1] = line;
    end
    f:close();
    if (not done) then lines[#lines + 1] = '[theme]'; lines[#lines + 1] = 'name =' .. name; end
    local g = io.open(plugin.ini, 'w');
    if (g == nil) then return false; end
    g:write(table.concat(lines, '\n') .. '\n'); g:close();
    return true;
end

-- once a frame; returns a message when a switch finished or failed
function plugin.update()
    local s = plugin.switching;
    if (s == nil) then return nil; end
    if (s.step == 'unload') then
        if (not plugin.loaded()) then
            local ok = set_theme_in_ini(s.name);
            s.step = 'load'; s.t = os.clock();
            plugin.command('/load minimap');
            if (not ok) then plugin.switching = nil; return 'The Minimap plugin\'s settings file could not be changed.'; end
        elseif (os.clock() - s.t > 5) then
            plugin.switching = nil; return 'The Minimap plugin did not unload; its theme was not changed.';
        end
    elseif (s.step == 'load') then
        if (plugin.loaded()) then plugin.switching = nil; return ('The Minimap plugin now uses %s.'):fmt(s.name); end
        if (os.clock() - s.t > 5) then plugin.switching = nil; return 'The Minimap plugin did not load again: type /load minimap.'; end
    end
    return nil;
end

return plugin;
