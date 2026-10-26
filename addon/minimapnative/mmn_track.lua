--[[
* minimapnative - the tracked target (the game's Wide Scan track) on the map, as the compass shows it.
*
* The target: the game's track packets (incoming 0x0F5: its position X at 0x04, height at 0x08, Y at 0x0C, its index at
* 0x12), and its live position from the entity list while it is near. Tracking ends with the game's cancel (outgoing
* 0x0F6), a zone change, or no word of it for 3 seconds.
*
* Where it is on the map: the Minimap plugin keeps the player at its map's middle, and the DLL knows the map point
* there (mmn_map_point). As the player moves, that point against the player's position (X east, Y north, the ground)
* gives the map's scale and place: u = a * x + b, v = c * y + d (the map is north up, the same scale both ways, its
* signs as they come), fitted to the points seen, kept for the zone; a new map (another texture) or points that no
* longer fit start it again.
--]]

require 'common';
local ffi = require 'ffi';
local struct = require 'struct';

local track = T{ index = nil, x = nil, y = nil, heard = 0, names = {} };   -- names: from the Wide Scan list, by index

local QUIET = 3;                                     -- (seconds without word of the target: no longer tracked; the game
                                                     -- sends it about every 0.4 s while it tracks, and no word when it stops)
local N = 60;                                        -- (the points kept to fit)

-- the fit: per map (its texture id), the points seen and the mapping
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

-- once a frame: the fit fed and checked; s: settings (the fits kept per zone), zone
function track.update(lib, s, zone)
    lib.mmn_map_point(mp, 4);
    if (mp[0] == 0) then return; end
    local x, y = player();
    if (x == nil) then return; end
    local u, v, map = mp[1], mp[2], mp[3];
    if (map ~= fit.map) then                         -- another map: what was kept for the zone, if it still fits
        fit.map = map; fit.pts = {}; fit.a = nil;
        local k = zone and s.track_fit and s.track_fit[tostring(zone)];
        if (k ~= nil and math.abs(k.a * x + k.b - u) < 0.01 and math.abs(k.c * y + k.d - v) < 0.01) then
            fit.a, fit.b, fit.c, fit.d = k.a, k.b, k.c, k.d;
        end
    end
    local last = fit.pts[#fit.pts];
    if (last == nil or (x - last[1]) ^ 2 + (y - last[2]) ^ 2 > 1) then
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
    lib.mmn_track_name(track.index ~= nil and track.name(track.index) or '');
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
function track.name(index)
    local ok, n = pcall(function () return AshitaCore:GetMemoryManager():GetEntity():GetName(index); end);
    local function real(x) return type(x) == 'string' and x ~= '' and x:lower() ~= 'none' and x or nil; end   -- ("none": an empty slot)
    return real(ok and n) or real(track.names[index]) or real(zone_name(index)) or '';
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
