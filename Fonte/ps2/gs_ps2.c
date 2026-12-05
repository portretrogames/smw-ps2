/* Alvo do desenho pelo GS no PS2 (veja gs_ps2.h e engine/src/snes/ppu_gs.h).
   Adaptado do ps2/gs_ps2.c do port do Rock n' Roll Racing (v4l): o pacote do GIF em dois
   buffers, o contexto 2 devolvido ao gsKit, os caches de tiles em PSMT4 com a CLUT da
   CGRAM e os OBJ por linha numa camada CT32 com o Z no alfa. Diferenças no Mario: sem
   tiles de 8 bpp; peças da fonte extra (ptbr.h) num cache próprio; as cores já vêm
   prontas do motor (com o brilho), então não há passada de brilho; CLUTs da mistura do
   fundo (as camadas da tela secundária); a VRAM do SNES é comparada com uma cópia a
   cada quadro (o motor escreve nela direto, sem gancho).

   VRAM do GS (cada área numa página de 8 KB):
     Z 32 bits 384x224; 2 bpp PSMT4 512x512 (64 tiles por linha); 4 bpp PSMT4 256x512 (32
     por linha); fonte extra PSMT4 128x32 (16 por linha); CLUTs CT32 64x64 (um bloco 8x8
     por paleta de 16: 0-7 4 bpp, 8-15 2 bpp, 16-23 4 bpp da mistura, 24-31 2 bpp da
     mistura, 32-39 4 bpp e 40-47 2 bpp da mistura com a cor fixa, 48-51 a CLUT de 256 de uma
     cor da camada 3 com a secundária, 52-55 e 59-62 as CLUTs "índice" e 56-58 as marcas das
     cores 1-3 da camada 3); OBJ CT32 384x224 (também rascunho dos índices da secundária).
     Na área emprestada (a textura das telas, só usada fora do jogo): os planos 0 e 1 PSMT8
     384x224 e as CLUTs de 256 dos planos (CT32 64x32, seis de 16x16: modo 7 e mosaico, nas
     paletas normal, do fundo e da cor fixa).
   O quadro do alvo tem 256 colunas no 4:3 e 342 no 16:9 (a coluna 0 da tela nativa na
   coluna S.dx): o XYOFFSET leva a coluna x da tela para x + S.dx, e as texturas do OBJ e
   dos planos são lidas na coluna do quadro (OBJ) ou em x + PPU_GS_X0 (planos).
   Teste de Z "maior" com o Z da ppu_gs.h; teste de alfa tira o índice 0 (alfa 0). */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <kernel.h>
#include <timer.h>
#include "gs_ps2.h"
#include "src/ptbr.h"
/* As duas funções da libdma do ps2sdk (dma.h). O dma.h não entra aqui: o dma_reset dele
   tem o mesmo nome do dma_reset do motor (snes/dma.h, que vem com a ppu.h). O canal do
   GIF é o 2 nos dois (DMA_CHANNEL_GIF do dmaKit do gsKit). */
extern int dma_channel_wait(int channel, int timeout);
extern int dma_channel_send_normal(int channel, void *data, int qwc, int flags, int spr);

typedef unsigned long long u64x;

/* registradores do GS (contexto 2 onde há dois) */
enum {
  R_PRIM = 0x00, R_RGBAQ = 0x01, R_UV = 0x03, R_XYZ2 = 0x05, R_TEX0_2 = 0x07, R_CLAMP_2 = 0x09,
  R_TEX1_2 = 0x15, R_XYOFFSET_2 = 0x19, R_TEXFLUSH = 0x3f, R_SCISSOR_2 = 0x41, R_ALPHA_2 = 0x43,
  R_TEST_2 = 0x48, R_FRAME_2 = 0x4d, R_ZBUF_2 = 0x4f, R_BITBLTBUF = 0x50, R_TRXPOS = 0x51,
  R_TRXREG = 0x52, R_TRXDIR = 0x53
};
enum { PSM_CT32 = 0x00, PSM_T8 = 0x13, PSM_T4 = 0x14, PSM_T8H = 0x1b, PSMZ_32 = 0x00 };
/* blocos das CLUTs "índice" da camada 3 com a secundária (paletas 0-7) */
static const uint8_t g_bloco_indice[8] = {52, 53, 54, 55, 59, 60, 61, 62};
enum { ATST_EQUAL = 4, ATST_GREATER = 6, ZTST_ALWAYS = 1, ZTST_GEQUAL = 2, ZTST_GREATER = 3 };
enum { LINHAS = PPU_GS_LINHAS, Z_FUNDO = 0x05 };
/* largura máxima do quadro do alvo (16:9: 256 + 2 * 43 = 342) e das áreas de Z e de OBJ */
enum { LARGURA_MAX = 384, BYTES_384 = 42 * 8192 };
/* planos: PSMT8 384x224 (3 x 4 páginas de 128x64); CLUTs de 256 dos planos: 2 páginas */
enum { BYTES_PLANO = 12 * 8192, BYTES_CLUT2 = 2 * 8192, BYTES_EMPRESTADA = 224 * 1024 };
_Static_assert((int)PPU_GS_COLUNAS == (int)LARGURA_MAX, "a largura do plano é a do quadro");

#define TAG(nloop, eop, flg, nreg) ((u64x)(nloop) | ((u64x)(eop) << 15) | ((u64x)(flg) << 58) | ((u64x)(nreg) << 60))
#define TEX0(tbp, tbw, psm, tw, th, cbp, cld) \
  ((u64x)(tbp) | ((u64x)(tbw) << 14) | ((u64x)(psm) << 20) | ((u64x)(tw) << 26) | ((u64x)(th) << 30) | \
   (1ull << 34) /* TCC */ | (1ull << 35) /* DECAL */ | ((u64x)(cbp) << 37) | ((u64x)(cld) << 61))
#define TEST(ate, atst, aref, zte, ztst) \
  ((u64x)(ate) | ((u64x)(atst) << 1) | ((u64x)(aref) << 4) | ((u64x)(zte) << 16) | ((u64x)(ztst) << 17))
/* o teste do alfa do destino (DATE, DATM): o bit 31 do quadro CT32 */
#define TEST_D(ate, atst, aref, datm, zte, ztst) (TEST(ate, atst, aref, zte, ztst) | (1ull << 14) | ((u64x)(datm) << 15))
#define PRIM_SPRITE(tme, abe) (6ull | ((u64x)(tme) << 4) | ((u64x)(abe) << 6) | (1ull << 8) | (1ull << 9))
#define XYZ(x, y, z) ((u64x)(((2048 + (x)) << 4) & 0xffff) | ((u64x)(((2048 + (y)) << 4) & 0xffff) << 16) | ((u64x)(z) << 32))
#define UV(u, v) ((u64x)((u) & 0x3fff) | ((u64x)((v) & 0x3fff) << 16))
#define SCISSOR(x0, x1, y0, y1) ((u64x)(x0) | ((u64x)(x1) << 16) | ((u64x)(y0) << 32) | ((u64x)(y1) << 48))

/* pacote do GIF: dois alternados, um vai ao GIF pela DMA enquanto o EE monta o outro */
enum { PAC_QW = 32768 };
static u64x g_pacs[2][PAC_QW * 2] __attribute__((aligned(64)));
static u64x *g_pac = g_pacs[0];
static unsigned g_pac_i;
static bool g_em_voo, g_devolver, g_falhou;
static unsigned g_n;   /* em u64 */
static unsigned g_ad;  /* início do bloco A+D aberto (+1), 0 = nenhum */

