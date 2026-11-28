--[[
* ximap - little-endian numbers from a string's bytes (a packet's data, a file's), for both loaders (Ashita's struct
* library is not Windower's). Offsets from 0, as the packets' are documented. Plain Lua 5.1.
--]]

local bytes = {};

function bytes.u8(s, o) return s:byte(o + 1) or 0; end
function bytes.u16(s, o) local a, b = s:byte(o + 1, o + 2); return (a or 0) + (b or 0) * 256; end
function bytes.u32(s, o)
    local a, b, c, d = s:byte(o + 1, o + 4);
    return (a or 0) + (b or 0) * 256 + (c or 0) * 65536 + (d or 0) * 16777216;
end
function bytes.i8(s, o) local v = bytes.u8(s, o); return v >= 128 and v - 256 or v; end
-- an IEEE 754 single
function bytes.f32(s, o)
    local v = bytes.u32(s, o);
    local sign = v >= 2147483648 and -1 or 1;
    local e = math.floor(v / 8388608) % 256;
    local m = v % 8388608;
    if (e == 0) then return sign * m * 2 ^ -149; end
    if (e == 255) then return m == 0 and sign * math.huge or 0 / 0; end
    return sign * (1 + m / 8388608) * 2 ^ (e - 127);
end
-- the text at o, n bytes, to its first 0
function bytes.str(s, o, n) return (s:sub(o + 1, o + n):gsub('%z.*', '')); end

return bytes;
