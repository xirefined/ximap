"""The game's sound effects (sound\\win\\se\\*\\*.spw, "SeWave") as WAV files: for finding which one a sound is, and
for the hover minimapnative's buttons play (the game's own sound, decoded on this PC, never shipped).
SeWave: a 0x30-byte header (format at 0x0C: 0 ADPCM, 1 16-bit PCM; blocks at 0x14; channels at 0x2A), then the
sound. ADPCM: 9-byte blocks of 16 samples, a header byte (filter in its high nibble, shift in its low) and 8 bytes of
4-bit samples, low nibble first, predicted from the two before (the PlayStation's filters); stereo: blocks
alternate by channel.
usage: spw2wav.py <out folder> <rate> <file.spw> [...]"""
import os, struct, sys, wave
import numpy as np

COEF = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]

def decode(data):
    assert data[:6] == b'SeWave', 'not a SeWave file'
    fmt, ident, blocks = struct.unpack_from('<III', data, 0x0C)
    channels = max(1, data[0x2A])
    body = data[0x30:]
    if fmt == 1:                                            # 16-bit PCM
        pcm = np.frombuffer(body[:len(body) // 2 * 2], '<i2')
        return pcm.reshape(-1, channels) if channels > 1 else pcm[:, None], channels
    out = [[] for _ in range(channels)]
    hist = [[0, 0] for _ in range(channels)]
    nb = len(body) // 9
    for b in range(nb):
        ch = b % channels
        blk = body[b * 9:b * 9 + 9]
        filt, shift = blk[0] >> 4, blk[0] & 15
        c1, c2 = COEF[filt] if filt < 5 else (0, 0)
        h1, h2 = hist[ch]
        o = out[ch]
        for i in range(16):
            n = (blk[1 + i // 2] >> (4 * (i & 1))) & 15
            if n >= 8: n -= 16
            s = ((n << 12) >> shift) + (h1 * c1 + h2 * c2) // 64
            s = max(-32768, min(32767, s))
            o.append(s); h2, h1 = h1, s
        hist[ch] = [h1, h2]
    n = min(len(x) for x in out)
    return np.array([x[:n] for x in out], np.int16).T, channels

if __name__ == '__main__':
    out, rate, files = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
    os.makedirs(out, exist_ok=True)
    for f in files:
        pcm, ch = decode(open(f, 'rb').read())
        name = os.path.join(out, os.path.splitext(os.path.basename(f))[0] + '.wav')
        with wave.open(name, 'wb') as w:
            w.setnchannels(ch); w.setsampwidth(2); w.setframerate(rate); w.writeframes(pcm.astype('<i2').tobytes())
        print(os.path.basename(name), '%.2f s' % (len(pcm) / rate), 'peak', int(np.abs(pcm).max()))
