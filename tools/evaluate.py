# SPDX-FileCopyrightText: 2026 Glosmira contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Objective evaluation of Glosmira pitch correction on real recordings.

usage: python tools/evaluate.py <vf_render.exe> <folder with wav files> [key=value engine params]
Needs numpy, scipy, soundfile. Uses its own offline reference pitch tracker (autocorrelation +
Viterbi), so the engine's detector is never judged by itself.
"""
import sys, os, subprocess, tempfile, numpy as np, soundfile as sf
from concurrent.futures import ThreadPoolExecutor
from scipy.signal import butter, sosfiltfilt, resample_poly, stft

HOP = 0.005
def reference(x, fs):
    x = sosfiltfilt(butter(4, [60, 2500], 'band', fs=fs, output='sos'), x)
    q = max(1, round(fs / 16000)); x = resample_poly(x, 1, q); fs = fs / q
    W = int(fs * .04); hop = fs * HOP; lo, hi = int(fs / 1400), int(fs / 60); n = int((len(x) - W) / hop); N = 4096
    win = np.hanning(W); aw = np.fft.irfft(np.abs(np.fft.rfft(win, N)) ** 2)[:hi + 2]
    cands = []; lev = np.zeros(n)
    for i in range(n):
        s = x[int(i * hop):int(i * hop) + W]; lev[i] = np.sqrt(np.mean(s ** 2)); s = (s - s.mean()) * win
        a = np.fft.irfft(np.abs(np.fft.rfft(s, N)) ** 2)[:hi + 2]; a = a / (a[0] + 1e-12) / (aw / aw[0])
        k = np.where((a[lo:hi] > a[lo - 1:hi - 1]) & (a[lo:hi] >= a[lo + 1:hi + 1]) & (a[lo:hi] > .3))[0] + lo
        k = k[np.argsort(-a[k] + .02 * np.log2(k))][:6]; c = []
        for t in k:
            l, m, r = a[t - 1:t + 2]; p = t + .5 * (l - r) / (l - 2 * m + r - 1e-12); c.append((69 + 12 * np.log2(fs / p / 440), m - .03 * np.log2(t / lo), m))
        cands.append(c)
    cost, back = [], []                                   # states: candidates + unvoiced
    for i, c in enumerate(cands):
        loc = [1 - v[1] for v in c] + [.45 if lev[i] > 2e-4 else 0.]
        if i == 0: cost.append(np.array(loc)); back.append(None); continue
        p, pc = cost[-1], cands[i - 1]; cur, b = [], []
        for j in range(len(loc)):
            tr = [min(1.5, .12 * abs(pc[k][0] - c[j][0])) if j < len(c) and k < len(pc) else (0 if j == len(c) and k == len(pc) else .25) for k in range(len(p))]
            t = p + np.array(tr); m = int(t.argmin()); cur.append(t[m] + loc[j]); b.append(m)
        cost.append(np.array(cur)); back.append(b)
    out = np.full(n, np.nan); cl = np.zeros(n); j = int(cost[-1].argmin())
    for i in range(n - 1, -1, -1):
        if j < len(cands[i]): out[i] = cands[i][j][0]; cl[i] = cands[i][j][2]
        if back[i] is not None: j = back[i][j]
    return (np.arange(n) * HOP + .02), out, cl

def notes(t, m):
    """Mean pitch of stretches that stay on one note for at least 150 ms (vibrato averaged)."""
    k = 37; r = []
    ok = np.convolve(~np.isnan(m), np.ones(k), 'same') == k; f = np.nan_to_num(m); c = np.convolve(f, np.ones(k) / k, 'same')
    for i in np.where(ok)[0]:
        if i > 10 and i < len(c) - 10 and ok[i - 10] and ok[i + 10] and abs(c[i + 10] - c[i - 10]) < .12: r.append(i)
    return np.array(r, int), c

def logspec(x, fs):
    _, _, z = stft(x, fs, nperseg=int(fs * .025)); e = np.abs(z) ** 2; f = np.linspace(0, fs / 2, e.shape[0]); ed = np.geomspace(150, 12000, 25)
    return np.array([10 * np.log10(e[(f >= a) & (f < b)].mean(0) + 1e-9) for a, b in zip(ed, ed[1:])])

def one(path, exe, extra):
    name = os.path.basename(path); x, fs = sf.read(path); x = x if x.ndim == 1 else x.mean(1); x = x[:fs * 14]
    with tempfile.TemporaryDirectory() as d:
        a, b = d + '/a.wav', d + '/b.wav'; sf.write(a, x, fs, 'PCM_24')
        tr = np.array([[float(v) for v in l.split()] for l in subprocess.run([exe, '--track', a], capture_output=True, text=True).stdout.splitlines()])
        subprocess.run([exe, a, b, 'pitchOn=1'] + extra, check=True, stdout=subprocess.DEVNULL); y = sf.read(b)[0].mean(1)
    t, m, cx = reference(x, fs); ours = np.interp(t, tr[:, 0], tr[:, 1]); near = np.searchsorted(tr[:, 0], t).clip(0, len(tr) - 1); ours[tr[near, 1] < 0] = np.nan
    both = ~np.isnan(m) & ~np.isnan(ours); e = ours[both] - m[both]
    octv = np.mean(np.abs(np.abs(e) - 12) < 1) * 100; gross = np.mean(np.abs(e) > .5) * 100; fine = np.median(np.abs(e)) * 100; miss = np.mean(np.isnan(ours[~np.isnan(m) & (cx > .85)])) * 100
    _, my, cy = reference(y, fs); k = min(len(m), len(my)); m, my, cx, cy, t = m[:k], my[:k], cx[:k], cy[:k], t[:k]
    ix, c = notes(t, m); iy, d = notes(t, my); dev = lambda v: np.median(np.abs(v - np.round(v))) * 100 if len(v) else np.nan
    com = np.intersect1d(ix, iy); wob = lambda s, z: np.std([s[i] - z[i] for i in com]) if len(com) else np.nan
    v = ~np.isnan(m) & ~np.isnan(my); moved = np.median(np.abs(my[v] - m[v])) * 100
    jump = lambda s: np.mean(np.abs(np.diff(s))[~np.isnan(np.diff(s))] > 1) * 100
    A, B = logspec(x, fs), logspec(y, fs); q = min(A.shape[1], B.shape[1]); loud = A[:, :q].max(0) > A.max() - 35; env = np.mean(np.abs(A[:, :q] - B[:, :q])[:, loud])
    return name, fine, gross, octv, miss, dev(c[ix]), dev(d[iy]), wob(my, d) / wob(m, c), moved, (cx[v] - cy[v]).mean() * 100, jump(my) - jump(m), env

if __name__ == '__main__':
    exe, folder, extra = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3:]
    files = [os.path.join(folder, f) for f in sorted(os.listdir(folder)) if f.endswith('.wav')]
    with ThreadPoolExecutor(6) as p: rows = list(p.map(lambda f: one(f, exe, extra), files))
    print(f"{'file':38s} fineC gross% oct% miss% | devIn devOut vibr  moved | clarLoss jumps% envdB")
    for r in rows: print(f"{r[0][:38]:38s} {r[1]:5.1f} {r[2]:6.2f} {r[3]:4.2f} {r[4]:5.2f} | {r[5]:5.1f} {r[6]:6.1f} {r[7]:4.2f} {r[8]:6.1f} | {r[9]:8.2f} {r[10]:6.2f} {r[11]:5.2f}")
    a = np.array([r[1:] for r in rows]); print('mean'.ljust(38), ' '.join(f'{v:.2f}' for v in np.nanmean(a, 0)))
