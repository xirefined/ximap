--[[
* ximap - Ashita's side of what the shared code asks (mmn_game, mmn_mem, the DLL's buffers), and the pieces only Ashita
* has: the Minimap plugin's opacities, xirange's shared block. host.start(lib) once the DLL is loaded.
--]]

local ffi = require 'ffi';
local struct = require 'struct';
local game = require 'mmn_game';
local mem = require 'mmn_mem';
local control = require 'mmn_control';
local track = require 'mmn_track';
local xr = require 'mmn_xr';

local host = {};

local CT = { d = 'double', f = 'float', i = 'int32_t', u = 'uint32_t', c = 'char', q = 'int64_t' };
-- a buffer for the DLL: n of kind (d, f, i, u, c, q), indexed from 0
function host.buf(kind, n) return ffi.new(CT[kind] .. '[?]', n); end
-- a char buffer's text
function host.str(b) return ffi.string(b); end

local function mm() return AshitaCore:GetMemoryManager(); end
local function try(f, ...) local ok, a, b, c = pcall(f, ...); if (ok) then return a, b, c; end end

game.me = function ()
    local i = try(function () return mm():GetParty():GetMemberTargetIndex(0); end);
    return (i ~= nil and i > 0) and i or nil;
end
game.pos = function (i)
    return try(function () local e = mm():GetEntity(); return e:GetLocalPositionX(i), e:GetLocalPositionY(i), e:GetLocalPositionZ(i); end);
end
game.heading = function (i) return try(function () return mm():GetEntity():GetHeading(i); end); end
game.drawn = function (i) local r = try(function () return mm():GetEntity():GetRenderFlags0(i); end); return r ~= nil and bit.band(r, 0x200) ~= 0; end
game.kind = function (i)
    local f = try(function () return mm():GetEntity():GetSpawnFlags(i); end);
    if (f == nil) then return nil; end
    return bit.band(f, 0x10) ~= 0 and 'monster' or bit.band(f, 0x01) ~= 0 and 'player' or 'npc';
end
game.name = function (i) return try(function () return mm():GetEntity():GetName(i); end) or ''; end
game.status = function (i) return try(function () return mm():GetEntity():GetStatus(i); end) or 0; end
game.hpp = function (i) return try(function () return mm():GetEntity():GetHPPercent(i); end) or 0; end
game.claim = function (i)
    local c = try(function () return mm():GetEntity():GetClaimStatus(i); end) or 0;
    return c < 0 and c + 4294967296 or c;        -- (unsigned, as a server id)
end
game.party = function (k)
    return try(function ()
        local p = mm():GetParty();
        return { active = p:GetMemberIsActive(k) == 1, zone = p:GetMemberZone(k), index = p:GetMemberTargetIndex(k),
                 id = p:GetMemberServerId(k), name = p:GetMemberName(k) };
    end);
end
game.zone = function () return try(function () return mm():GetParty():GetMemberZone(0); end) or 0; end
game.buffs = function () return try(function () return mm():GetPlayer():GetBuffs(); end) or {}; end
game.key_item = function (id) return try(function () return mm():GetPlayer():HasKeyItem(id); end) == true; end
game.login = function () return try(function () return mm():GetPlayer():GetLoginStatus(); end) or 0; end
game.typing = function ()
    local v = try(function () return AshitaCore:GetChatManager():IsInputOpen(); end);
    return v ~= nil and v ~= 0 and v ~= false;
end
game.zone_name = function (id) return try(function () return AshitaCore:GetResourceManager():GetString('zones.names', id); end) or ''; end
-- (the zone's npc list, as Ashita's ffxi.dats finds it: 32-byte entries, a 28-byte name then the id, its index the id's
-- low 12 bits)
game.npc_names = function (zone)
    return try(function ()
        local file = require('ffxi.dats').get_zone_npclist(zone, 0);
        local f = file and file ~= '' and io.open(file, 'rb') or nil;
        if (f == nil) then return nil; end
        local data = f:read('*a'); f:close();
        local out = {};
        for o = 1, #data - 0x1F, 0x20 do
            local nm = data:sub(o, o + 27):gsub('%z.*', '');
            local id = struct.unpack('L', data, o + 28);
            if (nm ~= '') then out[bit.band(id, 0x0FFF)] = nm; end
        end
        return out;
    end);
end

-- the Minimap plugin's opacities, through its event (0x01: map, frame, arrow, monsters, npcs, players)
control.plugin_opacities = function (...)
    AshitaCore:GetPluginManager():RaiseEvent('minimap', struct.pack('Lffffff', 0x01, ...):totable());
end
track.xr_distance = xr.distance;
track.unload = xr.close;

function host.start(lib) mem.init(lib, host.buf); end

return host;
