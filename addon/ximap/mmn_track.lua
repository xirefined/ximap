--[[
* ximap - the tracked target (the game's Wide Scan track) on the map, as the compass shows it.
*
* The target: the game's track packets (incoming 0x0F5: its position X at 0x04, height at 0x08, Y at 0x0C, its index at
* 0x12), and its live position from the entity list while it is near. Tracking ends with the game's cancel (outgoing
* 0x0F6), a zone change, or no word of it for 3 seconds.
*
* Where it is on the map: the Minimap plugin keeps the player at its map's middle, and the DLL knows the map point
* there (mmn_map_point). As the player moves, that point against the player's position (X east, Y north, the ground)
* gives the map's scale and place: u = a * x + b, v = c * y + d (the map is north up, the same scale both ways, its
* signs as they come), fitted to the points seen, kept for the zone; another zone or map (keyed by both: a new zone's
* map can come in the old one's texture, reused) or points that no longer fit start it again.
--]]

require 'common';
local ffi = require 'ffi';
local struct = require 'struct';

local track = T{ index = nil, x = nil, y = nil, heard = 0, names = {} };   -- names: from the Wide Scan list, by index

-- the distance to it, measured by xirange (0.2.0 on): its shared block Local\xirange_<pid> (96 bytes: track_req at 52,
-- written here, the index it is about to measure, 0 none; xirange answers track_index at 56 and track_text at 68, and
-- counts frame at 12; seq at 8 odd while it writes; its magic at 0, its layout's version (1) at 4). Opened when first
-- found, looked for again every second until then; the handle closed once mapped (the view keeps the block open), the
-- view let go when it is not xirange's (or not that layout), and at unload.
pcall(ffi.cdef, [[
    void* OpenFileMappingA(uint32_t access, int inherit, const char* name);
    void* MapViewOfFile(void* h, uint32_t access, uint32_t hi, uint32_t lo, size_t n);
    int UnmapViewOfFile(const void* p);
    int CloseHandle(void* h);
    uint32_t GetCurrentProcessId(void);
]]);
local xr = { p = nil, view = nil, looked = -10, frame = nil, seen = 0 };
local function xr_block()
    if (xr.p ~= nil) then return xr.p; end
    if (os.clock() - xr.looked < 1) then return nil; end
    xr.looked = os.clock();
    pcall(function ()
        local k = ffi.load('kernel32');
        local h = k.OpenFileMappingA(0x0006, 0, ('Local\\xirange_%d'):fmt(k.GetCurrentProcessId()));   -- (read, write)
        if (h == nil) then return; end
        local v = k.MapViewOfFile(h, 0x0006, 0, 0, 96);
        k.CloseHandle(h);
        if (v == nil) then return; end
        local u = ffi.cast('uint32_t*', v);
        if (u[0] == 0x474E5258 and u[1] == 1) then xr.p, xr.view = ffi.cast('uint8_t*', v), v; else k.UnmapViewOfFile(v); end
    end);
    return xr.p;
end
-- the tracked entity's distance as xirange gives it ("" when there is none, it is not current, or xirange stopped)
local function xr_distance(index)
    local p = xr_block();
    if (p == nil) then return ''; end
    local u = ffi.cast('uint32_t*', p);
    u[13] = index or 0;                                  -- (track_req)
    if (index == nil) then return ''; end
    local f = u[3];
    if (f ~= xr.frame) then xr.frame = f; xr.seen = os.clock(); end
    if (os.clock() - xr.seen > 0.5) then return ''; end  -- (stale: xirange stopped)
    for _ = 1, 3 do                                      -- (its seqlock: equal and even before and after)
        local a = u[2];
        if (a % 2 == 0) then
            local i, t = u[14], ffi.string(p + 68, 24);
            if (u[2] == a) then return i == index and (t:match('^[^%z]*') or '') or ''; end
        end
    end
    return '';
end
track._xr, track._distance = xr, xr_distance   -- (for the test)

-- The game's map points (home points, survival guides, zone changes, ...): its map screen's own list, read from the
-- game's memory. Its map object is a single one the game keeps at a global (found by the code that makes it: mov eax,
-- [global]; ...; push 0xA54 (its size)); at +0x6BC, 640 records of 20 bytes (word id, word type (0..11: Home Point,
-- Telepoint, Survival Guide, Waypoint, Beginner, ZoneChange, Atmos, Up, Down, Atmos(S), Eschan Portal, ...), word zone,
-- byte map, byte, int x, int y in thousandths of a yalm); at +0x102 the map of the zone it shows (the player's). The
-- game's label table gives each type its icon number; 0x0C to 0x0F are the menu sheet's maphp, mapsg, mapat, sndgls.
-- (its code looked for every 5 s, at most 3 times a session: code a game update changed is not found by more looks)
local mp_pts = { g = nil, labels = nil, looked = -10, tries = 0, read = -10, key = nil, list = {} };
local TYPE_ICON = { [0] = 0x0C, 0x0C, 0x0D, 0x13, 0x10, 0x0E, 0x0F, 0x11, 0x12, 0x0F, 0x13, 0x13 };   -- (as the game's table has them)
-- The list is the same for every zone (all of them, 20 blocks of 32 records, from the game's files), but the game
-- loads it only for its map screen and drops it after: so each block is kept as the game is seen to have it (+0x6B8:
-- the blocks it has), in track.points_file, and the map points come from that copy: seen once on the map screen, any
-- zone's show from then on.
local NBLK, BLK = 20, 0x280;
local cache = { raw = ffi.new('uint8_t[?]', NBLK * BLK), mask = 0, loaded = false };
local function cache_load()
    cache.loaded = true;
    local f = track.points_file and io.open(track.points_file, 'rb');
    if (f == nil) then return; end
    local d = f:read('*a'); f:close();
    if (#d ~= 4 + NBLK * BLK) then return; end
    cache.mask = d:byte(1) + d:byte(2) * 256 + d:byte(3) * 65536 + d:byte(4) * 16777216;
    ffi.copy(cache.raw, d:sub(5), NBLK * BLK);
end
local function cache_save()
    local f = track.points_file and io.open(track.points_file, 'wb');
    if (f == nil) then return; end
    local m = cache.mask;
    f:write(string.char(m % 256, math.floor(m / 256) % 256, math.floor(m / 65536) % 256, math.floor(m / 16777216) % 256));
    f:write(ffi.string(cache.raw, NBLK * BLK)); f:close();
end
-- the game's blocks it has now, copied (only those not kept yet: the list does not change)
local function cache_take(obj)
    local tab, have = ashita.memory.read_uint32(obj + 0x6BC), ashita.memory.read_uint32(obj + 0x6B8);
    if (tab == 0 or have == 0) then return false; end
    local got = false;
    local w = ffi.cast('uint32_t*', cache.raw);
    for i = 0, NBLK - 1 do
        local bitv = 2 ^ i;
        if (math.floor(have / bitv) % 2 == 1 and math.floor(cache.mask / bitv) % 2 == 0) then
            for j = 0, BLK / 4 - 1 do w[(i * BLK) / 4 + j] = ashita.memory.read_uint32(tab + i * BLK + j * 4); end
            cache.mask = cache.mask + bitv; got = true;
        end
    end
    if (got) then cache_save(); end
    return got;
end
local function points_read(zone)
    if (mp_pts.g == nil and mp_pts.tries < 3 and os.clock() - mp_pts.looked > 5) then
        mp_pts.looked = os.clock(); mp_pts.tries = mp_pts.tries + 1;
        local a = ashita.memory.find('FFXiMain.dll', 0, 'A1????????33DB3BC3752568540A0000', 0, 0);
        if (a ~= nil and a ~= 0) then mp_pts.g = ashita.memory.read_uint32(a + 1); end
        local l = ashita.memory.find('FFXiMain.dll', 0, '8B3CD5????????EB08', 0, 0);   -- (mov edi, [type * 8 + labels + 4])
        if (l ~= nil and l ~= 0) then mp_pts.labels = ashita.memory.read_uint32(l + 3) - 4; end
    end
    if (zone == nil) then return {}; end
    if (not cache.loaded) then cache_load(); end
    local obj = mp_pts.g ~= nil and ashita.memory.read_uint32(mp_pts.g) or 0;
    local key = tostring(zone);
    if (key == mp_pts.key and os.clock() - mp_pts.read < 2) then return mp_pts.list; end
    if (obj ~= 0) then cache_take(obj); end
    mp_pts.key, mp_pts.read, mp_pts.list = key, os.clock(), {};
    if (cache.mask == 0) then return mp_pts.list; end
    -- the zone's records, of every map of it: the player's map is not known with the map screen closed, and another
    -- map's points lie where they are in the zone, past this map's edge or off the crop
    local r16, r32 = ffi.cast('uint16_t*', cache.raw), ffi.cast('int32_t*', cache.raw);
    for i = 0, NBLK * 32 - 1 do
        if (r16[i * 10 + 2] == zone) then
            local t = r16[i * 10 + 1];
            local icon = TYPE_ICON[t];
            if (mp_pts.labels ~= nil and t < 12) then icon = ashita.memory.read_uint8(mp_pts.labels + t * 8); end
            if (icon ~= nil and icon >= 0x0C and icon <= 0x0F) then
                mp_pts.list[#mp_pts.list + 1] = { r32[i * 5 + 2] * 0.001, r32[i * 5 + 3] * 0.001, icon - 0x0C };
            end
        end
    end
    return mp_pts.list;
end
local pts_uv, pts_icon = ffi.new('float[128]'), ffi.new('int[64]');
track._points_read, track._mp_pts, track._points_cache = points_read, mp_pts, cache   -- (for the test)
-- the game's map screen open (menu: the game's window with the cursor, 'map' or 'map' and a digit): the game's list of
-- map points kept as it has it (the minimap, hidden meanwhile, reads nothing then); true when blocks were added
local watch_at = -10;
function track.points_watch(menu)
    if (not (menu or ''):match('^map%d?$') or os.clock() - watch_at < 0.5) then return false; end
    watch_at = os.clock();
    if (mp_pts.g == nil) then points_read(nil); end
    if (mp_pts.g == nil) then return false; end
    if (not cache.loaded) then cache_load(); end
    local obj = ashita.memory.read_uint32(mp_pts.g);
    mp_pts.seen = ('%s: object %08X, +6B8 %08X, table %08X'):fmt(menu, obj, obj ~= 0 and ashita.memory.read_uint32(obj + 0x6B8) or 0,
        obj ~= 0 and ashita.memory.read_uint32(obj + 0x6BC) or 0);   -- (for the diagnosis)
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
    local obj = ashita.memory.read_uint32(mp_pts.g);
    if (obj == 0) then return; end
    local map = ashita.memory.read_int32(obj + 0xFC);
    if (not follow.open) then                            -- (just opened: the player's map, unless from the region map)
        local w = was or '';
        follow.open, follow.zone, follow.map = true, zone, map;
        follow.ok = w:match('cnqframe') == nil and w:match('region') == nil;
    end
    if (not follow.ok or follow.zone ~= zone or follow.map ~= map) then return; end
    lib.mmn_map_follow(obj, map);
end
track._follow = follow   -- (for the test)
function track.unload()
    local p = xr.p;
    if (p ~= nil) then ffi.cast('uint32_t*', p)[13] = 0; end
    local v = xr.view;
    if (v ~= nil) then pcall(function () ffi.load('kernel32').UnmapViewOfFile(v); end); end
    xr.p, xr.view = nil, nil;
end

local QUIET = 3;                                     -- (seconds without word of the target: no longer tracked; the game
                                                     -- sends it about every 0.4 s while it tracks, and no word when it stops)
local N = 60;                                        -- (the points kept to fit)

-- the fit: per zone and map ('zone:texture id'), the points seen and the mapping
local fit = { map = nil, pts = {}, a = nil, b = nil, c = nil, d = nil };
local mp = ffi.new('double[4]');

local function player()
    local ok, x, y = pcall(function ()
        local idx = AshitaCore:GetMemoryManager():GetParty():GetMemberTargetIndex(0);
        local e = AshitaCore:GetMemoryManager():GetEntity();
        return e:GetLocalPositionX(idx), e:GetLocalPositionY(idx);
    end);
    if (ok) then return x, y; end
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
    w('zone %s  fit %s  player map (dll) %s', tostring(zone), tostring(fit.a ~= nil), tostring(mp[0] ~= 0 and mp[3] or nil));
    local x, y = player(); w('player %s %s', tostring(x), tostring(y));
    w('global %s  labels %s', mp_pts.g and ('%08X'):fmt(mp_pts.g) or 'NOT FOUND', mp_pts.labels and ('%08X'):fmt(mp_pts.labels) or 'NOT FOUND');
    if (lib ~= nil) then local st = lib.mmn_points_state(); w('dll: %d points, icons loaded %X', math.floor(st / 16), st % 16); end
    if (lib ~= nil and lib.mmn_points_debug ~= nil) then
        local d = ffi.new('double[12]'); lib.mmn_points_debug(d);
        w('dll drawing: %d calls (last %d frames ago), last drew %d, past the crop %d, no icon %d; first at %.1f %.1f (map middle %.1f %.1f), its map point %.4f %.4f',
            d[0], d[8], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[9], d[10]);
    end
    w('player map point %.4f %.4f; fit %s', mp[1], mp[2], fit.a and ('%.6f %.4f %.6f %.4f'):fmt(fit.a, fit.b, fit.c, fit.d) or 'none');
    for i, p in ipairs(mp_pts.list) do w('  point %d: %.1f %.1f icon %d -> %s', i, p[1], p[2], p[3], fit.a and ('%.4f %.4f'):fmt(fit.a * p[1] + fit.b, fit.c * p[2] + fit.d) or '?'); end
    if (not cache.loaded) then cache_load(); end
    w('kept: blocks %X in %s', cache.mask, tostring(track.points_file));
    w('last on the map screen: %s', mp_pts.seen or 'not seen open this session');
    if (mp_pts.labels ~= nil) then
        local t = {};
        for i = 0, 11 do t[#t + 1] = ('%02X'):fmt(ashita.memory.read_uint8(mp_pts.labels + i * 8)); end
        w('label icons %s', table.concat(t, ' '));
    end
    if (mp_pts.g ~= nil) then
        local obj = ashita.memory.read_uint32(mp_pts.g);
        w('object %08X', obj);
        if (obj ~= 0) then
            local tab = ashita.memory.read_uint32(obj + 0x6BC);
            w('+FC %d  +100 %d  +102 %d  +6B8 %08X  table %08X', ashita.memory.read_int32(obj + 0xFC), ashita.memory.read_uint16(obj + 0x100),
                ashita.memory.read_uint16(obj + 0x102), ashita.memory.read_uint32(obj + 0x6B8), tab);
            if (tab ~= 0) then cache_take(obj); end
        end
    end
    -- the kept copy's records: the zone's, and how many each zone has
    local r16, r32, u8 = ffi.cast('uint16_t*', cache.raw), ffi.cast('int32_t*', cache.raw), cache.raw;
    local n, zones = 0, {};
    for i = 0, NBLK * 32 - 1 do
        local id, z = r16[i * 10], r16[i * 10 + 2];
        if (id ~= 0 or z ~= 0) then n = n + 1; zones[z] = (zones[z] or 0) + 1; end
        if (z == zone and (id ~= 0 or z ~= 0)) then
            w('  %3d: id %d type %d zone %d map %d arg %d x %d y %d', i, id, r16[i * 10 + 1], z, u8[i * 20 + 6], u8[i * 20 + 7],
                r32[i * 5 + 2], r32[i * 5 + 3]);
        end
    end
    local zl = {};
    for z, c in pairs(zones) do zl[#zl + 1] = ('%d:%d'):fmt(z, c); end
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
    lib.mmn_map_point(mp, 4);
    if (mp[0] == 0) then return; end
    local x, y = player();
    if (x == nil) then return; end
    local u, v, map = mp[1], mp[2], mp[3];
    local key = ('%s:%s'):fmt(tostring(zone), tostring(map));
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
                s.track_fit = s.track_fit or T{};
                s.track_fit[tostring(zone)] = T{ a = f.a, b = f.b, c = f.c, d = f.d };
                track.dirty = true;                  -- (saved by the addon now and then)
            end
        end
    end
    -- the target's map point to the DLL
    local on = track.index ~= nil and fit.a ~= nil and os.clock() - track.heard < QUIET;
    if (on) then
        local tx, ty = track.x, track.y;
        local ok, ex, ey, ren = pcall(function ()
            local e = AshitaCore:GetMemoryManager():GetEntity();
            return e:GetLocalPositionX(track.index), e:GetLocalPositionY(track.index), e:GetRenderFlags0(track.index);
        end);
        if (ok and ren ~= nil and bit.band(ren, 0x200) ~= 0 and (ex ~= 0 or ey ~= 0)) then tx, ty = ex, ey; end   -- (near: live)
        lib.mmn_track(1, fit.a * tx + fit.b, fit.c * ty + fit.d, s.track_color or 0xc02080f0);
    else
        lib.mmn_track(0, 0, 0, 0);
    end
    -- the game's map points, placed as the target is; none in the Mog House (its zone is the town's, and so were the points:
    -- the town's home points and guides, scattered over the empty map where the compass has only the Moogle)
    local list = (s.map_points ~= false and fit.a ~= nil and not track.mog) and points_read(zone) or {};
    local n = math.min(#list, 64);
    for i = 1, n do
        local p = list[i];
        pts_uv[2 * i - 2], pts_uv[2 * i - 1], pts_icon[i - 1] = fit.a * p[1] + fit.b, fit.c * p[2] + fit.d, p[3];
    end
    lib.mmn_points(n, pts_uv, pts_icon, s.points_size or 1);
    lib.mmn_points_alpha(s.points_opacity or 1);
    local nm = track.index ~= nil and track.name(track.index) or '';
    local d = s.track_distance ~= false and xr_distance(track.index) or xr_distance(nil);
    -- (xirange measures only what the game has loaded, near you; a target further off (Wide Scan's, most often): from
    -- where its track says it is, as xirange shows it)
    if (d == '' and s.track_distance ~= false and track.index ~= nil and os.clock() - track.heard < QUIET and track.x ~= nil) then
        local px, py = player();
        if (px ~= nil) then
            local pz = nil;
            pcall(function ()
                local mm = AshitaCore:GetMemoryManager();
                pz = mm:GetEntity():GetLocalPositionZ(mm:GetParty():GetMemberTargetIndex(0));
            end);
            local dz = (pz ~= nil and track.z ~= nil) and (pz - track.z) or 0;
            d = ('%.1f'):fmt(math.sqrt((px - track.x) ^ 2 + (py - track.y) ^ 2 + dz ^ 2));
        end
    end
    if (nm ~= '' and d ~= '' and s.track_distance ~= false) then nm = nm .. '  ' .. d; end
    lib.mmn_track_name(nm);
end

-- the zone's entities' names by index, from the game's files (its npc list, as Ashita's ffxi.dats finds it: 32-byte
-- entries, a 28-byte name then the id, its index the id's low 12 bits); read once a zone, when first needed
local zone_names, zone_names_of = {}, nil;
local function zone_name(index)
    local zone = nil;
    pcall(function () zone = AshitaCore:GetMemoryManager():GetParty():GetMemberZone(0); end);
    if (zone == nil or zone == 0) then return nil; end
    if (zone_names_of ~= zone) then
        zone_names, zone_names_of = {}, zone;
        pcall(function ()
            local file = require('ffxi.dats').get_zone_npclist(zone, 0);
            local f = file and file ~= '' and io.open(file, 'rb') or nil;
            if (f == nil) then return; end
            local data = f:read('*a'); f:close();
            for o = 1, #data - 0x1F, 0x20 do
                local nm = data:sub(o, o + 27):gsub('%z.*', '');
                local id = struct.unpack('L', data, o + 28);
                if (nm ~= '') then zone_names[bit.band(id, 0x0FFF)] = nm; end
            end
        end);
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
    local ok, n = pcall(function () return AshitaCore:GetMemoryManager():GetEntity():GetName(index); end);
    local function real(x) return type(x) == 'string' and x ~= '' and x:lower() ~= 'none' and x or nil; end   -- ("none": an empty slot)
    return real(ok and n) or spaced(real(track.names[index])) or spaced(real(zone_name(index))) or '';
end

-- the game's track packets, and its Wide Scan list (0x0F4: an entry's index at 0x04, its name at 0x0C, 16 bytes)
function track.packet_in(e)
    if (e.id == 0x0F4 and e.size >= 0x1C) then
        local idx = struct.unpack('H', e.data, 0x04 + 1);
        local nm = e.data:sub(0x0C + 1, 0x0C + 16):gsub('%z.*', '');
        if (nm ~= '') then track.names[idx] = nm; end
    end
    if (e.id == 0x0F5 and e.size >= 0x18) then
        track.x = struct.unpack('f', e.data, 0x04 + 1);
        track.z = struct.unpack('f', e.data, 0x08 + 1);
        track.y = struct.unpack('f', e.data, 0x0C + 1);
        track.index = struct.unpack('H', e.data, 0x12 + 1);
        track.heard = os.clock();
    elseif (e.id == 0x00A or e.id == 0x00B) then     -- (zoning)
        track.index = nil; track.names = {};
    end
end
function track.packet_out(e)
    if (e.id == 0x0F6) then track.index = nil; end   -- (the game's track cancelled)
end

return track;
