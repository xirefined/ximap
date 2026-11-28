/* Windower's build of the DLL, as Windower loads it, without the game: Windower's own LuaCore.dll (its Lua 5.1) runs
 * test_wmodule.lua, which loads ximap-<version>-windower.dll with package.loadlib and calls the DLL through the
 * module's one caller. Nothing of Windower's is copied: its LuaCore.dll is loaded from the Windower folder given.
 *   test_wmodule.exe <windower folder> <ximap-<version>-windower.dll> [test_wmodule.lua]
 * Built by dll/build.sh; run by tools/install.ps1 (skipped where there is no Windower). */
#include <windows.h>
#include <stdio.h>

typedef struct lua_State lua_State;
typedef lua_State *(*newstate_t)(void);
typedef void (*openlibs_t)(lua_State *);
typedef int (*loadfile_t)(lua_State *, const char *);
typedef int (*pcall_t)(lua_State *, int, int, int);
typedef const char *(*tolstring_t)(lua_State *, int, size_t *);
typedef void (*pushstring_t)(lua_State *, const char *);
typedef void (*setfield_t)(lua_State *, int, const char *);
typedef void (*close_t)(lua_State *);
#define LUA_GLOBALSINDEX (-10002)

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: test_wmodule <windower folder> <ximap windower dll> [script]\n"); return 2; }
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\plugins\\LuaCore.dll", argv[1]);
    HMODULE m = LoadLibraryA(p);
    if (!m) { printf("FAIL LuaCore.dll not loaded from %s (%lu)\n", p, GetLastError()); return 1; }
    newstate_t newstate = (newstate_t)GetProcAddress(m, "luaL_newstate");
    openlibs_t openlibs = (openlibs_t)GetProcAddress(m, "luaL_openlibs");
    loadfile_t loadfile = (loadfile_t)GetProcAddress(m, "luaL_loadfile");
    pcall_t pcall = (pcall_t)GetProcAddress(m, "lua_pcall");
    tolstring_t tolstring = (tolstring_t)GetProcAddress(m, "lua_tolstring");
    pushstring_t pushstring = (pushstring_t)GetProcAddress(m, "lua_pushstring");
    setfield_t setfield = (setfield_t)GetProcAddress(m, "lua_setfield");
    close_t close = (close_t)GetProcAddress(m, "lua_close");
    if (!newstate || !openlibs || !loadfile || !pcall || !tolstring || !pushstring || !setfield) { printf("FAIL LuaCore.dll: not the Lua 5.1 expected\n"); return 1; }
    lua_State *L = newstate();
    openlibs(L);
    pushstring(L, argv[2]); setfield(L, LUA_GLOBALSINDEX, "DLL");
    const char *script = argc > 3 ? argv[3] : "test_wmodule.lua";
    if (loadfile(L, script) || pcall(L, 0, 1, 0)) { printf("FAIL %s\n", tolstring(L, -1, NULL)); return 1; }
    const char *r = tolstring(L, -1, NULL);
    int ok = r && !strcmp(r, "all passed");
    close(L);
    return ok ? 0 : 1;
}
