/* The buttons' sounds, as the game plays its own. DirectSound's IDirectSoundBuffer::Play is patched (in its class's
 * vtable, which all secondary buffers share: found from a buffer of our own), and SetVolume with it, while
 * minimapnative is installed, to know the game's button click when the game plays it or sets its volume (by its length and a hash of its bytes, measured from the
 * game's): that buffer is kept, and the buttons' click plays it, through the game's own sound (its volume, its focus
 * behaviour). The hover (the game's se000001 at 48 kHz: the game plays it some other way, never seen here) is our copy,
 * played at the volume the game last gave its click and with that buffer's focus behaviour. */
#include <mmsystem.h>
#include <dsound.h>

typedef HRESULT(__stdcall *DSBPlay_t)(IDirectSoundBuffer *, DWORD, DWORD, DWORD);
typedef HRESULT(__stdcall *DSBVol_t)(IDirectSoundBuffer *, LONG);
static DSBPlay_t g_dsb_play;                  /* the originals */
static DSBVol_t g_dsb_vol;
static void **g_dsb_slot, **g_dsb_vslot;      /* the vtable slots patched */
static HMODULE g_dsound;

#define CLICK_BYTES 196608u                   /* the game's click: 2.048 s of 48 kHz mono, the sound and its silence */
#define CLICK_HASH 0xaee54b33b3a08b1aULL
static IDirectSoundBuffer *g_game_click;      /* the game's own click (held), once seen */
static LONG g_ui_vol; static int g_ui_vol_known;   /* the volume the game gives it (hundredths of a dB, 0 loudest) */
static DWORD g_ui_focus = 0;                  /* DSBCAPS_GLOBALFOCUS when the game's click has it */

static uint64_t fnv(const uint8_t *p, DWORD n, uint64_t h) { for (DWORD i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h; }
static void sound_release(void);
/* the game's click: kept, with its volume (v, or the buffer's own when v is 1) and focus behaviour, when the game plays
 * it or sets its volume. Checked by its bytes each time (not remembered by address: the game's buffers come and go) */
static void note_click(IDirectSoundBuffer *b, LONG v) {
    DSBCAPS caps = { sizeof caps };
    if (FAILED(IDirectSoundBuffer_GetCaps(b, &caps)) || caps.dwBufferBytes != CLICK_BYTES) return;
    if (b != g_game_click) {
        int is = 0;
        WAVEFORMATEX wf; DWORD got = 0; void *p1, *p2; DWORD n1, n2;
        if (SUCCEEDED(IDirectSoundBuffer_GetFormat(b, &wf, sizeof wf, &got)) && wf.wFormatTag == WAVE_FORMAT_PCM &&
            SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER))) {
            uint64_t h = fnv(p1, n1, 1469598103934665603ULL); if (p2) h = fnv(p2, n2, h);
            IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
            is = h == CLICK_HASH;
        }
        if (!is) return;
    }
    if (v != 1 || SUCCEEDED(IDirectSoundBuffer_GetVolume(b, &v))) { g_ui_vol = v; g_ui_vol_known = 1; }
    DWORD focus = caps.dwFlags & DSBCAPS_GLOBALFOCUS;
    if (focus != g_ui_focus) { g_ui_focus = focus; sound_release(); }   /* (our copies made again with the game's focus) */
    if (g_game_click != b) {
        if (g_game_click) IDirectSoundBuffer_Release(g_game_click);
        g_game_click = b; IDirectSoundBuffer_AddRef(b);
    }
}
/* TEMPORARY (0.8.1 research): the game's Play and SetVolume calls, logged while /mmn sounddebug is on */
static FILE *g_sdbg; static int g_sdbg_n;
static void sdbg(const char *op, IDirectSoundBuffer *b, LONG v) {
    if (!g_sdbg || g_sdbg_n++ > 5000) return;
    DSBCAPS caps = { sizeof caps }; IDirectSoundBuffer_GetCaps(b, &caps);
    LONG cur = 0; IDirectSoundBuffer_GetVolume(b, &cur);
    fprintf(g_sdbg, "%lu %s %p bytes %lu flags %lx vol %ld cur %ld", GetTickCount(), op, (void *)b, caps.dwBufferBytes, caps.dwFlags, v, cur);
    if (caps.dwBufferBytes == CLICK_BYTES) {
        void *p1, *p2; DWORD n1, n2;
        if (SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER))) {
            int peak = 0; const short *sm = p1; for (DWORD i = 0; i < n1 / 2; i++) { int a = sm[i] < 0 ? -sm[i] : sm[i]; if (a > peak) peak = a; }
            fprintf(g_sdbg, " hash %016llx peak %d", (unsigned long long)fnv(p1, n1, 1469598103934665603ULL), peak);
            IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
        }
    }
    fprintf(g_sdbg, "%s\n", b == g_game_click ? " (held)" : ""); fflush(g_sdbg);
}
EXPORT int mmn_sound_debug(const char *path) {
    if (g_sdbg) { fclose(g_sdbg); g_sdbg = NULL; }
    if (path && path[0]) { g_sdbg = fopen(path, "w"); g_sdbg_n = 0; }
    return g_sdbg != NULL;
}
static HRESULT __stdcall sw_Play(IDirectSoundBuffer *b, DWORD r, DWORD p, DWORD fl) {
    if (!g_self) sdbg("play", b, 1);
    if (!g_self) note_click(b, 1);                        /* (the game's plays: not our buttons') */
    return g_dsb_play(b, r, p, fl);
}
static HRESULT __stdcall sw_SetVolume(IDirectSoundBuffer *b, LONG v) {
    HRESULT hr = g_dsb_vol(b, v);
    if (!g_self) sdbg("setvol", b, v);
    if (!g_self && SUCCEEDED(hr)) note_click(b, v);       /* (the game's sound-effect volume changed) */
    return hr;
}
static void patch(void **slot, void *fn) {
    DWORD old;
    if (VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) { *slot = fn; VirtualProtect(slot, sizeof(void *), old, &old); }
}
/* the hook in place (at install) or taken out (at uninstall); 0, or why not */
static int sound_hook(int on) {
    if (!on) {
        if (g_dsb_slot) { patch(g_dsb_slot, (void *)g_dsb_play); patch(g_dsb_vslot, (void *)g_dsb_vol); g_dsb_slot = g_dsb_vslot = NULL; }
        return 0;
    }
    if (g_dsb_slot) return 0;
    if (!g_dsound) g_dsound = LoadLibraryA("dsound.dll");
    HRESULT(WINAPI *create)(LPCGUID, LPDIRECTSOUND *, LPUNKNOWN) = g_dsound ? (void *)GetProcAddress(g_dsound, "DirectSoundCreate") : NULL;
    IDirectSound *d = NULL; IDirectSoundBuffer *buf = NULL;
    if (!create || FAILED(create(NULL, &d, NULL))) return 1;
    IDirectSound_SetCooperativeLevel(d, GetDesktopWindow(), DSSCL_NORMAL);
    WAVEFORMATEX wf = { WAVE_FORMAT_PCM, 1, 22050, 44100, 2, 16, 0 };
    DSBUFFERDESC bd = { sizeof bd, 0, 4096, 0, &wf };
    if (FAILED(IDirectSound_CreateSoundBuffer(d, &bd, &buf, NULL))) { IDirectSound_Release(d); return 2; }
    void **vt = *(void ***)buf;
    g_dsb_slot = &vt[offsetof(IDirectSoundBufferVtbl, Play) / sizeof(void *)];
    g_dsb_vslot = &vt[offsetof(IDirectSoundBufferVtbl, SetVolume) / sizeof(void *)];
    g_dsb_play = (DSBPlay_t)*g_dsb_slot; g_dsb_vol = (DSBVol_t)*g_dsb_vslot;
    patch(g_dsb_slot, (void *)sw_Play); patch(g_dsb_vslot, (void *)sw_SetVolume);
    IDirectSoundBuffer_Release(buf); IDirectSound_Release(d);
    return 0;
}

