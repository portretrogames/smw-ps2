/* Desenho da PPU pelo GS do PS2 (port SMW PS2, 12/2026). Mesma ideia do port do
   Rock n' Roll Racing (gs/desenho_gs.c de lá): as linhas que o GS desenha igual ao
   desenhador de software viram faixas, e cada faixa vira tiles 8x8 com o Z da
   prioridade do SNES (teste de Z "maior"); os OBJ vão por linha (o objBuffer do
   desenhador, só nas colunas que os sprites tocaram);
   o resto das linhas fica com o desenhador de software.

   Modos 1 e 7. As regras de cada linha estão em PpuGsLinhaVaiPeloGs (as do
   testes/contar_linhas_gs.c, com a mistura do fundo feita por uma paleta pré-misturada,
   como o desenhador faz).

   16:9 (12/2026, segunda leva): as colunas extras (extraLeftCur à esquerda, extraRightCur à
   direita) saem da VRAM como as outras, como no desenhador; a camada 3 fica só nas 256 da
   tela nativa (PpuWindows_Clear); o que passa das colunas da cena é preto. As colunas são
   contadas da coluna 0 da tela nativa (x de -PPU_GS_X0 a PPU_GS_COLUNAS - PPU_GS_X0 - 1).

   Modo 7 e mosaico (12/2026, segunda leva): o motor calcula, linha a linha (com os registros
   daquela linha), o índice da CGRAM de cada ponto da camada (como o desenhador) num "plano"
   de 8 bits; o alvo sobe as linhas da faixa como textura PSMT8 e desenha com uma CLUT de 256.
   No mosaico (camadas 1 e 2, as únicas que o jogo usa) o bit 7 é a prioridade do tile.

   Janelas (12/2026): cada linha calcula, ponto a ponto, o que as janelas escondem de cada
   camada (tela principal e secundária) e onde a janela de cor tira a mistura
   (PpuWindows_Calc e o PpuDrawWholeLine do desenhador: as janelas 1 e 2 juntam por "ou";
   no 16:9 a janela que encosta na borda da tela nativa continua pelas colunas extras). As
   camadas com a mesma máscara em todas as linhas da faixa formam uma classe; o alvo desenha
   os tiles de cada classe só fora da máscara dela. Os OBJ da tela principal já chegam sem
   os pontos escondidos.

   Os Z (byte alto do PpuZbufType do desenhador):
     fundo 0x05; BG1 0xC0/0x80 (modo 7: 0x50); BG2 0xB1/0x71; BG3 0xF2 ou 0x32 (bit 3 do
     $2105)/0x12; OBJ (p*4+2)*16 + 4 (paletas 4-7) ou + 6 (paletas 0-3);
     camadas da tela secundária na mistura do fundo: 0x06-0x0C (acima do fundo e abaixo
     de qualquer camada da tela principal), na mesma ordem.
   Este arquivo não conhece o GS: quem desenha é o "alvo" (PpuGsAlvo). */
#ifndef SNES_PPU_GS_H
#define SNES_PPU_GS_H

#include <stdbool.h>
#include <stdint.h>
#include "ppu.h"

/* colunas: a coluna x da tela (negativa à esquerda da tela nativa) fica em x + PPU_GS_X0 */
enum { PPU_GS_LINHAS = 224, PPU_GS_X0 = 64, PPU_GS_COLUNAS = 384, PPU_GS_PALAVRAS = PPU_GS_COLUNAS / 32 };

/* tipo da paleta de um tile */
enum { PPU_GS_PALETA_NORMAL = 0, PPU_GS_PALETA_FUNDO = 1, PPU_GS_PALETA_FIXA = 2 };

typedef struct PpuGsTile {
  int16_t x, y;          /* canto de cima à esquerda na tela (pode sair dela) */
  uint16_t fonte;        /* endereço (palavras) do tile na VRAM, já com & 0x7fff;
                            com extra, número da peça na g_smw_extra_font (0-63) */
  uint8_t bpp;           /* 2 ou 4 (2 = camada 3, só nas 256 colunas da tela nativa) */
  uint8_t extra;         /* 1 = peça da fonte extra (BG3 0x3C0-0x3FF, ptbr.h) */
  uint8_t paleta;        /* primeiro índice da CGRAM: 4 bpp pal*16; 2 bpp pal*4 */
  uint8_t tipo;          /* PPU_GS_PALETA_* */
  uint8_t espelho;       /* bit 0 horizontal, bit 1 vertical */
  uint8_t z;
  uint8_t classe;        /* 0 = sem janela; k = máscara classe[k-1] do PpuGsJanelas */
} PpuGsTile;