static struct {
  bool pronto, quadro;  /* quadro: o começo do quadro (caches) já foi */
  uint32_t alvo, z, c2, c4, cx, clut, obj;  /* endereços em bytes */
  uint32_t plano[PPU_GS_PLANOS], clut2;     /* na área emprestada (0 = sem planos) */
  const uint32_t *linhas;                   /* o renderBuffer */
  /* o quadro: S.dx colunas extras de cada lado (0 no 4:3), S.larg colunas, FBW S.fbw (em 64),
     linhas do software com S.pitch pontos; a cena do quadro atual: S.esq e S.dir colunas
     extras (o resto é preto) */
  unsigned dx, larg, fbw, pitch, esq, dir;
  uint8_t m2[512][256] __attribute__((aligned(16)));
  uint8_t m4[512][128] __attribute__((aligned(16)));
  uint8_t mx[32][64] __attribute__((aligned(16)));
  uint16_t sombra[0x8000] __attribute__((aligned(16)));
  uint16_t sombra_extra[64 * 8];
  uint8_t sujo2[4096 / 8], lsujo2[64], sujo4[2048 / 8], lsujo4[64];
  bool sujo_extra, tudo_sujo;
  uint32_t normal[256], fundo[256], fixa[256];
  bool clut_ok, clut2_ok;
  uint32_t clutimg[64 * 64] __attribute__((aligned(16)));
  uint32_t clut2img[64 * 32] __attribute__((aligned(16)));
  /* tiles da faixa, por grupo: 0-7 2 bpp, 8-15 4 bpp, 16-23 fonte extra (+24: mistura do
     fundo; +48: mistura com a cor fixa) */
  uint16_t ordem[8192];
  uint16_t l3[8192], ls[8192];  /* camada 3 com a secundária: tiles da camada 3 e da secundária */
  /* OBJ da linha y: pontos CT32 (Z no alfa) nas colunas do quadro ox0..ox1-1 (múltiplos de 4) */
  uint8_t tem_obj[LINHAS];
  uint16_t ox0[LINHAS], ox1[LINHAS];
  uint32_t objpix[LINHAS][LARGURA_MAX] __attribute__((aligned(16)));
  uint32_t z_obj[8];   /* Z usados pelos OBJ (um bit por valor) */
  uint8_t soft[LINHAS];
} S __attribute__((aligned(64)));

/* tempos para o medidor (Count do EE), zerados por smw_gs_tempos */
static SmwGsTempos g_t;

static GSGLOBAL *g_gs;
static uint32_t g_esp4[256];   /* bit (7-k) do byte no bit 0 do nibble k */
static uint8_t g_bloco_x[32], g_bloco_y[32];

/* ---------------------------------------------------------------- pacote --- */
static void envia(void) {
  if (g_falhou) { g_n = 0; g_ad = 0; return; }
  if (g_ad) { g_pac[g_ad - 1u] |= (u64x)((g_n - g_ad - 1u) / 2u); g_ad = 0; }
  if (!g_n) return;
  g_pac[g_n++] = TAG(0, 1, 0, 0); g_pac[g_n++] = 0;  /* fim do pacote (EOP) */
  FlushCache(0);
  /* espera limitada (~1 s) pelo envio anterior: se o GIF não andar, o desenho volta ao
     software (main.c); sem esperar este terminar (o próximo pacote é o outro buffer) */
  const uint32_t t0 = cpu_ticks();
  const bool esperou = dma_channel_wait(DMA_CHANNEL_GIF, 100000000) >= 0;
  g_t.espera += cpu_ticks() - t0;
  if (!esperou || dma_channel_send_normal(DMA_CHANNEL_GIF, g_pac, (int)(g_n / 2u), 0, 0) < 0) {
    if (!g_falhou) printf("SMW GS: o canal do GIF nao respondeu; desenho volta ao EE\n");
    g_falhou = true;
    g_n = 0;
    return;
  }
  g_em_voo = true;
  g_pac_i ^= 1u;
  g_pac = g_pacs[g_pac_i];
  g_n = 0;
}
static void ad(unsigned reg, u64x v);
static void fecha_ad(void);
/* O gsKit alterna os contextos a cada troca de tela: depois do nosso desenho, o contexto
   2 volta ao que o gsKit deixou (FRAME e SCISSOR dos dois o gsKit_setactive refaz). */
static void restaura_gskit(void) {
  GSGLOBAL *g = g_gs;
  ad(R_TEST_2, GS_SETREG_TEST(g->Test->ATE, g->Test->ATST, g->Test->AREF, g->Test->AFAIL,
                              g->Test->DATE, g->Test->DATM, g->Test->ZTE, g->Test->ZTST));
  ad(R_ZBUF_2, GS_SETREG_ZBUF(g->ZBuffer / 8192u, g->PSMZ, g->ZBuffering == GS_SETTING_ON ? 0 : 1));
  ad(R_XYOFFSET_2, GS_SETREG_XYOFFSET(g->OffsetX, g->OffsetY));
  ad(R_ALPHA_2, g->PrimAlpha);
  ad(R_CLAMP_2, GS_SETREG_CLAMP(g->Clamp->WMS, g->Clamp->WMT, g->Clamp->MINU, g->Clamp->MAXU,
                                g->Clamp->MINV, g->Clamp->MAXV));
  ad(R_TEX1_2, 0);
  fecha_ad();
}
static void envia_e_devolve(void) {
  restaura_gskit();
  envia();
  g_devolver = true;
}
void smw_gs_devolve(void) {
  if (g_em_voo) {
    const uint32_t t0 = cpu_ticks();
    if (!g_falhou && dma_channel_wait(DMA_CHANNEL_GIF, 100000000) < 0) {
      printf("SMW GS: o canal do GIF nao respondeu; desenho volta ao EE\n");
      g_falhou = true;
    }
    g_t.espera += cpu_ticks() - t0;
    g_em_voo = false;
  }
  if (g_devolver) {
    g_devolver = false;
    if (!g_falhou) gsKit_setactive(g_gs);
  }
}
static void cabe(unsigned qw) { if (g_n / 2u + qw + 16u > PAC_QW) envia(); }
static void ad(unsigned reg, u64x v) {
  if (g_n / 2u + 20u > PAC_QW) envia();
  if (!g_ad) { g_pac[g_n++] = TAG(0, 0, 0, 1); g_pac[g_n++] = 0xe; g_ad = g_n - 1u; }
  g_pac[g_n++] = v; g_pac[g_n++] = reg;
}
static void fecha_ad(void) {
  if (g_ad) { g_pac[g_ad - 1u] |= (u64x)((g_n - g_ad - 1u) / 2u); g_ad = 0; }
}
/* Transferência da memória do EE para a do GS; devolve onde escrever os dados (qw). */
static u64x *imagem(uint32_t dbp, unsigned dbw, unsigned psm, unsigned x, unsigned y, unsigned w, unsigned h, unsigned qw) {
  fecha_ad();
  cabe(qw + 24u);  /* TRXDIR e os dados no mesmo pacote */
  ad(R_BITBLTBUF, ((u64x)dbp << 32) | ((u64x)dbw << 48) | ((u64x)psm << 56));
  ad(R_TRXPOS, ((u64x)x << 32) | ((u64x)y << 48));
  ad(R_TRXREG, (u64x)w | ((u64x)h << 32));
  ad(R_TRXDIR, 0);
  fecha_ad();
  g_pac[g_n++] = TAG(qw, 0, 2, 0); g_pac[g_n++] = 0;
  u64x *d = &g_pac[g_n];
  g_n += qw * 2u;
  return d;
}

/* ------------------------------------------------------------ preparo --- */
void smw_gs_largura(unsigned extra, unsigned pitch) {
  if (extra > (unsigned)PPU_GS_X0) extra = PPU_GS_X0;
  S.dx = extra;
  S.larg = 256u + 2u * extra;
  S.fbw = (S.larg + 63u) / 64u;
  S.pitch = pitch < S.larg ? S.larg : pitch;
  S.esq = S.dir = extra;
}

