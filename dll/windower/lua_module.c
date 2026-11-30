/* ximap for Windower 4: the DLL as a Lua C module. Windower's Lua is plain Lua 5.1 (no LuaJIT, no ffi); its addons load
 * native code with package.loadlib, and the module calls Lua through Windower's LuaCore.dll (an import library made
 * from luacore.def at build time; nothing of Windower's is in the repository). Built only into
 * ximap-<version>-windower.dll (build.sh); the Ashita DLL has none of this.
 *
 * Rather than a hand-written binding for each of the seventy-odd exports, one caller for all: the addon declares the
 * exports once (addon/ximap/xm_cdef.lua, the same text Ashita's ffi reads) and on Windower turns each declaration
 * into a signature, which bind() makes a Lua function of. Every argument the exports take is four bytes (an int, a
 * float or a pointer) and every result an int, an unsigned, a float or nothing, so one call through a pointer with
 * ten words covers them all (cdecl: the caller pops what it pushed; a function reads only the arguments it has).
 * Arrays the exports fill or read are buffers made here (buf), indexed from 0 as ffi's arrays are.
 *   bind(name, sig)  sig: its result (v, i, u, f), then its arguments: i an integer (a number or a boolean), f a
 *                    float, s a string, b a buffer (or nil), p a pointer (light userdata, a number or a buffer)
 *   buf(kind, n)     n elements of kind d (double), f (float), i (int32), u (uint32), c (char), q (int64, as double)
 *   str(buf)         a char buffer's text, to its first 0
 *   device()         the game's Direct3D 8 device (light userdata; nil before it is made) */
#include "../ximap.c"                     /* (one unit: the exports bound below are this DLL's own; game_find) */
#include <stddef.h>

/* --- the Lua 5.1 API this uses (lua.h and lauxlib.h's declarations, as LuaCore.dll exports them) */
typedef struct lua_State lua_State;
typedef double lua_Number;
typedef ptrdiff_t lua_Integer;
typedef int (*lua_CFunction)(lua_State *L);
typedef struct { const char *name; lua_CFunction func; } luaL_Reg;
extern lua_Number lua_tonumber(lua_State *L, int idx);
extern int lua_toboolean(lua_State *L, int idx);
extern const char *lua_tolstring(lua_State *L, int idx, size_t *len);
extern int lua_type(lua_State *L, int idx);
extern int lua_gettop(lua_State *L);
extern void *lua_touserdata(lua_State *L, int idx);
extern void *lua_newuserdata(lua_State *L, size_t sz);
extern int lua_setmetatable(lua_State *L, int idx);
extern void lua_pushnumber(lua_State *L, lua_Number n);
extern void lua_pushstring(lua_State *L, const char *s);
extern void lua_pushlstring(lua_State *L, const char *s, size_t l);
extern void lua_pushnil(lua_State *L);
extern void lua_pushlightuserdata(lua_State *L, void *p);
extern void lua_pushboolean(lua_State *L, int b);
extern void lua_pushcclosure(lua_State *L, lua_CFunction fn, int n);
extern void lua_pushvalue(lua_State *L, int idx);
extern void lua_setfield(lua_State *L, int idx, const char *k);
extern void luaL_register(lua_State *L, const char *libname, const luaL_Reg *l);
extern int luaL_newmetatable(lua_State *L, const char *tname);
extern void *luaL_checkudata(lua_State *L, int ud, const char *tname);
extern const char *luaL_checklstring(lua_State *L, int narg, size_t *l);
extern lua_Integer luaL_checkinteger(lua_State *L, int narg);
extern int luaL_error(lua_State *L, const char *fmt, ...);
#define LUA_GLOBALSINDEX (-10002)
#define lua_upvalueindex(i) (LUA_GLOBALSINDEX - (i))
#define LUA_TNIL 0
#define LUA_TBOOLEAN 1
#define LUA_TLIGHTUSERDATA 2
#define LUA_TNUMBER 3
#define LUA_TSTRING 4
#define LUA_TUSERDATA 7