/* Uma linha: bit (x + PPU_GS_X0) (palavra / 32, bit % 32) = coluna x. Os bits das colunas
   fora da cena não importam (o alvo não desenha nelas). */
typedef uint32_t PpuGsMascara[PPU_GS_PALAVRAS];

/* As janelas de uma faixa (NULL no faixa() = nenhuma). As máscaras são indexadas pela
   linha da tela (0-223); só as linhas da faixa valem. */
typedef struct PpuGsJanelas {
  unsigned n;                         /* classes 1..n */
  const PpuGsMascara *classe[6];      /* classe[k-1][y]: colunas onde os tiles da classe k
                                         não aparecem */
  const PpuGsMascara *sem_mistura;    /* NULL ou [y]: colunas onde o fundo não mistura */
  uint32_t fundo_sem_mistura;         /* a cor do fundo nelas */
} PpuGsJanelas;

/* Mistura da camada 3 da principal com a tela secundária (as salas alagadas; estudo do
   SNESticle, 12/2026), por faixa: para cada cor k (índice da CGRAM, 0-31) dos tiles da
   camada 3, o alvo marca os pontos onde a camada 3 com a cor k é o ponto de cima (os tiles
   PPU_GS_PALETA_NORMAL de 2 bpp, só os pontos daquela cor, teste de Z "maior ou igual",
   sem gravar o Z), pinta neles paleta[k][0] (a cor k com a cor fixa) e desenha por cima,
   só neles, os tiles PPU_GS_PALETA_FUNDO (a tela secundária) do menor Z para o maior, com
   a paleta paleta[k] (a cor k com cada cor da secundária). Sem classes nesses tiles. */
typedef struct PpuGsCamada3 {
  unsigned n;
  uint8_t indice[24];
  const uint32_t *paleta[24];
} PpuGsCamada3;

/* Planos (modo 7 e mosaico): linhas[k][y][x + PPU_GS_X0] = o ponto x da linha y no plano k
   (0 = nada). Cada passada desenha as linhas da faixa de um plano nas colunas x0..x1-1, com
   a paleta do tipo e o teste de Z "maior": modo 7, o índice inteiro com o Z z_lo; mosaico, o
   índice & 0x7f com z_hi se o bit 7 estiver ligado e z_lo se não. */
enum { PPU_GS_PLANOS = 2, PPU_GS_PASSADAS = 8 };
typedef uint8_t PpuGsPlanoLinha[PPU_GS_COLUNAS];
typedef struct PpuGsPlano {
  uint8_t plano, modo7, tipo, z_lo, z_hi, classe;
  int16_t x0, x1;
} PpuGsPlano;
typedef struct PpuGsPlanos {
  unsigned n;
  PpuGsPlano p[PPU_GS_PASSADAS];
  const PpuGsPlanoLinha *linhas[PPU_GS_PLANOS];
} PpuGsPlanos;

