/* For finding which of the game's sound files a sound is: while on, every file the game opens under its sound folder
 * is written to a log, with the time. (Kernel32's CreateFileA/W, through each loaded module's import table; put back
 * when turned off.) A research tool: off unless asked for. */
#include <tlhelp32.h>

typedef HANDLE(WINAPI *CreateFileA_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI *CreateFileW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static CreateFileA_t g_cfa; static CreateFileW_t g_cfw;
static void *g_kba, *g_kbw;
static CreateFileA_t g_cfa_real; static CreateFileW_t g_cfw_real;   /* (called by ours: KernelBase's, not a patched stub) */                  /* (KernelBase's own, which modules importing API sets reach) */
static char g_fw_log[MAX_PATH];
static struct { void **slot; void *orig; } g_fw_slots[256]; static int g_fw_n;

static void fw_note(const char *name) {
    char low[MAX_PATH]; size_t i = 0;
    for (; name[i] && i < sizeof low - 1; i++) low[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    low[i] = 0;
    if (!strstr(low, "\\sound\\") && !strstr(low, "/sound/") && !strstr(low, ".spw")) return;
    FILE *f = fopen(g_fw_log, "a");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, name);
    fclose(f);
}
static HANDLE WINAPI fw_CreateFileA(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD fl, HANDLE t) {
    if (n) fw_note(n);
    return g_cfa_real(n, a, s, sa, c, fl, t);
}
static HANDLE WINAPI fw_CreateFileW(LPCWSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD fl, HANDLE t) {
    if (n) { char b[MAX_PATH]; WideCharToMultiByte(CP_ACP, 0, n, -1, b, sizeof b, NULL, NULL); fw_note(b); }
    return g_cfw_real(n, a, s, sa, c, fl, t);
}
/* every module's import of kernel32's CreateFileA/W, pointed at ours */
static void fw_patch_module(HMODULE m) {
    /* (not Windows' own: kernel32 reaches KernelBase through its imports, and the original is called from here) */
    if (m == GetModuleHandleA("kernel32.dll") || m == GetModuleHandleA("kernelbase.dll") || m == GetModuleHandleA("ntdll.dll")) return;
    uint8_t *base = (uint8_t *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); d->Name; d++) {
        for (IMAGE_THUNK_DATA *th = (IMAGE_THUNK_DATA *)(base + d->FirstThunk); th->u1.Function; th++) {
            void **slot = (void **)&th->u1.Function, *fn = *slot, *to = NULL;
            if (fn == (void *)g_cfa || (g_kba && fn == g_kba)) to = (void *)fw_CreateFileA;
            else if (fn == (void *)g_cfw || (g_kbw && fn == g_kbw)) to = (void *)fw_CreateFileW;
            if (!to || g_fw_n >= 256) continue;
            DWORD old;
            if (VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) {
                g_fw_slots[g_fw_n].slot = slot; g_fw_slots[g_fw_n++].orig = fn;
                *slot = to; VirtualProtect(slot, sizeof *slot, old, &old);
            }
        }
    }
}
/* on (path: the log) or off (NULL); returns the import slots patched */
EXPORT int mmn_debug_watch_files(const char *path) {
    for (int i = 0; i < g_fw_n; i++) {                       /* (off, and before turning on again) */
        DWORD old;
        if (VirtualProtect(g_fw_slots[i].slot, sizeof(void *), PAGE_READWRITE, &old)) { *g_fw_slots[i].slot = g_fw_slots[i].orig; VirtualProtect(g_fw_slots[i].slot, sizeof(void *), old, &old); }
    }
    g_fw_n = 0;
    if (!path || !path[0]) return 0;
    snprintf(g_fw_log, sizeof g_fw_log, "%s", path);
    HMODULE k = GetModuleHandleA("kernel32.dll");
    g_cfa = (CreateFileA_t)GetProcAddress(k, "CreateFileA"); g_cfw = (CreateFileW_t)GetProcAddress(k, "CreateFileW");
    HMODULE kb = GetModuleHandleA("kernelbase.dll");
    g_kba = kb ? (void *)GetProcAddress(kb, "CreateFileA") : NULL; g_kbw = kb ? (void *)GetProcAddress(kb, "CreateFileW") : NULL;
    if (g_kba) g_cfa_real = (CreateFileA_t)g_kba; else g_cfa_real = g_cfa;
    if (g_kbw) g_cfw_real = (CreateFileW_t)g_kbw; else g_cfw_real = g_cfw;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return -1;
    MODULEENTRY32 me = { sizeof me };
    for (BOOL ok = Module32First(snap, &me); ok; ok = Module32Next(snap, &me)) fw_patch_module(me.hModule);
    CloseHandle(snap);
    return g_fw_n;
}
