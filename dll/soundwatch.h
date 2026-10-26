/* The buttons' sounds, as the game plays its own. DirectSound's IDirectSoundBuffer::Play is patched (in its class's
 * vtable, which all secondary buffers share: found from a buffer of our own), and SetVolume with it, while
 * minimapnative is installed, to know the game's button click when the game plays it or sets its volume (by its
 * length and a hash of its bytes, measured from the game's): its sound is copied, and its volume and focus behaviour
 * noted. The buttons' click plays that copy (click.wav until the game has played its click), and the hover (the game's
 * se000001 at 48 kHz: the game plays it some other way, never seen here) our hover.wav, both in buffers of our own (the
 * game's own buffer is not played: the game stops and reuses its buffers) at the volume the game last gave its click
 * and with its focus behaviour. */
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
static uint8_t *g_click_pcm; static DWORD g_click_n;   /* the game's click's sound (copied), once seen */
static WAVEFORMATEX g_click_wf;
static IDirectSoundBuffer *g_click_last;     /* (the game's buffer it was last seen in: not held, only compared) */
static LONG g_ui_vol; static int g_ui_vol_known;   /* the volume the game gives it (hundredths of a dB, 0 loudest) */
static DWORD g_ui_focus = 0;                  /* DSBCAPS_GLOBALFOCUS when the game's click has it */

static uint64_t fnv(const uint8_t *p, DWORD n, uint64_t h) { for (DWORD i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h; }
static void sound_release(void);
/* the game's click: its sound copied, its volume (v, or the buffer's own when v is 1) and focus behaviour noted, when
 * the game plays it or sets its volume. Checked by its bytes when in a buffer not last seen with it (the game's buffers
 * come and go) */
static void note_click(IDirectSoundBuffer *b, LONG v) {
    DSBCAPS caps = { sizeof caps };
    if (FAILED(IDirectSoundBuffer_GetCaps(b, &caps)) || caps.dwBufferBytes != CLICK_BYTES) return;
    if (b != g_click_last) {
        int is = 0;
        WAVEFORMATEX wf; DWORD got = 0; void *p1, *p2; DWORD n1, n2;
        if (SUCCEEDED(IDirectSoundBuffer_GetFormat(b, &wf, sizeof wf, &got)) && wf.wFormatTag == WAVE_FORMAT_PCM &&
            SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER))) {
            uint64_t h = fnv(p1, n1, 1469598103934665603ULL); if (p2) h = fnv(p2, n2, h);
            is = h == CLICK_HASH;
            if (is && !g_click_pcm && (g_click_pcm = malloc(n1 + n2)) != NULL) {
                memcpy(g_click_pcm, p1, n1); if (p2) memcpy(g_click_pcm + n1, p2, n2);
                g_click_n = n1 + n2; g_click_wf = wf; g_click_wf.cbSize = 0;
            }
            IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
        }
        if (!is) { if (b == g_click_last) g_click_last = NULL; return; }
        g_click_last = b;
    }
    if (v != 1 || SUCCEEDED(IDirectSoundBuffer_GetVolume(b, &v))) { g_ui_vol = v; g_ui_vol_known = 1; }
    DWORD focus = caps.dwFlags & DSBCAPS_GLOBALFOCUS;
    if (focus != g_ui_focus) { g_ui_focus = focus; sound_release(); }   /* (our copies made again with the game's focus) */
}
static HRESULT __stdcall sw_Play(IDirectSoundBuffer *b, DWORD r, DWORD p, DWORD fl) {
    if (!g_self) note_click(b, 1);                        /* (the game's plays: not our buttons') */
    return g_dsb_play(b, r, p, fl);
}
static HRESULT __stdcall sw_SetVolume(IDirectSoundBuffer *b, LONG v) {
    HRESULT hr = g_dsb_vol(b, v);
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
/* a button's sound at the game's volume times gain (0..1): click (1) the game's own click once it has been seen,
 * else path (a WAV); 0, or why not */
EXPORT int mmn_play_sound(const char *path, float gain, int click) {
    if (gain <= 0.001f) return 0;
    if (click && g_click_pcm) path = "<the game's click>";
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
        WAVEFORMATEX wf; DWORD n; uint8_t *d;
        if (path[0] == '<') { wf = g_click_wf; n = g_click_n; if ((d = malloc(n)) != NULL) memcpy(d, g_click_pcm, n); }
        else d = read_wav(path, &wf, &n);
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
    free(g_click_pcm); g_click_pcm = NULL; g_click_n = 0; g_click_last = NULL;
}
