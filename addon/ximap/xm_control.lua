--[[
* ximap - when the map shows, and its zoom in each zone: what the minimapcontrol addon (by onimitch, MIT
* licence, see LICENSE-minimapcontrol.txt) does, folded in. The game's menu names, the memory patterns for the
* game's state and the hiding rules are minimapcontrol's; the fight test is ximap's own (claims read from the
* entity list instead of from packets).
--]]

local mem = require 'xm_mem';
local game = require 'xm_game';

local control = {};
-- the plugin's opacities (map, frame, arrow, monsters, npcs, players): Ashita's loader sends them to the Minimap plugin;
-- with no plugin (Windower) nothing to send
control.plugin_opacities = function () end

-- the game's menus, by the names it gives them (minimapcontrol's defines.lua)
local M = {
    menu1 = 'menuwind', menu2 = 'socialme', inventory = 'inventor', equip = 'equip', aux_inv = 'bank', key_items = 'evitem',
    item_sort = 'itmsort', item_sort_yn = 'sortyn', item_quantity = 'itemctrl', item_switch = 'itmstora', item_use = 'iuse',
    map = 'map', mission = 'miss', quest = 'quest', region_map = 'cnqframe', region_list = 'region', search_result = 'scresult',
    search_option = 'scoption', command = 'playermo', trade = 'handover', shop = 'shop', macro = 'mcr[%d]pall',
    config_menu = 'configwi', config_window = 'conf[%d]win', moghouse = 'mogcont', command_moghouse = 'myroom', query = 'query',
    misson_category = 'missionm', profile = 'statcom', auction_list = 'auclist', auction_history = 'auchisto',
    auction_menu = 'auc[%d]', command_magic = 'magic', command_ability = 'ability', command_mount = 'mount',
    synth_history = 'cmbhlst', synth_option = 'cmb', linkshell = 'link[%d]', comment = 'comment', helpdesk_menu = 'faqsub',
    emote = 'emote', widescan = 'scanlist', merit = 'merit[%d]', merit_categories = 'meritcat', confirm_yn = 'comyn',
    ability_select = 'abiselec', equip_storage_options = 'mnstorag', party = 'prty[%d]', alarm = 'alarm', magic_list = 'mgc',
    ability_list = 'abi$', jobpoint_categories = 'jbpcat', unity = 'ut_', gearset_edit = 'mcresed', post = 'post[%d]',
    nomadmoogle = 'mogext', delivery = 'delivery', delivery_entry = 'stringdl',
};
local COMMAND_MENU = { M.command_moghouse, M.query, M.command, M.command_magic, M.command_ability, M.command_mount, M.comment,
    M.emote, M.ability_select, M.nomadmoogle };
local WINDOW = { M.inventory, M.equip, M.aux_inv, M.key_items, M.mission, M.quest, M.search_result, M.trade, M.shop, M.profile,
    M.auction_list, M.auction_history, M.item_sort, M.item_sort_yn, M.item_quantity, M.item_switch, M.item_use, M.synth_history,
    M.linkshell, M.config_window, M.merit, M.merit_categories, M.confirm_yn, M.macro, M.equip_storage_options, M.search_option,
    M.jobpoint_categories, M.unity, M.gearset_edit, M.post, M.delivery, M.delivery_entry };
local MAIN_MENU = { M.menu1, M.menu2, M.config_menu, M.moghouse, M.misson_category, M.auction_menu, M.item_switch, M.item_sort,
    M.item_sort_yn, M.region_list, M.merit, M.equip_storage_options, M.party, M.alarm, M.search_option, M.magic_list,
    M.synth_option, M.ability_list };

-- the rules, as minimapcontrol's settings name them: true shows the map in that state
control.RULES = {
    { 'moving', 'While moving' }, { 'during_events', 'During cutscenes and events' }, { 'in_combat', 'In a fight' },
    { 'main_menu_open', 'With the main menu (Commands) open' }, { 'window_open', 'With a window open (inventory, equipment...)' },
    { 'command_menu_open', 'With an action menu open (magic, abilities, trade...)' }, { 'any_menu_open', 'With any other menu open' },
    { 'map_open', 'With the map open' }, { 'auction_open', 'At the auction house' }, { 'chat_expanded', 'With the chat log expanded' },
};

