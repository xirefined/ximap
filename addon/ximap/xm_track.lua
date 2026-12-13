--[[
* ximap - the tracked target (the game's Wide Scan track) on the map, as the compass shows it.
*
* The target: the game's track packets (incoming 0x0F5: its position X at 0x04, height at 0x08, Y at 0x0C, its index at
* 0x12), and its live position from the entity list while it is near. Tracking ends with the game's cancel (outgoing
* 0x0F6), a zone change, or no word of it for 3 seconds.
*
* Where it is on the map: the Minimap plugin keeps the player at its map's middle, and the DLL knows the map point
* there (xm_map_point). As the player moves, that point against the player's position (X east, Y north, the ground)
* gives the map's scale and place: u = a * x + b, v = c * y + d (the map is north up, the same scale both ways, its
* signs as they come), fitted to the points seen, kept for the zone; another zone or map (keyed by both: a new zone's
* map can come in the old one's texture, reused) or points that no longer fit start it again.
*
* Shared by both loaders (plain Lua 5.1): the game through xm_game, its memory through xm_mem (the DLL), packets
* through xm_bytes.
--]]

local mem = require 'xm_mem';
local game = require 'xm_game';
local bytes = require 'xm_bytes';

local track = { index = nil, x = nil, y = nil, heard = 0, names = {} };   -- names: from the Wide Scan list, by index


