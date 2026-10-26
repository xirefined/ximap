/* The zoom buttons: two of the game's round buttons (as on its config pages, the window type's 1 to 8) with a minus
 * and a plus from its menu font, at the right of the window's bottom row (or of a row above the map). Drawn as the game draws its own (measured from a
 * capture of the config page): a dark shadow, the button two texels up and left of it (three when it is the one the
 * cursor is on: lifted, and orange), its glyph a texel inside it with a soft shadow taken away two texels lower.
 * Hovered: lifted and orange, as the game's cursor shows a button; pressed: orange, down at its rest. */
typedef struct { float x, y; } btn_t;                 /* a button's shadow's top left, canvas texels */
static btn_t g_btn[2];                                /* 0: minus, 1: plus */
static unsigned g_btn_at;                     /* the frame they were last drawn in */
static int g_btn_on = 1, g_btn_hover = -1, g_btn_press = -1, g_btn_shown, g_btn_cursor = -1, g_btn_top = 0;
static float g_btn_k[2];                              /* (canvas to screen, for the addon) */
#define BTN 15                                        /* the game's: fifteen texels across */
#define BTN_STEP 20                                   /* from one to the next */
#define BTN_ROOM 22                                   /* the room their row takes */

/* the glyphs on the game's menu font sheet: texels x, y, w, h, and their top below the button's inside */
static const struct { int x, y, w, h, top; } BTN_GLYPH[2] = { { 11, 17, 8, 4, 4 }, { 111, 1, 8, 10, 1 } };

static void draw_buttons(void) {
    if (!g_t[T_ROUND] || !g_t[T_FONT]) { g_btn_shown = 0; return; }
    g_btn_shown = 1; g_btn_at = g_presents;
    const float s = 15 / 64.0f;
    ui_states(0);
    IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_ROUND]);
    for (int i = 0; i < 2; i++)
        quad(g_btn[i].x, g_btn[i].y, g_btn[i].x + BTN, g_btn[i].y + BTN, 0, 0, s, s, 0xa9010101, 0xa9010101, 0xa9010101, 0xa9010101);
    ui_states(1);
    for (int i = 0; i < 2; i++) {
        int lit = i == g_btn_hover || i == g_btn_press, up = (i == g_btn_hover && i != g_btn_press) ? 3 : 2;
        float bx = g_btn[i].x - up, by = g_btn[i].y - up;
        DWORD c = lit ? 0xa9613c20 : 0xa9616180;
        IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_ROUND]);
        quad(bx, by, bx + BTN, by + BTN, 0, 0, s, s, c, c, c, c);
        /* the glyph: its shadow taken away two texels lower, then the glyph added */
        DWORD gs = lit ? 0x31805020 : 0x31808080, gc = lit ? 0xc0805020 : 0xc0808080;
        float gx = bx + 1, gy = by + 1 + BTN_GLYPH[i].top;   /* (a texel inside, as the game's numbers) */
        float u0 = BTN_GLYPH[i].x / 256.0f, v0 = BTN_GLYPH[i].y / 256.0f, u1 = (BTN_GLYPH[i].x + BTN_GLYPH[i].w) / 256.0f, v1 = (BTN_GLYPH[i].y + BTN_GLYPH[i].h) / 256.0f;
        IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_FONT]);
        IDirect3DDevice8_SetRenderState(g_dev, D3DRS_BLENDOP, D3DBLENDOP_REVSUBTRACT);
        quad(gx + 2, gy + 2, gx + 2 + BTN_GLYPH[i].w, gy + 2 + BTN_GLYPH[i].h, u0, v0, u1, v1, gs, gs, gs, gs);
        IDirect3DDevice8_SetRenderState(g_dev, D3DRS_BLENDOP, D3DBLENDOP_ADD);
        quad(gx, gy, gx + BTN_GLYPH[i].w, gy + BTN_GLYPH[i].h, u0, v0, u1, v1, gc, gc, gc, gc);
    }
}


/* the game's menu cursor on the button the controller has, drawn after everything else in the window (it points over
 * the line beside the buttons) */
static void draw_btn_cursor(void) {
    if (!g_btn_shown) return;
    /* as the game draws it at a menu's item (measured from a capture): its arrow, in the frame the game's own shows (anim_rect), its texels at a canvas texel each, its right
     * edge at the item's left, level with its middle */
    if (g_btn_cursor >= 0 && g_btn_cursor < 2 && g_t[T_CURSOR]) {
        int i = g_btn_cursor, up = (i == g_btn_hover && i != g_btn_press) ? 3 : 2;
        float r[4]; anim_rect(0, r);
        float w = r[2] - r[0], h = r[3] - r[1];
        float bx = g_btn[i].x - up, my = g_btn[i].y - up + BTN / 2.0f;
        float x1 = bx + 1, x0 = x1 - w, y0 = floorf(my - h / 2) + 0.5f;
        ui_states(0);
        IDirect3DDevice8_SetTexture(g_dev, 0, g_t[T_CURSOR]);
        quad(x0, y0, x1, y0 + h, r[0] / 64, r[1] / 64, r[2] / 64, r[3] / 64, 0xc0808080, 0xc0808080, 0xc0808080, 0xc0808080);
    }
}
/* the square window's buttons in a row above the map (1) or below it (0) */
EXPORT void mmn_buttons_top(int top) { g_btn_top = top; }
/* which button the game's menu cursor is drawn at (the controller's: 0 minus, 1 plus, -1 none) */
EXPORT void mmn_button_cursor(int which) { g_btn_cursor = which; }
/* on: the buttons drawn; hover, press: which (0 minus, 1 plus, -1 none) */
EXPORT void mmn_buttons(int on, int hover, int press) { g_btn_on = on; g_btn_hover = hover; g_btn_press = press; }
/* where they are on screen, for the mouse: out[0..7] minus then plus (x0, y0, x1, y1, pixels), out[8] shown
 * (1, or 0: not drawn, the window hidden or the game's sheets not seen yet); no more than n are written */