/* --- the game's Direct3D 8 device (Windower gives its addons none): xi_find.h's xi_device, as the suite's DLLs find
 * it (the game's graphics object's global, read by the game's own code; its vtable checked). NULL before the game has
 * made it. */
static void *game_device(void) { return xi_device(NULL); }

/* --- buffers */
#define BUF "ximap.buf"
typedef struct { char kind; int n; uint8_t data[1]; } buf_t;
static int esize(char k) { return k == 'd' || k == 'q' ? 8 : k == 'c' ? 1 : 4; }
static buf_t *tobuf(lua_State *L, int i) { return (buf_t *)luaL_checkudata(L, i, BUF); }
static int buf_new(lua_State *L) {
    size_t kl; const char *k = luaL_checklstring(L, 1, &kl);
    lua_Integer n = luaL_checkinteger(L, 2);
    if (kl != 1 || !strchr("dfiucq", k[0]) || n < 1 || n > (1 << 24)) return luaL_error(L, "buf: kind d f i u c q, 1 or more");
    buf_t *b = lua_newuserdata(L, offsetof(buf_t, data) + (size_t)n * esize(k[0]));
    b->kind = k[0]; b->n = (int)n;
    memset(b->data, 0, (size_t)n * esize(k[0]));
    luaL_newmetatable(L, BUF);
    lua_setmetatable(L, -2);
    return 1;
}
static int buf_index(lua_State *L) {
    buf_t *b = tobuf(L, 1);
    if (lua_type(L, 2) != LUA_TNUMBER) { lua_pushnil(L); return 1; }
    int i = (int)lua_tonumber(L, 2);
    if (i < 0 || i >= b->n) { lua_pushnil(L); return 1; }
    void *p = b->data + (size_t)i * esize(b->kind);
    switch (b->kind) {
    case 'd': lua_pushnumber(L, *(double *)p); break;
    case 'f': lua_pushnumber(L, *(float *)p); break;
    case 'i': lua_pushnumber(L, *(int32_t *)p); break;
    case 'u': lua_pushnumber(L, *(uint32_t *)p); break;
    case 'c': lua_pushnumber(L, *(char *)p); break;
    default: lua_pushnumber(L, (double)*(int64_t *)p); break;
    }
    return 1;
}
static int buf_newindex(lua_State *L) {
    buf_t *b = tobuf(L, 1);
    int i = (int)lua_tonumber(L, 2);
    if (i < 0 || i >= b->n) return luaL_error(L, "buf: index %d out of 0..%d", i, b->n - 1);
    lua_Number v = lua_type(L, 3) == LUA_TBOOLEAN ? lua_toboolean(L, 3) : lua_tonumber(L, 3);
    void *p = b->data + (size_t)i * esize(b->kind);
    switch (b->kind) {
    case 'd': *(double *)p = v; break;
    case 'f': *(float *)p = (float)v; break;
    case 'i': *(int32_t *)p = (int32_t)v; break;
    case 'u': *(uint32_t *)p = (uint32_t)(int64_t)v; break;
    case 'c': *(char *)p = (char)v; break;
    default: *(int64_t *)p = (int64_t)v; break;
    }
    return 0;
}
static int buf_len(lua_State *L) { lua_pushnumber(L, tobuf(L, 1)->n); return 1; }
static int buf_str(lua_State *L) {
    buf_t *b = tobuf(L, 1);
    size_t n = b->kind == 'c' ? strnlen((const char *)b->data, b->n) : 0;
    lua_pushlstring(L, (const char *)b->data, n);
    return 1;
}

