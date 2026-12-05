#!/usr/bin/env python3
"""Gera o cartao_icone.h de um port: o icone 3D (.icn) e o icon.sys do save no Memory Card do PS2.

ps2-port-kit (0.12.0): uma ferramenta so para todos os ports. Veio do port SMW PS2 (Fonte/gerar_icone.py),
passou pelo Tekken 3 (ps2/tools/gerar_icone.py, V59) e foi copiada para o Digimon trocando so rotulo e titulo;
agora o que muda de port para port vem pela linha de comando. Com os valores do Tekken 3 a saida e igual,
byte a byte, ao cartao_icone.h de antes.

Sem icon.sys e icone, o navegador do PS2 mostra a pasta como "dados corrompidos". Arte original (nada de
jogo nenhum): um memory card cinza generico, levemente girado, com o rotulo do port em cima de "PS2".
Formato conferido com saves comerciais: cabecalho de 20 bytes, coordenadas em 1/4096 (Y negativo para cima),
quadros de animacao de 8 bytes e textura 128x128 ABGR1555 sem compressao (tipo 0x07).

Uso (exemplo do Tekken 3):
  python3 kit/ferramentas/gerar_icone.py --rotulo T3 --titulo "Tekken 3" --nome t3ps2.icn \
      --versao T3ICON1 --prefixo T3 --saida ps2/runtime/cartao_icone.h
Mudou o desenho? Mude --versao: o port regrava o icone no cartao (compara o icon.sys).
"""
import argparse
import math
import struct
from pathlib import Path

W = H = 128
BODY, DARK = (150, 150, 158), (95, 95, 105)
FONT = {
    'T': ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    '3': ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    'S': ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    'M': ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    'W': ["10001", "10001", "10001", "10101", "10101", "11011", "10001"],
    'P': ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    '2': ["01110", "10001", "00001", "00010", "00100", "01000", "11111"],
    ' ': ["00000"] * 7,
    'A': ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    'B': ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    'C': ["01111", "10000", "10000", "10000", "10000", "10000", "01111"],
    'D': ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    'E': ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    'F': ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    'G': ["01111", "10000", "10000", "10011", "10001", "10001", "01111"],
    'H': ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    'I': ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    'J': ["00111", "00010", "00010", "00010", "00010", "10010", "01100"],
    'K': ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    'L': ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    'N': ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    'O': ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    'Q': ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
    'R': ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    'U': ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    'V': ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
    'X': ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
    'Y': ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    'Z': ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
    '0': ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    '1': ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    '4': ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
    '5': ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    '6': ["00110", "01000", "10000", "11110", "10001", "10001", "01110"],
    '7': ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    '8': ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    '9': ["01110", "10001", "10001", "01111", "00001", "00010", "01100"],
}
LABEL_V = 120 / 128          # o rotulo usa as linhas 0-119; abaixo ficam as cores do cartucho
UV_BODY = (124 / 128, 124 / 128)
UV_DARK = (116 / 128, 124 / 128)

