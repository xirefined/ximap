/* The buttons' sounds, as the game plays its own. DirectSound's IDirectSoundBuffer::Play is patched (in its class's
 * vtable, which all secondary buffers share: found from a buffer of our own), and SetVolume with it, while
 * ximap is installed, to know the game's button click when the game plays it or sets its volume (by its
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
static int g_dsb_cov[2];                      /* (a slot left covered at uninstall: something over ours calls ours) */

#define CLICK_BYTES 196608u                   /* the game's click: 2.048 s of 48 kHz mono, the sound and its silence */
#define CLICK_HASH 0xaee54b33b3a08b1aULL
#define CLICK_MUTED (-5000)                  /* (a volume at or below: muted for now, not the setting; hundredths of a dB) */
static uint8_t *g_click_pcm; static DWORD g_click_n;   /* the game's click's sound (copied), once seen */
static WAVEFORMATEX g_click_wf;
static LONG g_ui_vol; static int g_ui_vol_known;   /* the volume the game gives it (hundredths of a dB, 0 loudest) */
static DWORD g_ui_focus = 0;                  /* DSBCAPS_GLOBALFOCUS when the game's click has it */

static uint64_t fnv(const uint8_t *p, DWORD n, uint64_t h) { for (DWORD i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; } return h; }
static void sound_release(void);
/* the game's click: its sound copied, its volume (v, or the buffer's own when v is 1) and focus behaviour noted, when
 * the game plays it or sets its volume. Checked by its bytes every time: the game reuses its buffers for other sounds
 * of the same length, whose volumes (a distant sound's, a fade) are not the sound-effect volume. Hashed until it has
 * been seen, compared with the copy after. */
static CRITICAL_SECTION g_snd_cs;             /* (the game's sound calls come on its threads, ours on the render thread) */
static void note_click_(IDirectSoundBuffer *b, LONG v, const DSBCAPS *pc);
static void note_click(IDirectSoundBuffer *b, LONG v) {
    DSBCAPS caps = { sizeof caps };
    if (FAILED(IDirectSoundBuffer_GetCaps(b, &caps)) || caps.dwBufferBytes != CLICK_BYTES) return;
    EnterCriticalSection(&g_snd_cs); note_click_(b, v, &caps); LeaveCriticalSection(&g_snd_cs);
}
static void note_click_(IDirectSoundBuffer *b, LONG v, const DSBCAPS *pc) {
    DSBCAPS caps = *pc;
    int is = 0;
    WAVEFORMATEX wf; DWORD got = 0; void *p1, *p2; DWORD n1, n2;
    if (SUCCEEDED(IDirectSoundBuffer_GetFormat(b, &wf, sizeof wf, &got)) && wf.wFormatTag == WAVE_FORMAT_PCM &&
        SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER))) {
        if (g_click_pcm) is = n1 + n2 == g_click_n && !memcmp(p1, g_click_pcm, n1) && (!p2 || !memcmp(p2, g_click_pcm + n1, n2));
        else {
            uint64_t h = fnv(p1, n1, 1469598103934665603ULL); if (p2) h = fnv(p2, n2, h);
            if ((is = h == CLICK_HASH) && (g_click_pcm = malloc(n1 + n2)) != NULL) {
                memcpy(g_click_pcm, p1, n1); if (p2) memcpy(g_click_pcm + n1, p2, n2);
                g_click_n = n1 + n2; g_click_wf = wf; g_click_wf.cbSize = 0;
            }
        }
        IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
    }
    if (!is) return;
    /* (its volume the sound-effect volume, unless the game has it muted for now: in the background it turns its
     * sounds right down (-100 dB), and that taken for the setting kept the buttons silent for good) */
    if ((v != 1 || SUCCEEDED(IDirectSoundBuffer_GetVolume(b, &v))) && v > CLICK_MUTED) { g_ui_vol = v; g_ui_vol_known = 1; }
    DWORD focus = caps.dwFlags & DSBCAPS_GLOBALFOCUS;
    if (focus != g_ui_focus) { g_ui_focus = focus; sound_release(); }   /* (our copies made again with the game's focus) */
}
static HRESULT __stdcall sw_Play(IDirectSoundBuffer *b, DWORD r, DWORD p, DWORD fl) {
    if (g_active && !g_self) note_click(b, 1);            /* (the game's plays: not our buttons'; uninstalled, nothing) */
    return g_dsb_play(b, r, p, fl);
}
static HRESULT __stdcall sw_SetVolume(IDirectSoundBuffer *b, LONG v) {
    HRESULT hr = g_dsb_vol(b, v);
    if (g_active && !g_self && SUCCEEDED(hr)) note_click(b, v);   /* (the game's sound-effect volume changed) */
    return hr;
}
static void patch(void **slot, void *fn) {
    DWORD old;
    if (VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old)) { *slot = fn; VirtualProtect(slot, sizeof(void *), old, &old); }
}
/* p is in dsound.dll itself (a slot as DirectSound set it, not a hook's) */
static int in_dsound(void *p) {
    HMODULE m = NULL;
    return g_dsound && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &m) && m == g_dsound;
}
/* the hook in place (at install) or taken out (at uninstall); 0, or why not. A slot something else patched over ours
 * (it calls ours, which passes on) is left to it at uninstall, the original kept: installing again then leaves it as
 * it is (ours still in its chain), never taking that hook for the original (ours would call itself round) */
