"""compara.py <saida.png> <rotulo> <mesen.png> <velha.ppm> <nova.ppm> [...]: folha lado a lado (Mesen | PPU antiga |
PPU nova do port) e a diferença em % de pixels contra o Mesen. A PPU antiga sai em BGR: troca R e B."""
import sys
from PIL import Image, ImageChops, ImageDraw
args = sys.argv[2:]
linhas = [args[i:i + 4] for i in range(0, len(args), 4)]
W, H = 256, 224
folha = Image.new("RGB", (W * 3 + 20, (H + 14) * len(linhas)), "white")
d = ImageDraw.Draw(folha)
for i, (rot, me, ve, no) in enumerate(linhas):
    m = Image.open(me).convert("RGB")
    if m.size != (W, H):   # o Mesen dá 256x239 com a borda: corta o meio
        top = (m.size[1] - H) // 2 if m.size[1] > H else 0
        m = m.crop((0, top, W, top + H))
    v = Image.open(ve).convert("RGB"); r, g, b = v.split(); v = Image.merge("RGB", (b, g, r))
    n = Image.open(no).convert("RGB")
    y = i * (H + 14)
    for j, im in enumerate((m, v, n)):
        folha.paste(im, (j * (W + 10), y + 14))
    def dif(a):
        c = ImageChops.difference(m, a).convert("L").point(lambda p: 255 if p > 24 else 0)
        return 100.0 * sum(1 for p in c.getdata() if p) / (W * H)
    t = f"{rot}: Mesen | PPU antiga {dif(v):.1f}% dif | PPU nova (PS2) {dif(n):.1f}% dif"
    d.text((2, y + 1), t, fill="black")
    print(t)
folha.save(sys.argv[1])
