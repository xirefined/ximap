/* The game's sounds, through DirectSound's IDirectSoundBuffer::Play (patched in its class's vtable, which all
 * secondary buffers share: found from a buffer of our own, while minimapnative is installed):
 *   - the volume the game gives its own button click (its sound-effect volume): the buttons' sounds are played at it;
 *   - for research, while asked (/mmn soundcatch): every sound the game starts is written out as a WAV, once for each
 *     speed it is played at, numbered in the order first played; every play is logged with its time, frequency and
 *     volume. */
#include <mmsystem.h>
#include <dsound.h>

typedef HRESULT(__stdcall *DSBPlay_t)(IDirectSoundBuffer *, DWORD, DWORD, DWORD);
static DSBPlay_t g_dsb_play;                  /* the original */
static void **g_dsb_slot;                     /* the vtable slot patched */
static HMODULE g_dsound;
static char g_sw_dir[MAX_PATH];               /* catching: where (empty: not catching) */
static struct { void *b; DWORD hz; int n; } g_sw_seen[512];
static int g_sw_nseen, g_sw_count;

/* the click, to know it when the game plays it: its bytes' length and a hash of them */
static DWORD g_click_bytes; static uint64_t g_click_hash;
static struct { void *b; int is; } g_click_seen[256]; static int g_click_nseen;
static LONG g_ui_vol; static int g_ui_vol_known;   /* the game's volume on its click (hundredths of a dB, 0 loudest) */

static uint64_t fnv(const uint8_t *p, DWORD n, uint64_t h) { for (DWORD i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h; }
static int buffer_bytes(IDirectSoundBuffer *b, WAVEFORMATEX *wf, DSBCAPS *caps) {
    DWORD got = 0; caps->dwSize = sizeof *caps;
    return SUCCEEDED(IDirectSoundBuffer_GetFormat(b, wf, sizeof *wf, &got)) && SUCCEEDED(IDirectSoundBuffer_GetCaps(b, caps)) &&
           wf->wFormatTag == WAVE_FORMAT_PCM && caps->dwBufferBytes && caps->dwBufferBytes <= (8u << 20);
}
static uint64_t buffer_hash(IDirectSoundBuffer *b) {
    void *p1, *p2; DWORD n1, n2; uint64_t h = 1469598103934665603ULL;
    if (FAILED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER))) return 0;
    h = fnv(p1, n1, h); if (p2) h = fnv(p2, n2, h);
    IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
    return h;
}

static void sw_log(int n, DWORD hz, LONG vol, DWORD flags) {
    char path[MAX_PATH]; snprintf(path, sizeof path, "%s\\sounds.log", g_sw_dir);
    FILE *f = fopen(path, "a");
    if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d.%03d played sound%03d.wav at %lu Hz, volume %ld (flags %#lx)\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
            n, (unsigned long)hz, (long)vol, (unsigned long)flags);
    fclose(f);
}
static void sw_dump(IDirectSoundBuffer *b, LONG vol) {
    DWORD hz = 0;
    IDirectSoundBuffer_GetFrequency(b, &hz);
    WAVEFORMATEX wf; DSBCAPS caps;
    if (!buffer_bytes(b, &wf, &caps)) return;
    for (int i = 0; i < g_sw_nseen; i++) if (g_sw_seen[i].b == b && g_sw_seen[i].hz == hz) { sw_log(g_sw_seen[i].n, hz, vol, caps.dwFlags); return; }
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
    sw_log(n, hz, vol, caps.dwFlags);
}
/* the game's click: its volume noted when the game plays it */
static void note_click(IDirectSoundBuffer *b, LONG vol, int have_vol) {
    if (!g_click_bytes || !have_vol) return;
    int is = -1;
    for (int i = 0; i < g_click_nseen; i++) if (g_click_seen[i].b == b) is = g_click_seen[i].is;
    if (is < 0) {
        WAVEFORMATEX wf; DSBCAPS caps;
        is = buffer_bytes(b, &wf, &caps) && caps.dwBufferBytes == g_click_bytes && buffer_hash(b) == g_click_hash;
        if (g_click_nseen < 256) { g_click_seen[g_click_nseen].b = b; g_click_seen[g_click_nseen++].is = is; }
    }
    if (is) { g_ui_vol = vol; g_ui_vol_known = 1; }
}
static HRESULT __stdcall sw_Play(IDirectSoundBuffer *b, DWORD r, DWORD p, DWORD fl) {
    if (!g_self) {                                        /* (the game's plays: not our buttons') */
        LONG vol = 0; int have_vol = SUCCEEDED(IDirectSoundBuffer_GetVolume(b, &vol));
        note_click(b, vol, have_vol);
        if (g_sw_dir[0]) sw_dump(b, have_vol ? vol : 1);
    }
    return g_dsb_play(b, r, p, fl);
}
/* the hook in place (at install) or taken out (at uninstall); 0, or why not */
static int sound_hook(int on) {
    if (!on) {
        if (g_dsb_slot) {
            DWORD old;
            if (VirtualProtect(g_dsb_slot, sizeof(void *), PAGE_READWRITE, &old)) { *g_dsb_slot = (void *)g_dsb_play; VirtualProtect(g_dsb_slot, sizeof(void *), old, &old); }
            g_dsb_slot = NULL;
        }
        return 0;
    }
    if (g_dsb_slot) return 0;
    if (!g_dsound) g_dsound = LoadLibraryA("dsound.dll");
    HRESULT(WINAPI *create)(LPCGUID, LPDIRECTSOUND *, LPUNKNOWN) = g_dsound ? (void *)GetProcAddress(g_dsound, "DirectSoundCreate") : NULL;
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
    return 0;
}
/* catching on (dir: where the sounds go) or off (NULL) */
EXPORT int mmn_debug_watch_sounds(const char *dir) {
    g_sw_dir[0] = 0; g_sw_nseen = 0;
    if (!dir || !dir[0]) return 0;
    int r = sound_hook(1);
    if (!r) snprintf(g_sw_dir, sizeof g_sw_dir, "%s", dir);
    return r;
}

