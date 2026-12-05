/* Desenho da PPU pelo GS: faixas de linhas, tiles e OBJ por linha (veja ppu_gs.h). */
#include "ppu_gs.h"

#include <stddef.h>
#include "../ptbr.h"
#include <string.h>

/* Estado da PPU que vale para uma faixa inteira (linhas seguidas iguais nisto). As
   bordas das janelas não entram: as máscaras de cada linha ficam em G.m. */
typedef struct Chave {
  uint8_t inidisp, bgmode, main, sub, mistura, cgadsub_alto, addsub, mistura_bg, mistura_bg3;
  uint8_t bgXsc[3];
  uint16_t bgTileAdr;
  uint16_t hScroll[3], vScroll[3];
  uint16_t fixedColor;
  uint32_t cgramVersao;
} Chave;

enum { MAX_TILES = 8192 };

/* mistura da linha: nenhuma, o fundo com a tela secundária (paleta pré-misturada) ou o
   fundo com a cor fixa */
enum { MISTURA_NAO = 0, MISTURA_SECUNDARIA = 1, MISTURA_FIXA = 2 };

/* máscaras de uma linha (bit = coluna escondida): BG1-3 da principal, BG1-3 da
   secundária, BG1-3 da principal com a paleta da mistura com a cor fixa (estudo do
   SNESticle, 12/2026), colunas sem mistura, OBJ da principal. As de 0 a M_OBJ - 1 ficam
   guardadas por linha na faixa (G.m). */
enum { M_SUB = 3, M_FIXA = 6, M_SEM_MISTURA = 9, M_OBJ = 10, M_TOTAL = 11 };

typedef struct Linha {
  uint8_t motivo;           /* PPU_GS_MOTIVO_*: por que a linha fica com o software */
  uint8_t mistura;
  bool mistura_obj;         /* OBJ das paletas 4-7 misturam com a secundária ($2131 bit 4) */
  uint8_t mistura_bg;       /* camadas BG1-3 (bits 0-2) com a mistura da cor fixa */
  bool mistura_bg3;         /* camada 3 com a tela secundária (PpuGsCamada3) */
  bool mascaras;            /* alguma das máscaras 0 a M_OBJ - 1 tem bit ligado */
  uint16_t escritas;        /* bit s: m[s] foi calculada (as outras valem 0, sem memset) */
  PpuGsMascara m[M_TOTAL];
} Linha;

static struct {
  const PpuGsAlvo *alvo;
  bool tambem_soft;
  bool aberta;
  unsigned y0, y1;
  Chave chave;
  bool mascaras;            /* alguma linha da faixa tem máscara */
  uint32_t normal[256], fundo[256], fixa[256], cor_fixa;
  /* camada 3 com a secundária: o estado de quando a faixa abriu (revisão de 05/12/2026) e as
     paletas feitas com ele, quando a PPU já mudou ao fechar */
  uint16_t c3_cgram[256], c3_fixa;
  uint8_t c3_controle, c3_brilho;
  uint32_t c3pal[24][256];
  PpuGsTile tiles[MAX_TILES];
  unsigned n;
  uint8_t soft[PPU_GS_LINHAS];
  PpuGsMascara m[M_OBJ][PPU_GS_LINHAS];
  PpuZbufType obj[256];     /* OBJ da linha sem os pontos que a janela esconde */
  uint32_t obj_cor[256];    /* cor de cada ponto de OBJ, com a mistura (mistura_obj) */
  PpuGsInfo info;
} G;

uint32_t (*PpuGsRelogio)(void);
bool PpuGsCamada3SempreCopia;
void (*PpuGsAoSoft)(const Ppu *ppu, unsigned y);

const PpuGsInfo *PpuGsInfoLe(void) { return &G.info; }

void PpuGsZeraTempos(void) {
  G.info.t_linhas = G.info.t_faixas = G.info.t_tiles = G.info.t_obj = G.info.t_fim = 0;
}

static inline uint32_t agora(void) { return PpuGsRelogio ? PpuGsRelogio() : 0; }