EXPORT int mmn_button_rects(double *out, int n) {
    double o[9];
    for (int i = 0; i < 2; i++) {
        o[4 * i] = (g_btn[i].x - 2) * g_btn_k[0]; o[4 * i + 1] = (g_btn[i].y - 2) * g_btn_k[1];
        o[4 * i + 2] = (g_btn[i].x - 2 + BTN) * g_btn_k[0]; o[4 * i + 3] = (g_btn[i].y - 2 + BTN) * g_btn_k[1];
    }
    o[8] = g_btn_shown && g_btn_on && g_presents - g_btn_at <= 2;   /* (drawn lately: not where they were before the map went) */
    for (int i = 0; i < n && i < 9; i++) out[i] = o[i];
    return 9;
}

/* The game's sound effect (sound\win\se\...\*.spw, "SeWave") as a WAV file, for the buttons' hover (made on this PC
 * from the game's own sound). SeWave: a 0x30-byte header (format at 0x0C: 0 ADPCM, 1 16-bit PCM; channels at 0x2A),
 * then the sound; ADPCM: 9-byte blocks of 16 samples (a header byte: filter high, shift low; 4-bit samples, low
 * nibble first), predicted from the two before, blocks alternating by channel. Returns 0, or why not. */
EXPORT int mmn_make_wav(const char *spw, const char *wav, int rate) {
    FILE *f = fopen(spw, "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0x30 || n > (16 << 20)) { fclose(f); return 2; }
    uint8_t *d = malloc(n);
    if (!d || fread(d, 1, n, f) != (size_t)n) { fclose(f); free(d); return 2; }
    fclose(f);
    if (memcmp(d, "SeWave", 6)) { free(d); return 3; }
    uint32_t fmt; memcpy(&fmt, d + 0x0C, 4);
    int ch = d[0x2A] ? d[0x2A] : 1;
    if (ch > 2) { free(d); return 3; }                  /* (mono or stereo only) */
    const uint8_t *body = d + 0x30; long blen = n - 0x30;
    int16_t *pcm; long frames;
    if (fmt == 1) { frames = blen / 2 / ch; pcm = malloc(frames * ch * 2); if (pcm) memcpy(pcm, body, frames * ch * 2); }
    else {
        static const int CO[5][2] = { { 0, 0 }, { 60, 0 }, { 115, -52 }, { 98, -55 }, { 122, -60 } };
        long nb = blen / 9; frames = nb / ch * 16;
        pcm = calloc(frames * ch + 16, 2);
        int h1[8] = { 0 }, h2[8] = { 0 };
        for (long b = 0; pcm && b < nb; b++) {
            int c = b % ch; long fr0 = (b / ch) * 16;
            const uint8_t *k = body + b * 9;
            int filt = k[0] >> 4, shift = k[0] & 15, c1 = filt < 5 ? CO[filt][0] : 0, c2 = filt < 5 ? CO[filt][1] : 0;
            for (int i = 0; i < 16 && fr0 + i < frames; i++) {
                int v = (k[1 + i / 2] >> (4 * (i & 1))) & 15; if (v >= 8) v -= 16;
                int smp = ((v << 12) >> shift) + ((h1[c] * c1 + h2[c] * c2) >> 6);   /* (rounded down, as spw2wav.py) */
                smp = smp > 32767 ? 32767 : smp < -32768 ? -32768 : smp;
                pcm[(fr0 + i) * ch + c] = (int16_t)smp; h2[c] = h1[c]; h1[c] = smp;
            }
        }
    }
    free(d);
    if (!pcm) return 4;
    f = fopen(wav, "wb");
    if (!f) { free(pcm); return 5; }
    uint32_t bytes = frames * ch * 2, riff = 36 + bytes, fmtlen = 16, sr = rate, br = rate * ch * 2;
    uint16_t pcmfmt = 1, chn = ch, align = ch * 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtlen, 4, 1, f);
    fwrite(&pcmfmt, 2, 1, f); fwrite(&chn, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f); fwrite(pcm, 2, frames * ch, f);
    fclose(f); free(pcm);
    return 0;
}
