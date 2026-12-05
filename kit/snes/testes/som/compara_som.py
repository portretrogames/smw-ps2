"""compara_som.py <pasta> [blargg|driver]: compara mario.raw com a referência (blargg.raw ou driver.raw). Grava WAVs e um resumo."""
import sys, wave, numpy as np
pasta = sys.argv[1]
m = np.fromfile(f"{pasta}/mario.raw", dtype="<i2").reshape(-1, 2).astype(np.float64)
ref = sys.argv[2] if len(sys.argv) > 2 else "blargg"   # ou driver (o driver original)
b = np.fromfile(f"{pasta}/{ref}.raw", dtype="<i2").reshape(-1, 2).astype(np.float64)
n = min(len(m), len(b)); m, b = m[:n], b[:n]
for nome, x in (("mario", m), (ref, b)):
    with wave.open(f"{pasta}/{nome}.wav", "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(32000)
        w.writeframes(x.astype("<i2").tobytes())

def db(x): return 20 * np.log10(max(x, 1e-9))
def rms(x): return float(np.sqrt(np.mean(x ** 2)))

# atraso que melhor alinha (procura +-256 amostras num trecho com som)
ativo = np.where(np.abs(b[:, 0]) > 200)[0]
ini = int(ativo[0]) if len(ativo) else 0
fim = min(n, ini + 32000 * 10)
melhor = (0, -2)
for lag in range(-256, 257):
    a = m[max(ini, ini + lag):fim + min(0, lag) - 300, 0]
    c = b[max(ini, ini + lag) - lag:fim + min(0, lag) - 300 - lag, 0]
    k = min(len(a), len(c)); a, c = a[:k], c[:k]
    if k < 1000: continue
    r = float(np.corrcoef(a, c)[0, 1])
    if r > melhor[1]: melhor = (lag, r)
lag = melhor[0]
if lag >= 0: mm, bb = m[lag:], b[:n - lag]
else: mm, bb = m[:n + lag], b[-lag:]
print(f"amostras {n} ({n/32000:.1f} s); som começa em {ini/32000:.2f} s")
print(f"atraso que alinha: {lag} amostras (mario em relação ao blargg), correlação {melhor[1]:.4f}")
for canal, cn in ((0, "E"), (1, "D")):
    d = mm[:, canal] - bb[:, canal]
    print(f"canal {cn}: rms mario {db(rms(mm[:,canal])):.1f} dBFS-ish, blargg {db(rms(bb[:,canal])):.1f}, "
          f"diferença {db(rms(d)):.1f} -> relação sinal/diferença {db(rms(bb[:,canal]))-db(rms(d)):.1f} dB, "
          f"iguais {100*np.mean(d==0):.1f}%, |dif|<=2 {100*np.mean(np.abs(d)<=2):.1f}%, corr {np.corrcoef(mm[:,canal], bb[:,canal])[0,1]:.4f}")
# por segundo
print("segundo: corr E | relação dB")
for s in range(0, len(mm) // 32000):
    a = mm[s*32000:(s+1)*32000, 0]; c = bb[s*32000:(s+1)*32000, 0]
    if rms(c) < 30: continue
    print(f"{s:3d}: {np.corrcoef(a, c)[0,1]:.4f} | {db(rms(c))-db(rms(a-c)):.1f}")
