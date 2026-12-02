/* Desenho da PPU pelo GS do PS2 (port SMW PS2, 12/2026). Mesma ideia do port do
   Rock n' Roll Racing (gs/desenho_gs.c de lá): as linhas que o GS desenha igual ao
   desenhador de software viram faixas, e cada faixa vira tiles 8x8 com o Z da
   prioridade do SNES (teste de Z "maior"); os OBJ vão por linha (o objBuffer do
   desenhador, só nas colunas que os sprites tocaram);
   o resto das linhas fica com o desenhador de software.

   Só no 4:3 (a tela larga lê colunas extras pelo Map16, largo.c) e só no modo 1.
   As regras de cada linha estão em PpuGsLinhaVaiPeloGs (as do testes/contar_linhas_gs.c,
   com a mistura do fundo feita por uma paleta pré-misturada, como o desenhador faz).

   Os Z (byte alto do PpuZbufType do desenhador):
     fundo 0x05; BG1 0xC0/0x80; BG2 0xB1/0x71; BG3 0xF2 ou 0x32 (bit 3 do $2105)/0x12;
     OBJ (p*4+2)*16 + 4 (paletas 4-7) ou + 6 (paletas 0-3);
     camadas da tela secundária na mistura do fundo: 0x06-0x0C (acima do fundo e abaixo
     de qualquer camada da tela principal), na mesma ordem.
   Este arquivo não conhece o GS: quem desenha é o "alvo" (PpuGsAlvo). */
#ifndef SNES_PPU_GS_H
#define SNES_PPU_GS_H

#include <stdbool.h>
#include <stdint.h>
#include "ppu.h"

enum { PPU_GS_LINHAS = 224 };

/* tipo da paleta de um tile */
enum { PPU_GS_PALETA_NORMAL = 0, PPU_GS_PALETA_FUNDO = 1 };

typedef struct PpuGsTile {
  int16_t x, y;          /* canto de cima à esquerda na tela (0-255, 0-223; pode sair dela) */
  uint16_t fonte;        /* endereço (palavras) do tile na VRAM, já com & 0x7fff;
                            com extra, número da peça na g_smw_extra_font (0-63) */
  uint8_t bpp;           /* 2 ou 4 */
  uint8_t extra;         /* 1 = peça da fonte extra (BG3 0x3C0-0x3FF, ptbr.h) */
  uint8_t paleta;        /* primeiro índice da CGRAM: 4 bpp pal*16; 2 bpp pal*4 */
  uint8_t tipo;          /* PPU_GS_PALETA_* */
  uint8_t espelho;       /* bit 0 horizontal, bit 1 vertical */
  uint8_t z;
} PpuGsTile;

typedef struct PpuGsAlvo {
  void *ctx;
  /* uma faixa de linhas da tela (0-223): as cores (256, PpuPackRgb, com o brilho), a
     do fundo e os tiles; Z = 0x05 no fundo. apagada: preto (sem tiles). Os tiles saem
     da ppu->vram (ou da g_smw_extra_font), que não muda durante o quadro. */
  void (*faixa)(void *ctx, const Ppu *ppu, unsigned y0, unsigned y1, uint32_t fundo, bool apagada,
                const uint32_t *normal, const uint32_t *fundo_paleta,
                const PpuGsTile *tiles, unsigned n);
  /* OBJ de uma linha (0-223): os pontos x0..x1-1 (0 <= x0 < x1 <= 256) de o (o objBuffer
     do desenhador a partir da coluna 0 da tela: byte baixo = índice da CGRAM, 0 = sem
     OBJ; byte alto = Z), com as cores da faixa (cores[índice]). Fora de x0..x1 não há
     OBJ na linha. */
  void (*obj)(void *ctx, unsigned y, const PpuZbufType *o, unsigned x0, unsigned x1,
              const uint32_t *cores);
  /* a linha (0-223) foi desenhada pelo software no renderBuffer da PPU */
  void (*soft)(void *ctx, unsigned y);
  /* fim do quadro */
  void (*fim)(void *ctx);
} PpuGsAlvo;

typedef struct PpuGsInfo {
  unsigned long quadros, linhas_gs, linhas_soft, faixas, tiles, linhas_obj;
  /* com PpuGsRelogio: tempo (no relógio dele) do gancho de cada linha (tudo), das faixas
     (tiles e o alvo; t_tiles: só a lista de tiles), dos OBJ da linha e do fim do quadro
     (o alvo) */
  uint32_t t_linhas, t_faixas, t_tiles, t_obj, t_fim;
} PpuGsInfo;

/* Relógio para medir (no PS2, o Count do EE); NULL = sem medida. */
extern uint32_t (*PpuGsRelogio)(void);

/* Liga no ppu (ppu->gsLinha). tambem_soft: o desenhador de software desenha todas as
   linhas também (para comparar no PC). */
void PpuGsLiga(Ppu *ppu, const PpuGsAlvo *alvo, bool tambem_soft);
void PpuGsDesliga(Ppu *ppu);
/* Depois de um quadro desenhado (smw_frame com desenho): manda a última faixa e o fim. */
void PpuGsFimQuadro(Ppu *ppu);
const PpuGsInfo *PpuGsInfoLe(void);
/* Zera os tempos da medida (t_*). */
void PpuGsZeraTempos(void);
/* A linha (estado atual da PPU) pode ir pelo GS? */
bool PpuGsLinhaVaiPeloGs(const Ppu *ppu);

#endif