/* ---------------------------------------------------------------- máscaras --- */
static inline void mascara_zera(PpuGsMascara m) { memset(m, 0, sizeof(PpuGsMascara)); }
static inline void mascara_cheia(PpuGsMascara m) { memset(m, 0xff, sizeof(PpuGsMascara)); }
static inline bool mascara_vazia(const PpuGsMascara m) {
  return !(m[0] | m[1] | m[2] | m[3] | m[4] | m[5] | m[6] | m[7]);
}
static inline bool mascara_toda(const PpuGsMascara m) {
  return (m[0] & m[1] & m[2] & m[3] & m[4] & m[5] & m[6] & m[7]) == 0xffffffffu;
}
/* bits a..b (inclusive; a, b de 0 a 255), ou nada se a > b; palavra por palavra */
static void mascara_faixa(PpuGsMascara m, unsigned a, unsigned b) {
  for (unsigned w = 0; w < 8u; ++w) {
    const unsigned lo = w * 32u, hi = lo + 31u;
    if (a > b || b < lo || a > hi) { m[w] = 0; continue; }
    const unsigned ini = a > lo ? a - lo : 0u, fim = b < hi ? b - lo : 31u;
    m[w] = (fim == 31u ? 0xffffffffu : ((1u << (fim + 1u)) - 1u)) & ~((1u << ini) - 1u);
  }
}

/* As janelas da linha por valor de 4 bits do $2123-$2125 (as bordas são as mesmas para
   todas as camadas): calculadas só quando pedidas. */
typedef struct Janelas {
  const Ppu *p;
  uint16_t feitas;
  PpuGsMascara m[16];
} Janelas;

/* Onde a janela da camada (0-3 BG, 4 OBJ, 5 cor) vale nesta linha, como o
   PpuWindows_Calc do desenhador no 4:3: cada janela ligada conta se não estiver vazia
   (esquerda <= direita); invertida, conta fora dela (vazia e invertida = a linha toda);
   as duas juntam por "ou". */
static const uint32_t *janela(Janelas *J, unsigned layer) {
  const Ppu *p = J->p;
  const unsigned f = (unsigned)(GET_WINDOW_FLAGS(p, layer) & 15u);
  uint32_t *m = J->m[f];
  if (J->feitas & (1u << f)) return m;
  J->feitas |= (uint16_t)(1u << f);
  PpuGsMascara t;
  mascara_zera(m);
  if (f & kWindow1Enabled) {
    mascara_faixa(t, p->window1left, p->window1right);
    for (unsigned w = 0; w < 8u; ++w) m[w] |= (f & kWindow1Inversed) ? ~t[w] : t[w];
  }
  if (f & kWindow2Enabled) {
    mascara_faixa(t, p->window2left, p->window2right);
    for (unsigned w = 0; w < 8u; ++w) m[w] |= (f & kWindow2Inversed) ? ~t[w] : t[w];
  }
  return m;
}

static inline bool bit(const PpuGsMascara m, unsigned x) { return (m[x >> 5] >> (x & 31u)) & 1u; }

/* as janelas da linha que o analisa calculou (o gs_linha_d usa as da secundária) */
static Janelas g_jan;

/* Índice da CGRAM do ponto x da linha y (0-223) da tela secundária (0 = nada, fica o
   fundo), como o PpuDrawBackgrounds do desenhador com sub: os OBJ (objBuffer) e as
   camadas 1-3, o maior Z, fora das janelas da secundária. Só no modo 1, tiles 8x8, sem
   mosaico (as regras da linha garantem). */