bool smw_gs_prepara(GSGLOBAL *gs, uint32_t alvo, const uint32_t *linhas, uint32_t emprestada) {
  /* número de cada bloco 8x8 numa página PSMCT32 (8 x 4 blocos), como o GS guarda */
  static const uint8_t bl[4][8] = {{0,1,4,5,16,17,20,21},{2,3,6,7,18,19,22,23},{8,9,12,13,24,25,28,29},{10,11,14,15,26,27,30,31}};
  S.pronto = false;
  g_gs = gs;
  S.linhas = linhas;
  if (!S.larg) smw_gs_largura(0, 256);
  if (alvo & 8191u) {
    printf("SMW GS: textura do quadro fora de uma pagina (%lx)\n", (unsigned long)alvo);
    return false;
  }
  /* Z 336 KB, 2 bpp 128 KB, 4 bpp 64 KB, fonte extra 8 KB, CLUT 16 KB, OBJ 336 KB */
  const uint32_t tam = BYTES_384 + 131072u + 65536u + 8192u + 16384u + BYTES_384;
  uint32_t base = gsKit_vram_alloc(gs, tam + 8192u, GSKIT_ALLOC_USERBUFFER);
  if (base == GSKIT_ALLOC_ERROR) {
    printf("SMW GS: sem VRAM para o desenho pelo GS (%lu bytes)\n", (unsigned long)tam);
    return false;
  }
  uint32_t a = (base + 8191u) & ~8191u;
  S.alvo = alvo; S.z = a; a += BYTES_384; S.c2 = a; a += 131072u; S.c4 = a; a += 65536u;
  S.cx = a; a += 8192u; S.clut = a; a += 16384u; S.obj = a;
  /* planos na área emprestada (alinhada à página; sem lugar, modo 7 e mosaico ficam no EE) */
  const uint32_t e = (emprestada + 8191u) & ~8191u;
  if (emprestada && emprestada != (uint32_t)GSKIT_ALLOC_ERROR &&
      e + 2u * BYTES_PLANO + BYTES_CLUT2 <= emprestada + BYTES_EMPRESTADA) {
    S.plano[0] = e; S.plano[1] = e + BYTES_PLANO; S.clut2 = e + 2u * BYTES_PLANO;
  } else {
    S.plano[0] = S.plano[1] = S.clut2 = 0;
  }
  PpuGsPlanosLigados = S.clut2 != 0;  /* sem a área: modo 7 e mosaico ficam no software */
  for (unsigned b = 0; b < 256u; b++) {
    uint32_t v = 0;
    for (unsigned k = 0; k < 8u; k++) v |= (uint32_t)((b >> (7u - k)) & 1u) << (4u * k);
    g_esp4[b] = v;
  }
  for (unsigned y = 0; y < 4u; y++)
    for (unsigned x = 0; x < 8u; x++) g_bloco_x[bl[y][x]] = (uint8_t)x, g_bloco_y[bl[y][x]] = (uint8_t)y;
  smw_gs_tudo_sujo();
  S.quadro = false;
  memset(S.tem_obj, 0, sizeof(S.tem_obj));
  memset(S.soft, 0, sizeof(S.soft));
  memset(S.z_obj, 0, sizeof(S.z_obj));
  /* um envio ainda na DMA termina antes de o estado recomeçar */
  if (g_em_voo) {
    if (dma_channel_wait(DMA_CHANNEL_GIF, 100000000) < 0) { g_falhou = true; return false; }
    g_em_voo = false;
  }
  g_n = 0; g_ad = 0;
  g_devolver = false;
  g_pac_i = 0; g_pac = g_pacs[0];
  S.pronto = true;
  printf("SMW GS: alvo %lx z %lx c2 %lx c4 %lx cx %lx clut %lx obj %lx fim %lx planos %lx %lx clut2 %lx\n",
         (unsigned long)S.alvo, (unsigned long)S.z, (unsigned long)S.c2, (unsigned long)S.c4,
         (unsigned long)S.cx, (unsigned long)S.clut, (unsigned long)S.obj, (unsigned long)(S.obj + BYTES_384),
         (unsigned long)S.plano[0], (unsigned long)S.plano[1], (unsigned long)S.clut2);
  return true;
}

bool smw_gs_pronto(void) { return S.pronto && !g_falhou; }

void smw_gs_tempos(SmwGsTempos *t) {
  *t = g_t;
  memset(&g_t, 0, sizeof(g_t));
}

void smw_gs_tudo_sujo(void) {
  S.tudo_sujo = true;
  S.clut_ok = false;
  S.clut2_ok = false;
}

/* ------------------------------------------------------- caches de tiles --- */
/* Compara a VRAM do SNES com a cópia e marca os tiles que mudaram (16 bytes = um tile de
   2 bpp; um de 4 bpp são dois seguidos). Lê a VRAM de 64 em 64 bits (ld do R5900 pede
   endereço múltiplo de 8): o ppu_init reserva a Ppu com memalign(64) e a vram fica num
   múltiplo de 16 dentro dela (conferido aqui; revisão 1). */
_Static_assert(offsetof(Ppu, vram) % 16 == 0, "Ppu.vram fora de um múltiplo de 16");
static void marca_sujos(const Ppu *p) {
  if (S.tudo_sujo) {
    memset(S.sujo2, 0xff, sizeof(S.sujo2)); memset(S.lsujo2, 1, sizeof(S.lsujo2));
    memset(S.sujo4, 0xff, sizeof(S.sujo4)); memset(S.lsujo4, 1, sizeof(S.lsujo4));
    memcpy(S.sombra, p->vram, sizeof(S.sombra));
    S.sujo_extra = true;
    S.tudo_sujo = false;
  } else {
    const u64x *v = (const u64x *)p->vram;
    u64x *s = (u64x *)S.sombra;
    for (unsigned u = 0; u < 4096u; u++, v += 2, s += 2) {
      if (v[0] == s[0] && v[1] == s[1]) continue;
      s[0] = v[0]; s[1] = v[1];
      S.sujo2[u >> 3] |= (uint8_t)(1u << (u & 7u)); S.lsujo2[u >> 6] = 1;
      S.sujo4[(u >> 1) >> 3] |= (uint8_t)(1u << ((u >> 1) & 7u)); S.lsujo4[u >> 6] = 1;
    }
  }
  if (memcmp(S.sombra_extra, g_smw_extra_font, sizeof(S.sombra_extra)) != 0) {
    memcpy(S.sombra_extra, g_smw_extra_font, sizeof(S.sombra_extra));
    S.sujo_extra = true;
  }
}

static void converte(void) {
  const uint8_t *vram = (const uint8_t *)S.sombra;
  for (unsigned row = 0; row < 64u; row++) {
    if (!S.lsujo2[row]) continue;
    for (unsigned t = row * 64u; t < row * 64u + 64u; t++) {
      if (!(S.sujo2[t >> 3] & (1u << (t & 7u)))) continue;
      const uint8_t *v = vram + t * 16u;
      for (unsigned r = 0; r < 8u; r++)
        *(uint32_t *)&S.m2[row * 8u + r][(t & 63u) * 4u] = g_esp4[v[r * 2u]] | (g_esp4[v[r * 2u + 1u]] << 1);
    }
    memset(&S.sujo2[row * 8u], 0, 8);
    memcpy(imagem(S.c2 / 256u, 8, PSM_T4, 0, row * 8u, 512, 8, 128), S.m2[row * 8u], 2048);
    S.lsujo2[row] = 0;
  }
  for (unsigned row = 0; row < 64u; row++) {
    if (!S.lsujo4[row]) continue;
    for (unsigned t = row * 32u; t < row * 32u + 32u; t++) {
      if (!(S.sujo4[t >> 3] & (1u << (t & 7u)))) continue;
      const uint8_t *v = vram + t * 32u;
      for (unsigned r = 0; r < 8u; r++)
        *(uint32_t *)&S.m4[row * 8u + r][(t & 31u) * 4u] = g_esp4[v[r * 2u]] | (g_esp4[v[r * 2u + 1u]] << 1) |
            (g_esp4[v[16u + r * 2u]] << 2) | (g_esp4[v[16u + r * 2u + 1u]] << 3);
    }
    memset(&S.sujo4[row * 4u], 0, 4);
    memcpy(imagem(S.c4 / 256u, 4, PSM_T4, 0, row * 8u, 256, 8, 64), S.m4[row * 8u], 1024);
    S.lsujo4[row] = 0;
  }
  if (S.sujo_extra) {  /* fonte extra: 64 peças de 2 bpp, 16 por linha */
    const uint8_t *v0 = (const uint8_t *)S.sombra_extra;
    for (unsigned t = 0; t < 64u; t++) {
      const uint8_t *v = v0 + t * 16u;
      for (unsigned r = 0; r < 8u; r++)
        *(uint32_t *)&S.mx[(t >> 4) * 8u + r][(t & 15u) * 4u] = g_esp4[v[r * 2u]] | (g_esp4[v[r * 2u + 1u]] << 1);
    }
    memcpy(imagem(S.cx / 256u, 2, PSM_T4, 0, 0, 128, 32, 128), S.mx, sizeof(S.mx));
    S.sujo_extra = false;
  }
}

