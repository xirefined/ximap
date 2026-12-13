--[[
* ximap - the game's own map (its map screen's), drawn where no other map is: which map the player is on, as the
* game's compass has it, its picture (one of the game's files) and its fit (yalms to the picture). Plain Lua 5.1 and
* ffi-free beyond the buffer the loader gives; shared by both loaders. The DLL's side: dll/gamemap.h.
--]]

local gm = {};

local N = 13;
local RETRY = 10;                                -- (seconds before a picture that could not be read now is asked again)
-- pictures that would not load: { why, at } by file. why -1: none (no such picture, or not one read here: not asked
-- again until the overlays change); -2: not now (the file locked, memory or its texture not had: asked again after RETRY)
local failed = {};
gm.state = 'none';                               -- ('none': no map here, or its key item not held; 'loading'; 'failed'; 'ready')
gm.failed = nil;                                 -- (while 'failed': { file, why })
gm.loading_since = nil;                          -- (while 'loading': since when, os.clock())
-- the fit of the map the player is on (its record's), whether or not its picture is drawn: the squares the game names
-- there (A-O, 1-15) for the grid in a zone whose map you lack. nil: no map here
local grid = {};
gm.grid = nil;

-- the map's fit (yalms to the picture) and the player's place on it, from its record (the game's: px = round(0.2 scale
-- x + 0.5) - offx, py = -round(0.2 scale y + 0.5) - offy, in a 512-pixel picture)
local function fit(t, x, y)
    local k = 0.2 * t.scale / 512;
    local f = t.fit;
    f.a, f.b, f.c, f.d = k, (0.5 - t.offx) / 512, -k, (-0.5 - t.offy) / 512;
    t.u, t.v, t.k = f.a * x + f.b, f.c * y + f.d, k;
end

-- the map the player is on now, or nil (no map in this zone, its key item not held, or its picture not loaded):
-- { map, zone, scale, offx, offy, file, key, px, py, x, y, fit = { a, b, c, d }, u, v, k }. lib: the DLL; out: a
-- double[13] buffer; ffxi: the game's folder; has_key(id): whether the player holds key item id. Asked from the time
-- the player is in a zone, before the map shows, so its picture is read by then (the DLL makes it off the game's thread
-- and puts it in over a few frames). While a picture of the zone is being made, the last one drawn of the same zone
-- (another floor's) stays, the player placed on it by its own fit: no grid between them
-- (two tables, filled each frame: nothing made a frame for the collector)
local c = { fit = {} };
local last = { fit = {} };                       -- (the last picture drawn: its record, kept)
function gm.update(lib, out, ffxi, has_key)
    gm.failed = nil;
    local state = 'none';
    if (lib.xm_gm_player(out, N) == 0 or out[0] == 0) then gm.cur, gm.state, gm.loading_since, gm.grid, gm.map_now = nil, state, nil, nil, nil; return nil; end
    c.map, c.zone, c.scale, c.offx, c.offy, c.file, c.key = out[2], out[3], out[4], out[5], out[6], out[7], out[8];
    gm.map_now = c.map;                          -- (the map the player is on, its picture held or not: the map points' map)
    c.px, c.py, c.x, c.y = out[9], out[10], out[11], out[12];
    fit(c, c.x, c.y); grid.a, grid.b, grid.c, grid.d = c.fit.a, c.fit.b, c.fit.c, c.fit.d; gm.grid = grid;
    if (c.key ~= 0 and not has_key(c.key)) then gm.cur, gm.state, gm.loading_since = nil, state, nil; return nil; end
    local fl = failed[c.file];
    local r = (fl ~= nil and (fl.why == -1 or os.clock() - fl.at < RETRY)) and fl.why or lib.xm_gm_load(ffxi, c.file);
    if (r < 0) then
        if (fl == nil or fl.why ~= r or os.clock() - fl.at >= RETRY) then failed[c.file] = { why = r, at = os.clock() }; end
        gm.failed = { file = c.file, why = r };
        gm.cur, gm.state, gm.loading_since = nil, 'failed', nil;
        return nil;
    end
    failed[c.file] = nil;
    if (r == 0) then                             -- (its picture being made, off the game's thread)
        if (gm.state ~= 'loading') then gm.loading_since = os.clock(); end
        gm.state = 'loading';
        if (last.file ~= nil and last.zone == c.zone and last.file ~= c.file) then   -- (another floor's, kept meanwhile)
            fit(last, c.x, c.y); last.x, last.y = c.x, c.y;
            gm.cur = last;
            return last;
        end
        gm.cur = nil;
        return nil;
    end
    fit(c, c.x, c.y);
    for kk, v in pairs(c) do if (kk ~= 'fit') then last[kk] = v; end end
    gm.cur, gm.state, gm.loading_since = c, 'ready', nil;
    return c;
end
-- every picture asked again (the overlays changed: one that was none may be there now)
function gm.forget()
    failed = {}; last.file = nil;
end

-- Pivot's overlays (its pivot.ini's text): their folders, the first the one Pivot tries first ([overlays] 0, 1, ...),
-- under its root_path; joined by '|' for the DLL (xm_gm_overlays). nil text: none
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

-- VanaCore's own overlays ([pivot] enabled, rootfolder, [pivot.order] 0, 1, ...: folders under rootfolder, or absolute
-- paths; catseyexi last when rootfolder has it), as pivot_overlays gives them; get: vana.config.get, base: VanaCore's
-- folder (rootfolder's is relative to it). '' when it is off
function gm.vana_overlays(get, base)
    local function val(sec, key) local ok, v = pcall(get, sec, key); return ok and v ~= nil and tostring(v) or nil; end
    if (val('pivot', 'enabled') ~= '1' and val('pivot', 'enabled') ~= 'true') then return ''; end
    local root = val('pivot', 'rootfolder') or 'pivot';
    local function abs(p) return (p:match('^%a:[\\/]') or p:match('^[\\/][\\/]')) and p or nil; end
    root = abs(root) or (base:gsub('[\\/]$', '') .. '\\' .. root);
    local out, cats = {}, false;
    for i = 0, 63 do
        local o = val('pivot.order', tostring(i));
        if (o ~= nil and o ~= '') then
            out[#out + 1] = abs(o) or (root .. '\\' .. o);
            if (o:lower() == 'catseyexi') then cats = true; end
        end
    end
    if (not cats) then out[#out + 1] = root .. '\\catseyexi'; end   -- (a folder the DLL doesn't find is passed over)
    return table.concat(out, '|');
end

-- the grid square the game names for a map pixel ("M-5"), as its compass line does
function gm.square(px, py)
    local col, row = math.floor((px - 16) / 32), math.floor((py - 16) / 32) + 1;
    if (col < 0 or col > 25 or row < 1) then return nil; end
    return ('%s-%d'):format(string.char(65 + col), row);
end

return gm;