static unsigned ponto_secundaria(const Ppu *p, unsigned x, unsigned y) {
  const unsigned sub = p->screenEnabled[1], win = p->screenWindowed[1];
  unsigned melhor = 0, z_melhor = 0x0500;
  if ((sub & 0x10u) && p->lineHasSprites && !((win & 0x10u) && bit(janela(&g_jan, 4), x))) {
    const unsigned v = p->objBuffer.data[kPpuExtraLeftRight + x];
    if (v & 0xffu) melhor = v & 0xffu, z_melhor = v & 0xff00u;
  }
  static const unsigned zhi[3] = {0xC000, 0xB100, 0}, zlo[3] = {0x8000, 0x7100, 0x1200};
  for (unsigned l = 0; l < 3u; ++l) {
    if (!(sub & (1u << l)) || ((win & (1u << l)) && bit(janela(&g_jan, l), x))) continue;
    const bool four = l < 2u;
    const unsigned sc_reg = p->bgXsc[l], wide = sc_reg & 1u, high = sc_reg & 2u;
    const unsigned mapadr = (sc_reg & 0xfcu) << 8;
    const unsigned base = ((p->bgTileAdr >> (l * 4u)) & 0xfu) << 12;
    const unsigned xx = (x + (p->hScroll[l] & 0x3ffu)) & 511u, yy = (y + 1u + (p->vScroll[l] & 0x3ffu)) & 511u;
    unsigned sc = mapadr + (((yy >> 3) & 31u) << 5);
    if ((yy & 256u) && high) sc += wide ? 0x800u : 0x400u;
    const unsigned map = ((xx >> 8) & 1u) ? ((sc + (wide ? 0x400u : 0u)) & 0x7fffu) : (sc & 0x7fffu);
    const unsigned e = p->vram[map + ((xx >> 3) & 31u)], num = e & 1023u;
    unsigned px = xx & 7u, py = yy & 7u;
    if (e & 0x4000u) px = 7u - px;
    if (e & 0x8000u) py = 7u - py;
    const unsigned b = 7u - px;
    unsigned c;
    if (!four && l == 2u && num >= 0x3C0u) {  /* BG3: fonte com acentos (ptbr.h) */
      const unsigned w = g_smw_extra_font[(num - 0x3C0u) * 8u + py];
      c = ((w >> b) & 1u) | (((w >> (b + 8u)) & 1u) << 1);
    } else {
      const unsigned a = (base + num * (four ? 16u : 8u) + py) & 0x7fffu, w = p->vram[a];
      c = ((w >> b) & 1u) | (((w >> (b + 8u)) & 1u) << 1);
      if (four) {
        const unsigned w2 = p->vram[(a + 8u) & 0x7fffu];
        c |= (((w2 >> b) & 1u) << 2) | (((w2 >> (b + 8u)) & 1u) << 3);
      }
    }
    if (!c) continue;
    const unsigned zh = l == 2u ? ((p->bgmode & 8u) ? 0xF200u : 0x3200u) : zhi[l];
    const unsigned z = (e & 0x2000u) ? zh : zlo[l];
    if (z > z_melhor) {
      z_melhor = z;
      melhor = (four ? ((e & 0x1c00u) >> 6) : ((e & 0x1c00u) >> 8)) + c;
    }
  }
  return melhor;
}

