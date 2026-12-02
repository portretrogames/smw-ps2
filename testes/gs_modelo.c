/* Modelo no PC do desenho pelo GS (Fonte/engine/src/snes/ppu_gs.c): um "alvo" que
   desenha as faixas, os tiles e os OBJ com as regras do GS (sprite 8x8, textura com
   CLUT, teste de alfa tirando o índice 0, teste de Z "maior"), e compara cada linha que
   foi pelo GS com a que o desenhador de software desenhou (ponto a ponto, mesma cor).
   O desenhador de software continua desenhando tudo (PpuGsLiga com tambem_soft).

   Uso: gs_modelo <pasta com o jogo> <quadros por sala> <sala> [<sala>...]
   Roteiro igual ao do salas.c (título, arquivo 1 e a primeira fase, depois cada sala).
   Saída: "INICIO ..." e "SALA <hex> ..." com as linhas pelo GS, as linhas diferentes e,
   na primeira diferença, onde foi. Termina com 1 se alguma linha pelo GS saiu diferente. */
#include "files.h"
#include "src/common_rtl.h"
#include "src/variables.h"
#include "src/snes/snes.h"
#include "src/snes/ppu.h"
#include "src/snes/ppu_gs.h"
#include "src/snes/dma.h"
#include "src/ptbr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;
static uint32_t pixels[SMW_MAX_PITCH * SMW_HEIGHT] __attribute__((aligned(64)));
static int16_t amostras[SMW_MAX_SAMPLES * 2];
static uint8_t ram_base[sizeof(g_ram)];
static Snes snes_base;
static Ppu ppu_base;
static Dma dma_base;

