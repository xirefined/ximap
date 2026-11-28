-- The DLL's exports as the addon declares them (addon/ximap/mmn_cdef.lua) against the C itself (dll/*.c, dll/*.h):
-- every declared export is in the C with the same result and arguments, and every one can be called by Windower's
-- module (dll/windower/lua_module.c: its arguments four bytes each, its result an int, an unsigned, a float or none).
--   luajit test_native.lua   (from tests/)
package.path = '../addon/ximap/?.lua;' .. package.path
local cdef = require('mmn_cdef')

local fails = 0
local function check(what, ok, extra)
    if ok then print('ok   ' .. what) else fails = fails + 1; print('FAIL ' .. what .. (extra and ('  (' .. extra .. ')') or '')) end
end

local sigs = cdef.signatures()
local n = 0; for _ in pairs(sigs) do n = n + 1 end
check(('every declaration a signature the module calls (%d)'):format(n), n > 70)

-- the C's exports: "EXPORT <result> <name>(<arguments>)", as signatures the same way
local c_text = {}
for _, f in ipairs({ 'ximap.c', 'buttons.h', 'dat.h', 'gamemap.h', 'gdiphook.h', 'soundwatch.h' }) do
    local h = io.open('../dll/' .. f, 'rb'); c_text[#c_text + 1] = h:read('*a'); h:close()
end
local decl = {}
for ret, name, args in table.concat(c_text, '\n'):gmatch('EXPORT%s+([%w_]+)%s+%**%s*(mmn_[%w_]+)%s*%(([^)]*)%)') do
    args = args:gsub('%s*%*%s*', '* ')
    local parts = {}
    for a in (args .. ','):gmatch('([^,]+),') do parts[#parts + 1] = a end
    -- (the C's "type *name" as the cdef's "type* name")
    if sigs[name] then   -- (only those the addon calls: others are the tests' and the replayer's)
        decl[name] = ('    %s %s(%s);'):format(ret, name, (table.concat(parts, ','):gsub('^%s+', '')))
    end
end
local c_sigs = cdef.signatures(table.concat((function () local t = {} for _, v in pairs(decl) do t[#t + 1] = v end return t end)(), '\n'))
local missing, differ = {}, {}
for name, sig in pairs(sigs) do
    if c_sigs[name] == nil then missing[#missing + 1] = name
    elseif c_sigs[name] ~= sig then differ[#differ + 1] = ('%s: declared %s, C %s'):format(name, sig, c_sigs[name]) end
end
check('every declared export is in the C', #missing == 0, table.concat(missing, ', '))
check('... with the same result and arguments', #differ == 0, table.concat(differ, '; '))
-- (a few signatures as the module reads them)
check('signatures: "int mmn_gm_load(const char*, int)" is isi; a buffer out is b; a pointer p; a float result f',
      sigs.mmn_gm_load == 'isi' and sigs.mmn_hdui_version == 'ibi' and sigs.mmn_install == 'ip' and sigs.mmn_zoom_c == 'f'
      and sigs.mmn_dat_load == 'usb' and sigs.mmn_uninstall == 'i')
check('a declaration the module cannot call is refused (a double argument)',
      not pcall(cdef.signatures, '    void mmn_x(double d);'))
print(fails == 0 and 'all passed' or (fails .. ' failed'))
os.exit(fails == 0 and 0 or 1)