/* A linha pode ir pelo GS? Calcula as máscaras dela em L. */
static bool analisa(const Ppu *p, Linha *L) {
  L->motivo = PPU_GS_MOTIVO_NENHUM;
  L->mistura = MISTURA_NAO;
  L->mistura_obj = false;
  L->mistura_bg = 0;
  L->mistura_bg3 = false;
  L->mascaras = false;
  L->escritas = 0;
  if (p->inidisp & 0x80u) return true;  /* tela apagada: preto */
  /* 16:9: as colunas extras vêm do Map16 (largo.c) */
  if (p->extraLeftRight || p->extraLeftCur || p->extraRightCur || p->largoCena || p->wideTile || p->wideSpan)
    return L->motivo = PPU_GS_MOTIVO_LARGO, false;
  /* este desenhador só tem os modos 1 e 7 */
  if ((p->bgmode & 7u) != 1u) return L->motivo = PPU_GS_MOTIVO_MODO, false;
  if (p->bgmode & 0xf0u) return L->motivo = PPU_GS_MOTIVO_16X16, false;
  if (p->setini & 0x0fu) return L->motivo = PPU_GS_MOTIVO_HIRES, false;  /* hires, entrelaçado, overscan */
  const unsigned main = p->screenEnabled[0] & 0x1fu, sub = p->screenEnabled[1] & 0x1fu;
  const unsigned prevent = (p->cgwsel >> 4) & 3u, clip = (p->cgwsel >> 6) & 3u;
  /* janela de cor: o recorte para preto só se não recortar nada nesta linha */
  g_jan.p = p;
  g_jan.feitas = 0;
  PpuGsMascara ok;
  const uint32_t *cor = janela(&g_jan, 5);
  if (clip == 3u || (clip == 1u && !mascara_toda(cor)) || (clip == 2u && !mascara_vazia(cor)))
    return L->motivo = PPU_GS_MOTIVO_RECORTE, false;
  /* onde a mistura vale (PpuDrawWholeLine: 0 sempre, 1 dentro, 2 fora, 3 nunca) */
  if (prevent == 0u) mascara_cheia(ok);
  else if (prevent == 1u) memcpy(ok, cor, sizeof(PpuGsMascara));
  else if (prevent == 2u) for (unsigned w = 0; w < 8u; ++w) ok[w] = ~cor[w];
  else mascara_zera(ok);
  unsigned usadas = main;
  const unsigned math = p->cgadsub & 0x3fu & (main | 0x20u);
  const bool soma_sub = (p->cgwsel & 2u) && sub != 0;
  /* a mistura muda alguma cor? (o atalho do PpuDrawWholeLine, só com as camadas da
     principal, e em alguma coluna) */
  if (math && prevent != 3u && (p->fixedColor != 0 || (p->cgadsub & 0x40u) || soma_sub) && !mascara_vazia(ok)) {
    /* a mistura do fundo, a dos OBJ (cada ponto de OBJ das paletas 4-7 com o ponto da
       secundária, calculado aqui) e a das camadas BG1-3 com a cor fixa: sem a tela
       secundária somada (ou somada e vazia), o resultado de um ponto só depende da cor
       dele, então vai por uma paleta pré-misturada, como a do fundo (estudo do SNESticle,
       12/2026). A das camadas com a tela secundária fica com o software. No modo 1 não
       há BG4 (o bit 3 não muda nenhum ponto). */
    if ((math & 7u) && soma_sub) {
      /* a camada 3 com a tela secundária (as salas alagadas, $2131 = 0x24 ou 0x34): uma
         passada por cor da camada 3 com a paleta pré-misturada do desenhador
         (PpuGsPaletaCamada3, veja PpuGsCamada3). Só com o fundo também misturado, a mistura
         em todas as colunas, sem janela escondendo a camada 3 ou a secundária na linha, sem
         a camada 3 na secundária e sem OBJ da secundária na linha. */
      bool ok3 = (math & 7u) == 4u && (math & 0x20u) && prevent == 0u && !(sub & 4u) &&
                 !((sub & 0x10u) && p->lineHasSprites);
      if (ok3 && (p->screenWindowed[0] & 4u)) ok3 = mascara_vazia(janela(&g_jan, 2));
      for (unsigned l = 0; l < 2u && ok3; ++l)
        if ((sub & (1u << l)) && (p->screenWindowed[1] & (1u << l))) ok3 = mascara_vazia(janela(&g_jan, l));
      if (!ok3) return L->motivo = PPU_GS_MOTIVO_MISTURA, false;
      L->mistura_bg3 = true;
    } else {
      L->mistura_bg = (uint8_t)(math & 7u);
    }
    for (unsigned w = 0; w < 8u; ++w) L->m[M_SEM_MISTURA][w] = ~ok[w];
    L->escritas |= 1u << M_SEM_MISTURA;
    if ((math & 0x10u) && p->lineHasSprites) {
      L->mistura_obj = true;
      if (p->cgwsel & 2u) usadas |= sub;  /* a secundária é lida ponto a ponto */
    }
    if (math & 0x20u) {
      L->mistura = soma_sub ? MISTURA_SECUNDARIA : MISTURA_FIXA;
      if (soma_sub) {
        usadas |= sub;
        for (unsigned l = 0; l < 3u; ++l) {
          if (!(sub & (1u << l))) continue;
          L->escritas |= (uint8_t)(1u << (M_SUB + l));
          if (p->screenWindowed[1] & (1u << l)) {
            const uint32_t *jl = janela(&g_jan, l);
            for (unsigned w = 0; w < 8u; ++w) L->m[M_SUB + l][w] = jl[w] | ~ok[w];
          } else {
            for (unsigned w = 0; w < 8u; ++w) L->m[M_SUB + l][w] = ~ok[w];
          }
        }
        /* OBJ da secundária: só se em nenhum ponto com OBJ ele aparecer misturado sem o
           OBJ da principal no mesmo ponto (mesmo objBuffer) */
        if ((sub & 0x10u) && p->lineHasSprites) {
          static const PpuGsMascara nada = {0}, tudo = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
          const uint32_t *js = (p->screenWindowed[1] & 0x10u) ? janela(&g_jan, 4) : nada;
          const uint32_t *jm = !(main & 0x10u) ? tudo : (p->screenWindowed[0] & 0x10u) ? janela(&g_jan, 4) : nada;
          const int x0 = p->objX0 < 0 ? 0 : p->objX0, x1 = p->objX1 > 256 ? 256 : p->objX1;
          const PpuZbufType *o = p->objBuffer.data + kPpuExtraLeftRight;
          for (int x = x0; x < x1; ++x)
            if ((o[x] & 0xffu) && bit(ok, (unsigned)x) && !bit(js, (unsigned)x) && bit(jm, (unsigned)x))
              return L->motivo = PPU_GS_MOTIVO_OBJ_SECUNDARIA, false;
        }
      }
    }
  }
  if ((p->mosaic & 0xf0u) && (p->mosaic & usadas & 0x0fu)) return L->motivo = PPU_GS_MOTIVO_MOSAICO, false;
  for (unsigned l = 0; l < 3u; ++l) {
    if (!(main & (1u << l))) continue;
    const bool jw = (p->screenWindowed[0] & (1u << l)) != 0;
    if (L->mistura_bg & (1u << l)) {
      /* duas passadas da camada: a da paleta da cor fixa onde a mistura vale e a da
         normal nas colunas sem mistura (a janela da camada esconde as duas) */
      static const PpuGsMascara nada = {0};
      const uint32_t *jl = jw ? janela(&g_jan, l) : nada, *sem = L->m[M_SEM_MISTURA];
      for (unsigned w = 0; w < 8u; ++w) {
        L->m[M_FIXA + l][w] = jl[w] | sem[w];
        L->m[l][w] = jl[w] | ~sem[w];
      }
      L->escritas |= (uint16_t)((1u << l) | (1u << (M_FIXA + l)));
    } else if (jw) {
      memcpy(L->m[l], janela(&g_jan, l), sizeof(PpuGsMascara));
      L->escritas |= (uint16_t)(1u << l);
    }
  }
  if ((main & 0x10u) && (p->screenWindowed[0] & 0x10u)) {
    memcpy(L->m[M_OBJ], janela(&g_jan, 4), sizeof(PpuGsMascara));
    L->escritas |= 1u << M_OBJ;
  }
  for (unsigned k = 0; k < M_OBJ && !L->mascaras; ++k)
    L->mascaras = (L->escritas & (1u << k)) && !mascara_vazia(L->m[k]);
  return true;
}