/* bloco b (0-63) da imagem de CLUTs (64 pontos de largura = 2 páginas de 64x32) */
static uint32_t *clut_bloco(unsigned b) {
  unsigned x = g_bloco_x[b & 31u] * 8u, y = (b >> 5) * 32u + g_bloco_y[b & 31u] * 8u;
  return &S.clutimg[y * 64u + x];
}
static void paleta_em(unsigned bloco, const uint32_t *cores, unsigned primeiro, unsigned n) {
  uint32_t *c = clut_bloco(bloco);
  for (unsigned e = 0; e < 16u; e++)
    c[(e >> 3) * 64u + (e & 7u)] = (e && e < n) ? ((cores[primeiro + e] & 0xffffffu) | 0x80000000u) : 0;
}
/* As CLUTs das cores da faixa (sobem só quando mudam). */
static void cluts(const uint32_t *normal, const uint32_t *fundo, const uint32_t *fixa) {
  bool muda = !S.clut_ok || memcmp(S.normal, normal, sizeof(S.normal)) != 0 ||
              (fundo && memcmp(S.fundo, fundo, sizeof(S.fundo)) != 0) ||
              (fixa && memcmp(S.fixa, fixa, sizeof(S.fixa)) != 0);
  if (!muda) return;
  g_t.cluts++;
  memcpy(S.normal, normal, sizeof(S.normal));
  if (fundo) memcpy(S.fundo, fundo, sizeof(S.fundo));
  if (fixa) memcpy(S.fixa, fixa, sizeof(S.fixa));
  S.clut_ok = true;
  S.clut2_ok = false;  /* as dos planos sobem quando uma faixa com plano pedir */
  for (unsigned k = 0; k < 8u; k++) {
    paleta_em(k, S.normal, k * 16u, 16);       /* 4 bpp */
    paleta_em(8u + k, S.normal, k * 4u, 4);    /* 2 bpp (BG3) */
    paleta_em(16u + k, S.fundo, k * 16u, 16);  /* mistura do fundo */
    paleta_em(24u + k, S.fundo, k * 4u, 4);
    paleta_em(32u + k, S.fixa, k * 16u, 16);   /* mistura com a cor fixa */
    paleta_em(40u + k, S.fixa, k * 4u, 4);
  }
  /* marcas da camada 3 com a secundária: só a cor c (1-3) com alfa (1: bit 7 em 0) */
  for (unsigned c = 1; c <= 3u; c++) {
    uint32_t *m = clut_bloco(55u + c);
    for (unsigned e = 0; e < 16u; e++) m[(e >> 3) * 64u + (e & 7u)] = e == c ? 0x01000000u : 0;
  }
  /* CLUTs "índice" (camada 3 com a secundária): alfa = paleta*16 + cor, 0 transparente */
  for (unsigned q = 0; q < 8u; q++) {
    uint32_t *m = clut_bloco(g_bloco_indice[q]);
    for (unsigned e = 0; e < 16u; e++) m[(e >> 3) * 64u + (e & 7u)] = e ? (q * 16u + e) << 24 : 0;
  }
  memcpy(imagem(S.clut / 256u, 1, PSM_CT32, 0, 0, 64, 64, 1024), S.clutimg, sizeof(S.clutimg));
  ad(R_TEXFLUSH, 0);
}

/* CLUTs de 256 dos planos (CSM1: os bits 3 e 4 do índice trocados), seis quadrados de
   16x16 na imagem 64x32: (tipo, mosaico) em x = (2 * tipo + mosaico) % 4 * 16,
   y = (2 * tipo + mosaico) / 4 * 16. Modo 7: o índice inteiro (0 transparente, alfa 0x80);
   mosaico: o índice & 0x7f com alfa 0x40 (prioridade 0) ou 0x80 (bit 7 ligado). */
static unsigned clut2_bloco(unsigned tipo, bool mosaico) {
  static const uint8_t bloco[8] = {0, 4, 16, 20, 8, 12, 24, 28};  /* (x, y) de 16 em 16 -> bloco da página */
  return bloco[(2u * tipo + (mosaico ? 1u : 0u)) & 7u];
}
static void cluts_planos(void) {
  if (S.clut2_ok) return;
  S.clut2_ok = true;
  const uint32_t *pal[3] = {S.normal, S.fundo, S.fixa};
  for (unsigned q = 0; q < 6u; q++) {
    const unsigned tipo = q / 2u;
    const bool mos = (q & 1u) != 0;
    uint32_t *d = &S.clut2img[(q / 4u) * 16u * 64u + (q % 4u) * 16u];
    for (unsigned i = 0; i < 256u; i++) {
      const unsigned pos = (i & ~0x18u) | ((i & 0x10u) >> 1) | ((i & 0x08u) << 1);
      const unsigned c = mos ? (i & 0x7fu) : i;
      const uint32_t alfa = mos ? ((i & 0x80u) ? 0x80000000u : 0x40000000u) : 0x80000000u;
      d[(pos >> 4) * 64u + (pos & 15u)] = c ? ((pal[tipo][c] & 0xffffffu) | alfa) : 0;
    }
  }
  memcpy(imagem(S.clut2 / 256u, 1, PSM_CT32, 0, 0, 64, 32, 512), S.clut2img, sizeof(S.clut2img));
  ad(R_TEXFLUSH, 0);
}

/* -------------------------------------------------------------- desenho --- */
/* FRAME e ZBUF do contexto 2 no nosso quadro: fbmsk = bits que o desenho não muda;
   zmsk = 1, não grava o Z */
static u64x frame2_em(uint32_t base, uint32_t fbmsk) {
  return (u64x)(base / 8192u) | ((u64x)S.fbw << 16) | ((u64x)PSM_CT32 << 24) | ((u64x)fbmsk << 32);
}
static u64x frame2(uint32_t fbmsk) { return frame2_em(S.alvo, fbmsk); }
static u64x zbuf2(unsigned zmsk) { return (u64x)(S.z / 8192u) | ((u64x)PSMZ_32 << 24) | ((u64x)zmsk << 32); }

/* recortes: o quadro todo, a cena e a tela nativa (as linhas y0..y1) */
static void recorte(int x0, int x1, unsigned y0, unsigned y1) {
  ad(R_SCISSOR_2, SCISSOR((unsigned)(x0 + (int)S.dx), (unsigned)(x1 - 1 + (int)S.dx), y0, y1));
}
static void recorte_cena(unsigned y0, unsigned y1) { recorte(-(int)S.esq, 256 + (int)S.dir, y0, y1); }

static void estado(void) {
  ad(R_FRAME_2, frame2(0));
  ad(R_ZBUF_2, zbuf2(0));
  ad(R_XYOFFSET_2, (u64x)((2048 - S.dx) << 4) | ((u64x)(2048 << 4) << 32));
  ad(R_TEX1_2, 0);
  ad(R_CLAMP_2, 0);
}

static void comeca_quadro(const Ppu *p) {
  if (S.quadro) return;
  S.quadro = true;
  if (p->extraLeftRight != S.dx) smw_gs_largura(p->extraLeftRight, S.pitch);
  S.esq = p->extraLeftCur < S.dx ? p->extraLeftCur : S.dx;
  S.dir = p->extraRightCur < S.dx ? p->extraRightCur : S.dx;
  estado();
  const uint32_t t0 = cpu_ticks();
  marca_sujos(p);
  converte();
  g_t.sujos += cpu_ticks() - t0;
  ad(R_TEXFLUSH, 0);
}

/* grupo do tile: a classe da janela (0-6), depois o tipo de paleta (0-2), o cache e a
   paleta */