-- The game's map points (home points, survival guides, zone changes, ...): its map screen's own list, 640 records of
-- 20 bytes in 20 blocks (word id, word type (0..11: Home Point, Telepoint, Survival Guide, Waypoint, Beginner,
-- ZoneChange, Atmos, Up, Down, Atmos(S), Eschan Portal, Ethereal Ingress), word zone, byte map (the map of the zone it
-- is on: the game's map screen shows only the points of the map it shows), byte (its bit in its type's registration
-- mask), int x, int y in thousandths of a yalm, then its height). Read from the game's own file (the DLL:
-- xm_points_words, gamemap.h), every zone's from the start. If that can't be read: from the game's memory, where its map
-- object (a single one the game keeps at a global, found by the code that makes it: mov eax, [global]; ...; push 0xA54
-- (its size)) holds it at +0x6BC while its map screen is open; at +0x102 the map of the zone it shows. The game's label
-- table gives each type its icon number, 0x0C to 0x13, which the DLL draws as the map screen does (dll/xm/pins.c).
-- (its code looked for every 5 s, at most 3 times a session: code a game update changed is not found by more looks)
local mp_pts = { g = nil, labels = nil, looked = -10, tries = 0, read = -10, key = nil, list = {} };
local TYPE_ICON = { [0] = 0x0C, 0x0C, 0x0D, 0x13, 0x10, 0x0E, 0x0F, 0x11, 0x12, 0x0F, 0x13, 0x13 };   -- (as the game's table has them)
-- The list is the same for every zone (all of them, 20 blocks of 32 records, from the game's files), but the game
-- loads it only for its map screen and drops it after: so each block is kept as the game is seen to have it (+0x6B8:
-- the blocks it has), in track.points_file, and the map points come from that copy: seen once on the map screen, any
-- zone's show from then on. The copy: its 32-bit words (w[0] on), as the game's memory has them.
local NBLK, BLK = 20, 0x280;
local NW = NBLK * BLK / 4;
local cache = { w = {}, mask = 0, loaded = false };
for i = 0, NW - 1 do cache.w[i] = 0; end
-- the list from the game's file, through the DLL (once read, the memory's copy is not used); looked for again every 5 s
-- until it is (the DLL knows the game's folder only once the window's pieces are read)
local file = { ok = false, tried = -10 };
local fbuf = nil;
local function file_take(lib)
    if (file.ok or lib == nil or lib.xm_points_words == nil or os.clock() - file.tried < 5) then return file.ok; end
    file.tried = os.clock();
    fbuf = fbuf or mem.buf('u', 256);
    local mask = lib.xm_points_words(fbuf, 0, 0);
    if (mask == 0) then return false; end
    for o = 0, NW - 1, 256 do
        local k = math.min(256, NW - o);
        lib.xm_points_words(fbuf, k, o);
        for i = 0, k - 1 do cache.w[o + i] = fbuf[i]; end
    end
    cache.mask, cache.loaded, file.ok = mask, true, true;
    mp_pts.key = nil;                                -- (the list made again from it)
    return true;
end
-- record i of the copy: id, type, zone, map, its byte after, x, y (thousandths of a yalm)
local function s32(v) return v >= 2147483648 and v - 4294967296 or v; end
local function record(i)
    local w0, w1 = cache.w[i * 5], cache.w[i * 5 + 1];
    return w0 % 65536, math.floor(w0 / 65536), w1 % 65536, math.floor(w1 / 65536) % 256, math.floor(w1 / 16777216),
        s32(cache.w[i * 5 + 2]), s32(cache.w[i * 5 + 3]);
end
local function cache_load()
    cache.loaded = true;
    local f = track.points_file and io.open(track.points_file, 'rb');
    if (f == nil) then return; end
    local d = f:read('*a'); f:close();
    if (#d ~= 4 + NBLK * BLK) then return; end
    cache.mask = bytes.u32(d, 0);
    for i = 0, NW - 1 do cache.w[i] = bytes.u32(d, 4 + i * 4); end
end
local function cache_save()
    local f = track.points_file and io.open(track.points_file, 'wb');
    if (f == nil) then return; end
    local out, ch = {}, string.char;
    local function word(v) return ch(v % 256, math.floor(v / 256) % 256, math.floor(v / 65536) % 256, math.floor(v / 16777216) % 256); end
    out[1] = word(cache.mask);
    for i = 0, NW - 1 do out[#out + 1] = word(cache.w[i]); end
    f:write(table.concat(out)); f:close();
end
-- the game's blocks it has now, copied (only those not kept yet: the list does not change)
local function cache_take(obj)
    local tab, have = mem.u32(obj + 0x6BC), mem.u32(obj + 0x6B8);
    if (tab == 0 or have == 0) then return false; end
    local got = false;
    for i = 0, NBLK - 1 do
        local bitv = 2 ^ i;
        if (math.floor(have / bitv) % 2 == 1 and math.floor(cache.mask / bitv) % 2 == 0) then
            if (mem.words(tab + i * BLK, BLK / 4, cache.w, i * BLK / 4) == 1) then cache.mask = cache.mask + bitv; got = true; end
        end
    end
    if (got) then cache_save(); end
    return got;
end
local dll = nil;                                     -- (the DLL, as track.update has it)
-- Which points the game's map screen shows unregistered (it makes them flash): the registration bits the server sends,
-- in a block its code hands out (mov al, [flags]; and al, 8; neg al; sbb eax, eax; and eax, block; ret: the block, or
-- none until the server has sent it), each kind's bits at its offset and the record's own byte the bit (FFXiMain, the
-- checks its map screen calls for kinds 0-3, 9 and 10; the other kinds are always registered). With no block yet, every
-- point of those kinds counts as unregistered, as the game's own check has it.
local REG_AT = { [0] = 0x00, [1] = 0x30, [2] = 0x10, [3] = 0x20, [9] = 0x34, [10] = 0x38 };
local function unregistered(t, bit)
    local at = REG_AT[t];
    if (at == nil) then return false; end
    if (mp_pts.reg == nil or mp_pts.regflags == nil) then return false; end   -- (the block's code not found: none flash)
    if (math.floor(mem.u8(mp_pts.regflags) / 8) % 2 == 0) then return true; end
    local w = mem.u32(mp_pts.reg + at + math.floor(bit / 32) * 4);
    return math.floor(w / 2 ^ (bit % 32)) % 2 == 0;
end
-- the points of the zone, on its map map (nil: every map of it), each { x, y, icon, unregistered }
local function points_read(zone, map)
    if (mp_pts.g == nil and mp_pts.tries < 3 and os.clock() - mp_pts.looked > 5 and mem.ready()) then
        mp_pts.looked = os.clock(); mp_pts.tries = mp_pts.tries + 1;
        local a = mem.find('A1????????33DB3BC3752568540A0000', 0);
        if (a ~= 0) then mp_pts.g = mem.u32(a + 1); end
        local l = mem.find('8B3CD5????????EB08', 0);   -- (mov edi, [type * 8 + labels + 4])
        if (l ~= 0) then mp_pts.labels = mem.u32(l + 3) - 4; end
        local r = mem.find('A0????????2408F6D81BC025????????C3', 0);
        if (r ~= 0) then mp_pts.regflags, mp_pts.reg = mem.u32(r + 1), mem.u32(r + 12); end
    end
    if (zone == nil) then return {}; end
    local from_file = file_take(dll);
    if (not cache.loaded) then cache_load(); end
    local obj = (not from_file and mp_pts.g ~= nil) and mem.u32(mp_pts.g) or 0;
    local key = ('%s:%s'):format(tostring(zone), tostring(map));
    if (key == mp_pts.key and os.clock() - mp_pts.read < 2) then return mp_pts.list; end
    if (obj ~= 0) then cache_take(obj); end
    mp_pts.key, mp_pts.read, mp_pts.list = key, os.clock(), {};
    if (cache.mask == 0) then return mp_pts.list; end
    -- the zone's records on the map shown (the game's map screen shows those of its map only: another map's lie where
    -- they are in the zone, over this one's picture where they don't belong); every map's when it isn't known
    for i = 0, NBLK * 32 - 1 do
        local _, t, z, m, bit, x, y = record(i);
        if (z == zone and (map == nil or m == map)) then
            local icon = TYPE_ICON[t];
            if (mp_pts.labels ~= nil and t < 12) then icon = mem.u8(mp_pts.labels + t * 8); end
            if (icon ~= nil and icon >= 0x0C and icon <= 0x13) then
                mp_pts.list[#mp_pts.list + 1] = { x * 0.001, y * 0.001, icon, unregistered(t, bit) };
            end
        end
    end
    return mp_pts.list;
end
local pts_uv, pts_icon = nil, nil;               -- (the DLL's arrays, made with the first frame)
track._points_read, track._mp_pts, track._points_cache, track._points_file = points_read, mp_pts, cache, file   -- (for the test)
track._use_dll = function (l) dll = l; end                                                                   -- (for the test)
-- the game's map screen open (menu: the game's window with the cursor, 'map' or 'map' and a digit): the game's list of
-- map points kept as it has it (the minimap, hidden meanwhile, reads nothing then); true when blocks were added
local watch_at = -10;
function track.points_watch(menu)
    if (not (menu or ''):match('^map%d?$') or os.clock() - watch_at < 0.5) then return false; end
    watch_at = os.clock();
    if (mp_pts.g == nil) then points_read(nil); end
    if (mp_pts.g == nil or file.ok or file_take(dll)) then return false; end   -- (read from the game's file, or now: nothing to keep)
    if (not cache.loaded) then cache_load(); end
    local obj = mem.u32(mp_pts.g);
    mp_pts.seen = ('%s: object %08X, +6B8 %08X, table %08X'):format(menu, obj, obj ~= 0 and mem.u32(obj + 0x6B8) or 0,
        obj ~= 0 and mem.u32(obj + 0x6BC) or 0);   -- (for the diagnosis)
    if (obj == 0 or not cache_take(obj)) then return false; end
    mp_pts.key = nil;                                    -- (the list read again)
    return true;
end
-- the game's map screen open: its marker for the player kept where the player is (the game sets it only as it opens;
-- the DLL calls the game's own code for it, on the map object found above). Only on the player's own map: the one the
-- screen shows as it opens from the menu (Commands > Map: the player's), noted then with the zone, and followed while
-- the screen still shows that one in that zone; not a map opened from the region map (another zone's, maybe), nor the
-- region map or Wide Scan's list. menu: the game's window with the cursor (the map screen: 'map', or 'map' and a
-- digit), was: the one before it
local follow = { open = false, ok = false, zone = nil, map = nil };
function track.map_follow(lib, zone, menu, was)
    if (not (menu or ''):match('^map%d?$')) then follow.open = false; return; end
    if (mp_pts.g == nil) then points_read(nil); end      -- (finds the global, now and then)
    if (mp_pts.g == nil or zone == nil) then return; end
    local obj = mem.u32(mp_pts.g);
    if (obj == 0) then return; end
    local map = mem.i32(obj + 0xFC);
    if (not follow.open) then                            -- (just opened: the player's map, unless from the region map)
        local w = was or '';
        follow.open, follow.zone, follow.map = true, zone, map;
        follow.ok = w:match('cnqframe') == nil and w:match('region') == nil;
    end
    if (not follow.ok or follow.zone ~= zone or follow.map ~= map) then return; end
    lib.xm_map_follow(obj, map, mp_pts.g);              -- (the global: the DLL checks it still holds obj)
end
track._follow = follow   -- (for the test)
track.unload = function () end

local QUIET = 3;                                     -- (seconds without word of the target: no longer tracked; the game
                                                     -- sends it about every 0.4 s while it tracks, and no word when it stops)
local N = 60;                                        -- (the points kept to fit)

-- the fit: per zone and map ('zone:texture id'), the points seen and the mapping
local fit = { map = nil, pts = {}, a = nil, b = nil, c = nil, d = nil };
local mp = nil;                                      -- (the DLL's map point, a buffer made with the first frame)

local function player()
    local me = game.me();
    if (me == nil) then return nil; end
    local x, y = game.pos(me);
    return x, y;
end

-- least squares, same scale both ways: u = su * s * x + b, v = sv * s * y + d, for the signs su, sv; the best of the four
local function solve(pts)
    local n = #pts;
    if (n < 2) then return nil; end
    local mx, my, mu, mv = 0, 0, 0, 0;
    for _, p in ipairs(pts) do mx = mx + p[1] / n; my = my + p[2] / n; mu = mu + p[3] / n; mv = mv + p[4] / n; end
    local sxx, syy, sxu, syv = 0, 0, 0, 0;
    for _, p in ipairs(pts) do
        local dx, dy = p[1] - mx, p[2] - my;
        sxx = sxx + dx * dx; syy = syy + dy * dy; sxu = sxu + dx * (p[3] - mu); syv = syv + dy * (p[4] - mv);
    end
    if (sxx + syy < 25) then return nil; end         -- (moved too little to tell: five yalms or so)
    local best = nil;
    for _, su in ipairs({ 1, -1 }) do for _, sv in ipairs({ 1, -1 }) do
        local s = (su * sxu + sv * syv) / (sxx + syy);
        if (s > 0) then
            local err = 0;
            for _, p in ipairs(pts) do
                local eu = mu + su * s * (p[1] - mx) - p[3]; local ev = mv + sv * s * (p[2] - my) - p[4];
                err = err + eu * eu + ev * ev;
            end
            if (best == nil or err < best.err) then best = { err = err, a = su * s, b = mu - su * s * mx, c = sv * s, d = mv - sv * s * my }; end
        end
    end end
    return best;
end

-- (a diagnosis) each step of the map points' reading (points_read), written to path: what was found, the map object, the records of the zone
function track.points_dump(lib, path, zone)
    local o = {};
    local function w(...) o[#o + 1] = string.format(...); end
    if (mp_pts.g == nil) then mp_pts.tries = 0; mp_pts.looked = -10; points_read(nil); end
    w('zone %s  fit %s  player map (dll) %s', tostring(zone), tostring(fit.a ~= nil), tostring(mp ~= nil and mp[0] ~= 0 and mp[3] or nil));
    local x, y = player(); w('player %s %s', tostring(x), tostring(y));
    w('global %s  labels %s', mp_pts.g and ('%08X'):format(mp_pts.g) or 'NOT FOUND', mp_pts.labels and ('%08X'):format(mp_pts.labels) or 'NOT FOUND');
    if (lib ~= nil) then local st = lib.xm_points_state(); w('dll: %d points, sheets loaded %X', math.floor(st / 64), st % 64); end
    w('from the game\'s file: %s; map shown %s', file.ok and ('yes, blocks %X'):format(cache.mask) or 'no', tostring(track.points_map));
    w('list: %d points for %s, made %.1f s ago; Mog House %s, map_points %s', #mp_pts.list, tostring(mp_pts.key), os.clock() - (mp_pts.read or 0), tostring(track.mog), tostring(track.points_on));
    if (lib ~= nil and lib.xm_points_debug ~= nil) then
        local d = mem.buf('d', 12); lib.xm_points_debug(d);
        w('dll drawing: %d calls (last %d frames ago), last drew %d, past the crop %d, no icon %d; first at %.1f %.1f (map middle %.1f %.1f), its map point %.4f %.4f',
            d[0], d[8], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[9], d[10]);
    end
    if (mp ~= nil) then w('player map point %.4f %.4f; fit %s', mp[1], mp[2], fit.a and ('%.6f %.4f %.6f %.4f'):format(fit.a, fit.b, fit.c, fit.d) or 'none'); end
    w('registration bits: %s', mp_pts.reg and ('%08X (flags %08X: %s)'):format(mp_pts.reg, mp_pts.regflags, math.floor(mem.u8(mp_pts.regflags) / 8) % 2 == 1 and 'from the server' or 'not yet sent') or 'NOT FOUND');
    for i, p in ipairs(mp_pts.list) do w('  point %d: %.1f %.1f icon %d%s -> %s', i, p[1], p[2], p[3], p[4] and ' unregistered' or '', fit.a and ('%.4f %.4f'):format(fit.a * p[1] + fit.b, fit.c * p[2] + fit.d) or '?'); end
    if (not cache.loaded) then cache_load(); end
    w('kept: blocks %X in %s', cache.mask, tostring(track.points_file));
    w('last on the map screen: %s', mp_pts.seen or 'not seen open this session');
    if (mp_pts.labels ~= nil) then
        local t = {};
        for i = 0, 11 do t[#t + 1] = ('%02X'):format(mem.u8(mp_pts.labels + i * 8)); end
        w('label icons %s', table.concat(t, ' '));
    end
    if (mp_pts.g ~= nil) then
        local obj = mem.u32(mp_pts.g);
        w('object %08X', obj);
        if (obj ~= 0) then
            local tab = mem.u32(obj + 0x6BC);
            w('+FC %d  +100 %d  +102 %d  +6B8 %08X  table %08X', mem.i32(obj + 0xFC), mem.u16(obj + 0x100),
                mem.u16(obj + 0x102), mem.u32(obj + 0x6B8), tab);
            if (tab ~= 0) then cache_take(obj); end
        end
    end
    -- the kept copy's records: the zone's, and how many each zone has
    local n, zones = 0, {};
    for i = 0, NBLK * 32 - 1 do
        local id, t, z, map, arg, rx, ry = record(i);
        if (id ~= 0 or z ~= 0) then n = n + 1; zones[z] = (zones[z] or 0) + 1; end
        if (z == zone and (id ~= 0 or z ~= 0)) then
            w('  %3d: id %d type %d zone %d map %d arg %d x %d y %d', i, id, t, z, map, arg, rx, ry);
        end
    end
    local zl = {};
    for z, c in pairs(zones) do zl[#zl + 1] = ('%d:%d'):format(z, c); end
    table.sort(zl);
    w('%d records kept; by zone %s', n, table.concat(zl, ' '));
    local f = io.open(path, 'w');
    if (f == nil) then return nil; end
    f:write(table.concat(o, '\n'), '\n'); f:close();
    return o;
end
-- a place (yalms) as a map point, by the fit (the empty map's own, or the one learned), or nil until there is one
function track.map_uv(x, y)
    if (fit.a == nil or x == nil or y == nil) then return nil; end
    return fit.a * x + fit.b, fit.c * y + fit.d;
end
-- once a frame: the fit fed and checked; s: settings (the fits kept per zone), zone
function track.update(lib, s, zone)
    dll = lib;
    if (mp == nil) then mp = mem.buf('d', 4); pts_uv, pts_icon = mem.buf('f', 128), mem.buf('i', 64); end
    lib.xm_map_point(mp, 4);
    if (mp[0] == 0) then return; end
    local x, y = player();
    if (x == nil) then return; end
    local u, v, map = mp[1], mp[2], mp[3];
    local key = ('%s:%s'):format(tostring(zone), tostring(map));
    if (track.exact ~= nil) then                     -- (the empty map: its mapping known, not learned, nor kept for the zone)
        fit.map = key; fit.pts = {};
        fit.a, fit.b, fit.c, fit.d = track.exact.a, track.exact.b, track.exact.c, track.exact.d;
    elseif (key ~= fit.map) then                     -- another zone or map: what was kept for the zone, if it still fits
        fit.map = key; fit.pts = {}; fit.a = nil;
        local k = zone and s.track_fit and s.track_fit[tostring(zone)];
        if (k ~= nil and math.abs(k.a * x + k.b - u) < 0.01 and math.abs(k.c * y + k.d - v) < 0.01) then
            fit.a, fit.b, fit.c, fit.d = k.a, k.b, k.c, k.d;
        end
    end
    local last = fit.pts[#fit.pts];
    if (track.exact == nil and (last == nil or (x - last[1]) ^ 2 + (y - last[2]) ^ 2 > 1)) then
        fit.pts[#fit.pts + 1] = { x, y, u, v };
        if (#fit.pts > N) then table.remove(fit.pts, 1); end
        local f = solve(fit.pts);
        if (f ~= nil and f.err / #fit.pts < 2e-5) then   -- (each point within about 0.004 of the map: it fits)
            fit.a, fit.b, fit.c, fit.d = f.a, f.b, f.c, f.d;
            if (zone ~= nil) then
                s.track_fit = s.track_fit or {};
                s.track_fit[tostring(zone)] = { a = f.a, b = f.b, c = f.c, d = f.d };
                track.dirty = true;                  -- (saved by the addon now and then)
            end
        end
    end
    -- the current target (not me), placed as the tracked one: the game's field cursor over it on the maps
    local ti = (s.target_mark ~= false and fit.a ~= nil) and game.target() or nil;
    local gx, gy = nil, nil;
    if (ti ~= nil and ti ~= game.me()) then gx, gy = game.pos(ti); end
    local marked = gx ~= nil and (gx ~= 0 or gy ~= 0);
    if (marked) then
        lib.xm_target(1, fit.a * gx + fit.b, fit.c * gy + fit.d, s.target_size or 1);
    else
        lib.xm_target(0, 0, 0, 1);
    end
    -- the tracked target's map point to the DLL; none while it is the target too (its cursor marks it, not both
    -- arrows over each other)
    local on = track.index ~= nil and fit.a ~= nil and os.clock() - track.heard < QUIET and not (marked and ti == track.index);
    if (on) then
        local tx, ty = track.x, track.y;
        local ex, ey = game.pos(track.index);
        if (ex ~= nil and game.drawn(track.index) and (ex ~= 0 or ey ~= 0)) then tx, ty = ex, ey; end   -- (near: live)
        lib.xm_track(1, fit.a * tx + fit.b, fit.c * ty + fit.d, s.track_color or 0xc02080f0);
    else
        lib.xm_track(0, 0, 0, 0);
    end
    -- the game's map points, placed as the target is; none in the Mog House (its zone is the town's, and so were the points:
    -- the town's home points and guides, scattered over the empty map where the compass has only the Moogle)
    track.points_on = s.map_points;
    local list = (s.map_points ~= false and fit.a ~= nil and not track.mog) and points_read(zone, track.points_map) or {};
    local n = math.min(#list, 64);
    for i = 1, n do
        local p = list[i];
        pts_uv[2 * i - 2], pts_uv[2 * i - 1], pts_icon[i - 1] = fit.a * p[1] + fit.b, fit.c * p[2] + fit.d, p[3] + (p[4] and 0x100 or 0);
    end
    lib.xm_points(n, pts_uv, pts_icon, s.points_size or 1);
    lib.xm_points_alpha(s.points_opacity or 1);
    local nm = track.index ~= nil and track.name(track.index) or '';
    -- (its distance, ximap's own: from where the game draws it while it is near (live), else from where its track says
    -- it is (the game's track packets, about every 0.4 s); the same on both loaders)
    local d = '';
    if (s.track_distance ~= false and track.index ~= nil and os.clock() - track.heard < QUIET) then
        local me = game.me();
        local px, py, pz = nil, nil, nil;
        if (me ~= nil) then px, py, pz = game.pos(me); end
        local tx, ty, tz = track.x, track.y, track.z;
        if (game.drawn(track.index)) then
            local ex, ey, ez = game.pos(track.index);
            if (ex ~= nil and (ex ~= 0 or ey ~= 0)) then tx, ty, tz = ex, ey, ez; end
        end
        if (px ~= nil and tx ~= nil) then
            local dz = (pz ~= nil and tz ~= nil) and (pz - tz) or 0;
            d = ('%.2f'):format(math.sqrt((px - tx) ^ 2 + (py - ty) ^ 2 + dz ^ 2));
        end
    end
    if (nm ~= '' and d ~= '' and s.track_distance ~= false) then nm = nm .. '  ' .. d; end
    lib.xm_track_name(nm);
end

-- the zone's entities' names by index, from the game's files (its npc list), read once a zone, when first needed
local zone_names, zone_names_of = {}, nil;
local function zone_name(index)
    local zone = game.zone();
    if (zone == nil or zone == 0) then return nil; end
    if (zone_names_of ~= zone) then
        zone_names, zone_names_of = game.npc_names(zone) or {}, zone;
    end
    return zone_names[index];
end

-- the target's name: from the entity list, as the Wide Scan list gave it, or from the zone's list in the game's files
-- (a target tracked from before the addon loaded, far away)
-- a name as the game's lists keep it (Wide Scan's, the zone's: "HugeHornet", "Goblin_Smithy"), as it shows it
local function spaced(n)
    if (n == nil) then return nil; end
    return (n:gsub('_', ' '):gsub('(%l)(%u)', '%1 %2'));
end
track._spaced = spaced   -- (for the test)
function track.name(index)
    local n = game.name(index);
    local function real(x) return type(x) == 'string' and x ~= '' and x:lower() ~= 'none' and x or nil; end   -- ("none": an empty slot)
    return real(n) or spaced(real(track.names[index])) or spaced(real(zone_name(index))) or '';
end

-- the game's track packets, and its Wide Scan list (0x0F4: an entry's index at 0x04, its name at 0x0C, 16 bytes).
-- e: { id, size, data } (data the packet's bytes, its header too, as both loaders give them)
function track.packet_in(e)
    if (e.id == 0x0F4 and e.size >= 0x1C) then
        local idx = bytes.u16(e.data, 0x04);
        local nm = bytes.str(e.data, 0x0C, 16);
        if (nm ~= '') then track.names[idx] = nm; end
    end
    if (e.id == 0x0F5 and e.size >= 0x18) then
        track.x = bytes.f32(e.data, 0x04);
        track.z = bytes.f32(e.data, 0x08);
        track.y = bytes.f32(e.data, 0x0C);
        track.index = bytes.u16(e.data, 0x12);
        track.heard = os.clock();
    elseif (e.id == 0x00A or e.id == 0x00B) then     -- (zoning)
        track.index = nil; track.names = {};
    end
end
function track.packet_out(e)
    if (e.id == 0x0F6) then track.index = nil; end   -- (the game's track cancelled)
end

return track;
