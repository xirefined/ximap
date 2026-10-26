/* For finding the game's own sound for a thing it does (its buttons' hover and click): while on, every sound buffer
 * the game starts playing (DirectSound's IDirectSoundBuffer::Play, patched in its class's vtable, which all secondary
 * buffers share: found from a buffer of our own) is written out as a WAV in a folder, once for each speed it is played
 * at (the game plays one sound at different pitches by its frequency: the WAV's rate is that frequency, so it sounds as
 * the game played it), numbered in the order they are first played; every play is logged with its time and frequency.
 * A research tool: off unless asked for, put back when off. */
#include <mmsystem.h>
#include <dsound.h>

typedef HRESULT(__stdcall *DSBPlay_t)(IDirectSoundBuffer *, DWORD, DWORD, DWORD);
static DSBPlay_t g_dsb_play;                  /* the original */
static void **g_dsb_slot;                     /* the vtable slot patched */
static char g_sw_dir[MAX_PATH];
static struct { void *b; DWORD hz; int n; } g_sw_seen[512];
static int g_sw_nseen, g_sw_count;

static void sw_log(int n, DWORD hz, DWORD bytes) {
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\sounds.log", g_sw_dir);
    FILE *f = fopen(path, "a");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d.%03d played sound%03d.wav at %lu Hz (%lu bytes)\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, n,
            (unsigned long)hz, (unsigned long)bytes);
    fclose(f);
}
static void sw_dump(IDirectSoundBuffer *b) {
    DWORD hz = 0;
    IDirectSoundBuffer_GetFrequency(b, &hz);
    for (int i = 0; i < g_sw_nseen; i++) if (g_sw_seen[i].b == b && g_sw_seen[i].hz == hz) { sw_log(g_sw_seen[i].n, hz, 0); return; }
    WAVEFORMATEX wf; DWORD got = 0; DSBCAPS caps = { sizeof caps };
    if (FAILED(IDirectSoundBuffer_GetFormat(b, &wf, sizeof wf, &got)) || FAILED(IDirectSoundBuffer_GetCaps(b, &caps))) return;
    if (wf.wFormatTag != WAVE_FORMAT_PCM || caps.dwBufferBytes == 0 || caps.dwBufferBytes > (8u << 20)) return;
    if (hz) { wf.nSamplesPerSec = hz; wf.nAvgBytesPerSec = hz * wf.nBlockAlign; }   /* (as the game plays it) */
    void *p1, *p2; DWORD n1, n2;
    if (FAILED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER))) return;
    int n = ++g_sw_count;
    if (g_sw_nseen < 512) { g_sw_seen[g_sw_nseen].b = b; g_sw_seen[g_sw_nseen].hz = hz; g_sw_seen[g_sw_nseen++].n = n; }
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\sound%03d.wav", g_sw_dir, n);
    FILE *f = fopen(path, "wb");
    if (f) {
        uint32_t bytes = n1 + (p2 ? n2 : 0), riff = 36 + bytes, fl = 16;
        fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fl, 4, 1, f);
        fwrite(&wf, 1, 16, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
        fwrite(p1, 1, n1, f); if (p2) fwrite(p2, 1, n2, f);
        fclose(f);
    }
    IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
    sw_log(n, hz, caps.dwBufferBytes);
}
static HRESULT __stdcall sw_Play(IDirectSoundBuffer *b, DWORD r, DWORD p, DWORD fl) {
    if (g_sw_dir[0]) sw_dump(b);
    return g_dsb_play(b, r, p, fl);
}
/* on (dir: where the sounds go) or off (NULL); returns 0, or why not */
EXPORT int mmn_debug_watch_sounds(const char *dir) {
    if (g_dsb_slot) {                                       /* (off, and before on again) */
        DWORD old;
        if (VirtualProtect(g_dsb_slot, sizeof(void *), PAGE_READWRITE, &old)) { *g_dsb_slot = (void *)g_dsb_play; VirtualProtect(g_dsb_slot, sizeof(void *), old, &old); }
        g_dsb_slot = NULL;
    }
    g_sw_dir[0] = 0;
    if (!dir || !dir[0]) return 0;
    snprintf(g_sw_dir, sizeof g_sw_dir, "%s", dir);
    HMODULE ds = LoadLibraryA("dsound.dll");
    HRESULT(WINAPI *create)(LPCGUID, LPDIRECTSOUND *, LPUNKNOWN) = ds ? (void *)GetProcAddress(ds, "DirectSoundCreate") : NULL;
    IDirectSound *d = NULL; IDirectSoundBuffer *buf = NULL;
    if (!create || FAILED(create(NULL, &d, NULL))) return 1;
    IDirectSound_SetCooperativeLevel(d, GetDesktopWindow(), DSSCL_NORMAL);
    WAVEFORMATEX wf = { WAVE_FORMAT_PCM, 1, 22050, 44100, 2, 16, 0 };
    DSBUFFERDESC bd = { sizeof bd, DSBCAPS_CTRLFREQUENCY, 4096, 0, &wf };
    if (FAILED(IDirectSound_CreateSoundBuffer(d, &bd, &buf, NULL))) { IDirectSound_Release(d); return 2; }
    void **vt = *(void ***)buf;
    g_dsb_slot = &vt[offsetof(IDirectSoundBufferVtbl, Play) / sizeof(void *)];
    g_dsb_play = (DSBPlay_t)*g_dsb_slot;
    DWORD old;
    if (VirtualProtect(g_dsb_slot, sizeof(void *), PAGE_READWRITE, &old)) { *g_dsb_slot = (void *)sw_Play; VirtualProtect(g_dsb_slot, sizeof(void *), old, &old); }
    IDirectSoundBuffer_Release(buf); IDirectSound_Release(d);
    g_sw_nseen = 0;
    return 0;
}
