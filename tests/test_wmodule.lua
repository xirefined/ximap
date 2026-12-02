-- Windower's build of the DLL through its Lua module, in Windower's own Lua 5.1 (run by test_wmodule.exe; DLL: the
-- module's path). Every declared export bound; buffers, numbers, floats, strings and results through the one caller.
package.path = '../addon/ximap/?.lua;' .. package.path
local fails = 0
local function check(what, ok, extra)
    if ok then print('ok   ' .. what) else fails = fails + 1; print('FAIL ' .. what .. (extra and ('  (' .. tostring(extra) .. ')') or '')) end
end
check('Lua 5.1, no ffi (as Windower\'s)', _VERSION == 'Lua 5.1' and not pcall(require, 'ffi'), _VERSION)

local open, err = package.loadlib(DLL, 'luaopen_ximap')
check('the module loads with package.loadlib', open ~= nil, err)
if open == nil then return '1 failed' end
local m = open()
check('... as a table of bind, buf, str, device', type(m.bind) == 'function' and type(m.buf) == 'function' and type(m.str) == 'function' and type(m.device) == 'function')

-- buffers: indexed from 0, as ffi's arrays
local d, i, c = m.buf('d', 4), m.buf('i', 2), m.buf('c', 16)
d[0], d[3], i[1] = 1.5, -2.25, -7
check('buffers: kinds kept, 0 to n - 1, zero at first, nil past the end, # their size',
      d[0] == 1.5 and d[3] == -2.25 and d[1] == 0 and i[1] == -7 and d[4] == nil and #d == 4 and #c == 16)
check('... written past the end: an error', not pcall(function () d[4] = 1 end))
check('... a wrong kind: an error', not pcall(m.buf, 'x', 3))

-- every export the addon declares, bound
local cdef = require('xm_cdef')
local sigs, lib, unbound = cdef.signatures(), {}, {}
for name, sig in pairs(sigs) do lib[name] = m.bind(name, sig); if lib[name] == nil then unbound[#unbound + 1] = name end end
check('every declared export bound (in the DLL, its signature taken)', #unbound == 0, table.concat(unbound, ', '))
check('a name not exported: nil (the addon can tell)', m.bind('xm_no_such', 'v') == nil)
check('a bad signature: an error', not pcall(m.bind, 'xm_zoom_c', 'fx'))

-- calls: floats in and a buffer out (the DLL's zoom ratios, a function the replayer uses), a float result, strings in
-- and a char buffer out, an int result
local zr = m.bind('xm_test_zooms', 'vffffb')
local out = m.buf('f', 2)
zr(0.5, 1, 0.5, 0.5, out)   -- (span 0.5 at zooms 1 and 0.5, drawn at 0.5: the small map at half, the big at one)
check('floats in, a float buffer out (the zoom ratios: 0.5, 1)', math.abs(out[0] - 0.5) < 1e-6 and math.abs(out[1] - 1) < 1e-6, out[0] .. ' ' .. out[1])
check('a float result (the learned span at zoom 1: 0.25)', math.abs(lib.xm_zoom_c() - 0.25) < 1e-6, lib.xm_zoom_c())
m.bind('xm_test_label', 'vsi')('Test label', 3)
local lb = m.buf('c', 64)
local orb = m.bind('xm_label_read', 'ibi')(lb, 64)
check('a string in, a char buffer out and an int result (the label: "Test label", orb 3)', m.str(lb) == 'Test label' and orb == 3, m.str(lb) .. ' ' .. tostring(orb))
local st = m.buf('d', 13)
check('outside the game: no map of the game\'s (0), the buffer zero', lib.xm_gm_player(st, 13) == 0 and st[0] == 0)
check('... no device (nil)', m.device() == nil)
check('... and no picture made without one (0)', lib.xm_gm_load('C:\\nowhere', 5312) == 0)
-- (the game's code is called only at a Present on Windower: from the addon's thread, the last answer, or an ask kept)
check("... the game's option not read yet: -1 (read at the next Present)", lib.xm_game_config(164) == -1)
check("... its map screen followed: asked, not done here (1)", lib.xm_map_follow(0, 0, 0) == 1)
local c0 = m.clock(); local c1 = c0; while c1 == c0 do c1 = m.clock() end
check('its clock: seconds, finer than a millisecond', type(c0) == 'number' and c1 > c0 and c1 - c0 < 0.001, c1 - c0)
m.bind('xm_test_label', 'vsi')('x', -3)
check('a negative int in and out kept negative (-3)', m.bind('xm_label_read', 'ibi')(lb, 64) == -3)
-- a call made on the render thread (posted: render_call.h) suspends the coroutine that made it, so it cannot be made
-- from the main thread; with no game here there is no device either (said, nothing posted)
local ok1, e1 = pcall(lib.xm_install, nil)
check('a posted call outside a coroutine: refused, said', not ok1 and tostring(e1):find('outside a coroutine', 1, true) ~= nil, e1)
local co = coroutine.create(function () return lib.xm_install(nil) end)
local ok2, e2 = coroutine.resume(co)
check('... in a coroutine with no device: refused, said, nothing waits', not ok2 and tostring(e2):find('no device', 1, true) ~= nil and type(m.collect) == 'function' and m.collect() == false, e2)
print(fails == 0 and 'all passed' or (fails .. ' failed'))
return fails == 0 and 'all passed' or (fails .. ' failed')
