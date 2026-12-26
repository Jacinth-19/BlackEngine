#!/usr/bin/env python3
"""Synthesize Club Mirage audio (original, no samples):
  content/audio/club_techno.wav — 32-bar 128 BPM techno loop (60 s):
    bars 0-7 groove, 8-15 full (+stabs/arp), 16-23 breakdown (pad, riser),
    24-31 drop. Am-F-C-G, sidechain-pumped music bus.
  content/audio/club_crowd.wav  — 60 s crowd bed with swells, cheers, whistles.
  content/audio/club_clink.wav  — short glass-clink for the bar interaction.
Run: python3 tools/make_club_audio.py"""
import numpy as np
from scipy import signal
import wave, os

SR = 44100
BPM = 128.0
BEAT = 60.0 / BPM
BAR = BEAT * 4
NBARS = 32
DUR = BAR * NBARS
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rng = np.random.default_rng(128)

def lp(x, fc, order=3):
    sos = signal.butter(order, fc, btype='low', fs=SR, output='sos')
    return signal.sosfilt(sos, x)

def bp(x, lo, hi=None, order=3):
    if hi is None: lo, hi = lo
    sos = signal.butter(order, [lo, hi], btype='band', fs=SR, output='sos')
    return signal.sosfilt(sos, x)

def hp(x, fc, order=3):
    sos = signal.butter(order, fc, btype='high', fs=SR, output='sos')
    return signal.sosfilt(sos, x)

def adsr_env(n, a, d, s=0.7, level=1.0):
    e = np.ones(n) * level
    na = min(n - 1, max(1, int(a * SR))); nd = max(1, min(n - na, int(d * SR)))
    e[:na] = np.linspace(0, level, na)
    e[na:na+nd] = np.linspace(level, level * s, nd)
    return e

def place(buf, sig, t0):
    i = int(t0 * SR)
    if i >= len(buf): return
    j = min(len(buf), i + len(sig))
    buf[i:j] += sig[:j - i]

def tone(freq, t, kind='saw'):
    n = max(2, int(t * SR)); ph = 2 * np.pi * freq * np.arange(n) / SR
    if kind == 'saw': return 2 * (ph / (2 * np.pi) % 1) - 1
    if kind == 'square': return np.sign(np.sin(ph)) * .7
    if kind == 'sine': return np.sin(ph)
    return np.sin(ph)

# ---------- techno ----------
song = np.zeros(int(DUR * SR))
kickbus = np.zeros_like(song)
CHORDS = [  # (root Hz, chord tones Hz) Am F C G
    (110.00, [220.00, 261.63, 329.63]),   # Am: A3? tones A C E (octaves below)
    (87.31,  [174.61, 220.00, 261.63]),   # F
    (130.81, [196.00, 261.63, 329.63]),   # C (G3 C4 E4)
    (65.41,  [196.00, 246.94, 293.66]),   # G (root one octave down for weight)
]
CHORDS[3] = (98.00, CHORDS[3][1])

def kick(t0):
    n = int(.30 * SR); tt = np.arange(n) / SR
    f = 48 + 110 * np.exp(-tt * 22)
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-tt * 9)
    x += rng.standard_normal(n) * np.exp(-tt * 90) * .25
    place(song, x * .95, t0); place(kickbus, x, t0)

def clap(t0, gain=.5):
    for off in (0, .018, .045):
        n = int(.22 * SR)
        x = bp(rng.standard_normal(n), [900, 3200]) * np.exp(-np.arange(n) / SR * 16) * gain
        place(song, x, t0 + off)

def hat(t0, open_=False, gain=.16):
    n = int((.30 if open_ else .055) * SR)
    x = hp(rng.standard_normal(n), 7500) * np.exp(-np.arange(n) / SR * (10 if open_ else 70)) * gain
    place(song, x, t0)

def ride(t0, gain=.10):
    n = int(.20 * SR); tt = np.arange(n) / SR
    x = hp(rng.standard_normal(n), 9000) * .6 + np.sin(2 * np.pi * 6200 * tt) * .25 + np.sin(2 * np.pi * 8400 * tt) * .12
    place(song, x * np.exp(-tt * 16) * gain, t0)

def bass(t0, f0, t=.22, gain=.5):
    x = lp(tone(f0, t, 'saw') + tone(f0 * 2, t, 'sine') * .5, 320)
    place(song, x * adsr_env(len(x), .004, .16, .55, gain), t0)

def stab(t0, tones, gain=.16):
    x = np.zeros(int(.28 * SR))
    for f in tones:
        for det in (-4, 0, 4):
            x += lp(tone(f * (1 + det / 1200), .28, 'saw'), 2600)
    x = lp(x, 1800) * adsr_env(len(x), .003, .14, .25, gain)
    place(song, x, t0)

def arp(t0, f, gain=.11):
    x = lp(tone(f, .16, 'square'), 2400) * adsr_env(int(.16 * SR), .002, .1, .3, gain)
    place(song, x, t0)

def pad(t0, tones, gain=.05):
    n = int(BAR * SR)
    x = np.zeros(n)
    for f in tones:
        for det in (-6, 0, 6):
            x += tone(f * (1 + det / 1200), BAR, 'saw')
    x = lp(x, 700)
    env = np.ones(n); na = int(.5 * SR)
    env[:na] = np.linspace(0, 1, na); env[-na:] = np.linspace(1, .3, na)
    place(song, x * env * gain, t0)

