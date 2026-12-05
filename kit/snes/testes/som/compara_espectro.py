"""Comparação "de ouvido": envelope de volume (10 ms) e espectrograma em bandas (log), por trecho.
uso: compara_espectro.py a.raw b.raw [segundos_por_trecho]"""
import sys, numpy as np
def le(p): return np.fromfile(p, dtype="<i2").reshape(-1, 2).astype(np.float64).mean(axis=1)
a, b = le(sys.argv[1]), le(sys.argv[2])
n = min(len(a), len(b)); a, b = a[:n], b[:n]
trecho = int(sys.argv[3]) if len(sys.argv) > 3 else 8
J = 1024
def espec(x):
    k = len(x) // J
    f = np.abs(np.fft.rfft(x[:k * J].reshape(k, J) * np.hanning(J), axis=1))
    # 24 bandas logarítmicas de 60 Hz a 16 kHz
    fr = np.fft.rfftfreq(J, 1 / 32000)
    bordas = np.geomspace(60, 16000, 25)
    return np.stack([f[:, (fr >= bordas[i]) & (fr < bordas[i + 1])].sum(axis=1) for i in range(24)], axis=1)
def env(x):
    k = len(x) // 320
    return np.sqrt((x[:k * 320].reshape(k, 320) ** 2).mean(axis=1))
def cor(x, y):
    x = x.ravel(); y = y.ravel()
    if x.std() == 0 or y.std() == 0: return float("nan")
    return float(np.corrcoef(x, y)[0, 1])
print("trecho | envelope corr | espectro(log) corr | diferença média por banda (dB) | volume a/b (dB)")
L = 32000 * trecho
for t in range(n // L):
    x, y = a[t * L:(t + 1) * L], b[t * L:(t + 1) * L]
    ea, eb = env(x), env(y)
    sa, sb = espec(x), espec(y)
    la, lb = 20 * np.log10(sa + 1), 20 * np.log10(sb + 1)
    dif = float(np.mean(np.abs(la.mean(axis=0) - lb.mean(axis=0))))
    va = 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-9); vb = 20 * np.log10(np.sqrt(np.mean(y ** 2)) + 1e-9)
    print(f"{t:2d} | {cor(ea, eb):.3f} | {cor(la, lb):.3f} | {dif:.2f} | {va - vb:+.2f}")
