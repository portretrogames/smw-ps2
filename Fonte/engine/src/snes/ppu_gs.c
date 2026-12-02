/* Desenho da PPU pelo GS: faixas de linhas, tiles e OBJ por linha (veja ppu_gs.h). */
#include "ppu_gs.h"

#include <stddef.h>
#include <string.h>

/* Estado da PPU que vale para uma faixa inteira (linhas seguidas iguais nisto). */
typedef struct Chave {
  uint8_t inidisp, bgmode, main, sub, mistura, cgadsub_alto;
  uint8_t bgXsc[3];
  uint16_t bgTileAdr;
  uint16_t hScroll[3], vScroll[3];
  uint16_t fixedColor;
  uint32_t cgramVersao;
} Chave;

enum { MAX_TILES = 8192 };

static struct {
  const PpuGsAlvo *alvo;
  bool tambem_soft;
  bool aberta;
  unsigned y0, y1;
  Chave chave;
  uint32_t normal[256], fundo[256];
  PpuGsTile tiles[MAX_TILES];
  unsigned n;
  uint8_t soft[PPU_GS_LINHAS];
  PpuGsInfo info;
} G;

uint32_t (*PpuGsRelogio)(void);

const PpuGsInfo *PpuGsInfoLe(void) { return &G.info; }

void PpuGsZeraTempos(void) {
  G.info.t_linhas = G.info.t_faixas = G.info.t_tiles = G.info.t_obj = G.info.t_fim = 0;
}

static inline uint32_t agora(void) { return PpuGsRelogio ? PpuGsRelogio() : 0; }

/* A janela 1 ou 2 recorta algo da camada? (como o PpuWindows_Calc: ligada e não vazia,
   ou ligada e invertida) */
static bool janela_ligada(const Ppu *p, unsigned layer) {
  uint32_t flags = GET_WINDOW_FLAGS(p, layer);
  return ((flags & kWindow1Enabled) && (p->window1left <= p->window1right || (flags & kWindow1Inversed))) ||
         ((flags & kWindow2Enabled) && (p->window2left <= p->window2right || (flags & kWindow2Inversed)));
}

static bool janela_em(const Ppu *p, unsigned camadas) {
  for (unsigned l = 0; l < 5; ++l)
    if ((camadas & (1u << l)) && janela_ligada(p, l)) return true;
  return false;
}

/* A mistura de cor muda alguma cor nesta linha? (o mesmo atalho do PpuDrawWholeLine,
   com só as camadas que estão na tela principal) */
static bool tem_mistura(const Ppu *p) {
  unsigned main = p->screenEnabled[0] & 0x1fu, sub = p->screenEnabled[1] & 0x1fu;
  unsigned math = p->cgadsub & 0x3fu & (main | 0x20u), prevent = (p->cgwsel >> 4) & 3u;
  bool soma_sub = (p->cgwsel & 2u) && sub != 0;
  return math && prevent != 3u && (p->fixedColor != 0 || (p->cgadsub & 0x40u) || soma_sub);
}

bool PpuGsLinhaVaiPeloGs(const Ppu *p) {
  if (p->inidisp & 0x80u) return true;  /* tela apagada: preto */
  /* 16:9: as colunas extras vêm do Map16 (largo.c) */
  if (p->extraLeftRight || p->extraLeftCur || p->extraRightCur || p->largoCena || p->wideTile || p->wideSpan)
    return false;
  if ((p->bgmode & 7u) != 1u) return false;   /* este desenhador só tem os modos 1 e 7 */
  if (p->bgmode & 0xf0u) return false;        /* tiles 16x16 */
  if ((p->cgwsel >> 6) & 3u) return false;    /* recorte para preto (janela de cor) */
  if (p->setini & 0x0fu) return false;        /* hires, entrelaçado, overscan */
  unsigned main = p->screenEnabled[0] & 0x1fu, sub = p->screenEnabled[1] & 0x1fu, usadas = main;
  if (tem_mistura(p)) {
    /* só a mistura do fundo com a tela secundária (0x20, sem janela de cor) */
    unsigned math = p->cgadsub & 0x3fu & (main | 0x20u);
    if (math != 0x20u || ((p->cgwsel >> 4) & 3u) != 0 || !(p->cgwsel & 2u) || !sub) return false;
    if ((sub & 0x10u) && !(main & 0x10u)) return false;  /* OBJ só na tela secundária */
    if (janela_em(p, sub & p->screenWindowed[1])) return false;
    usadas |= sub;
  }
  if ((p->mosaic & 0xf0u) && (p->mosaic & usadas & 0x0fu)) return false;
  if (janela_em(p, main & p->screenWindowed[0])) return false;
  return true;
}