/* --- the buttons' sounds, played through DirectSound at the game's sound-effect volume ---------------------------- */
static IDirectSound *g_ds;
static struct { char path[MAX_PATH]; IDirectSoundBuffer *b; } g_snd[4];
static HWND g_game_hwnd;

static uint8_t *read_wav(const char *path, WAVEFORMATEX *wf, DWORD *bytes) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t hd[12]; uint8_t *data = NULL; *bytes = 0;
    if (fread(hd, 1, 12, f) == 12 && !memcmp(hd, "RIFF", 4) && !memcmp(hd + 8, "WAVE", 4)) {
        uint8_t ch[8]; int have_fmt = 0;
        while (fread(ch, 1, 8, f) == 8) {
            uint32_t n; memcpy(&n, ch + 4, 4);
            if (!memcmp(ch, "fmt ", 4) && n >= 16) { fread(wf, 1, 16, f); wf->cbSize = 0; fseek(f, n - 16, SEEK_CUR); have_fmt = 1; }
            else if (!memcmp(ch, "data", 4) && have_fmt && n <= (8u << 20)) { data = malloc(n); if (data && fread(data, 1, n, f) == n) *bytes = n; break; }
            else fseek(f, n + (n & 1), SEEK_CUR);
        }
    }
    fclose(f);
    if (!*bytes) { free(data); return NULL; }
    return data;
}
/* the click to recognise in the game (its WAV, as caught): the game's volume is read from its plays of it */
EXPORT int mmn_sound_click(const char *path) {
    WAVEFORMATEX wf; DWORD n; uint8_t *d = read_wav(path, &wf, &n);
    if (!d) { g_click_bytes = 0; return 1; }
    g_click_bytes = n; g_click_hash = fnv(d, n, 1469598103934665603ULL); g_click_nseen = 0;
    free(d);
    return sound_hook(1);
}
/* the volume the game last gave its click (hundredths of a dB), or 1 when not seen; set: a kept value (from before) */
EXPORT int mmn_sound_volume(int set) { if (set <= 0) { g_ui_vol = set; g_ui_vol_known = 1; } return g_ui_vol_known ? g_ui_vol : 1; }
/* a WAV played at the game's sound-effect volume, and at gain (0..1) of that; 0, or why not */
EXPORT int mmn_play_sound(const char *path, float gain) {
    if (!g_ds) {
        if (!g_dsound) g_dsound = LoadLibraryA("dsound.dll");
        HRESULT(WINAPI *create)(LPCGUID, LPDIRECTSOUND *, LPUNKNOWN) = g_dsound ? (void *)GetProcAddress(g_dsound, "DirectSoundCreate") : NULL;
        if (!create || FAILED(create(NULL, &g_ds, NULL))) { g_ds = NULL; return 1; }
        if (!g_game_hwnd && g_dev) { D3DDEVICE_CREATION_PARAMETERS cp; if (SUCCEEDED(IDirect3DDevice8_GetCreationParameters(g_dev, &cp))) g_game_hwnd = cp.hFocusWindow; }
        IDirectSound_SetCooperativeLevel(g_ds, g_game_hwnd ? g_game_hwnd : GetDesktopWindow(), DSSCL_NORMAL);
    }
    int slot = -1;
    for (int i = 0; i < 4 && slot < 0; i++) if (g_snd[i].b && !strcmp(g_snd[i].path, path)) slot = i;
    if (slot < 0) {
        for (int i = 0; i < 4 && slot < 0; i++) if (!g_snd[i].b) slot = i;
        if (slot < 0) { slot = 0; IDirectSoundBuffer_Release(g_snd[0].b); g_snd[0].b = NULL; }
        WAVEFORMATEX wf; DWORD n; uint8_t *d = read_wav(path, &wf, &n);
        if (!d) return 2;
        DSBUFFERDESC bd = { sizeof bd, DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS, n, 0, &wf };
        IDirectSoundBuffer *b = NULL;
        if (FAILED(IDirectSound_CreateSoundBuffer(g_ds, &bd, &b, NULL))) { free(d); return 3; }
        void *p1, *p2; DWORD n1, n2;
        if (SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, n, &p1, &n1, &p2, &n2, 0))) {
            memcpy(p1, d, n1); if (p2) memcpy(p2, d + n1, n2);
            IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
        }
        free(d);
        snprintf(g_snd[slot].path, sizeof g_snd[slot].path, "%s", path); g_snd[slot].b = b;
    }
    IDirectSoundBuffer *b = g_snd[slot].b;
    LONG v = g_ui_vol_known ? g_ui_vol : 0;
    if (gain <= 0.001f) return 0;
    if (gain < 1) v += (LONG)(2000 * log10f(gain));       /* (hundredths of a dB) */
    if (v < DSBVOLUME_MIN) v = DSBVOLUME_MIN;
    IDirectSoundBuffer_SetVolume(b, v);
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    g_self++;                                             /* (our own play: not the game's) */
    HRESULT hr = IDirectSoundBuffer_Play(b, 0, 0, 0);
    g_self--;
    return SUCCEEDED(hr) ? 0 : 4;
}
static void sound_release(void) {
    for (int i = 0; i < 4; i++) if (g_snd[i].b) { IDirectSoundBuffer_Release(g_snd[i].b); g_snd[i].b = NULL; }
    if (g_ds) { IDirectSound_Release(g_ds); g_ds = NULL; }
}