PENTA = [440.0, 523.25, 587.33, 659.25, 783.99, 880.0]  # A minor pentatonic sparkle
ARP_PAT = [0, 2, 4, 3, 5, 4, 2, 1, 0, 2, 4, 5, 4, 2, 3, 1]

for bar in range(NBARS):
    root, tones = CHORDS[bar % 4]
    b0 = bar * BAR
    breakdown = 16 <= bar < 24
    intro = bar < 8
    full = bar >= 8 and not breakdown
    if breakdown:
        pad(b0, tones)
        if bar >= 18:
            for s16 in range(16):
                arp(b0 + s16 * BEAT / 4, PENTA[ARP_PAT[(s16 + bar) % 16]] * (1 if tones[0] < 250 else .5))
        if bar in (16, 18, 20, 22):
            bass(b0, root / 2 if root > 100 else root, t=BAR * .9, gain=.35)
        if bar >= 22:  # riser over last 2 bars
            n = int(BAR * (2 if bar == 22 else 1) * SR) if bar == 22 else int(BAR * SR)
            x = hp(rng.standard_normal(n), 900 + (bar - 22) * 1600) * np.linspace(.02, .2, n)
            place(song, x, b0 if bar == 22 else b0)
        if bar == 23:
            for s16 in range(0, 16, 2): hat(b0 + s16 * BEAT / 4, gain=.07)
        continue
    # groove sections
    for b in range(4):
        kick(b0 + b * BEAT)
        if b in (1, 3) and bar >= 1: clap(b0 + b * BEAT)
        hat(b0 + b * BEAT + BEAT / 2, open_=full, gain=.16 if full else .11)
        if full:
            stab(b0 + b * BEAT + BEAT / 2, tones)
            bass(b0 + b * BEAT + BEAT / 2, root, gain=.42)
            bass(b0 + b * BEAT + BEAT * .75, root * (2 if b in (1, 3) else 1.5), t=.16, gain=.34)
        else:
            bass(b0 + b * BEAT + BEAT / 2, root, gain=.48)
        if not intro:
            ride(b0 + b * BEAT + BEAT * .75, gain=.09)
    for s16 in range(16):
        hat(b0 + s16 * BEAT / 4, gain=.045 if s16 % 2 else .0)
        if full and s16 % 2 == 0:
            base = tones[0] * 2
            arp(b0 + s16 * BEAT / 4, PENTA[ARP_PAT[(s16 + bar * 3) % 16]] * (base / 440.0) ** .5)

# sidechain pump: duck everything but the kick bus after each kick hit
duck = np.ones_like(song)
kidx = np.where(np.abs(kickbus) > 1e-4)[0]
if len(kidx):
    rel = np.exp(-np.arange(int(.24 * SR)) / SR * 11)
    for i in range(0, len(kidx), int(.2 * SR)):
        j = min(len(duck), i + len(rel))
        duck[i:j] = np.minimum(duck[i:j], 1 - .38 * rel[:j - i])
# song already contains the kicks; duck the whole mix, then reinforce the kick transient
techno = song * duck + kickbus * .5
techno = lp(techno, 16000) * .9
techno /= max(1e-9, np.max(np.abs(techno)) / .88)

# ---------- crowd ----------
crowd = np.zeros(int(DUR * SR))
bed = lp(rng.standard_normal(len(crowd)), 420) * .045
mur = bp(rng.standard_normal(len(crowd)), [700, 2600]) * .02
t_all = np.arange(len(crowd)) / SR
mur *= (.6 + .4 * np.sin(2 * np.pi * .07 * t_all) ** 2)
crowd += bed + mur
for bt in (8.5, 16.5, 24.5, 28.5, 31.0):  # cheers on the drops (bars)
    t0 = bt * BAR
    n = int(2.4 * SR); tt = np.arange(n) / SR
    env = np.sin(np.minimum(tt / 2.4, 1) * np.pi) ** 1.5
    x = bp(rng.standard_normal(n), [900, 3400]) * env * .16
    place(crowd, x, t0 - 1.2)
    for _ in range(3):  # whistles
        f0 = rng.uniform(1700, 2100); t1 = t0 + rng.uniform(-.4, 1.4)
        nn = int(.28 * SR); ttt = np.arange(nn) / SR
        w = np.sin(2 * np.pi * (f0 * ttt + 350 * ttt ** 2 * SR / SR)) * np.exp(-ttt * 9) * .028
        place(crowd, w, t1)
crowd /= max(1e-9, np.max(np.abs(crowd)) / .6)

def write_wav(path, x, gain=1.0):
    x = np.clip(x * gain, -1, 1)
    inter = np.stack([x, x], axis=1)
    pcm = (inter * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    print('wrote', path, os.path.getsize(path) // 1024, 'KB')

os.makedirs(os.path.join(ROOT, 'content/audio'), exist_ok=True)
write_wav(os.path.join(ROOT, 'content/audio/club_techno.wav'), techno)
write_wav(os.path.join(ROOT, 'content/audio/club_crowd.wav'), crowd)

# ---------- glass clink ----------
cl = np.zeros(int(1.0 * SR))
for t0, g in ((.04, .30), (.20, .18), (.38, .10)):
    n = int(.16 * SR); tt = np.arange(n) / SR
    x = (np.sin(2 * np.pi * 5230 * tt) + .6 * np.sin(2 * np.pi * 7410 * tt) + .35 * np.sin(2 * np.pi * 9870 * tt))
    place(cl, x * np.exp(-tt * 42) * g, t0)
write_wav(os.path.join(ROOT, 'content/audio/club_clink.wav'), cl * .8)