static void chave_da_linha(const Ppu *p, Chave *k) {
  memset(k, 0, sizeof(*k));
  k->inidisp = p->inidisp;
  if (p->inidisp & 0x80u) return;  /* apagada: só isto importa */
  k->bgmode = p->bgmode;
  k->main = p->screenEnabled[0] & 7u;
  k->mistura = tem_mistura(p);
  if (k->mistura) {
    k->sub = p->screenEnabled[1] & 7u;
    k->fixedColor = p->fixedColor;
    k->cgadsub_alto = p->cgadsub & 0xc0u;
  }
  for (unsigned l = 0; l < 3; ++l) {
    k->bgXsc[l] = p->bgXsc[l];
    k->hScroll[l] = p->hScroll[l] & 0x3ffu;
    k->vScroll[l] = p->vScroll[l] & 0x3ffu;
  }
  k->bgTileAdr = p->bgTileAdr;
  k->cgramVersao = p->cgramVersao;
}

/* Z das camadas da tela secundária: a ordem das prioridades da principal, em 0x06-0x0C. */
static uint8_t z_sub(uint8_t z) {
  static const uint8_t ordem[] = {0x12, 0x32, 0x71, 0x80, 0xB1, 0xC0, 0xF2};
  for (unsigned i = 0; i < sizeof(ordem); ++i)
    if (ordem[i] == z) return (uint8_t)(0x06 + i);
  return 0x06;
}

/* Os tiles da camada l (0-2) que cobrem as linhas y0..y1 da tela (0-223), com o estado
   da chave. A linha y da tela usa a linha y + 1 + vScroll do mapa (ppu_runLine). */
static void tiles_camada(const Ppu *p, const Chave *k, unsigned l, unsigned y0, unsigned y1,
                         uint8_t zhi, uint8_t zlo, uint8_t tipo) {
  const bool four = l < 2;
  const unsigned sc_reg = k->bgXsc[l], wide = sc_reg & 1u, high = sc_reg & 2u;
  const unsigned mapadr = (sc_reg & 0xfcu) << 8;
  const unsigned base = ((k->bgTileAdr >> (l * 4)) & 0xfu) << 12;
  const int hs = k->hScroll[l], vs = k->vScroll[l];
  const int r0 = ((int)y0 + 1 + vs) >> 3, r1 = ((int)y1 + 1 + vs) >> 3;
  const int c0 = hs >> 3, c1 = (hs + 255) >> 3;
  for (int r = r0; r <= r1; ++r) {
    const unsigned yy = (unsigned)(r * 8) & 511u;
    unsigned sc = mapadr + (((yy >> 3) & 31u) << 5);
    if ((yy & 256u) && high) sc += wide ? 0x800u : 0x400u;
    const int ytop = r * 8 - vs - 1;
    for (int c = c0; c <= c1; ++c) {
      const unsigned xx = (unsigned)(c * 8) & 511u;
      const unsigned map = ((xx >> 8) & 1u) ? ((sc + (wide ? 0x400u : 0u)) & 0x7fffu) : (sc & 0x7fffu);
      const uint16_t e = p->vram[map + ((xx >> 3) & 31u)];
      const unsigned num = e & 1023u;
      if (G.n >= MAX_TILES) return;
      PpuGsTile *t = &G.tiles[G.n++];
      t->x = (int16_t)(c * 8 - hs);
      t->y = (int16_t)ytop;
      t->bpp = four ? 4 : 2;
      t->extra = !four && l == 2 && num >= 0x3C0u;
      t->fonte = t->extra ? (uint16_t)(num - 0x3C0u) : (uint16_t)((base + num * (four ? 16u : 8u)) & 0x7fffu);
      t->paleta = (uint8_t)(four ? ((e & 0x1c00u) >> 6) : ((e & 0x1c00u) >> 8));
      t->tipo = tipo;
      t->espelho = (uint8_t)(((e >> 14) & 1u) | (((e >> 15) & 1u) << 1));
      t->z = (e & 0x2000u) ? zhi : zlo;
    }
  }
}