/* --- a call made on the game's render thread. Windower runs its addons' Lua on a thread of its own, and the game's
 * device is not made for two threads (xihdui's textures made from that thread broke DXVK's list of mapped textures; the
 * game crashed a few frames later). The few exports that make, fill or let go of the device's things, or hook it
 * (install, uninstall, reading the game's files into textures: ON_RENDER), are run at the next Present, the caller
 * waiting; a hook of Present of our own runs them (out of the slot again first, while still on top, so an install
 * puts our hooks where they belong). The rest only set or read what the DLL keeps, and the per-frame ones that touch
 * the device (the game's map's picture, its states) leave that to the drawing itself (gamemap.h). If the game draws
 * no frame in 300 ms the call is made here: nothing is drawing then (Windower holds the game while it loads or unloads
 * an addon; the game closing). */
static const char *const ON_RENDER[] = { "xm_install", "xm_uninstall", "xm_dat_load" };
typedef struct { void (*run)(void *); void *ctx; volatile LONG state; } rjob_t;   /* state: 0 waiting, 1 running, 2 done, 3 taken back */
static rjob_t *volatile g_rjob;
static void **g_boot_vtbl; static void *g_boot_orig;
#define V_PRESENT (offsetof(IDirect3DDevice8Vtbl, Present) / sizeof(void *))
static HRESULT __stdcall boot_present(IDirect3DDevice8 *self, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) {
    if (g_boot_vtbl[V_PRESENT] == (void *)boot_present) xi_chain_write(g_boot_vtbl, V_PRESENT, g_boot_orig);
    rjob_t *j = (rjob_t *)InterlockedExchangePointer((PVOID volatile *)&g_rjob, NULL);
    if (j && InterlockedCompareExchange(&j->state, 1, 0) == 0) { j->run(j->ctx); InterlockedExchange(&j->state, 2); }
    return ((HRESULT(__stdcall *)(IDirect3DDevice8 *, const RECT *, const RECT *, HWND, const RGNDATA *))g_boot_orig)(self, a, b, w, r);
}
/* 1 if run on the render thread, 0 if the game drew no frame in timeout_ms (then not run) */
static int render_call(void *dev, void (*run)(void *), void *ctx, int timeout_ms) {
    if (!dev) return 0;
    void **vt = *(void ***)dev;
    rjob_t j = { run, ctx, 0 };
    if (vt[V_PRESENT] != (void *)boot_present) { g_boot_vtbl = vt; g_boot_orig = vt[V_PRESENT]; xi_chain_write(vt, V_PRESENT, (void *)boot_present); }
    InterlockedExchangePointer((PVOID volatile *)&g_rjob, &j);
    DWORD t0 = GetTickCount();
    while (j.state != 2) {
        if (GetTickCount() - t0 > (DWORD)timeout_ms && InterlockedCompareExchange(&j.state, 3, 0) == 0) {
            InterlockedCompareExchangePointer((PVOID volatile *)&g_rjob, NULL, &j);
            if (g_boot_vtbl[V_PRESENT] == (void *)boot_present) xi_chain_write(g_boot_vtbl, V_PRESENT, g_boot_orig);
            return 0;
        }
        Sleep(1);
    }
    return 1;
}

