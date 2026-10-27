--[[
* minimapnative - the Minimap plugin (atom0s): its settings file, and the commands that change it.
* The plugin keeps working out the map; minimapnative draws it, and tells the plugin where it is and how large
* (through its own commands) so its mouse wheel zoom covers it.
--]]

require 'common';

local plugin = T{};

local install = AshitaCore:GetInstallPath():gsub('[\\/]$', '');
plugin.ini = install .. '\\config\\minimap\\minimap.ini';
plugin.MASK = 200;                           -- the mask size of the plugin's stock themes: its map is MASK * scale pixels

function plugin.loaded()
    local ok, r = pcall(function () return AshitaCore:GetPluginManager():IsLoaded('minimap'); end);
    return ok and r == true;
end

function plugin.command(s)
    AshitaCore:GetChatManager():QueueCommand(1, s);
end

-- minimap.ini as { section = { key = value } } (strings), or nil. Read at most every half second (the mouse wheel
-- asks on every step); the plugin writes the file when it is told a zoom, and reading it then can fail ("Permission
-- denied", the wheel turned fast): the last copy read is given instead
local ini_last, ini_at = nil, -1;
function plugin.read_ini()
    if (ini_last ~= nil and os.clock() - ini_at < 0.5) then return ini_last; end
    local ok, t = pcall(function ()
        local f = io.open(plugin.ini, 'r');
        if (f == nil) then return nil; end
        local t, sec = T{}, nil;
        local ok, err = pcall(function ()
            for line in f:lines() do
                local s = line:match('^%s*%[([^%]]+)%]');
                if (s ~= nil) then sec = s:lower(); t[sec] = t[sec] or T{};
                elseif (sec ~= nil and not line:match('^%s*;')) then
                    local k, v = line:match('^%s*([%w_%.]+)%s*=%s*(.-)%s*$');
                    if (k ~= nil) then t[sec][k:lower()] = v; end
                end
            end
        end);
        f:close();
        if (not ok) then error(err); end
        return t;
    end);
    if (ok and t ~= nil) then ini_last, ini_at = t, os.clock(); return t; end
    return ini_last;
end
-- (the next read_ini reads the file again: after something here changed the plugin's settings)
function plugin.ini_changed() ini_at = -1; end

return plugin;
