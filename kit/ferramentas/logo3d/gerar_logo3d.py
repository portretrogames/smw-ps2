#!/usr/bin/env python3
"""Gera src/logo3d_dados.h (logomarca da Retrogames em 3D) a partir da imagem da logo.

    python3 ferramentas/logo3d/gerar_logo3d.py ["ferramentas/logo3d/logo loja retrogames.jpg"] [src/logo3d_dados.h]

O que sai no .h (lido por src/logo3d.c), formato 2 (kit 0.18.0):
  - logo3d_tex[TH][TW]: 16 bits por texel:
        bits 0-3   alfa 0..15 (0 = vazio)
        bits 4-7   cor (índice em logo3d_pal)
        bits 8-13  classe do chanfro (0 = face plana; 1.. = borda arredondada, ver LOGO3D_CHANFRO_*)
        bit 15     "miolo": este texel e os vizinhos da direita, de baixo e da diagonal são cheios (alfa 15),
                   então não há borda para suavizar: o .c lê só o texel mais perto (caminho rápido)
        bit 14     "vazio": este texel e os mesmos 3 vizinhos estão vazios: o .c pula o pixel
  - logo3d_pal[16]: as 16 cores (0x00RRGGBB) da logo, achadas por quantização;
  - logo3d_chanfro[]: para cada classe, a normal da face em 3D (x, y, z em -127..127, z para fora da frente);
  - logo3d_bordas[]: os texels da borda da silhueta (onde nasce a lateral da extrusão),
    com a normal para fora (nx, ny em -127..127) e a cor da borda.

O chanfro: a beira da logo é arredondada (um quarto de círculo de CHANFRO texels). A distância de cada texel
até a borda (medida na imagem grande, 2x a textura) dá a inclinação; a direção vem do gradiente dessa
distância. Quantizado em DIRS direções x NIVEIS inclinações, o .c calcula a luz de cada classe uma vez por
quadro (tabela), em vez de por pixel.

A logo é separada do fundo roxo pela cor: branco (os três canais altos) e o vermelho da marca
(R alto, G e B baixos). A linha "MANUTENÇÃO . COMPRA . VENDA" fica de fora (fina demais para a
lateral 3D na resolução do PS2): a abertura escreve ela em texto.
Requer Pillow e numpy (sem scipy).
"""
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

AQUI = Path(__file__).resolve().parent
ENTRADA = Path(sys.argv[1]) if len(sys.argv) > 1 else AQUI / "logo loja retrogames.jpg"
SAIDA = Path(sys.argv[2]) if len(sys.argv) > 2 else AQUI.parent.parent / "src" / "logo3d_dados.h"

TW = 256          # largura da textura (texels); a altura sai da proporção da logo
CORTE_Y = 200     # abaixo disto, na imagem original, é a linha de serviços (fica de fora)
LIMIAR = 8        # alfa (0..15) a partir do qual o texel é "cheio" para a lateral 3D
CHANFRO = 2.6     # largura da beira arredondada, em texels
DIRS = 16         # direções do chanfro
NIVEIS = 3        # inclinações do chanfro (da quase plana à quase de lado)


def separar(img):
    a = np.asarray(img.convert("RGB")).astype(np.float32)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    menor = np.minimum(np.minimum(r, g), b)
    branco = np.clip((menor - 120) / 80, 0, 1)
    vermelho = (np.clip(((r - g) - 40) / 50, 0, 1) * np.clip((r - 90) / 50, 0, 1) *
                np.clip(((r - b) - 20) / 40, 0, 1))
    alfa = np.clip(branco + vermelho, 0, 1)
    alfa[CORTE_Y:] = 0
    # engrossa 1 pixel (da imagem original): o contorno do controle tem ~3 px e, reduzido para a
    # textura, quebrava em pontos soltos
    alfa = np.asarray(Image.fromarray((alfa * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3)),
                      np.float32) / 255
    soma = branco + vermelho + 1e-6
    cor_branca = np.array([255, 255, 255], np.float32)
    cor_verm = np.array([196, 40, 44], np.float32)    # vermelho da marca (medido na imagem: ~178,45,45)
    cor = (branco[..., None] * cor_branca + vermelho[..., None] * cor_verm) / soma[..., None]
    # revisão 0.18.0: o pixel que só entrou pelo engrossamento tinha cor preta (branco = vermelho = 0) e
    # escurecia a borda na redução; ele pega a cor dos vizinhos (o mesmo MaxFilter, canal a canal)
    sem_cor = (branco + vermelho) < 0.05
    for k in range(3):
        canal = np.where(sem_cor, 0, cor[..., k]).astype(np.uint8)
        viz = np.asarray(Image.fromarray(canal).filter(ImageFilter.MaxFilter(3)), np.float32)
        cor[..., k] = np.where(sem_cor, viz, cor[..., k])
    return alfa, cor


