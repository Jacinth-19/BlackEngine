#!/usr/bin/env python3
"""Champagne-ivory silk satin for the dancer's gown, after examples/dancer/dressMaterials.ts
in NeDO-Web-Sim: a procedural micro-weave height field turned into normal + roughness maps,
here at 1024px with a faint damask motif and seam bands for the cloth tube UV (u around, v along)."""
import numpy as np
from pathlib import Path
from PIL import Image
OUT = Path(__file__).resolve().parent.parent / "content/tex"
S = 1024; TAU = np.pi * 2
yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
nx, ny = xx / S * TAU, yy / S * TAU
warp = np.sin(nx * 180) * .55 + np.sin(nx * 360 + .7) * .20
weft = np.sin(ny * 120 + np.sin(nx * 12) * .6) * .25
twill = np.sin(nx * 60 + ny * 120) * .18
slub = np.sin(nx * 6 + np.cos(ny * 4) * 1.4) * .12 + np.sin(ny * 10 - np.sin(nx * 8) * .9) * .10
h = warp + weft + twill + slub
dhdx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .30
dhdy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .30
inv = 1 / np.sqrt(dhdx**2 + dhdy**2 + 1)
nrm = np.stack([(-dhdx * inv * .5 + .5) * 255, (-dhdy * inv * .5 + .5) * 255, (inv * .5 + .5) * 255, np.full_like(h, 255)], -1)
rough = np.clip(.29 + h * .05, .22, .38)
orm = np.stack([np.full_like(h, 255), rough * 255, np.zeros_like(h), np.full_like(h, 255)], -1)
micro = (rough - rough.min()) / max(1e-6, rough.max() - rough.min())
base = np.array([242, 234, 219], np.float32)
var = (.985 + .03 * micro) * (1 + slub * .06)
col = base[None, None, :] * var[..., None]
u, v = (xx + yy) / 64, (xx - yy) / 64
motif = np.sin(u * TAU) * np.sin(v * TAU)
gold = np.clip((motif - .55) / .45, 0, 1) * .16
col = col * (1 - gold[..., None]) + np.array([233, 214, 176], np.float32)[None, None, :] * gold[..., None]
col *= (1 + motif * .018)[..., None]
seam = np.exp(-((yy - 7) / 3)**2) + np.exp(-((yy - (S - 8)) / 3)**2) + np.exp(-((xx - 4) / 2.5)**2) * .6
seam = np.clip(seam, 0, 1)
col = col * (1 - seam[..., None] * .20) + np.array([203, 187, 160], np.float32)[None, None, :] * (seam * .20)[..., None]
rng = np.random.default_rng(11); fleck = rng.random((S, S)) > .9985
col[fleck] = col[fleck] * .75 + np.array([238, 220, 170], np.float32) * .25
hem = np.clip(1 - yy / (S * .08), 0, 1) * .04 + np.clip((yy - S * .94) / (S * .06), 0, 1) * .03
col *= (1 + hem)[..., None]
alpha = np.full((S, S, 1), 255, np.float32)
Image.fromarray(np.clip(np.concatenate([col, alpha], -1), 0, 255).astype(np.uint8)).save("/tmp/gown_satin_col.png")
Image.fromarray(nrm.astype(np.uint8)).save("/tmp/gown_satin_nrm.png")
Image.fromarray(orm.astype(np.uint8)).save("/tmp/gown_satin_orm.png")
print("wrote /tmp/gown_satin_{col,nrm,orm}.png")