static void fecha_faixa(Ppu *p) {
  if (!G.aberta) return;
  const uint32_t t0 = agora();
  G.aberta = false;
  const Chave *k = &G.chave;
  const bool apagada = (k->inidisp & 0x80u) != 0;
  G.n = 0;
  if (!apagada) {
    const uint8_t bg3hi = (k->bgmode & 8u) ? 0xF2 : 0x32;
    static const uint8_t hi[3] = {0xC0, 0xB1, 0}, lo[3] = {0x80, 0x71, 0x12};
    for (unsigned l = 0; l < 3; ++l) {
      const uint8_t zh = l == 2 ? bg3hi : hi[l], zl = lo[l];
      if (k->main & (1u << l)) tiles_camada(p, k, l, G.y0, G.y1, zh, zl, PPU_GS_PALETA_NORMAL);
      if (k->mistura && (k->sub & (1u << l)))
        tiles_camada(p, k, l, G.y0, G.y1, z_sub(zh), z_sub(zl), PPU_GS_PALETA_FUNDO);
    }
  }
  G.info.t_tiles += agora() - t0;
  const uint32_t fundo = apagada ? 0 : k->mistura ? G.fundo[0] : G.normal[0];
  G.alvo->faixa(G.alvo->ctx, p, G.y0, G.y1, fundo, apagada, G.normal, k->mistura ? G.fundo : NULL,
                G.tiles, G.n);
  G.info.faixas++;
  G.info.tiles += G.n;
  G.info.t_faixas += agora() - t0;
}

static bool gs_linha_d(Ppu *p, int line);
static bool gs_linha(Ppu *p, int line) {
  const uint32_t t0 = agora();
  const bool r = gs_linha_d(p, line);
  G.info.t_linhas += agora() - t0;
  return r;
}

static bool gs_linha_d(Ppu *p, int line) {
  if (line == 0) {  /* começo do quadro (também nos quadros sem desenho) */
    G.aberta = false;
    memset(G.soft, 0, sizeof(G.soft));
    return false;
  }
  const unsigned y = (unsigned)line - 1u;
  if (y >= PPU_GS_LINHAS) return false;
  if (!PpuGsLinhaVaiPeloGs(p)) {
    fecha_faixa(p);
    G.soft[y] = 1;
    G.info.linhas_soft++;
    return false;
  }
  G.info.linhas_gs++;
  Chave k;
  chave_da_linha(p, &k);
  if (!G.aberta || G.y1 + 1u != y || memcmp(&k, &G.chave, sizeof(k)) != 0) {
    fecha_faixa(p);
    G.aberta = true;
    G.y0 = y;
    G.chave = k;
    if (!(k.inidisp & 0x80u)) {
      memcpy(G.normal, PpuGsPaleta(p), sizeof(G.normal));
      if (k.mistura) memcpy(G.fundo, PpuGsPaletaFundo(p), sizeof(G.fundo));
    }
  }
  G.y1 = y;
  /* OBJ da linha: os pontos que o desenhador poria na tela principal */
  if (!(k.inidisp & 0x80u) && (p->screenEnabled[0] & 0x10u) && p->lineHasSprites) {
    const uint32_t t0 = agora();
    /* só as colunas que os OBJ tocaram (ppu_evaluateSprites); no 4:3 a linha tem 256 */
    const int x0 = p->objX0 < 0 ? 0 : p->objX0, x1 = p->objX1 > 256 ? 256 : p->objX1;
    if (x0 < x1) {
      G.alvo->obj(G.alvo->ctx, y, p->objBuffer.data + kPpuExtraLeftRight, (unsigned)x0, (unsigned)x1,
                  G.normal);
      G.info.linhas_obj++;
    }
    G.info.t_obj += agora() - t0;
  }
  return !G.tambem_soft;
}

void PpuGsFimQuadro(Ppu *p) {
  if (!G.alvo || p->gsLinha != gs_linha) return;
  const uint32_t t0 = agora();
  fecha_faixa(p);
  for (unsigned y = 0; y < PPU_GS_LINHAS; ++y)
    if (G.soft[y]) G.alvo->soft(G.alvo->ctx, y);
  G.alvo->fim(G.alvo->ctx);
  G.info.quadros++;
  memset(G.soft, 0, sizeof(G.soft));
  G.info.t_fim += agora() - t0;
}

void PpuGsLiga(Ppu *p, const PpuGsAlvo *alvo, bool tambem_soft) {
  memset(&G.info, 0, sizeof(G.info));
  G.alvo = alvo;
  G.tambem_soft = tambem_soft;
  G.aberta = false;
  memset(G.soft, 0, sizeof(G.soft));
  p->gsLinha = gs_linha;
}

void PpuGsDesliga(Ppu *p) {
  if (p->gsLinha == gs_linha) p->gsLinha = NULL;
  G.aberta = false;
}