static int sound_hook(int on) {
    if (!on) {
        /* (put back only where the slot is still ours: something patched after us keeps calling ours, which passes on) */
        if (g_dsb_slot) {
            g_dsb_cov[0] = *g_dsb_slot != (void *)sw_Play; g_dsb_cov[1] = *g_dsb_vslot != (void *)sw_SetVolume;
            if (!g_dsb_cov[0]) patch(g_dsb_slot, (void *)g_dsb_play);
            if (!g_dsb_cov[1]) patch(g_dsb_vslot, (void *)g_dsb_vol);
            g_dsb_slot = g_dsb_vslot = NULL;
        }
        return 0;
    }
    if (g_dsb_slot) return 0;
    static int cs; if (!cs) { InitializeCriticalSection(&g_snd_cs); cs = 1; }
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
    void *cur = *g_dsb_slot, *vcur = *g_dsb_vslot;
    /* (each slot: ours already, or covered by a hook still over ours, kept as it is; else its original noted, ours put) */
    if (!(cur == (void *)sw_Play && g_dsb_play) && !(g_dsb_cov[0] && g_dsb_play && !in_dsound(cur))) {
        g_dsb_play = (DSBPlay_t)cur; patch(g_dsb_slot, (void *)sw_Play);
    }
    if (!(vcur == (void *)sw_SetVolume && g_dsb_vol) && !(g_dsb_cov[1] && g_dsb_vol && !in_dsound(vcur))) {
        g_dsb_vol = (DSBVol_t)vcur; patch(g_dsb_vslot, (void *)sw_SetVolume);
    }
    g_dsb_cov[0] = g_dsb_cov[1] = 0;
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
EXPORT int xm_sound_volume(int set) { if (set <= 0) { g_ui_vol = set; g_ui_vol_known = 1; } return g_ui_vol_known ? g_ui_vol : 1; }
/* (the volume until the game's is known: before it has played its click on a fresh install. Quieter than full (0 dB,
 * which may be far louder than the game's sound effects are set); not measured: a quiet start until the game's comes) */
#define UI_VOL_UNKNOWN (-1000)
/* a value the game keeps in the registry (its config: "0007", sound on 1, off 0), as it reads it: HKLM\SOFTWARE\
 * PlayOnlineUS (else PlayOnline, PlayOnlineEU)\SquareEnix\FinalFantasyXI, the 32-bit view; -1 when not there. For
 * Windower, which gives its addons no config (Ashita's boot config overrides these, and the addon reads that) */
EXPORT int xm_game_registry(const char *name) {
    static const char *const K[] = { "SOFTWARE\\PlayOnlineUS\\SquareEnix\\FinalFantasyXI", "SOFTWARE\\PlayOnline\\SquareEnix\\FinalFantasyXI",
                                      "SOFTWARE\\PlayOnlineEU\\SquareEnix\\FinalFantasyXI" };
    if (!name) return -1;
    for (int i = 0; i < 3; i++) {
        HKEY k; DWORD v = 0, n = sizeof v, t = 0;
        if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, K[i], 0, KEY_READ | KEY_WOW64_32KEY, &k) != ERROR_SUCCESS) continue;
        LONG r = RegQueryValueExA(k, name, NULL, &t, (BYTE *)&v, &n);
        RegCloseKey(k);
        if (r == ERROR_SUCCESS && t == REG_DWORD) return (int)v;
    }
    return -1;
}
/* the game's click, once seen, saved as a WAV at path (the addon's click.wav: there from the start next time, on
 * Windower too): 1 saved, 0 not seen yet or not written */
