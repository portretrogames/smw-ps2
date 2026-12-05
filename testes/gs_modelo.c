/* Modelo no PC do desenho pelo GS (Fonte/engine/src/snes/ppu_gs.c): um "alvo" que
   desenha as faixas, os tiles e os OBJ com as regras do GS (sprite 8x8, textura com
   CLUT, teste de alfa tirando o índice 0, teste de Z "maior"), e compara cada linha que
   foi pelo GS com a que o desenhador de software desenhou (ponto a ponto, mesma cor).
   O desenhador de software continua desenhando tudo (PpuGsLiga com tambem_soft).

   16:9 (12/2026, segunda leva): com SMW_GS_LARGO=1 o jogo roda na tela larga (342 colunas, as
   pontas pretas onde a cena não tem colunas) e a linha inteira é comparada.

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
/* o quadro do alvo: a coluna x da tela na coluna x + dx (dx = ppu->extraLeftRight) */
enum { M_LARG = PPU_GS_COLUNAS };
static struct {
  uint32_t fb[PPU_GS_LINHAS][M_LARG];
  uint8_t zb[PPU_GS_LINHAS][M_LARG];
  uint8_t gs[PPU_GS_LINHAS];          /* linha desenhada pelo modelo neste quadro */
  uint8_t tem_obj[PPU_GS_LINHAS];
  uint32_t obj_cor[PPU_GS_LINHAS][M_LARG];
  uint8_t obj_z[PPU_GS_LINHAS][M_LARG];
  unsigned long linhas_plano;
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

/* coluna x da tela */
static inline bool m_bit(const PpuGsMascara m, int x) {
  const unsigned c = (unsigned)(x + PPU_GS_X0);
  return (m[c >> 5] >> (c & 31u)) & 1u;
}

static void m_faixa(void *ctx, const Ppu *p, unsigned y0, unsigned y1, uint32_t fundo, bool apagada,
                    const uint32_t *normal, const uint32_t *fundo_paleta, const uint32_t *fixa_paleta,
                    const PpuGsTile *tiles, unsigned n, const PpuGsJanelas *jan, const PpuGsCamada3 *c3,
                    const PpuGsPlanos *pl) {
  (void)ctx;
  /* o quadro: dx colunas extras de cada lado; a cena: xa..xb-1 (o resto preto) */
  const int dx = p->extraLeftRight, xa = -(int)p->extraLeftCur, xb = 256 + (int)p->extraRightCur;
  if (dx > PPU_GS_X0 || p->extraLeftCur > dx || p->extraRightCur > dx) {
    fprintf(stderr, "m_faixa: colunas extras %d/%u/%u fora do quadro\n", dx, p->extraLeftCur, p->extraRightCur);
    exit(EXIT_FAILURE);
  }
  for (unsigned y = y0; y <= y1; ++y) {
    for (int x = -dx; x < 256 + dx; ++x) {
      /* o fundo: a cor da faixa, ou a sem mistura nas colunas da janela de cor */
      const bool cena = x >= xa && x < xb;
      const bool sem = !apagada && cena && jan && jan->sem_mistura && m_bit(jan->sem_mistura[y], x);
      M.fb[y][x + dx] = apagada || !cena ? 0 : sem ? jan->fundo_sem_mistura : fundo;
      M.zb[y][x + dx] = 0x05;
    }
    M.gs[y] = 1;
  }
  M.faixas++;
  M.tiles += n;
  for (unsigned i = 0; i < n; ++i) {
    const PpuGsTile *t = &tiles[i];
    const uint32_t *pal = t->tipo == PPU_GS_PALETA_FUNDO ? fundo_paleta
                        : t->tipo == PPU_GS_PALETA_FIXA  ? fixa_paleta : normal;
    if (!pal) {
      fprintf(stderr, "m_faixa: tile do tipo %u sem a paleta\n", t->tipo);
      exit(EXIT_FAILURE);
    }
    if (t->classe && (!jan || t->classe > jan->n || t->classe > 6)) {
      fprintf(stderr, "m_faixa: tile da classe %u sem a máscara\n", t->classe);
      exit(EXIT_FAILURE);
    }
    for (unsigned py = 0; py < 8; ++py) {
      int y = t->y + (int)py;
      if (y < (int)y0 || y > (int)y1) continue;  /* recorte da faixa (SCISSOR) */
      for (unsigned px = 0; px < 8; ++px) {
        int x = t->x + (int)px;
        if (x < xa || x >= xb) continue;           /* recorte da cena */
        if (t->bpp == 2 && (x < 0 || x > 255)) continue;  /* a camada 3 só na tela nativa */
        /* janela: a coluna escondida para a classe do tile (no GS, o teste do alfa do
           destino) */
        if (t->classe && m_bit(jan->classe[t->classe - 1u][y], x)) continue;
        unsigned c = texel(p, t, px, py);
        if (!c) continue;                          /* teste de alfa: índice 0 transparente */
        if (t->z <= M.zb[y][x + dx]) continue;     /* teste de Z "maior" */
        M.fb[y][x + dx] = pal[(t->paleta + c) & 0xffu];
        M.zb[y][x + dx] = t->z;
      }
    }
  }
  /* planos (modo 7 e mosaico): um ponto por coluna, na linha do plano */
  for (unsigned i = 0; pl && i < pl->n; ++i) {
    const PpuGsPlano *q = &pl->p[i];
    const uint32_t *pal = q->tipo == PPU_GS_PALETA_FUNDO ? fundo_paleta
                        : q->tipo == PPU_GS_PALETA_FIXA  ? fixa_paleta : normal;
    if (!pal || q->plano >= PPU_GS_PLANOS || !pl->linhas[q->plano]) {
      fprintf(stderr, "m_faixa: plano %u do tipo %u sem a paleta ou as linhas\n", q->plano, q->tipo);
      exit(EXIT_FAILURE);
    }
    if (q->classe && (!jan || q->classe > jan->n || q->classe > 6)) {
      fprintf(stderr, "m_faixa: plano da classe %u sem a máscara\n", q->classe);
      exit(EXIT_FAILURE);
    }
    if (q->x0 < -PPU_GS_X0 || q->x1 > PPU_GS_COLUNAS - PPU_GS_X0) {
      fprintf(stderr, "m_faixa: plano nas colunas %d..%d\n", q->x0, q->x1);
      exit(EXIT_FAILURE);
    }
    for (unsigned y = y0; y <= y1; ++y) {
      M.linhas_plano++;
      for (int x = q->x0; x < q->x1; ++x) {
        if (x < xa || x >= xb) continue;
        if (q->classe && m_bit(jan->classe[q->classe - 1u][y], x)) continue;
        const unsigned v = pl->linhas[q->plano][y][x + PPU_GS_X0];
        const unsigned c = q->modo7 ? v : (v & 0x7fu);
        if (!c) continue;                           /* CLUT: 0 transparente */
        const unsigned z = q->modo7 ? q->z_lo : (v & 0x80u) ? q->z_hi : q->z_lo;
        if (z <= M.zb[y][x + dx]) continue;
        M.fb[y][x + dx] = pal[c];
        M.zb[y][x + dx] = (uint8_t)z;
      }
    }
  }
  if (!c3) return;
  /* camada 3 com a secundária (PpuGsCamada3), como o alvo do PS2 faz: os tiles da
     secundária pela ordem do Z (os de Z maior por último) */
  static uint16_t ordem[8192];
  unsigned ns = 0;
  for (unsigned z = 0; z < 256u; ++z)
    for (unsigned i = 0; i < n && ns < 8192u; ++i)
      if (tiles[i].tipo == PPU_GS_PALETA_FUNDO && tiles[i].z == z) ordem[ns++] = (uint16_t)i;
  static uint8_t marca[PPU_GS_LINHAS][256];  /* tela nativa (a camada 3 só existe nela) */
  for (unsigned k = 0; k < c3->n; ++k) {
    const unsigned idx = c3->indice[k];
    const uint32_t *pk = c3->paleta[k];
    for (unsigned y = y0; y <= y1; ++y) memset(marca[y], 0, sizeof(marca[y]));
    for (unsigned i = 0; i < n; ++i) {
      const PpuGsTile *t = &tiles[i];
      const bool l3 = t->tipo == PPU_GS_PALETA_NORMAL && t->bpp == 2;
      if ((l3 || t->tipo == PPU_GS_PALETA_FUNDO) && t->classe) {
        fprintf(stderr, "m_faixa: camada 3 com a secundária e tile com classe %u\n", t->classe);
        exit(EXIT_FAILURE);
      }
      /* o gs_ps2.c só desenha da secundária tiles de 4 bpp, Z 0x06-0x0C e paletas 0-7 (revisão de
         05/12/2026, Gemini): o modelo acusa o que o PS2 deixaria de fora */
      if (t->tipo == PPU_GS_PALETA_FUNDO && (t->bpp != 4 || t->z < 6 || t->z > 12 || t->paleta >= 128)) {
        fprintf(stderr, "m_faixa: tile da secundária que o GS não desenha (bpp %u z %02x paleta %u)\n",
                t->bpp, t->z, t->paleta);
        exit(EXIT_FAILURE);
      }
      if (!l3 || (t->paleta & 28u) != (idx & 28u)) continue;
      for (unsigned py = 0; py < 8; ++py) {
        int y = t->y + (int)py;
        if (y < (int)y0 || y > (int)y1) continue;
        for (unsigned px = 0; px < 8; ++px) {
          int x = t->x + (int)px;
          if (x < 0 || x > 255) continue;
          if (texel(p, t, px, py) != (idx & 3u)) continue;  /* CLUT da marca: só a cor k */
          if (t->z >= M.zb[y][x + dx]) marca[y][x] = 1;     /* Z "maior ou igual", sem gravar */
        }
      }
    }
    for (unsigned y = y0; y <= y1; ++y)
      for (unsigned x = 0; x < 256; ++x)
        if (marca[y][x]) M.fb[y][x + dx] = pk[0];
    for (unsigned s = 0; s < ns; ++s) {
      const PpuGsTile *t = &tiles[ordem[s]];
      for (unsigned py = 0; py < 8; ++py) {
        int y = t->y + (int)py;
        if (y < (int)y0 || y > (int)y1) continue;
        for (unsigned px = 0; px < 8; ++px) {
          int x = t->x + (int)px;
          if (x < 0 || x > 255 || !marca[y][x]) continue;
          unsigned c = texel(p, t, px, py);
          if (c) M.fb[y][x + dx] = pk[(t->paleta + c) & 0xffu];
        }
      }
    }
  }
}

/* Só as colunas x0..x1-1 (as outras ficam sem OBJ): se a faixa do motor deixasse um
   ponto de fora, a comparação com o software acusa. */
static void m_obj(void *ctx, unsigned y, const PpuZbufType *o, int x0, int x1,
                  const uint32_t *cores, const uint32_t *cor_x) {
  const Ppu *p = ctx;
  const int dx = p->extraLeftRight;
  if (dx > PPU_GS_X0 || p->extraLeftCur > dx || p->extraRightCur > dx) {  /* revisão 2, Gemini */
    fprintf(stderr, "m_obj: colunas extras %d/%u/%u fora do quadro\n", dx, p->extraLeftCur, p->extraRightCur);
    exit(EXIT_FAILURE);
  }
  if (y >= PPU_GS_LINHAS || x0 >= x1 || x0 < -(int)p->extraLeftCur || x1 > 256 + (int)p->extraRightCur) {
    fprintf(stderr, "m_obj: linha %u colunas %d..%d fora da cena\n", y, x0, x1);
    exit(EXIT_FAILURE);
  }
  memset(M.obj_z[y], 0, sizeof(M.obj_z[y]));
  for (int x = x0; x < x1; ++x) {
    const unsigned v = o[x];
    if (!(v & 0xffu)) continue;
    M.obj_cor[y][x + dx] = cor_x ? cor_x[x] : cores[v & 0xffu];
    M.obj_z[y][x + dx] = (uint8_t)(v >> 8);
  }
  M.tem_obj[y] = 1;
}

static void m_soft(void *ctx, unsigned y) {
  (void)ctx;
  M.gs[y] = 0;
}

static void m_fim(void *ctx) {
  const Ppu *p = ctx;
  const unsigned larg = 256u + 2u * p->extraLeftRight;
  /* OBJ por cima, com o teste de Z (como a passada de OBJ no fim do quadro) */
  for (unsigned y = 0; y < PPU_GS_LINHAS; ++y) {
    if (!M.tem_obj[y]) continue;
    M.tem_obj[y] = 0;
    if (!M.gs[y]) continue;
    for (unsigned x = 0; x < larg; ++x)
      if (M.obj_z[y][x] && M.obj_z[y][x] > M.zb[y][x]) M.fb[y][x] = M.obj_cor[y][x], M.zb[y][x] = M.obj_z[y][x];
  }
  /* compara com o desenhador de software */
  for (unsigned y = 0; y < PPU_GS_LINHAS; ++y) {
    if (!M.gs[y]) continue;
    M.gs[y] = 0;
    M.linhas_gs++;
    const uint32_t *soft = (const uint32_t *)(p->renderBuffer + y * p->renderPitch);
    unsigned dif = 0, primeiro = 0;
    for (unsigned x = 0; x < larg; ++x)
      if ((M.fb[y][x] & 0xffffffu) != (soft[x] & 0xffffffu)) { if (!dif) primeiro = x; dif++; }
    if (dif) {
      M.linhas_dif++;
      M.pontos_dif += dif;
      if (!M.mostrou) {
        M.mostrou = true;
        fprintf(stderr, "DIF sala %03X quadro %lu linha %u x %d: modelo %06x z %02x, software %06x (%u pontos)\n",
                M.sala, M.quadros, y, (int)primeiro - (int)p->extraLeftRight, M.fb[y][primeiro] & 0xffffffu,
                M.zb[y][primeiro], soft[primeiro] & 0xffffffu, dif);
        fprintf(stderr, "     modo %02x TM %02x TS %02x cgwsel %02x cgadsub %02x fixa %04x mosaico %02x inidisp %02x\n",
                p->bgmode, p->screenEnabled[0], p->screenEnabled[1], p->cgwsel, p->cgadsub,
                p->fixedColor, p->mosaic, p->inidisp);
        fprintf(stderr, "     colunas extras %u/%u de %u, setini %02x m7sel %02x\n", p->extraLeftCur, p->extraRightCur,
                p->extraLeftRight, p->setini, p->m7sel);
      }
    }
  }
  M.quadros++;
}

static PpuGsAlvo alvo = {NULL, m_faixa, m_obj, m_soft, m_fim};

/* ---------------------------------------------- SMW_GS_MOTIVOS: o que fica no software --- */
/* Com SMW_GS_MOTIVOS=1, cada linha que não vai pelo GS (PpuGsAoSoft) conta numa tabela
   pelo estado da PPU (o que decide); no fim, "MOTIVO <n> <parte> <estado>" no stderr (o
   gs_modelo.py soma). A comparação continua igual. */
typedef struct Assinatura {
  uint8_t bgmode, tm, ts, tmw, tsw, cgwsel, cgadsub, mosaico, setini, j1, j2, obj;
  uint32_t janelas;
} Assinatura;
enum { MAX_ASS = 4096 };
static struct { Assinatura a; unsigned long n; } g_ass[MAX_ASS];
static unsigned g_nass;
static const char *g_parte = "INICIO";

static uint8_t estado_janela(unsigned l, unsigned r) {
  return l > r ? 0 : (l == 0 && r == 255) ? 1 : 2;  /* vazia, cheia, parte */
}

static void ao_soft(const Ppu *p, unsigned y) {
  (void)y;
  {
    Assinatura a;
    memset(&a, 0, sizeof(a));
    a.bgmode = p->bgmode;
    a.tm = p->screenEnabled[0];
    a.ts = p->screenEnabled[1];
    a.tmw = p->screenWindowed[0];
    a.tsw = p->screenWindowed[1];
    a.cgwsel = p->cgwsel;
    a.cgadsub = p->cgadsub;
    a.mosaico = (p->mosaic & 0xf0u) ? p->mosaic : 0;
    a.setini = p->setini;
    a.j1 = estado_janela(p->window1left, p->window1right);
    a.j2 = estado_janela(p->window2left, p->window2right);
    a.obj = p->lineHasSprites;
    a.janelas = (uint32_t)p->windowsel & 0xffffffu;
    unsigned i;
    for (i = 0; i < g_nass; ++i)
      if (memcmp(&g_ass[i].a, &a, sizeof(a)) == 0) break;
    if (i == g_nass && g_nass < MAX_ASS) {
      g_ass[g_nass].a = a;
      g_ass[g_nass++].n = 0;  /* a entrada pode ter sido usada no INICIO (revisão 1) */
    }
    if (i < MAX_ASS) g_ass[i].n++;
  }
}

static void imprime_motivos(void) {
  for (unsigned i = 0; i < g_nass; ++i) {
    const Assinatura *a = &g_ass[i].a;
    fprintf(stderr, "MOTIVO %lu %s modo %02x TM %02x TS %02x TMW %02x TSW %02x janelas %06x j1 %u j2 %u "
            "cgwsel %02x cgadsub %02x mosaico %02x setini %02x obj %u\n",
            g_ass[i].n, g_parte, a->bgmode, a->tm, a->ts, a->tmw, a->tsw, (unsigned)a->janelas, a->j1,
            a->j2, a->cgwsel, a->cgadsub, a->mosaico, a->setini, a->obj);
  }
  g_nass = 0;
}

static void imprime(const char *rotulo) {
  printf("%s quadros=%lu linhas_gs=%lu linhas_dif=%lu pontos_dif=%lu faixas=%lu tiles=%lu linhas_plano=%lu\n", rotulo,
         M.quadros, M.linhas_gs, M.linhas_dif, M.pontos_dif, M.faixas, M.tiles, M.linhas_plano);
  M.quadros = M.linhas_gs = M.linhas_dif = M.pontos_dif = M.faixas = M.tiles = M.linhas_plano = 0;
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
  if (getenv("SMW_GS_LARGO")) smw_set_widescreen(true, pixels, SMW_MAX_PITCH);
  alvo.ctx = g_snes->ppu;
  PpuGsLiga(g_snes->ppu, &alvo, true);
  const bool motivos = getenv("SMW_GS_MOTIVOS") != NULL;
  PpuGsCamada3SempreCopia = getenv("SMW_GS_C3_COPIA") != NULL;
  if (motivos) PpuGsAoSoft = ao_soft;
  M.sala = 0xFFF;
  for (unsigned passo = 0; passo < 1800; ++passo) quadro(entrada_no_passo(passo));
  if (misc_game_mode != 0x14) {
    fprintf(stderr, "O roteiro inicial não chegou numa fase (modo %02x).\n", misc_game_mode);
    return EXIT_FAILURE;
  }
  unsigned long total_dif = M.linhas_dif;
  imprime("INICIO");
  if (motivos) {
    imprime_motivos();
    g_parte = "SALAS";
  }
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
  if (motivos) imprime_motivos();
  const PpuGsInfo *i = PpuGsInfoLe();
  printf("TOTAL linhas_gs=%lu linhas_soft=%lu faixas=%lu tiles=%lu linhas_obj=%lu linhas_plano=%lu linhas_dif=%lu\n",
         i->linhas_gs, i->linhas_soft, i->faixas, i->tiles, i->linhas_obj, i->linhas_plano, total_dif);
  /* 3 = rodou tudo e achou diferença; EXIT_FAILURE (1) = não rodou (revisão 1) */
  return total_dif ? 3 : 0;
}