enum { GRUPOS = 7u * 72u };
static unsigned grupo(const PpuGsTile *t) {
  unsigned pal = t->bpp == 4 ? (unsigned)t->paleta >> 4 : (unsigned)t->paleta >> 2;
  unsigned g = (t->extra ? 16u : t->bpp == 4 ? 8u : 0u) + (pal & 7u);
  return (t->classe < 7u ? t->classe : 6u) * 72u + g + (t->tipo <= PPU_GS_PALETA_FIXA ? t->tipo : 0u) * 24u;
}

/* Sprites 8x8 dos tiles da lista, com a TEX0 já posta (cache de tw x th, sh = log2 dos tiles
   por linha do cache): UV e XYZ2 aos pares (REGLIST). */
static void emite_tiles(const PpuGsTile *tiles, const uint16_t *lista, unsigned c, unsigned tw, unsigned th,
                        unsigned sh) {
  fecha_ad();
  cabe(c * 2u + 1u);
  g_pac[g_n++] = TAG(c, 0, 1, 4);
  g_pac[g_n++] = (u64x)R_UV | ((u64x)R_XYZ2 << 4) | ((u64x)R_UV << 8) | ((u64x)R_XYZ2 << 12);
  for (unsigned k = 0; k < c; k++) {
    const PpuGsTile *t = &tiles[lista[k]];
    const unsigned idx = t->extra ? t->fonte : t->bpp == 4 ? (unsigned)t->fonte >> 4 : (unsigned)t->fonte >> 3;
    /* o ponto k do sprite pega o texel u0 + k*(u1-u0)/8: começa meio texel para dentro e
       anda 8 texels. Espelhado anda para trás; o fim ficaria negativo no tile da borda:
       soma a largura (altura) da textura, que repete. */
    int u0 = (int)((idx & ((1u << sh) - 1u)) * 8u) << 4, v0 = (int)((idx >> sh) * 8u) << 4, u1, v1;
    if (t->espelho & 1u) { u0 += (16 << tw) + 120; u1 = u0 - 128; } else { u0 += 8; u1 = u0 + 128; }
    if (t->espelho & 2u) { v0 += (16 << th) + 120; v1 = v0 - 128; } else { v0 += 8; v1 = v0 + 128; }
    g_pac[g_n++] = UV(u0, v0); g_pac[g_n++] = XYZ(t->x, t->y, t->z);
    g_pac[g_n++] = UV(u1, v1); g_pac[g_n++] = XYZ(t->x + 8, t->y + 8, t->z);
  }
}

/* Sprites de uma linha (y) nas colunas ligadas de m: XYZ2 aos pares (REGLIST), com o
   PRIM e o RGBAQ que estiverem valendo. A maior parte das palavras é toda 0 ou toda 1. */
static void trechos(const PpuGsMascara m, unsigned y) {
  int16_t ini[PPU_GS_COLUNAS / 2 + 1], fim[PPU_GS_COLUNAS / 2 + 1];
  unsigned n = 0, x0 = 0;
  bool dentro = false;
  for (unsigned w = 0; w < PPU_GS_PALAVRAS; w++) {
    const uint32_t v = m[w];
    if (v == 0) {
      if (dentro) { ini[n] = (int16_t)x0; fim[n++] = (int16_t)(w * 32u); dentro = false; }
      continue;
    }
    if (v == 0xffffffffu) {
      if (!dentro) { x0 = w * 32u; dentro = true; }
      continue;
    }
    for (unsigned b = 0; b < 32u; b++) {
      const bool liga = (v >> b) & 1u;
      if (liga && !dentro) { x0 = w * 32u + b; dentro = true; }
      else if (!liga && dentro) { ini[n] = (int16_t)x0; fim[n++] = (int16_t)(w * 32u + b); dentro = false; }
    }
  }
  if (dentro) { ini[n] = (int16_t)x0; fim[n++] = PPU_GS_COLUNAS; }
  if (!n) return;
  fecha_ad();
  cabe(n + 2u);
  g_pac[g_n++] = TAG(n, 0, 1, 2);
  g_pac[g_n++] = (u64x)R_XYZ2 | ((u64x)R_XYZ2 << 4);
  for (unsigned k = 0; k < n; k++) {  /* bit -> coluna da tela */
    g_pac[g_n++] = XYZ(ini[k] - PPU_GS_X0, (int)y, Z_FUNDO);
    g_pac[g_n++] = XYZ(fim[k] - PPU_GS_X0, (int)y + 1, Z_FUNDO);
  }
}

/* Janela de uma classe: o bit 31 (alfa) do quadro vira 1 nas colunas escondidas das
   linhas y0..y1 e 0 no resto (só o bit 31 é gravado; sem Z); depois os tiles da classe
   passam só onde ele é 0 (DATE) e não o mudam. */
static void marca_classe(const PpuGsMascara *m, unsigned y0, unsigned y1) {
  ad(R_FRAME_2, frame2(0x7fffffffu));
  ad(R_ZBUF_2, zbuf2(1));
  ad(R_TEST_2, TEST(0, 0, 0, 1, ZTST_ALWAYS));
  ad(R_PRIM, PRIM_SPRITE(0, 0));
  ad(R_RGBAQ, 0);
  ad(R_XYZ2, XYZ(-(int)S.dx, (int)y0, Z_FUNDO));
  ad(R_XYZ2, XYZ(256 + (int)S.dx, (int)y1 + 1, Z_FUNDO));
  ad(R_RGBAQ, 0x80000000ull);
  for (unsigned y = y0; y <= y1; y++) trechos(m[y], y);
  ad(R_FRAME_2, frame2(0x80000000u));
  ad(R_ZBUF_2, zbuf2(0));
  ad(R_TEST_2, TEST_D(1, ATST_GREATER, 0, 0, 1, ZTST_GREATER));
  ad(R_PRIM, PRIM_SPRITE(1, 0));
}

/* Camada 3 com a tela secundária (PpuGsCamada3, estudo do SNESticle, 12/2026), depois dos
   tiles da faixa. Como o SNESticle (o índice da CGRAM de cada ponto vira cor por uma CLUT de
   256 no GS): (1) a secundária é desenhada uma vez como índices, no alfa da área dos OBJ
   (livre até o fim do quadro), do menor Z para o maior (CLUTs "índice": alfa = paleta*16 +
   cor); (2) para cada cor k da camada 3: o bit 31 do quadro vira 0 onde a camada 3 com a
   cor k é o ponto de cima (CLUT da marca, teste de Z "maior ou igual", só o bit 31
   gravado), um sprite da faixa lê os índices da secundária como PSMT8H com a CLUT de 256 da
   cor k (paleta[k]: o índice 0 é a cor k com a cor fixa) só nesses pontos (DATE) e o bit 31
   volta a 1. A camada 3 só existe na tela nativa (colunas 0-255). */
