--[[
* ximap - the tracked target's distance, measured by xirange (0.2.0 on), on Ashita: its shared block Local\xirange_<pid>
* (96 bytes: track_req at 52, written here, the index it is about to measure, 0 none; xirange answers track_index at 56
* and track_text at 68, and counts frame at 12; seq at 8 odd while it writes; its magic at 0, its layout's version (1)
* at 4). Opened when first found, looked for again every second until then; the handle closed once mapped (the view
* keeps the block open), the view let go when it is not xirange's (or not that layout), and at unload.
* Ashita only (ffi). Windower's xirange keeps no such block: there the map's label takes the distance from the track.
--]]

local ffi = require 'ffi';
local xr = { p = nil, view = nil, looked = -10, frame = nil, seen = 0 };

pcall(ffi.cdef, [[
    void* OpenFileMappingA(uint32_t access, int inherit, const char* name);
    void* MapViewOfFile(void* h, uint32_t access, uint32_t hi, uint32_t lo, size_t n);
    int UnmapViewOfFile(const void* p);
    int CloseHandle(void* h);
    uint32_t GetCurrentProcessId(void);
]]);
local function block()
    if (xr.p ~= nil) then return xr.p; end
    if (os.clock() - xr.looked < 1) then return nil; end
    xr.looked = os.clock();
    pcall(function ()
        local k = ffi.load('kernel32');
        local h = k.OpenFileMappingA(0x0006, 0, ('Local\\xirange_%d'):format(k.GetCurrentProcessId()));   -- (read, write)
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
function xr.distance(index)
    local p = block();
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
function xr.close()
    local p = xr.p;
    if (p ~= nil) then ffi.cast('uint32_t*', p)[13] = 0; end
    local v = xr.view;
    if (v ~= nil) then pcall(function () ffi.load('kernel32').UnmapViewOfFile(v); end); end
    xr.p, xr.view = nil, nil;
end

return xr;
