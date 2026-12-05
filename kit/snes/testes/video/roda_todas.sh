#!/bin/bash
# Roda todas as ROMs de teste (undisbeliever + gradient-test) no Mesen 2 e no snes/ do Mario (PPU antiga e nova),
# no quadro Q (Q=180 por padrão), na pasta de trabalho $SNES_TESTES (preparar.sh monta), e escreve resultados/tabela.tsv com a % de pixels diferentes do Mesen.
T=${SNES_TESTES:-$HOME/PROJETOS/_TESTES/snes-testroms}
K=$(cd "$(dirname "$0")" && pwd)
Q=${Q:-180}
cd "$T" || exit 1
mkdir -p resultados
: > resultados/tabela.tsv
ls_roms() { ls roms/*.sfc 2>/dev/null || true; find ref/undis/bin -name "*.sfc" | sort; }   # roms/: as suas (ex.: gradient-test da NovaSquirrel)
ls_roms | while IFS= read -r r; do
  n=$(echo "$r" | sed "s|ref/undis/bin/||; s|roms/||; s|/|__|g; s|\.sfc$||")
  bash "$K/mesen_foto.sh" "$r" "$Q" "$T/resultados/${n}_mesen.png" > /dev/null < /dev/null || true
  timeout 60 bin/roda_rom "$r" $Q "resultados/${n}_velha.ppm" velha 2>/dev/null < /dev/null; v=$?
  timeout 60 bin/roda_rom "$r" $Q "resultados/${n}_nova.ppm" 2>/dev/null < /dev/null; o=$?
  python3 - "$T/resultados" "$n" "$v" "$o" >> resultados/tabela.tsv <<'EOF'
import sys, os
from PIL import Image, ImageChops
d, n, v, o = sys.argv[1:]
W, H = 256, 224
def abre(p, bgr=False):
    if not os.path.exists(p): return None
    im = Image.open(p).convert("RGB")
    if im.size != (W, H):
        top = (im.size[1] - H) // 2 if im.size[1] > H else 0
        im = im.crop((0, top, W, top + H))
    if bgr:
        r, g, b = im.split(); im = Image.merge("RGB", (b, g, r))
    return im
m = abre(f"{d}/{n}_mesen.png")
def dif(a):
    if m is None or a is None: return "erro"
    c = ImageChops.difference(m, a).convert("L").point(lambda p: 255 if p > 24 else 0)
    return f"{100.0 * c.histogram()[255] / (W * H):.1f}"
print(f"{n}\t{dif(abre(f'{d}/{n}_velha.ppm', True)) if v == '0' else 'parou'+v}\t{dif(abre(f'{d}/{n}_nova.ppm')) if o == '0' else 'parou'+o}")
EOF
done
column -t resultados/tabela.tsv | head -120