static void camada3(const PpuGsCamada3 *c3, const PpuGsTile *tiles, unsigned n, unsigned y0, unsigned y1) {
  unsigned c3cont[16], c3ini[16], scont[56], sini[56];  /* camada 3: paleta*2 + extra; secundária: (z-6)*8 + paleta */
  memset(c3cont, 0, sizeof(c3cont));
  memset(scont, 0, sizeof(scont));
  for (unsigned i = 0; i < n; i++) {
    const PpuGsTile *t = &tiles[i];
    if (t->tipo == PPU_GS_PALETA_NORMAL && t->bpp == 2) c3cont[((t->paleta >> 2) & 7u) * 2u + (t->extra ? 1u : 0u)]++;
    else if (t->tipo == PPU_GS_PALETA_FUNDO && t->bpp == 4 && t->z >= 6u && t->z <= 12u)
      scont[(t->z - 6u) * 8u + ((t->paleta >> 4) & 7u)]++;
  }
  for (unsigned g = 0, i = 0; g < 16u; g++) { c3ini[g] = i; i += c3cont[g]; }
  for (unsigned g = 0, i = 0; g < 56u; g++) { sini[g] = i; i += scont[g]; }
  {
    unsigned a[16], b[56];
    memcpy(a, c3ini, sizeof(a));
    memcpy(b, sini, sizeof(b));
    for (unsigned i = 0; i < n; i++) {
      const PpuGsTile *t = &tiles[i];
      if (t->tipo == PPU_GS_PALETA_NORMAL && t->bpp == 2) S.l3[a[((t->paleta >> 2) & 7u) * 2u + (t->extra ? 1u : 0u)]++] = (uint16_t)i;
      else if (t->tipo == PPU_GS_PALETA_FUNDO && t->bpp == 4 && t->z >= 6u && t->z <= 12u)
        S.ls[b[(t->z - 6u) * 8u + ((t->paleta >> 4) & 7u)]++] = (uint16_t)i;
    }
  }
  /* só a tela nativa (a camada 3 não tem colunas extras; revisão 2 de 05/12/2026, Gemini) */
  if (S.esq | S.dir) recorte(0, 256, y0, y1);
  /* a textura dos índices: a área dos OBJ, na coluna do quadro (x + S.dx) */
  const unsigned tw = S.larg > 256u ? 9u : 8u;
  const int u0 = ((int)S.dx << 4) + 8;
  /* 1. a secundária em índices, no alfa da área dos OBJ (o RGB de lá não muda) */
  ad(R_FRAME_2, frame2_em(S.obj, 0x00ffffffu));
  ad(R_ZBUF_2, zbuf2(1));
  ad(R_TEST_2, TEST(0, 0, 0, 1, ZTST_ALWAYS));
  ad(R_PRIM, PRIM_SPRITE(0, 0));
  ad(R_RGBAQ, 0);
  ad(R_XYZ2, XYZ(0, (int)y0, Z_FUNDO));
  ad(R_XYZ2, XYZ(256, (int)y1 + 1, Z_FUNDO));
  ad(R_TEST_2, TEST(1, ATST_GREATER, 0, 1, ZTST_ALWAYS));
  ad(R_PRIM, PRIM_SPRITE(1, 0));
  for (unsigned g = 0; g < 56u; g++) {
    if (!scont[g]) continue;
    ad(R_TEX0_2, TEX0(S.c4 / 256u, 4, PSM_T4, 8, 9, S.clut / 256u + g_bloco_indice[g & 7u], 1));
    emite_tiles(tiles, &S.ls[sini[g]], scont[g], 8, 9, 5);
  }
  ad(R_TEXFLUSH, 0);
  for (unsigned k = 0; k < c3->n; k++) {
    const unsigned idx = c3->indice[k], pal3 = (idx >> 2) & 7u, cor = idx & 3u;
    const uint32_t *pk = c3->paleta[k];
    if (!cor || (!c3cont[pal3 * 2u] && !c3cont[pal3 * 2u + 1u])) continue;
    /* CLUT de 256 da cor k (CSM1: os bits 3 e 4 do índice trocados), blocos 48-51 */
    uint32_t *d = (uint32_t *)imagem(S.clut / 256u, 1, PSM_CT32, 32, 32, 16, 16, 64);
    for (unsigned i = 0; i < 256u; i++)
      d[(i & ~0x18u) | ((i & 0x10u) >> 1) | ((i & 0x08u) << 1)] = (pk[i] & 0xffffffu) | 0x80000000u;
    ad(R_TEXFLUSH, 0);
    /* marca */
    ad(R_FRAME_2, frame2(0x7fffffffu));
    ad(R_TEST_2, TEST(1, ATST_GREATER, 0, 1, ZTST_GEQUAL));
    ad(R_PRIM, PRIM_SPRITE(1, 0));
    if (c3cont[pal3 * 2u]) {
      ad(R_TEX0_2, TEX0(S.c2 / 256u, 8, PSM_T4, 9, 9, S.clut / 256u + 55u + cor, 1));
      emite_tiles(tiles, &S.l3[c3ini[pal3 * 2u]], c3cont[pal3 * 2u], 9, 9, 6);
    }
    if (c3cont[pal3 * 2u + 1u]) {
      ad(R_TEX0_2, TEX0(S.cx / 256u, 2, PSM_T4, 7, 5, S.clut / 256u + 55u + cor, 1));
      emite_tiles(tiles, &S.l3[c3ini[pal3 * 2u + 1u]], c3cont[pal3 * 2u + 1u], 7, 5, 4);
    }
    /* a secundária com a cor k, só nos pontos marcados (DATE; o bit 31 não muda) */
    ad(R_FRAME_2, frame2(0x80000000u));
    ad(R_TEST_2, TEST_D(0, 0, 0, 0, 1, ZTST_ALWAYS));
    ad(R_TEX0_2, TEX0(S.obj / 256u, S.fbw, PSM_T8H, tw, 8, S.clut / 256u + 48u, 1));
    ad(R_UV, UV(u0, ((int)y0 << 4) + 8));
    ad(R_XYZ2, XYZ(0, (int)y0, Z_FUNDO));
    ad(R_UV, UV(u0 + (256 << 4), (((int)y1 + 1) << 4) + 8));
    ad(R_XYZ2, XYZ(256, (int)y1 + 1, Z_FUNDO));
    /* o bit 31 de volta a 1 */
    ad(R_FRAME_2, frame2(0x7fffffffu));
    ad(R_TEST_2, TEST(0, 0, 0, 1, ZTST_ALWAYS));
    ad(R_PRIM, PRIM_SPRITE(0, 0));
    ad(R_RGBAQ, 0x80000000ull);
    ad(R_XYZ2, XYZ(0, (int)y0, Z_FUNDO));
    ad(R_XYZ2, XYZ(256, (int)y1 + 1, Z_FUNDO));
  }
  ad(R_FRAME_2, frame2(0));
  ad(R_ZBUF_2, zbuf2(0));
  ad(R_TEST_2, TEST(1, ATST_GREATER, 0, 1, ZTST_GREATER));
  if (S.esq | S.dir) recorte_cena(y0, y1);
}

/* As passadas de plano da classe c (veja PpuGsPlanos): sem gravar o alfa (o bit 31 fica como
   está); com o teste do alfa do destino quando c > 0 (a classe foi marcada). */
static void passadas_planos(const PpuGsPlanos *pl, unsigned c, unsigned y0, unsigned y1) {
  for (unsigned i = 0; i < pl->n; i++) {
    const PpuGsPlano *q = &pl->p[i];
    if (q->classe != c || q->plano >= PPU_GS_PLANOS || q->x0 >= q->x1) continue;
    const unsigned cbp = S.clut2 / 256u + clut2_bloco(q->tipo <= PPU_GS_PALETA_FIXA ? q->tipo : 0u, !q->modo7);
    ad(R_FRAME_2, frame2(0xff000000u));
    ad(R_TEX0_2, TEX0(S.plano[q->plano] / 256u, 6, PSM_T8, 9, 8, cbp, 1));
    ad(R_PRIM, PRIM_SPRITE(1, 0));
    for (unsigned pass = 0; pass < (q->modo7 ? 1u : 2u); pass++) {
      const unsigned z = q->modo7 ? q->z_lo : pass ? q->z_hi : q->z_lo;
      const u64x t = q->modo7 ? TEST(1, ATST_GREATER, 0, 1, ZTST_GREATER)
                              : TEST(1, ATST_EQUAL, pass ? 0x80 : 0x40, 1, ZTST_GREATER);
      ad(R_TEST_2, c ? (t | (1ull << 14)) : t);  /* DATE, DATM 0 */
      ad(R_UV, UV(((q->x0 + PPU_GS_X0) << 4) + 8, ((int)y0 << 4) + 8));
      ad(R_XYZ2, XYZ(q->x0, (int)y0, z));
      ad(R_UV, UV(((q->x1 + PPU_GS_X0) << 4) + 8, (((int)y1 + 1) << 4) + 8));
      ad(R_XYZ2, XYZ(q->x1, (int)y1 + 1, z));
    }
  }
  ad(R_FRAME_2, frame2(c ? 0x80000000u : 0u));
  ad(R_TEST_2, c ? TEST_D(1, ATST_GREATER, 0, 0, 1, ZTST_GREATER) : TEST(1, ATST_GREATER, 0, 1, ZTST_GREATER));
}

