"""Por trecho: diferença de energia (dB) em 10 bandas e 'SNR de espectro' (módulos, sem fase, quadros de 32 ms).
uso: compara_bandas.py a.raw b.raw [segundos]"""
import sys, numpy as np
def le(p): return np.fromfile(p, dtype="<i2").reshape(-1, 2).astype(np.float64).mean(axis=1)
a, b = le(sys.argv[1]), le(sys.argv[2])
n = min(len(a), len(b)); a, b = a[:n], b[:n]
T = int(sys.argv[3]) if len(sys.argv) > 3 else 256320  # amostras por trecho (8 s de quadros de 534 = 256320)
J = 1024; fr = np.fft.rfftfreq(J, 1 / 32000); bd = np.geomspace(50, 16000, 11)
def esp(x):
    k = len(x) // J
    return np.abs(np.fft.rfft(x[:k * J].reshape(k, J) * np.hanning(J), axis=1))
print("trecho | SNR espectro dB | energia a-b por banda (Hz:dB)")
for t in range(n // T):
    A, B = esp(a[t * T:(t + 1) * T]), esp(b[t * T:(t + 1) * T])
    snr = 10 * np.log10((B ** 2).sum() / max(((A - B) ** 2).sum(), 1e-9))
    bandas = []
    for i in range(10):
        s = (fr >= bd[i]) & (fr < bd[i + 1])
        bandas.append(f"{int(bd[i])}:{10*np.log10(((A[:, s]**2).sum()+1)/((B[:, s]**2).sum()+1)):+.1f}")
    print(f"{t:2d} | {snr:5.1f} | " + " ".join(bandas))
