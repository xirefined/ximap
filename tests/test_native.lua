-- The DLL's exports as the addon declares them (addon/ximap/xm_cdef.lua) against the C itself (dll/ximap.c and its pieces in dll/xm/, dll/*.h):
-- every declared export is in the C with the same result and arguments, and every one can be called by Windower's
-- module (dll/windower/lua_module.c: its arguments four bytes each, its result an int, an unsigned, a float or none).
--   luajit test_native.lua   (from tests/)
package.path = '../addon/ximap/?.lua;' .. package.path
local cdef = require('xm_cdef')

local fails = 0
local function check(what, ok, extra)
    if ok then print('ok   ' .. what) else fails = fails + 1; print('FAIL ' .. what .. (extra and ('  (' .. extra .. ')') or '')) end
end

local sigs = cdef.signatures()
local n = 0; for _ in pairs(sigs) do n = n + 1 end
check(('every declaration a signature the module calls (%d)'):format(n), n > 70)

-- the C's exports: "EXPORT <result> <name>(<arguments>)", as signatures the same way
local c_text = {}
for _, f in ipairs({ 'ximap.c', 'xm/settings.c', 'xm/textures.c', 'xm/window.c', 'xm/map.c', 'xm/marks.c', 'xm/pins.c', 'xm/compass.c', 'xm/text.c', 'xm/empty.c', 'xm/hooks.c', 'xm/chain.c', 'xm/install.c', 'buttons.h', 'dat.h', 'gamemap.h', 'gdiphook.h', 'soundwatch.h', 'memread.h', 'gameconfig.h' }) do
    local h = io.open('../dll/' .. f, 'rb'); c_text[#c_text + 1] = h:read('*a'); h:close()
end
local decl = {}
for ret, name, args in table.concat(c_text, '\n'):gmatch('EXPORT%s+([%w_]+)%s+%**%s*(xm_[%w_]+)%s*%(([^)]*)%)') do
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
check('signatures: "int xm_gm_load(const char*, int)" is isi; a buffer out is b; a pointer p; a float result f',
      sigs.xm_gm_load == 'isi' and sigs.xm_xh_version == 'ibi' and sigs.xm_install == 'ip' and sigs.xm_zoom_c == 'f'
      and sigs.xm_dat_load == 'usb' and sigs.xm_uninstall == 'i')
check('a declaration the module cannot call is refused (a double argument)',
      not pcall(cdef.signatures, '    void xm_x(double d);'))
-- the packets' numbers, read from their bytes (xm_bytes: Windower has no struct library)
local bytes = require('xm_bytes')
local s = string.char(0, 0, 0x79, 0x43) .. string.char(0, 0, 0xC0, 0xBF) .. string.char(0x34, 0x12) .. 'Leech' .. string.char(0, 9)
check('bytes: floats (249, -1.5), a word (0x1234), text to its 0', bytes.f32(s, 0) == 249 and bytes.f32(s, 4) == -1.5
      and bytes.u16(s, 8) == 0x1234 and bytes.str(s, 10, 7) == 'Leech' and bytes.u32(s, 0) == 0x43790000 and bytes.i8(s, 7) == -65)
-- the game's memory through the DLL (xm_mem), on a stand-in DLL over a table of bytes
local mem = require('xm_mem')
local ram = { [0x100] = 0x78, [0x101] = 0x56, [0x102] = 0x34, [0x103] = 0x92, [0x200] = 65, [0x201] = 66, [0x202] = 0 }
local function buf(kind, n)   -- (as the loaders' buffers: indexed from 0; bytes kept apart for the stand-in)
    return { kind = kind, n = n, b = {} }
end
local fake = {
    xm_mem_find = function (pat, off) return pat == 'A1??' and 0x100 + off or 0 end,
    xm_mem_read = function (a, b, n)
        for k = 0, n - 1 do if ram[a + k] == nil and a + k < 0x100 then return 0 end end
        for k = 0, n - 1 do b.b[k] = ram[a + k] or 0 end
        return 1
    end,
}
-- (the stand-in's buffers read as their kind: words from their bytes, chars as signed)
local mt = { __index = function (t, i)
    if t.kind == 'u' then local b = t.b; return (b[i * 4] or 0) + (b[i * 4 + 1] or 0) * 256 + (b[i * 4 + 2] or 0) * 65536 + (b[i * 4 + 3] or 0) * 16777216 end
    local v = t.b[i] or 0; return v >= 128 and v - 256 or v end }
mem.init(fake, function (k, n) return setmetatable(buf(k, n), mt) end)
check('mem: found with its offset; 0 not found', mem.find('A1??', 1) == 0x101 and mem.find('FF', 0) == 0)
check('mem: u32, i32 (negative), u16, u8 as little-endian', mem.u32(0x100) == 0x92345678 and mem.i32(0x100) == 0x92345678 - 4294967296
      and mem.u16(0x100) == 0x5678 and mem.u8(0x103) == 0x92)
check('mem: text to its 0; nothing where it cannot read', mem.str(0x200, 8) == 'AB' and mem.u32(0x10) == 0 and mem.str(0, 4) == '')
local into = {}
check('mem: words into a table from an index', mem.words(0x100, 1, into, 5) == 1 and into[5] == 0x92345678)
print(fails == 0 and 'all passed' or (fails .. ' failed'))
os.exit(fails == 0 and 0 or 1)