/* --- the caller */
typedef uint32_t W;
typedef W(__cdecl *wfn_t)(W, W, W, W, W, W, W, W, W, W);
typedef float(__cdecl *ffn_t)(W, W, W, W, W, W, W, W, W, W);
typedef struct { void *fn; char ret; W a[10]; W r; float f; } ncall_t;
static void ncall_run(void *p) {
    ncall_t *c = p;
    if (c->ret == 'f') c->f = ((ffn_t)c->fn)(c->a[0], c->a[1], c->a[2], c->a[3], c->a[4], c->a[5], c->a[6], c->a[7], c->a[8], c->a[9]);
    else c->r = ((wfn_t)c->fn)(c->a[0], c->a[1], c->a[2], c->a[3], c->a[4], c->a[5], c->a[6], c->a[7], c->a[8], c->a[9]);
}
/* upvalues: 1 the function's address (light userdata), 2 its signature, 3 made on the render thread */
static int nat_call(lua_State *L) {
    void *fn = lua_touserdata(L, lua_upvalueindex(1));
    const char *sig = lua_tolstring(L, lua_upvalueindex(2), NULL);
    W a[10] = { 0 };
    int n = 0;
    for (const char *s = sig + 1; *s && n < 10; s++, n++) {
        int i = n + 1, t = lua_type(L, i);
        switch (*s) {
        case 'i': a[n] = t == LUA_TBOOLEAN ? (W)lua_toboolean(L, i) : (W)(int64_t)lua_tonumber(L, i); break;
        case 'f': { float f = (float)lua_tonumber(L, i); memcpy(&a[n], &f, 4); break; }
        case 's': a[n] = t == LUA_TSTRING ? (W)(uintptr_t)lua_tolstring(L, i, NULL) : 0; break;
        case 'b': a[n] = t == LUA_TUSERDATA ? (W)(uintptr_t)tobuf(L, i)->data : 0; break;
        case 'p': a[n] = t == LUA_TLIGHTUSERDATA ? (W)(uintptr_t)lua_touserdata(L, i)   /* (void*: a pointer, or any buffer) */
                       : t == LUA_TUSERDATA ? (W)(uintptr_t)tobuf(L, i)->data : (W)(uintptr_t)(uint64_t)lua_tonumber(L, i); break;
        default: return luaL_error(L, "bind: argument kind %c", *s);
        }
    }
    ncall_t c = { fn, sig[0], { 0 }, 0, 0 };
    memcpy(c.a, a, sizeof c.a);
    if (!lua_toboolean(L, lua_upvalueindex(3)) || !render_call(game_device(), ncall_run, &c, 300)) ncall_run(&c);
    if (sig[0] == 'f') { lua_pushnumber(L, c.f); return 1; }
    if (sig[0] == 'v') return 0;
    lua_pushnumber(L, sig[0] == 'u' ? (lua_Number)c.r : (lua_Number)(int32_t)c.r);
    return 1;
}
static int nat_bind(lua_State *L) {
    const char *name = luaL_checklstring(L, 1, NULL);
    const char *sig = luaL_checklstring(L, 2, NULL);
    if (!strchr("vifu", sig[0]) || strspn(sig + 1, "ifsbp") != strlen(sig + 1) || strlen(sig + 1) > 10)
        return luaL_error(L, "bind %s: bad signature %s", name, sig);
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)nat_bind, &self);
    FARPROC fn = self ? GetProcAddress(self, name) : NULL;
    if (!fn) { lua_pushnil(L); return 1; }   /* (not in this build: the addon says so) */
    lua_pushlightuserdata(L, (void *)fn);
    lua_pushvalue(L, 2);
    int on_render = 0;
    for (unsigned i = 0; i < sizeof ON_RENDER / sizeof *ON_RENDER; i++) on_render |= !strcmp(name, ON_RENDER[i]);
    lua_pushboolean(L, on_render);
    lua_pushcclosure(L, nat_call, 3);
    return 1;
}
static int device(lua_State *L) {
    void *d = game_device();
    if (d) lua_pushlightuserdata(L, d); else lua_pushnil(L);
    return 1;
}

__declspec(dllexport) int luaopen_ximap(lua_State *L) {
    luaL_newmetatable(L, BUF);
    lua_pushcclosure(L, buf_index, 0); lua_setfield(L, -2, "__index");
    lua_pushcclosure(L, buf_newindex, 0); lua_setfield(L, -2, "__newindex");
    lua_pushcclosure(L, buf_len, 0); lua_setfield(L, -2, "__len");
    static const luaL_Reg f[] = { { "bind", nat_bind }, { "buf", buf_new }, { "str", buf_str }, { "device", device }, { NULL, NULL } };
    luaL_register(L, "ximap_native", f);
    return 1;
}