void Die(const char *msg) {
  fprintf(stderr, "Falha no motor: %s\n", msg);
  exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------ alvo do PC --- */
static struct {
  uint32_t fb[PPU_GS_LINHAS][256];
  uint8_t zb[PPU_GS_LINHAS][256];
  uint8_t gs[PPU_GS_LINHAS];          /* linha desenhada pelo modelo neste quadro */
  uint8_t tem_obj[PPU_GS_LINHAS];
  uint32_t obj_cor[PPU_GS_LINHAS][256];
  uint8_t obj_z[PPU_GS_LINHAS][256];
  /* contas da sala */
  unsigned long linhas_gs, linhas_dif, pontos_dif, tiles, faixas, quadros;
  bool mostrou;
  unsigned sala;
} M;

/* índice (0-15) do ponto (px, py) de um tile 8x8, com os espelhos */
static unsigned texel(const Ppu *p, const PpuGsTile *t, unsigned px, unsigned py) {
  if (t->espelho & 1u) px = 7u - px;
  if (t->espelho & 2u) py = 7u - py;
  const uint16_t *w = t->extra ? &g_smw_extra_font[t->fonte * 8u] : &p->vram[t->fonte];
  unsigned b = 7u - px, c = ((w[py] >> b) & 1u) | (((w[py] >> (b + 8u)) & 1u) << 1);
  if (t->bpp == 4)
    c |= (((w[py + 8u] >> b) & 1u) << 2) | (((w[py + 8u] >> (b + 8u)) & 1u) << 3);
  return c;
}

static void m_faixa(void *ctx, const Ppu *p, unsigned y0, unsigned y1, uint32_t fundo, bool apagada,
                    const uint32_t *normal, const uint32_t *fundo_paleta,
                    const PpuGsTile *tiles, unsigned n) {
  (void)ctx;
  for (unsigned y = y0; y <= y1; ++y) {
    for (unsigned x = 0; x < 256; ++x) M.fb[y][x] = apagada ? 0 : fundo, M.zb[y][x] = 0x05;
    M.gs[y] = 1;
  }
  M.faixas++;
  M.tiles += n;
  for (unsigned i = 0; i < n; ++i) {
    const PpuGsTile *t = &tiles[i];
    const uint32_t *pal = t->tipo == PPU_GS_PALETA_FUNDO ? fundo_paleta : normal;
    for (unsigned py = 0; py < 8; ++py) {
      int y = t->y + (int)py;
      if (y < (int)y0 || y > (int)y1) continue;  /* recorte da faixa (SCISSOR) */
      for (unsigned px = 0; px < 8; ++px) {
        int x = t->x + (int)px;
        if (x < 0 || x > 255) continue;
        unsigned c = texel(p, t, px, py);
        if (!c) continue;                          /* teste de alfa: índice 0 transparente */
        if (t->z <= M.zb[y][x]) continue;          /* teste de Z "maior" */
        M.fb[y][x] = pal[(t->paleta + c) & 0xffu];
        M.zb[y][x] = t->z;
      }
    }
  }
}

/* Só as colunas x0..x1-1 (as outras ficam sem OBJ): se a faixa do motor deixasse um
   ponto de fora, a comparação com o software acusa. */
static void m_obj(void *ctx, unsigned y, const PpuZbufType *o, unsigned x0, unsigned x1,
                  const uint32_t *cores) {
  (void)ctx;
  if (y >= PPU_GS_LINHAS || x0 >= x1 || x1 > 256) {
    fprintf(stderr, "m_obj: linha %u colunas %u..%u fora do quadro\n", y, x0, x1);
    exit(EXIT_FAILURE);
  }
  memset(M.obj_z[y], 0, sizeof(M.obj_z[y]));
  for (unsigned x = x0; x < x1; ++x) {
    const unsigned v = o[x];
    if (!(v & 0xffu)) continue;
    M.obj_cor[y][x] = cores[v & 0xffu];
    M.obj_z[y][x] = (uint8_t)(v >> 8);
  }
  M.tem_obj[y] = 1;
}

static void m_soft(void *ctx, unsigned y) {
  (void)ctx;
  M.gs[y] = 0;
}

static void m_fim(void *ctx) {
  const Ppu *p = ctx;
  /* OBJ por cima, com o teste de Z (como a passada de OBJ no fim do quadro) */
  for (unsigned y = 0; y < PPU_GS_LINHAS; ++y) {
    if (!M.tem_obj[y]) continue;
    M.tem_obj[y] = 0;
    if (!M.gs[y]) continue;
    for (unsigned x = 0; x < 256; ++x)
      if (M.obj_z[y][x] && M.obj_z[y][x] > M.zb[y][x]) M.fb[y][x] = M.obj_cor[y][x], M.zb[y][x] = M.obj_z[y][x];
  }
  /* compara com o desenhador de software */
  for (unsigned y = 0; y < PPU_GS_LINHAS; ++y) {
    if (!M.gs[y]) continue;
    M.gs[y] = 0;
    M.linhas_gs++;
    const uint32_t *soft = (const uint32_t *)(p->renderBuffer + y * p->renderPitch);
    unsigned dif = 0, primeiro = 0;
    for (unsigned x = 0; x < 256; ++x)
      if ((M.fb[y][x] & 0xffffffu) != (soft[x] & 0xffffffu)) { if (!dif) primeiro = x; dif++; }
    if (dif) {
      M.linhas_dif++;
      M.pontos_dif += dif;
      if (!M.mostrou) {
        M.mostrou = true;
        fprintf(stderr, "DIF sala %03X quadro %lu linha %u x %u: modelo %06x z %02x, software %06x (%u pontos)\n",
                M.sala, M.quadros, y, primeiro, M.fb[y][primeiro] & 0xffffffu, M.zb[y][primeiro],
                soft[primeiro] & 0xffffffu, dif);
        fprintf(stderr, "     modo %02x TM %02x TS %02x cgwsel %02x cgadsub %02x fixa %04x mosaico %02x inidisp %02x\n",
                p->bgmode, p->screenEnabled[0], p->screenEnabled[1], p->cgwsel, p->cgadsub,
                p->fixedColor, p->mosaic, p->inidisp);
      }
    }
  }
  M.quadros++;
}

static PpuGsAlvo alvo = {NULL, m_faixa, m_obj, m_soft, m_fim};

static void imprime(const char *rotulo) {
  printf("%s quadros=%lu linhas_gs=%lu linhas_dif=%lu pontos_dif=%lu faixas=%lu tiles=%lu\n", rotulo,
         M.quadros, M.linhas_gs, M.linhas_dif, M.pontos_dif, M.faixas, M.tiles);
  M.quadros = M.linhas_gs = M.linhas_dif = M.pontos_dif = M.faixas = M.tiles = 0;
  M.mostrou = false;
}

/* ------------------------------------------------------------ roteiro --- */
static const struct { unsigned inicio, fim; uint16_t botoes; } roteiro[] = {
  {200, 204, 0x008}, {245, 249, 0x008}, {365, 369, 0x008},
  {700, 705, 0x001}, {760, 765, 0x001}, {975, 1000, 0x040},
  {1030, 1038, 0x001}, {1300, 1302, 0x002}, {1450, 1485, 0x040},
  {1580, 1588, 0x001}
};

static uint16_t entrada_no_passo(unsigned passo) {
  uint16_t botoes = 0;
  for (size_t i = 0; i < sizeof(roteiro) / sizeof(roteiro[0]); ++i)
    if (passo >= roteiro[i].inicio && passo <= roteiro[i].fim) botoes |= roteiro[i].botoes;
  return botoes;
}

static void quadro(uint16_t botoes) {
  smw_frame(botoes, 0, 1, amostras, SMW_SAMPLES, true);  /* o smw_frame chama o PpuGsFimQuadro */
}

int main(int argc, char **argv) {
  if (argc < 4) {
    fprintf(stderr, "uso: %s <pasta com o jogo> <quadros por sala> <sala> [<sala>...]\n", argv[0]);
    return EXIT_FAILURE;
  }
  setbuf(stdout, NULL);
  uint8_t *rom;
  uint32_t crc;
  char arquivo[SMW_PATH];
  if (smw_find_rom(argv[1], &rom, arquivo, &crc) != ROM_GOOD) {
    fprintf(stderr, "O carregador rejeitou a cópia do jogo.\n");
    return EXIT_FAILURE;
  }
  unsigned quadros = strtoul(argv[2], NULL, 0);
  g_ptbr = getenv("SMW_INGLES") == NULL;
  smw_start(rom, pixels);
  free(rom);
  alvo.ctx = g_snes->ppu;
  PpuGsLiga(g_snes->ppu, &alvo, true);
  M.sala = 0xFFF;
  for (unsigned passo = 0; passo < 1800; ++passo) quadro(entrada_no_passo(passo));
  if (misc_game_mode != 0x14) {
    fprintf(stderr, "O roteiro inicial não chegou numa fase (modo %02x).\n", misc_game_mode);
    return EXIT_FAILURE;
  }
  unsigned long total_dif = M.linhas_dif;
  imprime("INICIO");
  memcpy(ram_base, g_ram, sizeof(g_ram));
  snes_base = *g_snes;
  ppu_base = *g_snes->ppu;
  dma_base = *g_snes->dma;

  for (int a = 3; a < argc; ++a) {
    unsigned sala = strtoul(argv[a], NULL, 0);
    M.sala = sala;
    memcpy(g_ram, ram_base, sizeof(g_ram));
    *g_snes = snes_base;
    *g_snes->ppu = ppu_base;
    *g_snes->dma = dma_base;
    player_xpos = player_ypos = 0;
    player_current_state = 0;
    misc_intro_level_flag = 0;
    flag_use_secondary_entrance = 0;
    counter_sublevels_entered = 1;
    ow_players_map[0] = sala >> 8;
    misc_subscreen_exit_entrance_number_lo[0] = sala & 0xff;
    misc_game_mode = 0x11;
    mirror_mosaic_size_and_bgenable = 0xF0;  /* como no jogo (catálogo A12) */
    unsigned chegou = 0, f;
    uint32_t aleatorio = 0x19b35a2du ^ (sala * 1013u);
    for (f = 0; f < quadros; ++f) {
      aleatorio ^= aleatorio << 13;
      aleatorio ^= aleatorio >> 17;
      aleatorio ^= aleatorio << 5;
      uint16_t botoes = ((f / (quadros / 4 + 1)) & 1 ? 0x040 : 0x080) | 0x002 |
                        ((f % 90) < 24 ? 0x001 : 0);
      if ((aleatorio & 255) == 0) botoes |= 0x100;
      if ((aleatorio & 511) == 1) botoes |= 0x200;
      quadro(botoes);
      if (misc_game_mode == 0x14) chegou = 1;
      else if (chegou) break;
    }
    total_dif += M.linhas_dif;
    char rotulo[32];
    snprintf(rotulo, sizeof(rotulo), "SALA %03X chegou=%u", sala, chegou);
    imprime(rotulo);
  }
  const PpuGsInfo *i = PpuGsInfoLe();
  printf("TOTAL linhas_gs=%lu linhas_soft=%lu faixas=%lu tiles=%lu linhas_obj=%lu linhas_dif=%lu\n",
         i->linhas_gs, i->linhas_soft, i->faixas, i->tiles, i->linhas_obj, total_dif);
  /* 3 = rodou tudo e achou diferença; EXIT_FAILURE (1) = não rodou (revisão 1) */
  return total_dif ? 3 : 0;
}
