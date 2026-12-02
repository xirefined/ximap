--[[
* ximap - what the shared code asks of the game, answered by the loader (Ashita: xm_host_ashita.lua; Windower:
* windower/ximap/xm_host_windower.lua), which fills in these functions at load. Until then each answers nothing (nil,
* 0, false), as with no character logged in. Plain Lua 5.1.
*   me()              the player's entity index (nil: none)
*   target()          the current target's entity index (nil: none)
*   pos(i)            entity i's place: x (east), y (north), z (height), yalms; nil when it is not there
*   heading(i)        its facing (radians from east, clockwise from above)
*   drawn(i)          the game draws it (its render flag 0x200: near enough and not hidden)
*   kind(i)           'monster', 'npc', 'player' (its spawn flags 0x10, 0x01), or nil
*   name(i)           its name ('' none)
*   status(i)         its status (1: engaged)
*   hpp(i), claim(i)  its HP percent, the server id that claimed it (0 none)
*   mob(i)            kind(i), hpp(i), claim(i) at once (a loader that has them in one lookup gives its own)
*   party(k)          party slot k (0 me, 1..17 the alliance): { active, zone, index, id, name } or nil
*   zone()            the zone the player is in (0 none)
*   buffs()           the player's status effects: a list of ids
*   key_item(id)      the player holds key item id
*   login()           0 logged out, 1 loading, 2 in game
*   typing()          the chat line is open
*   zone_name(id)     the zone's name ('' none)
*   npc_names(zone)   { [index] = name } from the zone's list in the game's files, or nil
--]]

local game = {};
local function none() return nil; end
for _, k in ipairs({ 'me', 'target', 'pos', 'heading', 'kind', 'party' }) do game[k] = none; end
game.drawn = function () return false; end
game.name = function () return ''; end
game.status = function () return 0; end
game.hpp = function () return 0; end
game.claim = function () return 0; end
game.zone = function () return 0; end
game.buffs = function () return {}; end
game.key_item = function () return false; end
game.login = function () return 0; end
game.typing = function () return false; end
game.zone_name = function () return ''; end
game.npc_names = none;
game.mob = function (i) return game.kind(i), game.hpp(i), game.claim(i); end

return game;