EXPORT int xm_click_save(const char *path) {
    if (!path || !g_click_pcm) return 0;
    EnterCriticalSection(&g_snd_cs);
    int ok = 0;
    FILE *f = fopen(path, "wb");
    if (f) {
        uint32_t n = g_click_n, fmt = 16, riff = 4 + 8 + fmt + 8 + n;
        WAVEFORMATEX w = g_click_wf;
        ok = fwrite("RIFF", 1, 4, f) == 4 && fwrite(&riff, 4, 1, f) == 1 && fwrite("WAVEfmt ", 1, 8, f) == 8 && fwrite(&fmt, 4, 1, f) == 1 &&
             fwrite(&w, 1, 16, f) == 16 && fwrite("data", 1, 4, f) == 4 && fwrite(&n, 4, 1, f) == 1 && fwrite(g_click_pcm, 1, n, f) == n;
        fclose(f);
        if (!ok) DeleteFileA(path);
    }
    LeaveCriticalSection(&g_snd_cs);
    return ok;
}
/* a button's sound at the game's volume times gain (0..1): click (1) the game's own click once it has been seen,
 * else path (a WAV); 0, or why not */
/* the last button sound, for /xm status: [0] its result (xm_play_sound's), [1] the device's answer (HRESULT),
 * [2] the volume given (hundredths of a dB), [3] its buffer's status after Play (DSBSTATUS bits), [4] the game's focus
 * behaviour (1: heard when the game is in the background), [5] the game's window is in front, [6] the click is the
 * game's own (copied) */
static double g_snd_last[7];
static int play_sound(const char *path, float gain, int click);
EXPORT int xm_sound_last(double *out, int n) { for (int i = 0; i < n && i < 7; i++) out[i] = g_snd_last[i]; return 7; }
EXPORT int xm_play_sound(const char *path, float gain, int click) {
    if (!g_dsb_slot) return 6;                   /* (not installed) */
    EnterCriticalSection(&g_snd_cs);
    g_snd_last[1] = g_snd_last[2] = g_snd_last[3] = 0;
    int r = play_sound(path, gain, click);
    g_snd_last[0] = r; g_snd_last[4] = g_ui_focus != 0; g_snd_last[5] = g_game_hwnd && GetForegroundWindow() == g_game_hwnd;
    g_snd_last[6] = g_click_pcm != NULL;
    LeaveCriticalSection(&g_snd_cs);
    return r;
}
static int play_sound(const char *path, float gain, int click) {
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
        HRESULT ch = IDirectSound_CreateSoundBuffer(g_ds, &bd, &b, NULL);
        if (FAILED(ch)) { free(d); g_snd_last[1] = (double)(DWORD)ch; return 3; }
        void *p1, *p2; DWORD n1, n2;
        if (SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, n, &p1, &n1, &p2, &n2, 0))) {
            memcpy(p1, d, n1); if (p2) memcpy(p2, d + n1, n2);
            IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
        }
        free(d);
        snprintf(g_snd[slot].path, sizeof g_snd[slot].path, "%s", path); g_snd[slot].b = b;
    }
    IDirectSoundBuffer *b = g_snd[slot].b;
    LONG v = g_ui_vol_known ? g_ui_vol : UI_VOL_UNKNOWN;
    if (gain < 1) v += (LONG)(2000 * log10f(gain));       /* (hundredths of a dB) */
    if (v < DSBVOLUME_MIN) v = DSBVOLUME_MIN;
    g_self++; IDirectSoundBuffer_SetVolume(b, v); g_self--;
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    g_self++; HRESULT hr = IDirectSoundBuffer_Play(b, 0, 0, 0); g_self--;
    DWORD stat = 0; IDirectSoundBuffer_GetStatus(b, &stat);
    g_snd_last[1] = (double)(DWORD)hr; g_snd_last[2] = v; g_snd_last[3] = stat;
    return SUCCEEDED(hr) ? 0 : 4;
}
static void sound_release(void) {
    for (int i = 0; i < 4; i++) if (g_snd[i].b) { IDirectSoundBuffer_Release(g_snd[i].b); g_snd[i].b = NULL; }
    if (g_ds) { IDirectSound_Release(g_ds); g_ds = NULL; }
}
static void sound_forget(void) {
    EnterCriticalSection(&g_snd_cs);
    sound_release();
    free(g_click_pcm); g_click_pcm = NULL; g_click_n = 0;
    LeaveCriticalSection(&g_snd_cs);
}