static void p_faixa(void *ctx, const Ppu *p, unsigned y0, unsigned y1, uint32_t fundo, bool apagada,
                    const uint32_t *normal, const uint32_t *fundo_paleta, const uint32_t *fixa_paleta,
                    const PpuGsTile *tiles, unsigned n, const PpuGsJanelas *jan, const PpuGsCamada3 *c3,
                    const PpuGsPlanos *pl) {
  (void)ctx;
  if (!S.pronto || y0 > y1 || y1 >= LINHAS) return;
  comeca_quadro(p);
  if (!apagada) cluts(normal, fundo_paleta, fixa_paleta);
  /* o quadro todo preto onde não há cena (16:9 nas pontas da fase; tela apagada) */
  ad(R_TEST_2, TEST(0, 0, 0, 1, ZTST_ALWAYS));
  ad(R_PRIM, PRIM_SPRITE(0, 0));
  if (apagada || S.esq < S.dx || S.dir < S.dx) {
    recorte(-(int)S.dx, 256 + (int)S.dx, y0, y1);
    ad(R_RGBAQ, 0x80000000ull);
    ad(R_XYZ2, XYZ(-(int)S.dx, (int)y0, Z_FUNDO));
    ad(R_XYZ2, XYZ(256 + (int)S.dx, (int)y1 + 1, Z_FUNDO));
  }
  if (apagada) return;
  /* a faixa: recorte da cena, fundo e Z do fundo */
  recorte_cena(y0, y1);
  ad(R_RGBAQ, (u64x)(fundo & 0xffffffu) | 0x80000000ull);
  ad(R_XYZ2, XYZ(-(int)S.esq, (int)y0, Z_FUNDO));
  ad(R_XYZ2, XYZ(256 + (int)S.dir, (int)y1 + 1, Z_FUNDO));
  /* janela de cor: o fundo sem mistura nas colunas dela */
  if (jan && jan->sem_mistura) {
    ad(R_RGBAQ, (u64x)(jan->fundo_sem_mistura & 0xffffffu) | 0x80000000ull);
    for (unsigned y = y0; y <= y1; y++) trechos(jan->sem_mistura[y], y);
  }
  /* planos: as linhas da faixa sobem antes (PSMT8, 384 por linha) */
  const bool planos = pl && pl->n && S.clut2;
  if (planos) {
    cluts_planos();
    bool sobe[PPU_GS_PLANOS] = {false, false};
    for (unsigned i = 0; i < pl->n; i++)
      if (pl->p[i].plano < PPU_GS_PLANOS) sobe[pl->p[i].plano] = true;
    const unsigned nl = y1 - y0 + 1u;
    for (unsigned k = 0; k < PPU_GS_PLANOS; k++)
      if (sobe[k] && pl->linhas[k])
        memcpy(imagem(S.plano[k] / 256u, 6, PSM_T8, 0, y0, PPU_GS_COLUNAS, nl, (PPU_GS_COLUNAS / 16u) * nl),
               pl->linhas[k][y0], (size_t)PPU_GS_COLUNAS * nl);
    ad(R_TEXFLUSH, 0);
  }
  if (!n && !planos) return;
  /* os tiles, agrupados pela classe da janela e pela paleta (uma TEX0 por grupo) */
  unsigned cont[GRUPOS], ini[GRUPOS];
  memset(cont, 0, sizeof(cont));
  if (n > sizeof(S.ordem) / sizeof(S.ordem[0])) n = sizeof(S.ordem) / sizeof(S.ordem[0]);
  for (unsigned i = 0; i < n; i++) cont[grupo(&tiles[i])]++;
  for (unsigned g = 0, i = 0; g < GRUPOS; g++) { ini[g] = i; i += cont[g]; }  /* 504: pouco por faixa */
  for (unsigned i = 0; i < n; i++) S.ordem[ini[grupo(&tiles[i])]++] = (uint16_t)i;
  ad(R_TEST_2, TEST(1, ATST_GREATER, 0, 1, ZTST_GREATER));
  ad(R_PRIM, PRIM_SPRITE(1, 0));
  bool marcou = false;
  int recorte_atual = 1;  /* 1 = cena, 0 = tela nativa (a camada 3) */
  for (unsigned c = 0, i = 0; c < 7u; c++) {
    unsigned ntiles = 0;
    for (unsigned g = c * 72u; g < c * 72u + 72u; g++) ntiles += cont[g];
    bool tem_plano = false;
    for (unsigned k = 0; planos && k < pl->n; k++) tem_plano = tem_plano || pl->p[k].classe == c;
    if (!ntiles && !tem_plano) continue;
    if (c) {  /* tiles de uma classe com janela (a ppu_gs.c manda a máscara) */
      if (!jan || c > jan->n) { i += ntiles; continue; }
      if (!recorte_atual) { recorte_cena(y0, y1); recorte_atual = 1; }  /* a marca vale na cena toda */
      marca_classe(jan->classe[c - 1u], y0, y1);
      marcou = true;
    }
    for (unsigned g = c * 72u; g < c * 72u + 72u; g++) {
      const unsigned k = cont[g];
      if (!k) continue;
      const unsigned tipo = (g % 72u) / 24u, kind = (g % 24u) / 8u, pal = g & 7u;
      unsigned tbp, tbw, tw, th, sh, cbp;
      if (kind == 0) { tbp = S.c2 / 256u; tbw = 8; tw = 9; th = 9; sh = 6; cbp = 8u + pal; }
      else if (kind == 1) { tbp = S.c4 / 256u; tbw = 4; tw = 8; th = 9; sh = 5; cbp = pal; }
      else { tbp = S.cx / 256u; tbw = 2; tw = 7; th = 5; sh = 4; cbp = 8u + pal; }
      cbp += 16u * tipo;  /* 16-31 mistura do fundo, 32-47 mistura com a cor fixa */
      /* 2 bpp = camada 3: só na tela nativa (PpuWindows_Clear) */
      const int r = kind == 1 || !(S.esq | S.dir) ? 1 : 0;  /* sem colunas extras na cena: o mesmo */
      if (r != recorte_atual) {
        if (r) recorte_cena(y0, y1); else recorte(0, 256, y0, y1);
        recorte_atual = r;
      }
      ad(R_TEX0_2, TEX0(tbp, tbw, PSM_T4, tw, th, S.clut / 256u + cbp, 1));
      emite_tiles(tiles, &S.ordem[i], k, tw, th, sh);
      i += k;
    }
    if (tem_plano) {
      if (!recorte_atual) { recorte_cena(y0, y1); recorte_atual = 1; }
      passadas_planos(pl, c, y0, y1);
    }
  }
  if (!recorte_atual) recorte_cena(y0, y1);
  if (marcou) {
    /* o bit 31 (alfa) da faixa de volta a 1, como o resto do quadro (revisão 1: a
       textura não fica com alfa 0 nas colunas visíveis); depois o quadro inteiro de novo */
    ad(R_FRAME_2, frame2(0x7fffffffu));
    ad(R_ZBUF_2, zbuf2(1));
    ad(R_TEST_2, TEST(0, 0, 0, 1, ZTST_ALWAYS));
    ad(R_PRIM, PRIM_SPRITE(0, 0));
    ad(R_RGBAQ, 0x80000000ull);
    ad(R_XYZ2, XYZ(-(int)S.dx, (int)y0, Z_FUNDO));
    ad(R_XYZ2, XYZ(256 + (int)S.dx, (int)y1 + 1, Z_FUNDO));
    ad(R_FRAME_2, frame2(0));
    ad(R_ZBUF_2, zbuf2(0));
    ad(R_TEST_2, TEST(1, ATST_GREATER, 0, 1, ZTST_GREATER));
  }
  if (c3 && c3->n) camada3(c3, tiles, n, y0, y1);
}

/* Uma passada só: o objBuffer do motor (x0..x1-1) vira pontos CT32 com o Z no alfa, na
   coluna do quadro (x + S.dx). As colunas sobem em múltiplos de 4 (uma qw); as de fora de
   x0..x1 ficam zeradas. */