typedef struct PpuGsAlvo {
  void *ctx;
  /* uma faixa de linhas da tela (0-223): as cores (256, PpuPackRgb, com o brilho), a
     do fundo e os tiles; Z = 0x05 no fundo. apagada: preto (sem tiles). Os tiles saem
     da ppu->vram (ou da g_smw_extra_font), que não muda durante o quadro. janelas: NULL
     ou as máscaras (o fundo usa fundo_sem_mistura nas colunas sem mistura). As colunas
     da cena: -ppu->extraLeftCur a 255 + ppu->extraRightCur (o resto do quadro de
     256 + 2 * ppu->extraLeftRight colunas é preto). */
  /* fixa_paleta (NULL se nenhuma camada usa): as 256 cores da CGRAM já misturadas com a
     cor fixa, para os tiles PPU_GS_PALETA_FIXA (camadas BG da principal com mistura sem a
     tela secundária; estudo do SNESticle, 12/2026) */
  void (*faixa)(void *ctx, const Ppu *ppu, unsigned y0, unsigned y1, uint32_t fundo, bool apagada,
                const uint32_t *normal, const uint32_t *fundo_paleta, const uint32_t *fixa_paleta,
                const PpuGsTile *tiles, unsigned n, const PpuGsJanelas *janelas,
                const PpuGsCamada3 *camada3, const PpuGsPlanos *planos);
  /* OBJ de uma linha (0-223): os pontos x0..x1-1 (colunas da tela, dentro das da cena) de
     o (o objBuffer do desenhador, o[x] = coluna x: byte baixo = índice da CGRAM, 0 = sem
     OBJ; byte alto = Z), com as cores da faixa (cores[índice]) ou, se cor_x não for NULL,
     a cor de cada coluna (cor_x[x], já com a mistura de cor). Fora de x0..x1 não há OBJ
     na linha. */
  void (*obj)(void *ctx, unsigned y, const PpuZbufType *o, int x0, int x1,
              const uint32_t *cores, const uint32_t *cor_x);
  /* a linha (0-223) foi desenhada pelo software no renderBuffer da PPU */
  void (*soft)(void *ctx, unsigned y);
  /* fim do quadro */
  void (*fim)(void *ctx);
} PpuGsAlvo;

/* por que uma linha fica com o software (o primeiro que pega) */
enum {
  PPU_GS_MOTIVO_NENHUM, PPU_GS_MOTIVO_LARGO, PPU_GS_MOTIVO_MODO, PPU_GS_MOTIVO_16X16, PPU_GS_MOTIVO_HIRES,
  PPU_GS_MOTIVO_RECORTE, PPU_GS_MOTIVO_MISTURA, PPU_GS_MOTIVO_OBJ_SECUNDARIA, PPU_GS_MOTIVO_MOSAICO,
  PPU_GS_MOTIVOS
};

typedef struct PpuGsInfo {
  unsigned long quadros, linhas_gs, linhas_soft, faixas, tiles, linhas_obj;
  unsigned long linhas_janela;            /* linhas pelo GS com máscara de janela (camadas ou OBJ) */
  unsigned long cores_camada3;            /* passadas da camada 3 com a secundária (PpuGsCamada3) */
  unsigned long linhas_plano;             /* linhas pelo GS com plano (modo 7 ou mosaico) */
  unsigned long motivos[PPU_GS_MOTIVOS];  /* linhas no software por motivo */
  /* registros da última linha no software (diagnóstico do medidor): $2105, $212C/D,
     $212E/F, $2130, $2131, $2106 e as janelas ($2123-$2125) */
  uint8_t ult_modo, ult_tm, ult_ts, ult_tmw, ult_tsw, ult_cgwsel, ult_cgadsub, ult_mosaico;
  uint32_t ult_janelas;
  /* com PpuGsRelogio: tempo (no relógio dele) do gancho de cada linha (tudo), das faixas
     (tiles e o alvo; t_tiles: só a lista de tiles), dos OBJ da linha e do fim do quadro
     (o alvo) */
  uint32_t t_linhas, t_faixas, t_tiles, t_obj, t_fim;
  uint32_t t_planos;                      /* as linhas dos planos (modo 7 e mosaico) */
  uint32_t t_m7copia;                     /* a cópia da VRAM do modo 7 (dentro de t_planos) */
  unsigned long m7_rapido, m7_lento;      /* pontos do modo 7 de 4 em 4 e um a um */
} PpuGsInfo;

/* Teste no PC: a camada 3 com a secundária sempre com as paletas da cópia do estado de quando a
   faixa abriu (PpuGsPaletaCamada3De), para conferir que dão o mesmo que as do desenhador. */
extern bool PpuGsCamada3SempreCopia;
/* O alvo desenha planos (modo 7 e mosaico)? false: essas linhas ficam com o software. */
extern bool PpuGsPlanosLigados;
/* Relógio para medir (no PS2, o Count do EE); NULL = sem medida. */
extern uint32_t (*PpuGsRelogio)(void);
/* Teste no PC: chamado em cada linha que fica com o software (NULL = nada). */
extern void (*PpuGsAoSoft)(const Ppu *ppu, unsigned y);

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
