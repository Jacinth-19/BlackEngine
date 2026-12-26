#!/usr/bin/env python3
"""Generate the nightclub audio loops: a 128 BPM techno track (16 bars, loopable)
and a crowd ambience bed. Original synthesis, see levels/nightclub.blevel."""
import numpy as np
from scipy.io.wavfile import write as wavwrite
from scipy.signal import butter, sosfilt

SR = 44100
BPM = 128.0
BEAT = 60.0 / BPM
BARS = 16
N = int(SR * BEAT * 4 * BARS)
rng = np.random.default_rng(42)
L = np.zeros(N); R = np.zeros(N)

def add(sig, at, pan=0.0, gain=1.0):
    n = len(sig); i0 = int(at)
    if i0 >= N: return
    n = min(n, N - i0)
    L[i0:i0+n] += sig[:n] * gain * (1 - max(pan, 0) * 0.7)
    R[i0:i0+n] += sig[:n] * gain * (1 - max(-pan, 0) * 0.7)

def env(n, a, d):
    t = np.arange(n) / SR
    e = np.ones(n); ai = int(a * SR)
    if ai > 0: e[:ai] = np.linspace(0, 1, ai)
    e *= np.exp(-t / d)
    return e

def kick():
    n = int(0.28 * SR); t = np.arange(n) / SR
    f = 42 + 110 * np.exp(-t * 28)
    ph = np.cumsum(f) / SR * 2 * np.pi
    s = np.sin(ph) * env(n, 0.002, 0.085)
    s[:120] += rng.normal(0, .35, 120) * np.linspace(1, 0, 120)
    sos = butter(2, 900, 'low', fs=SR, output='sos')
    return sosfilt(sos, s)

def hat(dur, hp=9000):
    n = int(dur * SR)
    s = rng.normal(0, 1, n)
    sos = butter(2, hp, 'high', fs=SR, output='sos')
    return sosfilt(sos, s) * env(n, 0.001, dur * 0.4)

def clap():
    parts = []
    for k, off in enumerate((0, 0.012, 0.024)):
        n = int(0.28 * SR) + int(off * SR)
        s = rng.normal(0, 1, n)
        sos1 = butter(2, [900, 3200], 'bandpass', fs=SR, output='sos')
        s = sosfilt(sos1, s)
        s = s * env(len(s), .018, .09 if k < 2 else .16)
        parts.append(s)
    n = max(len(p) for p in parts)
    out = np.zeros(n)
    for p in parts: out[:len(p)] += p
    return out

def saw(freq, dur):
    n = int(dur * SR); t = np.arange(n) / SR
    ph = (t * freq) % 1.0
    return 2 * ph - 1

def one_pole_lp(s, coef):
    out = np.empty_like(s); acc = 0.0
    for i, x in enumerate(s):
        acc += coef * (x - acc); out[i] = acc
    return out

K = kick(); HC = hat(0.055); HO = hat(0.42); CL = clap()
roots = [55.0, 43.65, 65.41, 49.0]
BASSLEN = BEAT / 2
for bar in range(BARS):
    bt = bar * 4 * BEAT
    root = roots[(bar // 4) % 4]
    for b in range(4):
        add(K, (bt + b * BEAT) * SR, 0, 1.0)
    for b in (1, 3):
        add(CL, (bt + b * BEAT) * SR, 0, 0.75)
    vel16 = [1, .4, .7, .4, 1, .4, .8, .5, 1, .4, .7, .4, 1, .5, .85, .5]
    for s16 in range(16):
        at = (bt + s16 * BEAT / 4) * SR
        if s16 % 4 == 2:
            add(HO, at, 0.15, 0.5)
        else:
            add(HC, at, -0.1, 0.34 * vel16[s16])
    octpat = [1, 1, 2, 1, 1, 1, 2, 1.5]
    for e8 in range(8):
        f = root * octpat[e8]
        s = saw(f, BASSLEN) + 0.7 * saw(f / 2, BASSLEN)
        s = one_pole_lp(s, 0.09) * env(len(s), 0.004, BASSLEN * 2.2)
        add(s, (bt + e8 * BASSLEN) * SR, 0, 0.5)
    if bar % 2 == 0:
        tri = {0: [220.0, 261.63, 329.63], 1: [174.61, 220.0, 261.63],
               2: [261.63, 329.63, 392.0], 3: [196.0, 246.94, 293.66]}[(bar // 4) % 4]
        for f in tri:
            for det in (-4, 4):
                s = saw(f * (1 + det / 1200.0), BEAT * 0.9)
                s = one_pole_lp(s, 0.5) * env(len(s), 0.005, 0.16)
                add(s, (bt + 0.5 * BEAT) * SR, det / 8, 0.10)

def echo(sig, delay, fb, wet):
    n = len(sig); out = sig.copy(); d = int(delay * SR)
    for k in range(1, 4):
        sh = np.zeros(n + 3 * d); sh[k * d:k * d + n] += sig * (fb ** k)
        out += sh[:n] * wet
    return out

L = echo(L, BEAT * 0.75, 0.35, 0.12); R = echo(R, BEAT * 0.75, 0.35, 0.12)
mix = np.stack([L, R], axis=1)
mix = np.tanh(mix * 1.15)
mix *= 0.89 / max(1e-6, np.abs(mix).max())
wavwrite('content/audio/club_techno.wav', SR, (mix * 32767).astype(np.int16))
print('techno', mix.shape, 'duration', mix.shape[0] / SR)

# crowd ambience loop (noise bed + swells, crossfaded ends)
n = int(SR * 30)
white = rng.normal(0, 1, n + SR * 4)
sos = butter(2, 650, 'low', fs=SR, output='sos')
bed = sosfilt(sos, white)[:n]
t = np.arange(n) / SR
bed *= 0.75 + 0.25 * np.sin(2 * np.pi * t / 17.0)
for ct, dur in ((4, 3), (11, 4), (19, 3), (25, 5)):
    i0 = int(ct * SR); nn = int(dur * SR)
    swell = rng.normal(0, 1, nn)
    swell = sosfilt(butter(2, [500, 3200], 'bandpass', fs=SR, output='sos'), swell)
    swell *= np.sin(np.pi * np.arange(nn) / nn) ** 2 * 0.8
    bed[i0:i0+nn] += swell
xf = int(SR * 2)
bed[:xf] = bed[:xf] * np.linspace(0, 1, xf) + bed[-xf:] * np.linspace(1, 0, xf)
bed *= 0.5 / max(1e-6, np.abs(bed).max())
st = np.stack([bed, np.roll(bed, 997)], axis=1)
wavwrite('content/audio/club_crowd.wav', SR, (st * 32767).astype(np.int16))
print('crowd done')
