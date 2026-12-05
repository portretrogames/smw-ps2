#!/usr/bin/env python3
"""vram_orcamento.py <declaração.py> — confere no PC (no build) se o que o port põe na VRAM do GS (4 MB) cabe em
cada modo de vídeo. Ideia do SuperForge ("declarar e provar"), 04/12/2026; o modelo do gsKit foi conferido contra a
bancada no RnRR: os 4 modos medidos bateram byte a byte.

Regras do gsKit que o modelo segue:
  - tela (framebuffer): páginas inteiras do GS — CT32/CT24 = 64x32 pixels, CT16 = 64x64; 8 KB cada página;
  - textura (gsKit_vram_alloc de textura): blocos de 256 bytes.

A declaração é um arquivo Python do port (ex.: Codigo/ps2/vram_declaracao.py) que usa tela() e textura() e define:
  COMUM = [(nome, bytes), ...]                  # o que ocupa a VRAM em todos os modos
  MODOS = {nome: ([(nome, bytes), ...], medido)} # telas de cada modo; medido = fim da VRAM usada na bancada
                                                 # (log "VRAM do gsKit ate ...") ou None
  EXTRA = {nome: bytes}                          # opcional: o que se quer pôr a mais (mostra se cabe)
A declaração é código do próprio port (roda como o build dele): não usar declaração de fora sem ler.
Exemplo completo: ferramentas/vram_exemplo_rnrr.py. Sai com 1 se algum modo não couber ou o medido for diferente
do modelo (aí ou a declaração está velha ou o gsKit mudou)."""
import sys

VRAM = 4 * 1024 * 1024
PAGINA = 8192

def tela(w, h, psm):
    pw, ph = (64, 64) if psm == "CT16" else (64, 32)
    return ((w + pw - 1) // pw) * ((h + ph - 1) // ph) * PAGINA

def textura(w, h, bpp):
    n = w * h * bpp // 8
    return (n + 255) // 256 * 256

def main():
    if len(sys.argv) < 2:
        print(__doc__); sys.exit(2)
    decl = {"tela": tela, "textura": textura}
    exec(compile(open(sys.argv[1], encoding="utf-8").read(), sys.argv[1], "exec"), decl)
    comum, modos, extra = decl["COMUM"], decl["MODOS"], decl.get("EXTRA", {})
    if not modos:
        print("ERRO: a declaração não tem MODOS"); sys.exit(1)
    for nome, b in list(comum) + [x for t, _ in modos.values() for x in t] + list(extra.items()):
        if not isinstance(b, int) or b < 0:
            print(f"ERRO: tamanho inválido em {nome!r}: {b!r}"); sys.exit(1)
    falhou = False
    print(f"{'modo':34} {'usado':>9} {'livre':>9} {'medido':>9}" + "".join(f"  {n[:24]}" for n in extra))
    for nome, (telas, medido) in modos.items():
        usado = sum(t for _, t in telas) + sum(t for _, t in comum)
        livre = VRAM - usado
        conf = "—" if medido is None else ("igual" if medido == usado else f"{medido:#x}")
        cols = "".join(f"  {'cabe' if livre >= b else 'NÃO CABE':24}" for b in extra.values())
        print(f"{nome:34} {usado:#9x} {livre // 1024:7d}KB {conf:>9}{cols}")
        if livre < 0:
            print(f"  ERRO: {nome} passa da VRAM em {-livre} bytes"); falhou = True
        if medido is not None and medido != usado:
            print(f"  ERRO: {nome}: a bancada mediu {medido:#x}, o modelo dá {usado:#x}"); falhou = True
    sys.exit(1 if falhou else 0)

if __name__ == "__main__":
    main()