/* (for the self-test, without the game's device) */
EXPORT int mmn_test_sound_hook(int on) { return sound_hook(on); }

/* --- our copies (the hover; the click until the game has played its own) ------------------------------------------ */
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
/* the volume the game last gave its click (hundredths of a dB), or 1 when not seen; set (<= 0): a kept value */
EXPORT int mmn_sound_volume(int set) { if (set <= 0) { g_ui_vol = set; g_ui_vol_known = 1; } return g_ui_vol_known ? g_ui_vol : 1; }
/* 1 when the buttons' click is the game's own (its click seen) */
EXPORT int mmn_sound_game_click(void) { return g_game_click != NULL; }
/* a button's sound: click (1) plays the game's own click when it has been seen and gain is full; otherwise path (a
 * WAV) at the game's volume times gain (0..1); 0, or why not */
EXPORT int mmn_play_sound(const char *path, float gain, int click) {
    if (g_sdbg) { LONG cv = 0; if (g_game_click) IDirectSoundBuffer_GetVolume(g_game_click, &cv);
        fprintf(g_sdbg, "%lu ours click %d gain %.2f held %p held-vol %ld ui-vol %ld\n", GetTickCount(), click, gain, (void *)g_game_click, cv, g_ui_vol); fflush(g_sdbg); }
    if (gain <= 0.001f) return 0;
    if (click && g_game_click && gain >= 0.999f) {
        IDirectSoundBuffer_SetCurrentPosition(g_game_click, 0);
        g_self++; HRESULT hr = g_dsb_play(g_game_click, 0, 0, 0); g_self--;
        return SUCCEEDED(hr) ? 0 : 5;
    }
    if (!path || !path[0]) return 2;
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
        DSBUFFERDESC bd = { sizeof bd, DSBCAPS_CTRLVOLUME | g_ui_focus, n, 0, &wf };   /* (the game's focus behaviour) */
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
    if (gain < 1) v += (LONG)(2000 * log10f(gain));       /* (hundredths of a dB) */
    if (v < DSBVOLUME_MIN) v = DSBVOLUME_MIN;
    g_self++; IDirectSoundBuffer_SetVolume(b, v); g_self--;
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    g_self++; HRESULT hr = IDirectSoundBuffer_Play(b, 0, 0, 0); g_self--;
    return SUCCEEDED(hr) ? 0 : 4;
}
static void sound_release(void) {
    for (int i = 0; i < 4; i++) if (g_snd[i].b) { IDirectSoundBuffer_Release(g_snd[i].b); g_snd[i].b = NULL; }
    if (g_ds) { IDirectSound_Release(g_ds); g_ds = NULL; }
}
static void sound_forget(void) {
    sound_release();
    if (g_game_click) { IDirectSoundBuffer_Release(g_game_click); g_game_click = NULL; }
}