def texture():
    px = [[(0, 0, 0)] * W for _ in range(H)]
    def rect(x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(H, y1)):
            for x in range(max(0, x0), min(W, x1)):
                px[y][x] = c
    for y in range(H):  # fundo do rotulo: degrade azul escuro
        t = y / 120
        for x in range(W):
            px[y][x] = (int(20 + 30 * t), int(30 + 40 * t), int(90 + 70 * t))
    rect(0, 0, W, 4, (230, 40, 50))      # frisos vermelhos
    rect(0, 116, W, 120, (230, 40, 50))
    def text(t, y, scale, color, shadow):
        x = 64 - (len(t) * 6 * scale - scale) // 2
        for ch in t:
            for r, row in enumerate(FONT[ch]):
                for c, bit in enumerate(row):
                    if bit == '1':
                        X, Y = x + c * scale, y + r * scale
                        rect(X + 2, Y + 2, X + scale + 2, Y + scale + 2, shadow)
                        rect(X, Y, X + scale, Y + scale, color)
            x += 6 * scale
    text(ARGS.rotulo, ARGS.rotulo_y, ARGS.rotulo_escala, (255, 220, 60), (10, 10, 30))
    text("PS2", 68, 6, (255, 255, 255), (10, 10, 30))
    rect(0, 120, W, 128, BODY)           # cores do corpo do cartucho
    rect(112, 120, 120, 128, DARK)
    out = bytearray()
    for row in px:
        for r, g, b in row:
            out += struct.pack('<H', (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10 | 0x8000)
    return bytes(out), px

def quad(corners, normal, uvs):
    """Dois triangulos, mais as copias viradas (visiveis dos dois lados)."""
    tris = []
    for a, b, c in ((0, 1, 2), (0, 2, 3)):
        tri = [(corners[i], uvs[i]) for i in (a, b, c)]
        tris.append((tri, normal))
        tris.append(([tri[0], tri[2], tri[1]], tuple(-v for v in normal)))
    return tris

def box(x0, x1, yt, yb, zf, zb, uv):
    u = [uv] * 4
    return (quad([(x0, yt, zf), (x1, yt, zf), (x1, yb, zf), (x0, yb, zf)], (0, 0, -1), u) +
            quad([(x1, yt, zb), (x0, yt, zb), (x0, yb, zb), (x1, yb, zb)], (0, 0, 1), u) +
            quad([(x0, yt, zb), (x0, yt, zf), (x0, yb, zf), (x0, yb, zb)], (-1, 0, 0), u) +
            quad([(x1, yt, zf), (x1, yt, zb), (x1, yb, zb), (x1, yb, zf)], (1, 0, 0), u) +
            quad([(x0, yt, zb), (x1, yt, zb), (x1, yt, zf), (x0, yt, zf)], (0, -1, 0), u) +
            quad([(x0, yb, zf), (x1, yb, zf), (x1, yb, zb), (x0, yb, zb)], (0, 1, 0), u))

def cartridge():
    """Memory card generico, mais alto que largo: corpo cinza, conector
    escuro embaixo e rotulo com o texto do port e "PS2"."""
    tris = box(-1.1, 1.1, -2.5, 0.0, -0.18, 0.18, UV_BODY)              # corpo
    tris += box(-0.9, 0.9, -0.12, 0.08, -0.12, 0.12, UV_DARK)           # conector
    for i in range(3):                                                  # frisos de pegada
        y = -2.3 + i * 0.1
        tris += box(-0.8, 0.8, y, y + 0.04, -0.22, -0.18, UV_DARK)
    lab = [(0, 0), (1, 0), (1, LABEL_V), (0, LABEL_V)]
    zl = -0.2
    tris += quad([(-0.95, -1.95, zl), (0.95, -1.95, zl), (0.95, -0.3, zl), (-0.95, -0.3, zl)], (0, 0, -1), lab)
    return tris

def rotate(tris, yaw):
    c, s = math.cos(yaw), math.sin(yaw)
    rot = lambda v: (v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c)
    return [([(rot(p), uv) for p, uv in tri], rot(n)) for tri, n in tris]

def icn():
    f16 = lambda v: max(-32768, min(32767, int(round(v * 4096))))
    tris = rotate(cartridge(), math.radians(-18))   # levemente girado
    out = bytearray(struct.pack('<IIIfI', 0x10000, 1, 0x07, 1.0, len(tris) * 3))
    for tri, n in tris:
        for (x, y, z), (u, v) in tri:
            out += struct.pack('<hhhH', f16(x), f16(y), f16(z), 0x400)
            out += struct.pack('<hhhH', f16(n[0]), f16(n[1]), f16(n[2]), 0x400)
            out += struct.pack('<hh', f16(u), f16(v))
            out += bytes((255, 255, 255, 255))
    out += struct.pack('<IIfII', 1, 16, 1.0, 0, 1)                  # cabecalho da animacao
    out += struct.pack('<II', 0, 1) + struct.pack('<ff', 1.0, 1.0)  # 1 quadro, 1 chave
    out += texture()[0]
    return bytes(out)

def sjis(s):
    out = bytearray()
    for ch in s:
        o = ord(ch)
        if ch == ' ': out += b'\x81\x40'
        elif '0' <= ch <= '9': out += struct.pack('>H', 0x824F + o - 48)
        elif 'A' <= ch <= 'Z': out += struct.pack('>H', 0x8260 + o - 65)
        elif 'a' <= ch <= 'z': out += struct.pack('>H', 0x8281 + o - 97)
        else: raise ValueError(ch)
    return bytes(out)

def icon_sys(icon_name):
    line1, line2 = ARGS.titulo, ARGS.titulo2
    title = sjis(line1) + sjis(line2)
    if len(title) > 68:   # revisão 0.12.0: não com assert (python3 -O pula)
        sys.exit("gerar_icone.py: --titulo + --titulo2 passam de 68 bytes no icon.sys")
    d = bytearray(964)
    d[0:4] = b'PS2D'
    struct.pack_into('<HHII', d, 4, 0, len(sjis(line1)), 0, 0x60)
    for i, c in enumerate([(20, 32, 90, 0), (120, 20, 30, 0), (120, 20, 30, 0), (20, 32, 90, 0)]):
        struct.pack_into('<4i', d, 16 + 16 * i, *c)
    for i, v in enumerate([(0.5, 0.5, 0.5, 0.0), (0.0, -0.4, -0.1, 0.0), (-0.5, -0.5, 0.5, 0.0)]):
        struct.pack_into('<4f', d, 80 + 16 * i, *v)
    for i, v in enumerate([(0.3, 0.3, 0.3, 0.0), (0.4, 0.4, 0.4, 0.0), (0.5, 0.5, 0.5, 0.0)]):
        struct.pack_into('<4f', d, 128 + 16 * i, *v)
    struct.pack_into('<4f', d, 176, 0.5, 0.5, 0.5, 0.0)
    d[192:192 + len(title)] = title
    nome = icon_name.encode()   # revisão 0.12.0: tamanho em bytes, não em letras
    for off in (260, 324, 388):
        d[off:off + len(nome)] = nome
    d[452:452 + len(ARGS.versao.encode())] = ARGS.versao.encode()   # area reservada: marca a versao do desenho
    return bytes(d)

def c_array(name, data):
    lines = [f"static const uint8_t {name}[{len(data)}] __attribute__((aligned(64))) = {{"]
    for i in range(0, len(data), 24):
        lines.append("  " + ", ".join(str(b) for b in data[i:i + 24]) + ",")
    lines.append("};")
    return "\n".join(lines)


def principal():
    import sys
    p = argparse.ArgumentParser(description="icone do save no Memory Card do PS2 (cartao_icone.h)")
    p.add_argument("--rotulo", required=True, help="texto grande do rotulo (A-Z, 0-9; ex.: T3, WSC)")
    p.add_argument("--rotulo-y", type=int, default=14, help="linha do rotulo na textura (padrao 14)")
    p.add_argument("--rotulo-escala", type=int, default=7, help="tamanho do rotulo (padrao 7; 3 letras: 6)")
    p.add_argument("--titulo", required=True, help="1a linha do nome no navegador do PS2 (ex.: \"Tekken 3\")")
    p.add_argument("--titulo2", default="PS2 Retrogames", help="2a linha (padrao \"PS2 Retrogames\")")
    p.add_argument("--nome", required=True, help="nome do arquivo do icone no cartao (ex.: t3ps2.icn)")
    p.add_argument("--versao", required=True, help="marca do desenho no icon.sys, ate 8 letras (ex.: T3ICON1)")
    p.add_argument("--prefixo", required=True, help="prefixo dos nomes no .h (T3 -> T3_ICONE_NOME, kT3Icone)")
    p.add_argument("--saida", required=True, help="caminho do cartao_icone.h")
    p.add_argument("--spdx", default="", help="linha SPDX no topo do .h (opcional)")
    global ARGS
    ARGS = p.parse_args()
    for ch in ARGS.rotulo:
        if ch not in FONT:
            sys.exit("gerar_icone.py: letra sem desenho no rotulo: %r (use A-Z, 0-9 e espaco)" % ch)
    if not ARGS.nome.isascii() or not 0 < len(ARGS.nome) <= 63 or any(c in ARGS.nome for c in '/\\"'):
        sys.exit("gerar_icone.py: --nome precisa ser um nome simples em ASCII, até 63 letras")
    if len(ARGS.versao.encode()) > 8:
        sys.exit("gerar_icone.py: --versao tem no maximo 8 letras")
    pre = ARGS.prefixo
    pc = pre[0].upper() + pre[1:].lower()
    icon, sysf = icn(), icon_sys(ARGS.nome)
    topo = ("/* SPDX-License-Identifier: %s\n * " % ARGS.spdx) if ARGS.spdx else "/* "
    Path(ARGS.saida).write_text(
        topo + "Gerado por kit/ferramentas/gerar_icone.py: icone do save no Memory Card do PS2.\n"
        " * Incluido so por cartao_ps2.c (os dados ficam aqui mesmo). */\n"
        "#ifndef PS2_CARTAO_ICONE_H\n#define PS2_CARTAO_ICONE_H\n#include <stdint.h>\n"
        "#define %s_ICONE_NOME \"%s\"\n" % (pre.upper(), ARGS.nome) +
        c_array("k%sIcone" % pc, icon) + "\n" + c_array("k%sIconeSys" % pc, sysf) + "\n#endif\n")
    print(ARGS.saida, len(icon), len(sysf))


if __name__ == '__main__':
    principal()
