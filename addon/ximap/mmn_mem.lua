--[[
* ximap - the game's memory, read through the DLL (mmn_mem_find, mmn_mem_read: dll/memread.h), the same on Ashita and
* Windower (whose addons cannot read the game's memory). Plain Lua 5.1: no bit library, no ffi.
*   mem.init(lib, buf)   the DLL, and the loader's buffer maker (buf(kind, n), indexed from 0)
*   mem.find(pat, off)   the address of pat in FFXiMain.dll, plus off; 0 none (pat as Ashita's: hex, ?? any)
*   mem.u8/u16/u32/i32(addr), mem.str(addr, n): 0 or '' where it cannot be read
*   mem.words(addr, n, into, at)  n 32-bit words from addr into the table into from into[at] (1 read, 0 not)
--]]

local mem = {};
local lib, w, c, mk = nil, nil, nil, nil;        -- (the DLL; a buffer of 256 words; one of 256 chars; the loader's buf)

function mem.init(l, buf)
    lib, mk = l, buf;
    w = l and buf('u', 256) or nil; c = l and buf('c', 256) or nil;
end
-- a buffer for the DLL (kind d, f, i, u, c; n of them; indexed from 0), as the loader makes them
function mem.buf(kind, n) return mk(kind, n); end
function mem.ready() return lib ~= nil; end
function mem.find(pat, off)
    if (lib == nil) then return 0; end
    return lib.mmn_mem_find(pat, off or 0);
end
function mem.u32(a)
    if (lib == nil or a == nil or a == 0 or lib.mmn_mem_read(a, w, 4) == 0) then return 0; end
    return w[0];
end
function mem.i32(a)
    local v = mem.u32(a);
    return v >= 2147483648 and v - 4294967296 or v;
end
function mem.u16(a)
    if (lib == nil or a == nil or a == 0 or lib.mmn_mem_read(a, c, 2) == 0) then return 0; end
    return c[0] % 256 + (c[1] % 256) * 256;      -- (char: signed on Ashita's ffi; x86: the low byte first)
end
function mem.u8(a)
    if (lib == nil or a == nil or a == 0 or lib.mmn_mem_read(a, c, 1) == 0) then return 0; end
    return c[0] % 256;
end
function mem.str(a, n)
    n = math.min(n or 16, 256);
    if (lib == nil or a == nil or a == 0 or lib.mmn_mem_read(a, c, n) == 0) then return ''; end
    local t = {};
    for i = 0, n - 1 do
        local b = c[i] % 256;                    -- (char: signed on Ashita's ffi)
        if (b == 0) then break; end
        t[#t + 1] = string.char(b);
    end
    return table.concat(t);
end
function mem.words(a, n, into, at)
    if (lib == nil or a == nil or a == 0) then return 0; end
    for o = 0, n - 1, 256 do                     -- (256 at a time: the buffer)
        local k = math.min(256, n - o);
        if (lib.mmn_mem_read(a + o * 4, w, k * 4) == 0) then return 0; end
        for i = 0, k - 1 do into[at + o + i] = w[i]; end
    end
    return 1;
end

return mem;
