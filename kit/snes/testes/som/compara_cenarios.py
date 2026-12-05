"""Compara mario.raw x blargg.raw por cenário (cenarios.txt): melhor atraso, correlação, relação sinal/diferença, volume."""
import sys, numpy as np
d = sys.argv[1]
m = np.fromfile(f"{d}/mario.raw", dtype="<i2").reshape(-1, 2).astype(np.float64)
b = np.fromfile(f"{d}/blargg.raw", dtype="<i2").reshape(-1, 2).astype(np.float64)
fixo = None
import os
LAGMAX = int(os.environ.get("LAGMAX", "24"))
cen = [l.split() for l in open(f"{d}/cenarios.txt")]
def db(x): return 20 * np.log10(max(x, 1e-9))
print(f"{'cenário':28s} atraso  corr(E)  corr(D)  sinal/dif dB  vol mario-blargg dB")
for (ini, nome), (fim, _) in zip(cen, cen[1:]):
    ini, fim = int(ini), int(fim) - 800
    melhor = (0, -9)
    for lag in range(-LAGMAX, LAGMAX + 1):
        x = m[ini + 40 + lag:fim - 40 + lag]; y = b[ini + 40:fim - 40]
        if y[:, 0].std() == 0 or x[:, 0].std() == 0: continue
        r = np.corrcoef(x[:, 0], y[:, 0])[0, 1]
        if r > melhor[1]: melhor = (lag, r)
    lag = melhor[0]
    if len(sys.argv) > 2: lag = int(sys.argv[2])  # atraso fixo
    x = m[ini + 40 + lag:fim - 40 + lag]; y = b[ini + 40:fim - 40]
    rs = [np.corrcoef(x[:, k], y[:, k])[0, 1] if x[:, k].std() and y[:, k].std() else float("nan") for k in (0, 1)]
    rm = lambda z: float(np.sqrt(np.mean(z ** 2)))
    snr = db(rm(y)) - db(rm(x - y))
    print(f"{nome:28s} {lag:+4d}  {rs[0]:7.4f}  {rs[1]:7.4f}  {snr:8.1f}      {db(rm(x)) - db(rm(y)):+6.2f}")
