--[[
* ximap - the game's own map (its map screen's), drawn where no other map is: which map the player is on, as the
* game's compass has it, its picture (one of the game's files) and its fit (yalms to the picture). Plain Lua 5.1 and
* ffi-free beyond the buffer the loader gives; shared by both loaders. The DLL's side: dll/gamemap.h.
--]]

local gm = {};

local N = 13;
local failed = {};                               -- (pictures that would not load: not asked again)

-- the map the player is on now, or nil (no map in this zone, its key item not held, or its picture not loaded):
-- { map, zone, scale, offx, offy, file, key, px, py, x, y, fit = { a, b, c, d }, u, v, k }. lib: the DLL; out: a
-- double[13] buffer; ffxi: the game's folder; has_key(id): whether the player holds key item id
-- (one table, filled each frame: nothing made a frame for the collector)
local c = { fit = {} };
function gm.update(lib, out, ffxi, has_key)
    if (lib.mmn_gm_player(out, N) == 0 or out[0] == 0) then gm.cur = nil; return nil; end
    c.map, c.zone, c.scale, c.offx, c.offy, c.file, c.key = out[2], out[3], out[4], out[5], out[6], out[7], out[8];
    c.px, c.py, c.x, c.y = out[9], out[10], out[11], out[12];
    if (c.key ~= 0 and not has_key(c.key)) then gm.cur = nil; return nil; end
    local r = failed[c.file] and -1 or lib.mmn_gm_load(ffxi, c.file);
    if (r < 0) then failed[c.file] = true; end
    if (r ~= 1) then gm.cur = nil; return nil; end   -- (0: its picture being made, off the game's thread)
    -- (the game's: px = round(0.2 scale x + 0.5) - offx, py = -round(0.2 scale y + 0.5) - offy, in a 512-pixel picture)
    local k = 0.2 * c.scale / 512;
    local f = c.fit;
    f.a, f.b, f.c, f.d = k, (0.5 - c.offx) / 512, -k, (-0.5 - c.offy) / 512;
    c.u, c.v, c.k = f.a * c.x + f.b, f.c * c.y + f.d, k;
    gm.cur = c;
    return c;
end

-- Pivot's overlays (its pivot.ini's text): their folders, the first the one Pivot tries first ([overlays] 0, 1, ...),
-- under its root_path; joined by '|' for the DLL (mmn_gm_overlays). nil text: none
function gm.pivot_overlays(text, default_root)
    if (text == nil) then return ''; end
    local root, sec, over = default_root, nil, {};
    for line in text:gmatch('[^\r\n]+') do
        local h = line:match('^%s*%[(.-)%]%s*$');
        if (h ~= nil) then sec = h:lower();
        else
            local k, v = line:match('^%s*([^;=][^=]-)%s*=%s*(.-)%s*$');
            if (k ~= nil and sec == 'settings' and k:lower() == 'root_path' and v ~= '') then root = v; end
            if (k ~= nil and sec == 'overlays' and tonumber(k) ~= nil and v ~= '') then over[#over + 1] = { tonumber(k), v }; end
        end
    end
    table.sort(over, function (a, b) return a[1] < b[1]; end);
    local out = {};
    for _, o in ipairs(over) do out[#out + 1] = (root or '') .. '\\' .. o[2]; end
    return table.concat(out, '|');
end

-- the grid square the game names for a map pixel ("M-5"), as its compass line does
function gm.square(px, py)
    local col, row = math.floor((px - 16) / 32), math.floor((py - 16) / 32) + 1;
    if (col < 0 or col > 25 or row < 1) then return nil; end
    return ('%s-%d'):format(string.char(65 + col), row);
end

return gm;