bool PpuGsLinhaVaiPeloGs(const Ppu *p) {
  static Linha L;
  return analisa(p, &L);
}

static void chave_da_linha(const Ppu *p, const Linha *L, Chave *k) {
  memset(k, 0, sizeof(*k));
  k->inidisp = p->inidisp;
  if (p->inidisp & 0x80u) return;  /* apagada: só isto importa */
  k->bgmode = p->bgmode;
  k->main = p->screenEnabled[0] & 7u;
  k->mistura = L->mistura;
  k->mistura_bg = L->mistura_bg;
  k->mistura_bg3 = L->mistura_bg3;
  if (k->mistura || k->mistura_bg) {
    if (k->mistura == MISTURA_SECUNDARIA) k->sub = p->screenEnabled[1] & 7u;
    k->fixedColor = p->fixedColor;
    k->cgadsub_alto = p->cgadsub & 0xc0u;
    k->addsub = (p->cgwsel & 2u) != 0;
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
                         uint8_t zhi, uint8_t zlo, uint8_t tipo, uint8_t classe) {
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
      t->classe = classe;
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
  /* classes: as camadas com a mesma máscara em todas as linhas da faixa */
  PpuGsJanelas jan;
  uint8_t classe[M_SEM_MISTURA] = {0};
  /* passada normal de uma camada com mistura escondida na faixa toda (a mistura vale em
     todas as colunas): sem tiles */
  bool escondida[3] = {false, false, false};
  memset(&jan, 0, sizeof(jan));
  const size_t bytes = (size_t)(G.y1 - G.y0 + 1u) * sizeof(PpuGsMascara);
  if (!apagada && G.mascaras) {
    /* no máximo 6 classes: as da secundária (MISTURA_SECUNDARIA, com a secundária somada)
       e as da cor fixa (sem ela) não aparecem juntas */
    for (unsigned s = 0; s < M_SEM_MISTURA; ++s) {
      const bool desenha = s < M_SUB    ? (k->main & (1u << s)) != 0
                           : s < M_FIXA ? k->mistura == MISTURA_SECUNDARIA && (k->sub & (1u << (s - M_SUB)))
                                        : (k->mistura_bg & (1u << (s - M_FIXA))) != 0;
      if (!desenha) continue;
      bool vazia = true, toda = true;
      for (unsigned y = G.y0; y <= G.y1 && (vazia || toda); ++y) {
        if (!mascara_vazia(G.m[s][y])) vazia = false;
        if (!mascara_toda(G.m[s][y])) toda = false;
      }
      if (vazia) continue;
      if (s < M_SUB && toda && (k->mistura_bg & (1u << s))) { escondida[s] = true; continue; }
      unsigned c = 0;
      while (c < jan.n && memcmp(jan.classe[c] + G.y0, G.m[s] + G.y0, bytes) != 0) ++c;
      if (c == jan.n) jan.classe[jan.n++] = G.m[s];
      classe[s] = (uint8_t)(c + 1u);
    }
    if (k->mistura) {
      bool vazia = true;
      for (unsigned y = G.y0; y <= G.y1 && vazia; ++y) vazia = mascara_vazia(G.m[M_SEM_MISTURA][y]);
      if (!vazia) jan.sem_mistura = G.m[M_SEM_MISTURA];
    }
    jan.fundo_sem_mistura = G.normal[0];
  }
  if (!apagada) {
    const uint8_t bg3hi = (k->bgmode & 8u) ? 0xF2 : 0x32;
    static const uint8_t hi[3] = {0xC0, 0xB1, 0}, lo[3] = {0x80, 0x71, 0x12};
    for (unsigned l = 0; l < 3; ++l) {
      const uint8_t zh = l == 2 ? bg3hi : hi[l], zl = lo[l];
      if ((k->main & (1u << l)) && !escondida[l])
        tiles_camada(p, k, l, G.y0, G.y1, zh, zl, PPU_GS_PALETA_NORMAL, classe[l]);
      if ((k->main & (1u << l)) && (k->mistura_bg & (1u << l)))
        tiles_camada(p, k, l, G.y0, G.y1, zh, zl, PPU_GS_PALETA_FIXA, classe[M_FIXA + l]);
      if (k->mistura == MISTURA_SECUNDARIA && (k->sub & (1u << l)))
        tiles_camada(p, k, l, G.y0, G.y1, z_sub(zh), z_sub(zl), PPU_GS_PALETA_FUNDO, classe[M_SUB + l]);
    }
  }
  /* camada 3 com a secundária: as cores (índices 0-31) que os tiles da camada 3 têm */
  static PpuGsCamada3 c3;
  c3.n = 0;
  if (!apagada && k->mistura_bg3) {
    uint32_t usadas = 0;
    for (unsigned i = 0; i < G.n; ++i) {
      const PpuGsTile *t = &G.tiles[i];
      if (t->tipo != PPU_GS_PALETA_NORMAL || t->bpp != 2) continue;
      const uint16_t *w = t->extra ? &g_smw_extra_font[t->fonte * 8u] : &p->vram[t->fonte];
      unsigned c1 = 0, c2 = 0, c3b = 0;
      for (unsigned r = 0; r < 8u; ++r) {
        const unsigned lo = w[r] & 0xffu, hi = (w[r] >> 8) & 0xffu;
        c1 |= lo & ~hi; c2 |= ~lo & hi; c3b |= lo & hi;
      }
      const unsigned base = t->paleta & 28u;
      if (c1 & 0xffu) usadas |= 1u << (base + 1u);
      if (c2 & 0xffu) usadas |= 1u << (base + 2u);
      if (c3b & 0xffu) usadas |= 1u << (base + 3u);
    }
    /* A faixa fecha com a PPU na linha seguinte (revisão de 05/12/2026, ChatGPT e Gemini): com o
       mesmo estado da faixa, a paleta do desenhador (com o cache dele); senão, a da cópia de
       quando ela abriu. PpuGsCamada3SempreCopia (testes): sempre a da cópia. */
    const bool igual = !PpuGsCamada3SempreCopia && p->cgramVersao == k->cgramVersao &&
                       p->fixedColor == G.c3_fixa && (p->cgadsub & 0xc0u) == G.c3_controle &&
                       PPU_brightness(p) == G.c3_brilho && p->lastBrightnessMult == G.c3_brilho;
    for (unsigned i = 0; i < 32u && c3.n < 24u; ++i)
      if (usadas & (1u << i)) {
        c3.indice[c3.n] = (uint8_t)i;
        if (igual) {
          c3.paleta[c3.n] = PpuGsPaletaCamada3(p, i);
        } else {
          PpuGsPaletaCamada3De(G.c3_cgram, G.c3_fixa, G.c3_controle, G.c3_brilho, i, G.c3pal[c3.n]);
          c3.paleta[c3.n] = G.c3pal[c3.n];
        }
        c3.n++;
      }
    G.info.cores_camada3 += c3.n;
  }
  G.info.t_tiles += agora() - t0;
  const uint32_t fundo = apagada ? 0 : k->mistura == MISTURA_SECUNDARIA ? G.fundo[0]
                                     : k->mistura == MISTURA_FIXA ? G.cor_fixa : G.normal[0];
  G.alvo->faixa(G.alvo->ctx, p, G.y0, G.y1, fundo, apagada, G.normal,
                k->mistura == MISTURA_SECUNDARIA ? G.fundo : NULL, k->mistura_bg ? G.fixa : NULL, G.tiles, G.n,
                (jan.n || jan.sem_mistura) ? &jan : NULL, c3.n ? &c3 : NULL);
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
  static Linha L;
  if (!analisa(p, &L)) {
    if (PpuGsAoSoft) PpuGsAoSoft(p, y);
    fecha_faixa(p);
    G.soft[y] = 1;
    G.info.linhas_soft++;
    G.info.motivos[L.motivo < PPU_GS_MOTIVOS ? L.motivo : 0]++;
    G.info.ult_modo = p->bgmode, G.info.ult_tm = p->screenEnabled[0], G.info.ult_ts = p->screenEnabled[1];
    G.info.ult_tmw = p->screenWindowed[0], G.info.ult_tsw = p->screenWindowed[1];
    G.info.ult_cgwsel = p->cgwsel, G.info.ult_cgadsub = p->cgadsub, G.info.ult_mosaico = p->mosaic;
    G.info.ult_janelas = (uint32_t)p->windowsel & 0xffffffu;
    return false;
  }
  G.info.linhas_gs++;
  Chave k;
  chave_da_linha(p, &L, &k);
  if (!G.aberta || G.y1 + 1u != y || memcmp(&k, &G.chave, sizeof(k)) != 0) {
    fecha_faixa(p);
    G.aberta = true;
    G.y0 = y;
    G.chave = k;
    G.mascaras = false;
    if (!(k.inidisp & 0x80u)) {
      memcpy(G.normal, PpuGsPaleta(p), sizeof(G.normal));
      if (k.mistura == MISTURA_SECUNDARIA || (k.mistura == MISTURA_FIXA && k.addsub))
        memcpy(G.fundo, PpuGsPaletaFundo(p), sizeof(G.fundo));
      /* fundo com a cor fixa: com a tela secundária somada (vazia), o índice 0 da paleta
         pré-misturada; sem ela, a mistura com metade (o caminho geral do desenhador) */
      if (k.mistura == MISTURA_FIXA)
        G.cor_fixa = k.addsub ? G.fundo[0]
                              : PpuGsMistura(p, p->cgram[0], p->fixedColor, (p->cgadsub & 0x40u) != 0,
                                             (p->cgadsub & 0x80u) != 0);
      /* camadas BG com a cor fixa: o caminho geral do PpuDrawWholeLine (com a secundária
         somada e vazia, a cor fixa sem metade; sem ela, com metade) */
      if (k.mistura_bg) {
        const bool half = (p->cgadsub & 0x40u) && !k.addsub, menos = (p->cgadsub & 0x80u) != 0;
        for (unsigned i = 0; i < 256u; ++i) G.fixa[i] = PpuGsMistura(p, p->cgram[i], p->fixedColor, half, menos);
      }
      /* camada 3 com a secundária: as cores dela só se sabem ao fechar a faixa (os tiles);
         guarda o estado de agora */
      if (k.mistura_bg3) {
        memcpy(G.c3_cgram, p->cgram, sizeof(G.c3_cgram));
        G.c3_fixa = p->fixedColor;
        G.c3_controle = p->cgadsub & 0xc0u;
        G.c3_brilho = PPU_brightness(p);
      }
    }
  }
  G.y1 = y;
  /* máscaras da faixa só quando alguma linha dela tem (revisão 1: sem gravar 7 x 32
     bytes por linha nas faixas sem janela); a primeira zera as linhas de antes */
  /* a janela dos OBJ tira pontos sem passar pelas classes (revisão 2: conta no medidor) */
  const bool janela_obj = (L.escritas & (1u << M_OBJ)) && !mascara_vazia(L.m[M_OBJ]);
  if (L.mascaras || janela_obj) G.info.linhas_janela++;
  if (L.mascaras) {
    if (!G.mascaras) {
      for (unsigned s = 0; s < M_OBJ; ++s)
        for (unsigned yy = G.y0; yy < y; ++yy) mascara_zera(G.m[s][yy]);
      G.mascaras = true;
    }
    for (unsigned s = 0; s < M_OBJ; ++s) {
      if (L.escritas & (1u << s)) memcpy(G.m[s][y], L.m[s], sizeof(PpuGsMascara));
      else mascara_zera(G.m[s][y]);
    }
  } else if (G.mascaras) {
    for (unsigned s = 0; s < M_OBJ; ++s) mascara_zera(G.m[s][y]);
  }
  /* OBJ da linha: os pontos que o desenhador poria na tela principal */
  if (!(k.inidisp & 0x80u) && (p->screenEnabled[0] & 0x10u) && p->lineHasSprites) {
    const uint32_t t0 = agora();
    /* só as colunas que os OBJ tocaram (ppu_evaluateSprites); no 4:3 a linha tem 256 */
    const int x0 = p->objX0 < 0 ? 0 : p->objX0, x1 = p->objX1 > 256 ? 256 : p->objX1;
    if (x0 < x1) {
      const PpuZbufType *o = p->objBuffer.data + kPpuExtraLeftRight;
      if (janela_obj) {  /* sem os pontos que a janela esconde */
        for (int x = x0; x < x1; ++x) G.obj[x] = bit(L.m[M_OBJ], (unsigned)x) ? 0 : o[x];
        o = G.obj;
      }
      const uint32_t *cor_x = NULL;
      if (L.mistura_obj) {
        /* OBJ das paletas 4-7 (Z terminado em 4) com o ponto da secundária, onde a mistura
           vale: o caminho geral do PpuDrawWholeLine (com a secundária somada, o ponto dela ou
           a cor fixa sem metade; sem ela, a cor fixa com metade) */
        const bool half = (p->cgadsub & 0x40u) != 0, menos = (p->cgadsub & 0x80u) != 0, addsub = (p->cgwsel & 2u) != 0;
        static const PpuGsMascara nada = {0};
        const uint32_t *sem = (L.escritas & (1u << M_SEM_MISTURA)) ? L.m[M_SEM_MISTURA] : nada;
        for (int x = x0; x < x1; ++x) {
          const unsigned v = o[x], i = v & 0xffu;
          if (!i) continue;
          if (((v >> 8) & 0xfu) != 4u || bit(sem, (unsigned)x)) {
            G.obj_cor[x] = G.normal[i];
            continue;
          }
          const unsigned si = addsub ? ponto_secundaria(p, (unsigned)x, y) : 0;
          G.obj_cor[x] = PpuGsMistura(p, p->cgram[i], si ? p->cgram[si] : p->fixedColor,
                                      addsub ? (si && half) : half, menos);
        }
        cor_x = G.obj_cor;
      }
      G.alvo->obj(G.alvo->ctx, y, o, (unsigned)x0, (unsigned)x1, G.normal, cor_x);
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