-- the game's state (minimapcontrol's memory patterns), found once the DLL that reads memory is loaded (xm_mem)
local pMenu, pEvent, pHidden, pChat = nil, 0, 0, 0;
local function find_all()
    if (pMenu ~= nil or not mem.ready()) then return pMenu ~= nil; end
    pMenu = mem.find('8B480C85C974??8B510885D274??3B05', 16);
    pEvent = mem.find('A0????????84C0741AA1????????85C0741166A1????????663B05????????0F94C0C3', 0);
    pHidden = mem.find('8B4424046A016A0050B9????????E8????????F6D81BC040C3', 0);
    pChat = mem.find('83EC??B9????????E8????????0FBF4C24??84C0', 0x04);
    return true;
end

local function menu_name()
    if (control.menu_stand_in ~= nil) then return control.menu_stand_in; end   -- (the tests')
    if (not find_all() or pMenu == 0) then return ''; end
    local p = mem.u32(pMenu);
    local v = p ~= 0 and mem.u32(p) or 0;
    if (v == 0) then return ''; end
    local head = mem.u32(v + 4);
    if (head == 0) then return ''; end
    return (mem.str(head + 0x46, 16):gsub('menu[%s]+', ''):gsub('^%s+', ''):gsub('%s+$', ''));
end
local function in_event()
    if (not find_all() or pEvent == 0) then return false; end
    local p = mem.u32(pEvent + 1);
    return p ~= 0 and mem.u8(p) == 1;
end
local function ui_hidden()
    if (not find_all() or pHidden == 0) then return false; end
    local p = mem.u32(pHidden + 10);
    return p ~= 0 and mem.u8(p + 0xB4) == 1;
end
local function chat_expanded()
    if (not find_all() or pChat == 0) then return false; end
    local p = mem.u32(pChat);
    return p ~= 0 and mem.u8(p + 0xF1) ~= 0;
end
local function matches(name, list)
    for _, v in ipairs(list) do if (name:match(v)) then return true; end end
    return false;
end

-- what the menus show (as minimapcontrol works it out)
local state = { menu = nil, before = nil, any = false, map = false, window = false, main = false, command = false, auction = false };
local function update_menus()
    local now = menu_name();
    if (now == state.menu) then return; end
    state.before, state.menu = state.menu, now;
    local config, helpdesk = now:match(M.config_menu) ~= nil, now:match(M.helpdesk_menu) ~= nil;
    if (now == '') then state.any = false; end
    if (now:match(M.menu1) or now:match(M.menu2)) then state.any = true; end
    state.command = matches(now, COMMAND_MENU);
    state.auction = now:match(M.auction_menu) ~= nil;
    state.main = config or helpdesk or matches(now, MAIN_MENU);
    state.window = (config or helpdesk or matches(now, WINDOW)) and now:match(M.misson_category) == nil;
    state.map = now:match(M.map) ~= nil or now:match(M.region_map) ~= nil or now:match(M.widescan) ~= nil;
end

-- moving, and fighting: engaged, or a monster with HP left is claimed by someone in the party
local last_pos, moving = nil, false;
local function update_player()
    local me = game.me();
    moving = false;
    local x, y, z = nil, nil, nil;
    if (me ~= nil) then x, y, z = game.pos(me); end
    if (x ~= nil) then
        moving = last_pos ~= nil and (x ~= last_pos[1] or y ~= last_pos[2] or z ~= last_pos[3]);
        last_pos = { x, y, z };
    end
    return me;
end
local function mounted()
    for _, b in pairs(game.buffs()) do if (b == 252) then return true; end end
    return false;
end
-- (the claims: the whole monster part of the entity list, so looked at four times a second, not with every rules check)
local claim = { at = -1, was = false };
local function fighting(me)
    if (me ~= nil and game.status(me) == 1) then return true; end
    if (os.clock() - claim.at < 0.25) then return claim.was; end
    claim.at, claim.was = os.clock(), false;
    local ids = {};
    for i = 0, 17 do local m = game.party(i); if (m ~= nil and m.active) then ids[m.id] = true; end end
    for i = 1, 0x3FF do                                  -- (monsters: the first part of the entity list)
        local kind, hpp, c = game.mob(i);              -- (one lookup each: Windower's builds a table for it)
        if (kind == 'monster' and hpp > 0 and c ~= nil and c ~= 0 and ids[c]) then claim.was = true; return true; end
    end
    return false;
end

-- shown now, by the rules in s.show_when
function control.visible(s)
    if (ui_hidden()) then return false; end
    update_menus();
    local me = update_player();
    local w = s.show_when;
    if (not w.moving and moving) then return false; end
    if (not w.during_events and in_event()) then return false; end
    -- the menu open now decides by its own rule (the main menu by its, a window by its...); "any other menu" is for a
    -- menu none of them names (minimapcontrol hid the map if any rule that matched was off: the main menu is also "a
    -- menu", so its rule alone could not show the map)
    local rule = state.map and w.map_open or nil;
    if (rule == nil and state.auction) then rule = w.auction_open; end
    if (rule == nil and state.window) then rule = w.window_open; end
    if (rule == nil and state.command) then rule = w.command_menu_open; end
    if (rule == nil and state.main) then rule = w.main_menu_open; end
    if (rule == nil and state.any) then rule = w.any_menu_open; end
    if (rule == false) then return false; end
    if (not w.in_combat and not mounted() and fighting(me)) then return false; end
    if (not w.chat_expanded and chat_expanded()) then return false; end
    return true;
end

-- twenty times a second: the menus' state and the rules looked at, the fade (0..1) toward shown or hidden, and the
-- plugin's opacities with it (sent only when they change). force: shown whatever the rules say (the settings window
-- is open)
local fade, sent, last, ruled = 1, nil, 0, true;
-- instant: the map comes and goes at once (not faded: the game's Window Effect off, or the window opening and closing
-- as the game's in the DLL, or at once as chosen): the fade, not the rules, then every frame. shown_by: when not nil,
-- how much it shows (0..1), whatever the rules (the game's compass replaced: as much as the compass, as it animates);
-- the menus are still followed (the big map hidden on the game's map screen, its marker kept live there).
-- hold: the plugin's map kept drawn whatever the fade (the window closing with the game's Window Effect: the map
-- places it)
function control.update(s, force, instant, shown_by, hold)
    local t = os.clock();
    local due = t - last >= 0.05;
    if (not due and not instant) then return fade; end
    if (due) then last = t; update_menus(); end
    if (shown_by ~= nil and not force) then
        fade = math.max(0, math.min(1, shown_by));
    else
        if (due and not force) then ruled = control.visible(s); end
        local shown = force or ruled;
        if (instant) then fade = shown and 1 or 0;
        else fade = math.max(0, math.min(1, fade + (shown and 0.4 or -0.4))); end
    end
    local o, f = s.opacity, hold and 1 or fade;
    local now = { o.map * f, 0, o.arrow * f, o.monsters * f, o.npcs * f, o.players * f };
    local same = sent ~= nil;
    for i = 1, 6 do if (same and math.abs(now[i] - sent[i]) > 1e-4) then same = false; end end
    if (not same) then
        sent = now;
        control.plugin_opacities(now[1], now[2], now[3], now[4], now[5], now[6]);
    end
    return fade;
end
function control.resend() sent = nil; end
-- the name of the game's window that has the cursor ('' for none)
function control.menu_name() return menu_name(); end
-- as last looked at (twenty times a second): that window's name, and the one's that had the cursor before it
function control.menus() return state.menu or '', state.before or ''; end
-- the game's map screen (or its region map, or Wide Scan's list) open
function control.map_open() return state.map == true; end

-- (the zoom for each zone is ximap's own, s.zoom: the addon sends the plugin its zoom each frame, as the maps want it;
-- the plugin's minimap.ini is not read back, as it may hold the big map's)
control.ZONE_IN, control.ZONE_OUT = 0x00A, 0x00B;

-- the settings minimapcontrol saved for this character, if any: its rules, opacities and zooms (read, not run)
function control.import(path)
    local f = io.open(path, 'r');
    if (f == nil) then return nil; end
    local out = { show_when = {}, opacity = {}, zoom = {} };
    for line in f:lines() do
        local g, k, v = line:match('^settings%["([%w_]+)"%]%[([^%]]+)%]%s*=%s*(.-);?%s*$');
        if (g ~= nil) then
            k = k:gsub('^"(.*)"$', '%1');
            v = v:gsub('^"(.*)"$', '%1');
            if (g == 'show_when') then out.show_when[k] = v == 'true';
            elseif (g == 'opacity' and tonumber(v)) then out.opacity[k] = tonumber(v);
            elseif (g == 'zoom' and tonumber(v)) then out.zoom[k] = tonumber(v); end
        else
            local dz = line:match('^settings%["default_zoom"%]%s*=%s*([%d%.]+)');
            if (dz ~= nil) then out.default_zoom = tonumber(dz); end
        end
    end
    f:close();
    return out;
end

-- in a cutscene or event
function control.in_event() return in_event(); end
-- engaged (weapon drawn): the game's battle commands sit where the compass is, the compass shown only while they step
-- aside (the cursor on the chat log, a spell's target being chosen)
function control.engaged()
    local me = game.me();
    return me ~= nil and game.status(me) == 1;
end

return control;
