/*
 * kit/logo3d.h — a logomarca da Retrogames em 3D (kit 0.10.0), para a vinheta de abertura dos ports.
 *
 * Desenha a logo (controle + "play" vermelho + RETRO GAMES) extrudada, com lateral iluminada, girando,
 * num quadro 0x00RRGGBB feito pela CPU (o mesmo canvas das aberturas: 320 x 224 no SNES, 256 x 224 no
 * Tekken 3). Entra no lugar do cubo dourado.
 *
 *   kit_logo3d_desenha(px, W, H, W / 2, 80, 240, 240 * KIT_LOGO3D_PROPORCAO, ay, ax, nivel);
 *
 * largura / altura: tamanho na tela, em pixels do canvas, de frente e no plano do meio. Para pixel
 * não quadrado (256 x 224 numa TV 4:3), corrija a largura (o Tekken usa 0,8 no x do cubo).
 * ay: giro em torno do eixo vertical (0 = de frente; pi = de costas). ax: inclinação para a frente.
 * nivel: brilho 0..256 (para aparecer aos poucos).
 *
 * O desenho substitui os pixels por cima do que já está no canvas (partículas, fundo); a borda da
 * frente é misturada (antisserrilhado). Usa um z-buffer estático de KIT_LOGO3D_MAX_PX floats: um
 * canvas maior que isso não é desenhado.
 * 0.18.0: beira arredondada (chanfro com brilho) e borda suavizada (bilinear). Custo no PS2 (EE, 320 x 224,
 * largura 240): 10,1 ms/quadro em média, pior 11,5 ms (CHANGELOG 0.10.0 e 0.18.0). Só float, sem malloc.
 *
 * A imagem vem de ferramentas/logo3d/ (gerar_logo3d.py gera src/logo3d_dados.h).
 */
#ifndef KIT_LOGO3D_H
#define KIT_LOGO3D_H
#include <stdint.h>

#define KIT_LOGO3D_PROPORCAO 0.3242f   /* altura / largura da logo (83 / 256 texels) */
#define KIT_LOGO3D_PROPORCAO_X10000 3242 /* a mesma, em inteiro: conferida contra os dados em src/logo3d.c */
#define KIT_LOGO3D_MAX_PX (320 * 240)

void kit_logo3d_desenha(uint32_t *px, int w, int h, float cx, float cy, float largura, float altura,
                        float ay, float ax, int nivel);

/* Animação padrão da vinheta: q = quadros desde que a logo começa a aparecer (60 por segundo).
 * Entra girando rápido, freia e para de frente em KIT_LOGO3D_PARADA quadros; depois balança de leve.
 * Devolve o giro (ay) e a inclinação (ax) para kit_logo3d_desenha. */
#define KIT_LOGO3D_PARADA 90
void kit_logo3d_animacao(int q, float *ay, float *ax);

#endif
