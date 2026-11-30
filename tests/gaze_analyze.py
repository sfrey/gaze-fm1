#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Analyze GAZE-1 audit WAVs: loudness, crest, stereo width, spectral balance, click detection,
and section-level dynamics (how much the song changes over time)."""
import sys
import wave
import numpy as np


def load(path):
    with wave.open(path, "rb") as w:
        n = w.getnframes()
        x = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float64) / 32768.0
    return x.reshape(-1, 2)


def db(v):
    return 20 * np.log10(max(v, 1e-9))


def bands(mono, sr=44100):
    n = 1 << 15
    hop = n // 2
    win = np.hanning(n)
    acc = None
    for s in range(0, len(mono) - n, hop):
        sp = np.abs(np.fft.rfft(mono[s:s + n] * win)) ** 2
        acc = sp if acc is None else acc + sp
    if acc is None:
        return {}
    f = np.fft.rfftfreq(n, 1 / sr)
    edges = [(20, 80, "sub"), (80, 300, "low"), (300, 2000, "mid"), (2000, 6000, "pres"), (6000, 16000, "air")]
    tot = acc[(f >= 20) & (f < 16000)].sum()
    out = {name: 10 * np.log10(acc[(f >= a) & (f < b)].sum() / tot + 1e-12) for a, b, name in edges}
    cen = (acc * f).sum() / acc.sum()
    out["centroid"] = cen
    return out


def clicks(x, sr=44100):
    # 2nd-difference energy vs local RMS: isolated spikes flag discontinuities
    m = x.mean(axis=1)
    d2 = np.abs(np.diff(m, 2))
    k = 512
    loc = np.sqrt(np.convolve(m ** 2, np.ones(k) / k, mode="same"))[1:-1] + 1e-4
    ratio = d2 / loc
    thr = 1.6
    idx = np.where(ratio > thr)[0]
    # group events
    ev = 0
    last = -10**9
    for i in idx:
        if i - last > 2000:
            ev += 1
        last = i
    return ev, float(ratio.max())


def main():
    for p in sys.argv[1:]:
        x = load(p)
        skip = int(44100 * 1.0)
        x = x[skip:]
        L, R = x[:, 0], x[:, 1]
        mid, side = (L + R) / 2, (L - R) / 2
        rms = np.sqrt((x ** 2).mean())
        peak = np.abs(x).max()
        width = db(np.sqrt((side ** 2).mean())) - db(np.sqrt((mid ** 2).mean()))
        corr = np.corrcoef(L, R)[0, 1] if L.std() > 0 and R.std() > 0 else 1
        # dynamics: RMS over 2-second windows
        w = 44100 * 2
        seg = [db(np.sqrt((x[i:i + w] ** 2).mean())) for i in range(0, len(x) - w, w)]
        b = bands(mid)
        ev, mx = clicks(x)
        print(f"{p.split('/')[-1]:28s} rms {db(rms):6.1f} dB  pk {db(peak):5.1f}  crest {db(peak)-db(rms):4.1f}  "
              f"width(S/M) {width:5.1f} dB corr {corr:4.2f}  dyn {min(seg):5.1f}..{max(seg):5.1f}  "
              f"sub {b.get('sub',0):5.1f} low {b.get('low',0):5.1f} mid {b.get('mid',0):5.1f} pres {b.get('pres',0):5.1f} "
              f"air {b.get('air',0):5.1f} cen {b.get('centroid',0):5.0f}Hz  clickev {ev} (max {mx:.2f})")


if __name__ == "__main__":
    main()