def distancia_dentro(cheio, raio):
    """Distância (em pixels) de cada pixel cheio até o pixel vazio mais perto, até `raio` (numpy puro)."""
    h, w = cheio.shape
    d = np.full((h, w), float(raio), np.float32)
    r = int(math.ceil(raio))
    pad = np.pad(cheio, r, constant_values=False)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            dist = math.hypot(dx, dy)
            if dist == 0 or dist > raio:
                continue
            vazio = ~pad[r + dy:r + dy + h, r + dx:r + dx + w]
            np.minimum(d, np.where(vazio, dist - 0.5, raio), out=d)
    d[~cheio] = 0
    return d


def suaviza(m, vezes=1):
    k = np.array([1, 4, 6, 4, 1], np.float32)
    k /= k.sum()
    m = np.pad(m, 2, mode="edge")
    for _ in range(vezes):
        for eixo in (0, 1):
            m = np.apply_along_axis(lambda v: np.convolve(v, k, "same"), eixo, m)
    return m[2:-2, 2:-2]


def main():
    img = Image.open(ENTRADA)
    alfa, cor = separar(img)
    ys, xs = np.where(alfa > 0.5)
    if len(xs) == 0:
        sys.exit(f"{ENTRADA}: não achei a logo (nenhum pixel branco ou vermelho da marca)")
    # 2 pixels de folga em volta; a imagem ganha uma moldura vazia para a folga nunca sair dela
    alfa = np.pad(alfa, 2)
    cor = np.pad(cor, ((2, 2), (2, 2), (0, 0)))
    x0, x1, y0, y1 = xs.min(), xs.max() + 5, ys.min(), ys.max() + 5
    alfa, cor = alfa[y0:y1, x0:x1], cor[y0:y1, x0:x1]
    th = int(round(TW * alfa.shape[0] / alfa.shape[1]))

    # reduz por área: alfa e cor pré-multiplicada
    def reduz(canal, w=TW, h=th):
        return np.asarray(Image.fromarray(canal.astype(np.float32), "F").resize((w, h), Image.BOX))
    a = reduz(alfa)
    pm = np.stack([reduz(cor[..., k] * alfa) for k in range(3)], -1)
    c = pm / np.maximum(a, 1e-6)[..., None]
    a4 = np.clip(np.rint(a * 15), 0, 15).astype(np.uint16)

    # 16 cores: quantização das cores dos texels visíveis
    vis = a4 > 0
    amostra = np.clip(c[vis], 0, 255).astype(np.uint8).reshape(-1, 1, 3)
    q = Image.fromarray(amostra, "RGB").quantize(16, method=Image.Quantize.MEDIANCUT)
    lista = (q.getpalette() or [])[:48]
    lista += [0] * (48 - len(lista))      # logo com menos de 16 cores: o Pillow devolve paleta mais curta
    pal = np.array(lista, np.int32).reshape(16, 3)
    idx = np.zeros(a4.shape, np.uint16)
    cores = c[vis].reshape(-1, 1, 3)
    dist = ((cores - pal[None, :, :]) ** 2).sum(-1)
    idx[vis] = dist.argmin(1).astype(np.uint16)

    # ---- chanfro: distância até a borda na imagem 2x a textura ----
    g2w, g2h = TW * 2, th * 2
    a2 = reduz(alfa, g2w, g2h)
    d2 = distancia_dentro(a2 > 0.5, CHANFRO * 2 + 2) / 2.0         # em texels da textura
    d2 = suaviza(d2)
    gy2, gx2 = np.gradient(d2)
    # amostra no centro de cada texel (média dos 2x2)
    d = d2.reshape(th, 2, TW, 2).mean((1, 3))
    gx = gx2.reshape(th, 2, TW, 2).mean((1, 3))
    gy = gy2.reshape(th, 2, TW, 2).mean((1, 3))
    classe = np.zeros(a4.shape, np.uint16)
    for v in range(th):
        for u in range(TW):
            if a4[v, u] == 0 or d[v, u] >= CHANFRO:
                continue
            nx, ny = -gx[v, u], -gy[v, u]          # a distância cresce para dentro: para fora é -gradiente
            if nx * nx + ny * ny < 1e-6:
                continue
            ang = math.atan2(ny, nx)
            di = int(round(ang / (2 * math.pi) * DIRS)) % DIRS
            x = max(d[v, u], 0.0) / CHANFRO               # 0 na borda, 1 onde a face fica plana
            ni = min(int((1.0 - x) * NIVEIS), NIVEIS - 1)
            classe[v, u] = 1 + di * NIVEIS + ni
    chanfro = [(0, 0, 127)]
    for di in range(DIRS):
        ang = 2 * math.pi * di / DIRS
        for ni in range(NIVEIS):
            s = (ni + 0.5) / NIVEIS                       # seno da inclinação (quarto de círculo)
            s = min(s * 1.05, 0.97)
            z = math.sqrt(1 - s * s)
            chanfro.append((int(round(127 * s * math.cos(ang))), int(round(127 * s * math.sin(ang))),
                            int(round(127 * z))))

    tex = a4 | (idx << 4) | (classe << 8)
    # miolo: o próprio texel e os vizinhos (direita, baixo, diagonal) cheios (alfa 15): ali não há borda
    # para suavizar e o .c lê só o texel mais perto
    t = a4
    dir_ = np.pad(t, ((0, 0), (0, 1)))[:, 1:]
    bai = np.pad(t, ((0, 1), (0, 0)))[1:, :]
    dia = np.pad(t, ((0, 1), (0, 1)))[1:, 1:]
    miolo = (t == 15) & (dir_ == 15) & (bai == 15) & (dia == 15)
    # vazio: os 4 texels sem nada (alfa 0): o .c pula o pixel sem ler mais nada (metade da caixa da logo)
    vazio = (t == 0) & (dir_ == 0) & (bai == 0) & (dia == 0)
    tex = tex | (miolo.astype(np.uint16) << 15) | (vazio.astype(np.uint16) << 14)

    # bordas: texel cheio com vizinho (4 lados) vazio; normal = direção do chanfro (contínua)
    cheio = a4 >= LIMIAR
    pad = np.pad(cheio, 1)
    viz_vazio = ~pad[:-2, 1:-1] | ~pad[2:, 1:-1] | ~pad[1:-1, :-2] | ~pad[1:-1, 2:]
    borda = cheio & viz_vazio
    bordas = []
    for v, u in zip(*np.where(borda)):
        nx, ny = -gx[v, u], -gy[v, u]
        n = (nx * nx + ny * ny) ** 0.5
        if n < 1e-4:   # sem direção clara: aponta para o lado vazio
            nx = (not (u + 1 < TW and cheio[v, u + 1])) - (not (u > 0 and cheio[v, u - 1]))
            ny = (not (v + 1 < th and cheio[v + 1, u])) - (not (v > 0 and cheio[v - 1, u]))
            n = max((nx * nx + ny * ny) ** 0.5, 1e-4)
        bordas.append((u, v, int(round(127 * nx / n)), int(round(127 * ny / n)), int(idx[v, u])))

    with open(SAIDA, "w", encoding="utf-8") as f:
        f.write("/* logo3d_dados.h — GERADO por ferramentas/logo3d/gerar_logo3d.py a partir de\n")
        f.write(f" * \"{ENTRADA.name}\". Não editar à mão: troque a imagem e gere de novo. Formato 2 (0.18.0). */\n")
        f.write("#ifndef KIT_LOGO3D_DADOS_H\n#define KIT_LOGO3D_DADOS_H\n#include <stdint.h>\n\n")
        f.write(f"#define LOGO3D_FORMATO 2\n#define LOGO3D_TW {TW}\n#define LOGO3D_TH {th}\n")
        f.write(f"#define LOGO3D_NBORDAS {len(bordas)}\n#define LOGO3D_NCHANFRO {len(chanfro)}\n\n")
        f.write("static const uint32_t logo3d_pal[16] = {\n")
        f.write(",".join(f"0x{(r << 16) | (g << 8) | b:06X}" for r, g, b in pal) + "};\n\n")
        f.write("/* normal de cada classe de chanfro (x, y, z para fora da frente; 127 = 1) */\n")
        f.write("static const int8_t logo3d_chanfro[LOGO3D_NCHANFRO][3] = {\n")
        for i in range(0, len(chanfro), 8):
            f.write(" ".join(f"{{{x},{y},{z}}}," for x, y, z in chanfro[i:i + 8]) + "\n")
        f.write("};\n\n")
        f.write("/* alfa | cor << 4 | chanfro << 8 | vazio << 14 | miolo << 15 */\n")
        f.write("static const uint16_t logo3d_tex[LOGO3D_TH][LOGO3D_TW] = {\n")
        for linha in tex:
            f.write("{" + ",".join(str(int(x)) for x in linha) + "},\n")
        f.write("};\n\n")
        f.write("typedef struct { uint16_t u, v; int8_t nx, ny; uint8_t cor, _r; } logo3d_borda_t;\n")
        f.write("static const logo3d_borda_t logo3d_bordas[LOGO3D_NBORDAS] = {\n")
        for i in range(0, len(bordas), 6):
            f.write(" ".join(f"{{{u},{v},{nx},{ny},{ci},0}}," for u, v, nx, ny, ci in bordas[i:i + 6]) + "\n")
        f.write("};\n\n#endif\n")
    print(f"{SAIDA}: {TW}x{th} texels, {int(vis.sum())} visíveis, {int(miolo.sum())} de miolo, {int(vazio.sum())} vazios, "
          f"{int((classe > 0).sum())} no chanfro, {len(bordas)} de borda")


if __name__ == "__main__":
    main()