static void p_obj(void *ctx, unsigned y, const PpuZbufType *o, int x0, int x1,
                  const uint32_t *cores, const uint32_t *cor_x) {
  (void)ctx;
  const int dx = (int)S.dx;
  if (!S.pronto || y >= LINHAS || x0 >= x1 || x0 < -dx || x1 > 256 + dx) return;
  const unsigned c0 = (unsigned)(x0 + dx), c1 = (unsigned)(x1 + dx);
  const unsigned a0 = c0 & ~3u, a1 = (c1 + 3u) & ~3u;
  uint32_t *d = S.objpix[y];
  unsigned ult = 0;
  bool algum = false;
  for (unsigned c = a0; c < c0; c++) d[c] = 0;
  for (int x = x0; x < x1; x++) {
    const unsigned v = o[x], i = v & 0xffu, c = (unsigned)(x + dx);
    if (!i) { d[c] = 0; continue; }
    const unsigned zz = v >> 8;
    d[c] = ((cor_x ? cor_x[x] : cores[i]) & 0xffffffu) | ((uint32_t)zz << 24);
    if (zz != ult) { S.z_obj[zz >> 5] |= 1u << (zz & 31u); ult = zz; }
    algum = true;
  }
  if (!algum) return;
  for (unsigned c = c1; c < a1; c++) d[c] = 0;
  S.ox0[y] = (uint16_t)a0;
  S.ox1[y] = (uint16_t)a1;
  S.tem_obj[y] = 1;
}

static void p_soft(void *ctx, unsigned y) {
  (void)ctx;
  if (y < LINHAS) S.soft[y] = 1;
}

static void p_fim(void *ctx) {
  (void)ctx;
  if (!S.pronto) return;
  if (!S.quadro) {  /* só linhas de software neste quadro */
    S.quadro = true;
    estado();
  }
  const int dx = (int)S.dx;
  recorte(-dx, 256 + dx, 0, LINHAS - 1);
  /* OBJ: os trechos de linhas com OBJ sobem como textura CT32 com o Z no alfa (só as
     colunas usadas, as linhas vazias entre eles com até OBJ_VAO linhas entram zeradas);
     depois uma passada por Z (alfa igual) em cada trecho, com o teste de Z "maior" */
  enum { OBJ_VAO = 8, MAX_TRECHOS = LINHAS / 2 };
  const uint32_t t0 = cpu_ticks();
  uint8_t ta[MAX_TRECHOS], tb[MAX_TRECHOS];
  uint16_t tx0[MAX_TRECHOS], tx1[MAX_TRECHOS];
  unsigned nt = 0;
  for (unsigned y = 0; y < LINHAS; y++) {
    if (!S.tem_obj[y]) continue;
    if (nt && y - tb[nt - 1u] <= OBJ_VAO + 1u) {
      tb[nt - 1u] = (uint8_t)y;
      if (S.ox0[y] < tx0[nt - 1u]) tx0[nt - 1u] = S.ox0[y];
      if (S.ox1[y] > tx1[nt - 1u]) tx1[nt - 1u] = S.ox1[y];
    } else {
      ta[nt] = tb[nt] = (uint8_t)y;
      tx0[nt] = S.ox0[y]; tx1[nt] = S.ox1[y];
      nt++;
    }
  }
  for (unsigned k = 0; k < nt; k++) {
    const unsigned u0 = tx0[k], w = tx1[k] - u0, nl = tb[k] - ta[k] + 1u;
    uint32_t *d = (uint32_t *)imagem(S.obj / 256u, S.fbw, PSM_CT32, u0, ta[k], w, nl, (w * nl) / 4u);
    for (unsigned y = ta[k]; y <= tb[k]; y++, d += w) {
      if (!S.tem_obj[y]) { memset(d, 0, w * 4u); continue; }
      const unsigned a = S.ox0[y] - u0, b = S.ox1[y] - u0;
      if (a) memset(d, 0, a * 4u);
      memcpy(d + a, &S.objpix[y][S.ox0[y]], (b - a) * 4u);
      if (b < w) memset(d + b, 0, (w - b) * 4u);
      S.tem_obj[y] = 0;
    }
  }
  if (nt) {
    ad(R_TEXFLUSH, 0);
    ad(R_TEX0_2, TEX0(S.obj / 256u, S.fbw, PSM_CT32, S.larg > 256u ? 9 : 8, 8, 0, 0));
    for (unsigned zz = 1; zz < 256u; zz++) {
      if (!(S.z_obj[zz >> 5] & (1u << (zz & 31u)))) continue;
      ad(R_TEST_2, TEST(1, ATST_EQUAL, zz, 1, ZTST_GREATER));
      ad(R_PRIM, PRIM_SPRITE(1, 0));
      for (unsigned k = 0; k < nt; k++) {
        const int c0 = tx0[k], c1 = tx1[k], y0 = ta[k], y1 = tb[k] + 1;
        ad(R_UV, UV((c0 << 4) + 8, (y0 << 4) + 8));
        ad(R_XYZ2, XYZ(c0 - dx, y0, zz));
        ad(R_UV, UV((c1 << 4) + 8, (y1 << 4) + 8));
        ad(R_XYZ2, XYZ(c1 - dx, y1, zz));
      }
    }
  }
  g_t.obj += cpu_ticks() - t0;
  memset(S.z_obj, 0, sizeof(S.z_obj));
  /* linhas do desenhador de software (o renderBuffer), por cima de tudo: o quadro todo
     (S.larg colunas, até um múltiplo de 4) */
  const unsigned w = (S.larg + 3u) & ~3u;
  for (unsigned y = 0; y < LINHAS;) {
    if (!S.soft[y]) { y++; continue; }
    unsigned y1 = y;
    while (y1 + 1u < LINHAS && S.soft[y1 + 1u]) y1++;
    const unsigned nl = y1 - y + 1u;
    uint32_t *d = (uint32_t *)imagem(S.alvo / 256u, S.fbw, PSM_CT32, 0, y, w, nl, (w / 4u) * nl);
    if (w == S.pitch) {
      memcpy(d, S.linhas + y * S.pitch, 4u * w * nl);
    } else {  /* só as S.larg colunas da linha; o resto até o múltiplo de 4 sobe zerado (revisão 2) */
      for (unsigned k = 0; k < nl; k++) {
        memcpy(d + k * w, S.linhas + (y + k) * S.pitch, 4u * S.larg);
        memset(d + k * w + S.larg, 0, 4u * (w - S.larg));
      }
    }
    for (unsigned k = y; k <= y1; k++) S.soft[k] = 0;
    y = y1 + 1u;
  }
  ad(R_TEXFLUSH, 0);  /* a apresentação lê esta textura em seguida */
  fecha_ad();
  envia_e_devolve();
  S.quadro = false;
}

void smw_gs_sobe_ret(const uint32_t *pix, unsigned pitch, unsigned x, unsigned y, unsigned w, unsigned h) {
  if (!S.pronto || !w || !h || x >= S.larg || y >= LINHAS || pitch < S.larg) return;
  if (w > S.larg - x) w = S.larg - x;
  if (h > LINHAS - y) h = LINHAS - y;
  w = (w + 3u) & ~3u;  /* CT32: 4 pontos = 1 qw (quem chama preenche até o múltiplo de 4) */
  if (x + w > S.larg) x = S.larg > w ? S.larg - w : 0;
  u64x *d = imagem(S.alvo / 256u, S.fbw, PSM_CT32, x, y, w, h, (w * h + 3u) / 4u);
  const unsigned n = w < pitch - x ? w : pitch - x;  /* sem ler além da linha (revisão 2) */
  for (unsigned r = 0; r < h; r++) {
    memcpy((uint32_t *)d + r * w, pix + (y + r) * pitch + x, n * 4u);
    if (n < w) memset((uint32_t *)d + r * w + n, 0, (w - n) * 4u);
  }
  ad(R_TEXFLUSH, 0);
  fecha_ad();
  envia_e_devolve();
}

static const PpuGsAlvo g_alvo = {NULL, p_faixa, p_obj, p_soft, p_fim};
const PpuGsAlvo *smw_gs_alvo(void) { return &g_alvo; }
