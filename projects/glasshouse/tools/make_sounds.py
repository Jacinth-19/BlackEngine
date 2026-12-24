#!/usr/bin/env python3
"""Synthesises every sound in the game, so there is nothing to license."""
import numpy as np, wave
from pathlib import Path
R = 22050; OUT = Path(__file__).resolve().parent.parent / "content/audio"; rng = np.random.default_rng(7)
t = lambda d: np.arange(int(R*d))/R
noise = lambda d: rng.uniform(-1, 1, int(R*d))
def band(x, lo, hi): f = np.fft.rfft(x); q = np.fft.rfftfreq(len(x), 1/R); f *= 1/(1+(lo/np.maximum(q,1))**4) * 1/(1+(q/hi)**4); return np.fft.irfft(f, len(x))
def sweep(a, b, d, k=3): x = t(d); f = b+(a-b)*np.exp(-k*x/d); return np.sin(2*np.pi*np.cumsum(f)/R)
def save(n, x, peak=.9, fade=.01):
    x = np.asarray(x); k = int(R*fade)
    if k: x[-k:] *= np.linspace(1, 0, k)
    x = np.tanh(x/np.max(np.abs(x))*1.3); x = x/np.max(np.abs(x))*peak
    with wave.open(str(OUT/f"{n}.wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes((x*32767).astype("<i2").tobytes())
e = lambda d, k: np.exp(-t(d)*k)
def mix(*a): n = max(map(len, a)); o = np.zeros(n); [o.__setitem__(slice(0, len(x)), o[:len(x)]+x) for x in a]; return o
save("shot", mix(band(noise(.4), 300, 6000)*e(.4, 22), sweep(260, 50, .22)*e(.22, 16)*1.1, band(noise(.05), 2000, 9000)*e(.05, 60)*.8))
save("impact", mix(band(noise(.14), 600, 4000)*e(.14, 45), sweep(320, 90, .1)*e(.1, 40)*.6))
save("metal", mix(*[np.sin(2*np.pi*f*t(.35))*e(.35, k)*a for f, k, a in ((1180,16,.6),(1740,22,.5),(2630,28,.4),(3910,40,.3))], band(noise(.03), 1500, 9000)*.7))
save("explode", mix(band(noise(1.1), 40, 1400)*e(1.1, 4.5)*1.3, sweep(130, 28, .8)*e(.8, 5), band(noise(.12), 1500, 8000)*e(.12, 30)*.5))
save("bolt", mix(sweep(1500, 260, .24)*e(.24, 12), band(noise(.12), 900, 5000)*e(.12, 25)*.4))
save("charge", sweep(320, 980, .62, .8)*np.linspace(.1, 1, len(t(.62)))**2*(1+.4*np.sin(2*np.pi*34*t(.62))))
save("spawn", mix(sweep(180, 720, .5, 1)*e(.5, 5), band(noise(.5), 1500, 7000)*e(.5, 9)*.3))
save("hurt", mix(sweep(210, 80, .28)*e(.28, 11), band(noise(.18), 200, 1500)*e(.18, 20)*.8))
save("jump", band(noise(.18), 300, 2200)*np.sin(np.pi*t(.18)/.18)**2)
for i in range(4): save(f"step{i}", mix(band(noise(.11), 120, 1100+250*i)*e(.11, 48), sweep(140+12*i, 60, .07)*e(.07, 45)*.7, np.roll(band(noise(.11), 1500, 5000)*e(.11, 70), 500)*.25))
for i in range(3):
    d = 1.3; x = band(noise(d), 2500, 10000)*e(d, 13)*1.2
    for _ in range(46): f = rng.uniform(2200, 7800); at = int(R*rng.exponential(.17)); y = np.sin(2*np.pi*f*t(.22))*e(.22, rng.uniform(18, 50))*rng.uniform(.08, .34); n = min(len(y), len(x)-at); x[at:at+n] += y[:n] if n > 0 else 0
    save(f"glass{i}", x, .85)
bell = lambda f, d, k: (np.sin(2*np.pi*f*t(d))+.35*np.sin(2*np.pi*2.01*f*t(d)))*e(d, k)
def seq(n, gap, d, k): o = np.zeros(int(R*(gap*len(n)+d))); [o.__setitem__(slice(int(R*gap*i), int(R*gap*i)+len(bell(f, d, k))), o[int(R*gap*i):int(R*gap*i)+len(bell(f, d, k))]+bell(f, d, k)) for i, f in enumerate(n)]; return o
save("pickup", seq((660,880,1320), .06, .4, 9), .7); save("wave", seq((220,330,440), .13, .9, 4), .7); save("win", seq((392,494,587,784), .14, 1.3, 3), .75); save("lose", seq((330,262,196), .22, 1.2, 3), .75)
d = 8; x = band(np.tile(noise(d), 1), 60, 420)*(1+.4*np.sin(2*np.pi*t(d)/d*2))
for f, a in ((55,.05),(82.5,.035),(110,.025)): x = x/np.max(np.abs(x)) + np.sin(2*np.pi*round(f*d)/d*t(d))*a*6*(1+.3*np.sin(2*np.pi*3*t(d)/d))
save("ambience", x, .5, 0)
