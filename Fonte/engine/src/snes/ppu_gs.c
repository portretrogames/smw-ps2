/* Desenho da PPU pelo GS: faixas de linhas, tiles, planos e OBJ por linha (veja ppu_gs.h). */
#include "ppu_gs.h"

#include <stddef.h>
#include "../ptbr.h"
#include <string.h>

_Static_assert(PPU_GS_X0 <= kPpuExtraLeftRight, "colunas extras do plano fora do objBuffer");
_Static_assert(PPU_GS_COLUNAS - PPU_GS_X0 >= 256 + PPU_GS_X0, "plano sem as colunas da direita");

/* Estado da PPU que vale para uma faixa inteira (linhas seguidas iguais nisto). As
   bordas das janelas não entram: as máscaras de cada linha ficam em G.m. As camadas que
   vão por plano (modo 7 e mosaico) também não levam rolagem nem mapa: as linhas do plano
   já saem prontas, uma por linha. */
typedef struct Chave {
  uint8_t inidisp, bgmode, main, sub, mistura, cgadsub_alto, addsub, mistura_bg, mistura_bg3, planos;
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

/* Chave.planos: bits 0-1 = camadas 1 e 2 por plano (mosaico); PLANO_MODO7 = camada 1 do modo 7 */
enum { PLANO_MODO7 = 0x80 };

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
  uint8_t planos;           /* Chave.planos */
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
  PpuZbufType obj[PPU_GS_COLUNAS];     /* OBJ da linha sem os pontos que a janela esconde (x + X0) */
  uint32_t obj_cor[PPU_GS_COLUNAS];    /* cor de cada ponto de OBJ, com a mistura (mistura_obj) */
  PpuGsPlanoLinha plano[PPU_GS_PLANOS][PPU_GS_LINHAS] __attribute__((aligned(16)));
  PpuGsInfo info;
} G;

uint32_t (*PpuGsRelogio)(void);
bool PpuGsCamada3SempreCopia;
bool PpuGsPlanosLigados = true;
void (*PpuGsAoSoft)(const Ppu *ppu, unsigned y);

const PpuGsInfo *PpuGsInfoLe(void) { return &G.info; }

void PpuGsZeraTempos(void) {
  G.info.t_linhas = G.info.t_faixas = G.info.t_tiles = G.info.t_obj = G.info.t_fim = G.info.t_planos = 0;
  G.info.t_m7copia = 0;
}

static inline uint32_t agora(void) { return PpuGsRelogio ? PpuGsRelogio() : 0; }

/* colunas da cena (16:9: as extras da cena; 4:3: 0-255) */
static inline int cena_x0(const Ppu *p) { return -(int)p->extraLeftCur; }
static inline int cena_x1(const Ppu *p) { return 256 + (int)p->extraRightCur; }

/* ---------------------------------------------------------------- máscaras --- */
/* g_fora: as colunas fora da cena (as da linha que o analisa viu por último; a cena não
   muda durante o quadro). Uma máscara "vazia" não esconde nada da cena; "toda" esconde a
   cena toda. */
static PpuGsMascara g_fora;
static inline void mascara_zera(PpuGsMascara m) { memset(m, 0, sizeof(PpuGsMascara)); }
static inline void mascara_cheia(PpuGsMascara m) { memset(m, 0xff, sizeof(PpuGsMascara)); }
static inline bool mascara_vazia(const PpuGsMascara m) {
  uint32_t v = 0;
  for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) v |= m[w] & ~g_fora[w];
  return v == 0;
}
static inline bool mascara_toda(const PpuGsMascara m) {
  uint32_t v = ~0u;
  for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) v &= m[w] | g_fora[w];
  return v == 0xffffffffu;
}
/* colunas a..b da tela (inclusive; podem ser negativas), ou nada se a > b; palavra por
   palavra */
static void mascara_faixa(PpuGsMascara m, int a, int b) {
  a += PPU_GS_X0, b += PPU_GS_X0;
  if (a < 0) a = 0;
  if (b > PPU_GS_COLUNAS - 1) b = PPU_GS_COLUNAS - 1;
  for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) {
    const int lo = (int)w * 32, hi = lo + 31;
    if (a > b || b < lo || a > hi) { m[w] = 0; continue; }
    const unsigned ini = (unsigned)(a > lo ? a - lo : 0), fim = (unsigned)(b < hi ? b - lo : 31);
    m[w] = (fim == 31u ? 0xffffffffu : ((1u << (fim + 1u)) - 1u)) & ~((1u << ini) - 1u);
  }
}
static void calcula_fora(const Ppu *p) {
  mascara_faixa(g_fora, cena_x0(p), cena_x1(p) - 1);
  for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) g_fora[w] = ~g_fora[w];
}

/* As janelas da linha por valor de 4 bits do $2123-$2125 (as bordas são as mesmas para
   todas as camadas): calculadas só quando pedidas. */
typedef struct Janelas {
  const Ppu *p;
  uint16_t feitas;
  PpuGsMascara m[16];
} Janelas;

/* Onde a janela da camada (0-3 BG, 4 OBJ, 5 cor) vale nesta linha, como o
   PpuWindows_Calc do desenhador: cada janela ligada conta se não estiver vazia
   (esquerda <= direita); invertida, conta fora dela (vazia e invertida = a linha toda);
   as duas juntam por "ou". No 16:9, a borda 0 vai até a primeira coluna extra e a 255
   até a última (a camada 3 não tem colunas extras: o alvo a recorta na tela nativa). */
static const uint32_t *janela(Janelas *J, unsigned layer) {
  const Ppu *p = J->p;
  const unsigned f = (unsigned)(GET_WINDOW_FLAGS(p, layer) & 15u);
  uint32_t *m = J->m[f];
  if (J->feitas & (1u << f)) return m;
  J->feitas |= (uint16_t)(1u << f);
  PpuGsMascara t;
  mascara_zera(m);
  const int e = (int)p->extraLeftCur, d = (int)p->extraRightCur;
  if (f & kWindow1Enabled) {
    int l = p->window1left, r = p->window1right;
    if (l <= r) {
      if (l == 0) l = -e;
      if (r == 255) r = 255 + d;
    }
    mascara_faixa(t, l, r);
    for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) m[w] |= (f & kWindow1Inversed) ? ~t[w] : t[w];
  }
  if (f & kWindow2Enabled) {
    int l = p->window2left, r = p->window2right;
    if (l <= r) {
      if (l == 0) l = -e;
      if (r == 255) r = 255 + d;
    }
    mascara_faixa(t, l, r);
    for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) m[w] |= (f & kWindow2Inversed) ? ~t[w] : t[w];
  }
  return m;
}

/* coluna x da tela */
static inline bool bit(const PpuGsMascara m, int x) {
  const unsigned c = (unsigned)(x + PPU_GS_X0);
  return (m[c >> 5] >> (c & 31u)) & 1u;
}

/* as janelas da linha que o analisa calculou (o gs_linha_d usa as da secundária) */
static Janelas g_jan;

/* Índice da CGRAM do ponto x (coluna da tela) da linha y (0-223) da tela secundária (0 =
   nada, fica o fundo), como o PpuDrawBackgrounds do desenhador com sub: os OBJ
   (objBuffer) e as camadas 1-3 (a 3 só na tela nativa), o maior Z, fora das janelas da
   secundária. Só no modo 1, tiles 8x8, sem mosaico na secundária (as regras da linha
   garantem). */
static unsigned ponto_secundaria(const Ppu *p, int x, unsigned y) {
  /* só as camadas que existem no modo (no modo 7, só os OBJ chegam aqui: a camada 1 na
     secundária fica com o software; revisão 2 de 05/12/2026, ChatGPT e Gemini) */
  const unsigned existem = (p->bgmode & 7u) == 7u ? 0x10u : 0x17u;
  const unsigned sub = p->screenEnabled[1] & existem, win = p->screenWindowed[1];
  unsigned melhor = 0, z_melhor = 0x0500;
  if ((sub & 0x10u) && p->lineHasSprites && !((win & 0x10u) && bit(janela(&g_jan, 4), x))) {
    const unsigned v = p->objBuffer.data[kPpuExtraLeftRight + x];
    if (v & 0xffu) melhor = v & 0xffu, z_melhor = v & 0xff00u;
  }
  static const unsigned zhi[3] = {0xC000, 0xB100, 0}, zlo[3] = {0x8000, 0x7100, 0x1200};
  for (unsigned l = 0; l < 3u; ++l) {
    if (!(sub & (1u << l)) || ((win & (1u << l)) && bit(janela(&g_jan, l), x))) continue;
    if (l == 2u && (x < 0 || x > 255)) continue;  /* PpuWindows_Clear: a camada 3 só na nativa */
    const bool four = l < 2u;
    const unsigned sc_reg = p->bgXsc[l], wide = sc_reg & 1u, high = sc_reg & 2u;
    const unsigned mapadr = (sc_reg & 0xfcu) << 8;
    const unsigned base = ((p->bgTileAdr >> (l * 4u)) & 0xfu) << 12;
    const unsigned xx = ((unsigned)x + (p->hScroll[l] & 0x3ffu)) & 511u, yy = (y + 1u + (p->vScroll[l] & 0x3ffu)) & 511u;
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
  L->planos = 0;
  L->mascaras = false;
  L->escritas = 0;
  if (p->inidisp & 0x80u) return true;  /* tela apagada: preto */
  /* os ganchos de tela larga do desenhador original (não usados neste port) */
  if (p->wideTile || p->wideSpan) return L->motivo = PPU_GS_MOTIVO_LARGO, false;
  /* este desenhador só tem os modos 1 e 7 */
  const unsigned modo = p->bgmode & 7u;
  if (modo != 1u && modo != 7u) return L->motivo = PPU_GS_MOTIVO_MODO, false;
  if (modo == 1u && (p->bgmode & 0xf0u)) return L->motivo = PPU_GS_MOTIVO_16X16, false;
  if (p->setini & 0x0fu) return L->motivo = PPU_GS_MOTIVO_HIRES, false;  /* hires, entrelaçado, overscan */
  /* colunas extras além das que o plano e as máscaras têm (revisão 2, Gemini) */
  if (p->extraLeftCur > PPU_GS_X0 || p->extraRightCur > PPU_GS_COLUNAS - PPU_GS_X0 - 256)
    return L->motivo = PPU_GS_MOTIVO_LARGO, false;
  /* modo 7: sem o EXTBG */
  if (modo == 7u && ((p->setini & 0x40u) || !PpuGsPlanosLigados)) return L->motivo = PPU_GS_MOTIVO_MODO, false;
  calcula_fora(p);
  /* as camadas que existem no modo (o modo 7 só tem a camada 1; os bits das outras não
     mudam nenhum ponto do desenhador) */
  const unsigned existem = 0x10u | (modo == 7u ? 1u : 7u);
  const unsigned main = p->screenEnabled[0] & existem, sub = p->screenEnabled[1] & existem;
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
  else if (prevent == 2u) for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) ok[w] = ~cor[w];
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
         (PpuGsPaletaCamada3, veja PpuGsCamada3). Só no modo 1, com o fundo também
         misturado, a mistura em todas as colunas, sem janela escondendo a camada 3 ou a
         secundária na linha, sem a camada 3 na secundária e sem OBJ da secundária na linha. */
      bool ok3 = modo == 1u && (math & 7u) == 4u && (math & 0x20u) && prevent == 0u && !(sub & 4u) &&
                 !((sub & 0x10u) && p->lineHasSprites);
      if (ok3 && (p->screenWindowed[0] & 4u)) ok3 = mascara_vazia(janela(&g_jan, 2));
      for (unsigned l = 0; l < 2u && ok3; ++l)
        if ((sub & (1u << l)) && (p->screenWindowed[1] & (1u << l))) ok3 = mascara_vazia(janela(&g_jan, l));
      if (!ok3) return L->motivo = PPU_GS_MOTIVO_MISTURA, false;
      L->mistura_bg3 = true;
    } else {
      L->mistura_bg = (uint8_t)(math & 7u);
    }
    for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) L->m[M_SEM_MISTURA][w] = ~ok[w];
    L->escritas |= 1u << M_SEM_MISTURA;
    if ((math & 0x10u) && p->lineHasSprites) {
      L->mistura_obj = true;
      if (p->cgwsel & 2u) usadas |= sub;  /* a secundária é lida ponto a ponto */
      /* o ponto_secundaria só sabe ler as camadas do modo 1 (revisão de 05/12/2026, ChatGPT) */
      if (modo == 7u && (p->cgwsel & 2u) && (sub & 1u)) return L->motivo = PPU_GS_MOTIVO_MISTURA, false;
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
            for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) L->m[M_SUB + l][w] = jl[w] | ~ok[w];
          } else {
            for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) L->m[M_SUB + l][w] = ~ok[w];
          }
        }
        /* OBJ da secundária: só se em nenhum ponto com OBJ ele aparecer misturado sem o
           OBJ da principal no mesmo ponto (mesmo objBuffer) */
        if ((sub & 0x10u) && p->lineHasSprites) {
          static PpuGsMascara nada, tudo;
          if (!tudo[0]) mascara_cheia(tudo);
          const uint32_t *js = (p->screenWindowed[1] & 0x10u) ? janela(&g_jan, 4) : nada;
          const uint32_t *jm = !(main & 0x10u) ? tudo : (p->screenWindowed[0] & 0x10u) ? janela(&g_jan, 4) : nada;
          const int x0 = p->objX0 < cena_x0(p) ? cena_x0(p) : p->objX0;
          const int x1 = p->objX1 > cena_x1(p) ? cena_x1(p) : p->objX1;
          const PpuZbufType *o = p->objBuffer.data + kPpuExtraLeftRight;
          for (int x = x0; x < x1; ++x)
            if ((o[x] & 0xffu) && bit(ok, x) && !bit(js, x) && bit(jm, x))
              return L->motivo = PPU_GS_MOTIVO_OBJ_SECUNDARIA, false;
        }
      }
    }
  }
  /* mosaico (12/2026, segunda leva): as camadas 1 e 2 do modo 1 e a camada 1 do modo 7 vão
     por plano (o motor faz cada linha como o desenhador). Ficam com o software: a camada 3
     com mosaico, uma camada com mosaico e janela na linha (o desenhador recomeça o bloco
     na borda da janela), a camada 3 com a secundária (os tiles da secundária) e os OBJ
     misturados ponto a ponto com uma secundária com mosaico. */
  const unsigned mos = (p->mosaic & 0xf0u) ? (p->mosaic & usadas & 0x0fu & (existem & 7u)) : 0u;
  if (mos) {
    if ((mos & 4u) || L->mistura_bg3 || !PpuGsPlanosLigados) return L->motivo = PPU_GS_MOTIVO_MOSAICO, false;
    for (unsigned l = 0; l < 2u; ++l) {
      if (!(mos & (1u << l))) continue;
      for (unsigned s = 0; s < 2u; ++s)
        if ((usadas & (1u << l)) && (p->screenWindowed[s] & (1u << l)) && !mascara_vazia(janela(&g_jan, l)))
          return L->motivo = PPU_GS_MOTIVO_MOSAICO, false;
      if (L->mistura_obj && (sub & (1u << l))) return L->motivo = PPU_GS_MOTIVO_MOSAICO, false;
    }
  }
  if (modo == 7u) L->planos = (usadas & 1u) ? PLANO_MODO7 : 0u;  /* sem a camada 1 na linha: só OBJ */
  else L->planos = (uint8_t)mos;
  for (unsigned l = 0; l < 3u; ++l) {
    if (!(main & (1u << l))) continue;
    const bool jw = (p->screenWindowed[0] & (1u << l)) != 0;
    if (L->mistura_bg & (1u << l)) {
      /* duas passadas da camada: a da paleta da cor fixa onde a mistura vale e a da
         normal nas colunas sem mistura (a janela da camada esconde as duas) */
      static const PpuGsMascara nada = {0};
      const uint32_t *jl = jw ? janela(&g_jan, l) : nada, *sem = L->m[M_SEM_MISTURA];
      for (unsigned w = 0; w < PPU_GS_PALAVRAS; ++w) {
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
  const unsigned existem = (p->bgmode & 7u) == 7u ? 1u : 7u;
  k->bgmode = p->bgmode;
  k->main = p->screenEnabled[0] & existem;
  k->mistura = L->mistura;
  k->mistura_bg = L->mistura_bg;
  k->mistura_bg3 = L->mistura_bg3;
  k->planos = L->planos;
  if (k->mistura || k->mistura_bg) {
    if (k->mistura == MISTURA_SECUNDARIA) k->sub = p->screenEnabled[1] & existem;
    k->fixedColor = p->fixedColor;
    k->cgadsub_alto = p->cgadsub & 0xc0u;
    k->addsub = (p->cgwsel & 2u) != 0;
  }
  if ((p->bgmode & 7u) != 7u) {  /* o modo 7 não tem tiles */
    for (unsigned l = 0; l < 3; ++l) {
      if (k->planos & (1u << l)) continue;  /* camada por plano: a linha já sai pronta */
      k->bgXsc[l] = p->bgXsc[l];
      k->hScroll[l] = p->hScroll[l] & 0x3ffu;
      k->vScroll[l] = p->vScroll[l] & 0x3ffu;
    }
    k->bgTileAdr = p->bgTileAdr;
  }
  k->cgramVersao = p->cgramVersao;
}

/* Z das camadas da tela secundária: a ordem das prioridades da principal, em 0x06-0x0C. */
static uint8_t z_sub(uint8_t z) {
  static const uint8_t ordem[] = {0x12, 0x32, 0x71, 0x80, 0xB1, 0xC0, 0xF2};
  for (unsigned i = 0; i < sizeof(ordem); ++i)
    if (ordem[i] == z) return (uint8_t)(0x06 + i);
  return 0x06;
}

/* ---------------------------------------------------------------- planos --- */
/* Modo 7 no EE (bancada de 05/12/2026: a linha lida direto da VRAM custava ~8 ms por quadro
   na sala do Iggy/Larry, com faltas no cache de dados de 8 KB do EE): as palavras 0-16383 da
   VRAM (o mapa no byte baixo, os pontos dos tiles no byte alto) ficam separadas em dois
   vetores de bytes de 16 KB, refeitos uma vez por quadro só onde a VRAM mudou (a VRAM não
   muda durante o desenho do quadro). */
static struct {
  uint8_t mapa[16384] __attribute__((aligned(64)));
  uint8_t afasta[2048];  /* os dois vetores em conjuntos diferentes do cache de 2 vias do EE */
  uint8_t pix[16384] __attribute__((aligned(64)));
  uint16_t sombra[16384] __attribute__((aligned(16)));
  bool valido, feito_no_quadro;
} M7;

/* No PS2, os pontos dos tiles (16 KB) vão para a scratchpad do EE (16 KB em 0x70000000, um
   ciclo, sem falta de cache; nada mais deste port a usa: o único 0x70000000 do ELF é o ID de
   uma tag de DMA do gsKit), copiados a cada quadro com modo 7. No PC, o próprio vetor. */
#if defined(_EE) && defined(_MIPS_ARCH_R5900)
#define M7_PIX ((const uint8_t *)0x70000000)
#else
#define M7_PIX ((const uint8_t *)M7.pix)
#endif

static void m7_copia_spr(void) {
#if defined(_EE) && defined(_MIPS_ARCH_R5900)
  memcpy((void *)0x70000000, M7.pix, sizeof(M7.pix));
#endif
}

static void m7_atualiza_vetores(const Ppu *p) {
  const uint16_t *v = p->vram;
  if (!M7.valido) {
    for (unsigned i = 0; i < 16384u; ++i) {
      M7.sombra[i] = v[i];
      M7.mapa[i] = (uint8_t)v[i];
      M7.pix[i] = (uint8_t)(v[i] >> 8);
    }
    M7.valido = true;
    return;
  }
  const uint64_t *a = (const uint64_t *)v;
  uint64_t *b = (uint64_t *)M7.sombra;
  for (unsigned q = 0; q < 4096u; ++q) {  /* 4 palavras por vez */
    if (a[q] == b[q]) continue;
    b[q] = a[q];
    for (unsigned k = q * 4u; k < q * 4u + 4u; ++k) {
      M7.mapa[k] = (uint8_t)v[k];
      M7.pix[k] = (uint8_t)(v[k] >> 8);
    }
  }
}

static void m7_atualiza(const Ppu *p) {
  if (M7.feito_no_quadro) return;
  M7.feito_no_quadro = true;
  const uint32_t t0 = agora();
  m7_atualiza_vetores(p);
  m7_copia_spr();
  G.info.t_m7copia += agora() - t0;
}

/* Linha y (0-223) da camada 1 do modo 7 no plano 0, como o PpuDrawBackground_mode7 do
   desenhador (as colunas da cena, sem janela; com mosaico, o bloco recomeça na primeira
   coluna da cena): o índice da CGRAM de cada ponto, 0 = nada. */
static void plano_modo7(const Ppu *ppu, unsigned y) {
  uint8_t *d = G.plano[0][y] + PPU_GS_X0;  /* d[x], x = coluna da tela */
  memset(G.plano[0][y], 0, sizeof(PpuGsPlanoLinha));
  unsigned line = y + 1u;  /* o desenhador recebe a linha do ppu_runLine (1-224) */
  int hScroll = ((int16_t)(ppu->m7matrix[6] << 3)) >> 3;
  int vScroll = ((int16_t)(ppu->m7matrix[7] << 3)) >> 3;
  int xCenter = ((int16_t)(ppu->m7matrix[4] << 3)) >> 3;
  int yCenter = ((int16_t)(ppu->m7matrix[5] << 3)) >> 3;
  int clippedH = hScroll - xCenter;
  int clippedV = vScroll - yCenter;
  clippedH = (clippedH & 0x2000) ? (clippedH | ~1023) : (clippedH & 1023);
  clippedV = (clippedV & 0x2000) ? (clippedV | ~1023) : (clippedV & 1023);
  /* O desenhador usa o caminho do mosaico só pelo bit da camada 1, e o jogo deixa os bits das
     camadas 1 e 2 ligados com tamanho 1 depois de cada transição ($2106 = tamanho | 3): com
     tamanho 1 os blocos têm um ponto e a linha é ela mesma (mosaicModulo[i] = i), o mesmo
     resultado do caminho sem mosaico, que é o rápido (bancada de 05/12/2026: ~35 ciclos por
     ponto pelo caminho do mosaico, com um memset por ponto) */
  const bool mosaic_enabled = PPU_mosaicEnabled(ppu, 0) != 0 && PPU_mosaicSize(ppu) > 1;
  if (mosaic_enabled) line = ppu->mosaicModulo[line];
  uint32_t ry = PPU_m7yFlip(ppu) ? 255 - line : line;
  uint32_t m7startX = (ppu->m7matrix[0] * clippedH & ~63) + (ppu->m7matrix[1] * ry & ~63) +
    (ppu->m7matrix[1] * clippedV & ~63) + (xCenter << 8);
  uint32_t m7startY = (ppu->m7matrix[2] * clippedH & ~63) + (ppu->m7matrix[3] * ry & ~63) +
    (ppu->m7matrix[3] * clippedV & ~63) + (yCenter << 8);
  const int xa = cena_x0(ppu), xb = cena_x1(ppu);
  uint32_t rx = PPU_m7xFlip(ppu) ? (uint32_t)(255 - xa) : (uint32_t)xa;
  uint32_t xpos = m7startX + ppu->m7matrix[0] * rx;
  uint32_t ypos = m7startY + ppu->m7matrix[2] * rx;
  uint32_t dx = PPU_m7xFlip(ppu) ? -ppu->m7matrix[0] : ppu->m7matrix[0];
  uint32_t dy = PPU_m7xFlip(ppu) ? -ppu->m7matrix[2] : ppu->m7matrix[2];
  uint32_t outside_value = PPU_m7largeField(ppu) ? 0x3ffff : 0xffffffff;
  bool char_fill = PPU_m7charFill(ppu);
  m7_atualiza(ppu);
  const uint8_t *mapa = M7.mapa, *pix = M7_PIX;
  /* (os índices do desenhador, com os bytes já separados:
       (ypos >> 11 & 0x7f) * 128 + (xpos >> 11 & 0x7f) e tile * 64 + (ypos >> 8 & 7) * 8 + (xpos >> 8 & 7)) */
#define M7_TILE() mapa[((ypos >> 4) & 0x3f80u) | ((xpos >> 11) & 0x7fu)]
#define M7_PONTO(t) pix[((unsigned)(t) << 6) | ((ypos >> 5) & 0x38u) | ((xpos >> 8) & 7u)]
  if (mosaic_enabled) {
    const int size = PPU_mosaicSize(ppu);
    /* PpuMosaicPhase da primeira coluna (também negativa) */
    int w = size - (xa >= 0 ? xa - ppu->mosaicModulo[xa] : ((xa % size) + size) % size);
    for (int x = xa; x < xb; w = size) {
      if (w > xb - x) w = xb - x;
      unsigned tile;
      bool tem = true;
      if ((uint32_t)(xpos | ypos) > outside_value) {
        if (!char_fill) tem = false;
        tile = 0;
      } else {
        tile = M7_TILE();
      }
      if (tem) {
        const uint8_t pixel = M7_PONTO(tile);
        if (pixel) memset(d + x, pixel, (size_t)w);
      }
      xpos += dx * (uint32_t)w, ypos += dy * (uint32_t)w, x += w;
    }
  } else if (dy == 0 && dx == 256u && (uint32_t)ypos <= outside_value) {
    /* Sem giro e sem escala (a luta do Bowser quase toda): a linha é uma fileira de texels, um por
       ponto; os pontos de cada tile saem de uma vez (até 8 seguidos no vetor dos pontos). Fora do
       campo grande (no começo ou no fim da linha), ponto a ponto como no desenhador. */
    const uint8_t *fileira = mapa + ((ypos >> 4) & 0x3f80u);
    const unsigned rsel = (ypos >> 5) & 0x38u;
    for (int x = xa; x < xb;) {
      const unsigned fase = (xpos >> 8) & 7u;
      int n = 8 - (int)fase;
      if (n > xb - x) n = xb - x;
      const uint32_t ultimo = xpos + 256u * (uint32_t)(n - 1);
      if (xpos <= outside_value && ultimo <= outside_value && ultimo >= xpos) {
        const uint8_t *src = pix + (((unsigned)fileira[(xpos >> 11) & 0x7fu]) << 6) + rsel + fase;
        for (int k = 0; k < n; ++k) d[x + k] = src[k];
        x += n, xpos += 256u * (uint32_t)n;
      } else {  /* um ponto (o campo grande acaba neste tile) */
        if ((uint32_t)(xpos | ypos) > outside_value) { if (char_fill) d[x] = M7_PONTO(0); }
        else d[x] = M7_PONTO(M7_TILE());
        ++x, xpos += 256u;
      }
    }
  } else {
    /* um ponto, com o teste do campo grande (sem ele, outside_value = 0xffffffff e nada fica fora) */
#define M7_UM(dest) do { \
    if ((uint32_t)(xpos | ypos) > outside_value) { if (char_fill) (dest) = M7_PONTO(0); } \
    else (dest) = M7_PONTO(M7_TILE()); \
  } while (0)
    int x = xa;
    /* até a coluna alinhada de 4 em 4 (a linha do plano é alinhada a 16) */
    const int x_ini = x;
    unsigned long rapido = 0;
    for (; x < xb && ((x + PPU_GS_X0) & 3); ++x, xpos += dx, ypos += dy) M7_UM(d[x]);
    /* 4 pontos por volta (bancada de 05/12/2026: 6,9 ms por quadro no Iggy/Larry, ~40 ciclos por
       ponto): as contas dos 4 se intercalam e saem numa palavra só; o mesmo resultado ponto a ponto */
    const uint32_t dx2 = dx * 2u, dy2 = dy * 2u, dx3 = dx * 3u, dy3 = dy * 3u, dx4 = dx * 4u, dy4 = dy * 4u;
    for (; x + 4 <= xb; x += 4, xpos += dx4, ypos += dy4) {
      const uint32_t x0 = xpos, y0 = ypos, x1 = xpos + dx, y1 = ypos + dy;
      const uint32_t x2 = xpos + dx2, y2 = ypos + dy2, x3 = xpos + dx3, y3 = ypos + dy3;
      if ((uint32_t)(x0 | y0 | x1 | y1 | x2 | y2 | x3 | y3) <= outside_value) {
        const unsigned t0 = mapa[((y0 >> 4) & 0x3f80u) | ((x0 >> 11) & 0x7fu)];
        const unsigned t1 = mapa[((y1 >> 4) & 0x3f80u) | ((x1 >> 11) & 0x7fu)];
        const unsigned t2 = mapa[((y2 >> 4) & 0x3f80u) | ((x2 >> 11) & 0x7fu)];
        const unsigned t3 = mapa[((y3 >> 4) & 0x3f80u) | ((x3 >> 11) & 0x7fu)];
        const uint32_t p0 = pix[(t0 << 6) | ((y0 >> 5) & 0x38u) | ((x0 >> 8) & 7u)];
        const uint32_t p1 = pix[(t1 << 6) | ((y1 >> 5) & 0x38u) | ((x1 >> 8) & 7u)];
        const uint32_t p2 = pix[(t2 << 6) | ((y2 >> 5) & 0x38u) | ((x2 >> 8) & 7u)];
        const uint32_t p3 = pix[(t3 << 6) | ((y3 >> 5) & 0x38u) | ((x3 >> 8) & 7u)];
        *(uint32_t *)(d + x) = p0 | (p1 << 8) | (p2 << 16) | (p3 << 24);  /* little endian */
        rapido += 4;
      } else {
        const uint32_t sx = xpos, sy = ypos;
        for (unsigned k = 0; k < 4u; ++k, xpos += dx, ypos += dy) M7_UM(d[x + (int)k]);
        xpos = sx, ypos = sy;  /* a volta soma os 4 passos */
      }
    }
    for (; x < xb; ++x, xpos += dx, ypos += dy) M7_UM(d[x]);
    G.info.m7_rapido += rapido;
    G.info.m7_lento += (unsigned long)(xb - x_ini) - rapido;
#undef M7_UM
  }
#undef M7_TILE
#undef M7_PONTO
}

/* Linha y (0-223) da camada l (0 ou 1, 4 bpp) com mosaico no plano l, como o
   PpuDrawBackground_4bpp_mosaic do desenhador, nas colunas da cena e sem janela: o índice
   da CGRAM (paleta*16 + cor) com o bit 7 = prioridade do tile, 0 = nada. */
static void plano_mosaico(const Ppu *ppu, unsigned layer, unsigned y) {
#define GET_PIXEL() pixel = (bits) & 1 | (bits >> 7) & 2 | (bits >> 14) & 4 | (bits >> 21) & 8
#define GET_PIXEL_HFLIP() pixel = (bits >> 7) & 1 | (bits >> 14) & 2 | (bits >> 21) & 4 | (bits >> 28) & 8
#define READ_BITS(ta, tile) (addr = &ppu->vram[((ta) + (tile) * 16) & 0x7fff], addr[0] | addr[8] << 16)
  uint8_t *linha = G.plano[layer][y];
  memset(linha, 0, sizeof(PpuGsPlanoLinha));
  unsigned yy = ppu->mosaicModulo[y + 1u] + ppu->vScroll[layer];
  int sc_offs = PPU_bgTilemapAdr(ppu, layer) + (((yy >> 3) & 0x1f) << 5);
  if ((yy & 0x100) && PPU_bgTilemapHigher(ppu, layer))
    sc_offs += PPU_bgTilemapWider(ppu, layer) ? 0x800 : 0x400;
  const uint16_t *tps[2] = {
    &ppu->vram[sc_offs & 0x7fff],
    &ppu->vram[sc_offs + (PPU_bgTilemapWider(ppu, layer) ? 0x400 : 0) & 0x7fff]
  };
  int tileadr = PPU_bgTileAdr(ppu, layer), pixel;
  int tileadr1 = tileadr + 7 - (yy & 0x7), tileadr0 = tileadr + (yy & 0x7);
  const uint16_t *addr;
  const int sx = cena_x0(ppu), fim = cena_x1(ppu);
  uint8_t *dst = linha + PPU_GS_X0 + sx, *dst_end = linha + PPU_GS_X0 + fim;
  unsigned x = (unsigned)(sx + ppu->hScroll[layer]);
  const uint16_t *tp = tps[x >> 8 & 1] + ((x >> 3) & 0x1f);
  const uint16_t *tp_last = tps[x >> 8 & 1] + 31, *tp_next = tps[(x >> 8 & 1) ^ 1];
  x &= 7;
  const int mosaic_size = PPU_mosaicSize(ppu);
  /* PpuMosaicPhase (também para x negativo) */
  int fase = sx >= 0 ? sx - ppu->mosaicModulo[sx] : ((sx % mosaic_size) + mosaic_size) % mosaic_size;
  int w = mosaic_size - fase;
  do {
    if (w > dst_end - dst) w = (int)(dst_end - dst);
    uint32_t tile = *tp;
    int ta = (tile & 0x8000) ? tileadr1 : tileadr0;
    uint32_t bits = READ_BITS(ta, tile & 0x3ff);
    if (tile & 0x4000) bits >>= x, GET_PIXEL(); else bits <<= x, GET_PIXEL_HFLIP();
    if (pixel) {
      const unsigned v = (unsigned)(pixel + ((tile & 0x1c00) >> 6)) | ((tile & 0x2000) ? 0x80u : 0u);
      memset(dst, (int)v, (size_t)w);
    }
    dst += w, x += (unsigned)w;
    for (; x >= 8; x -= 8) {
      if (tp != tp_last) {
        tp++;
      } else {
        const uint16_t *half = tp_next;
        tp_next = tp_last - 31;
        tp_last = half + 31;
        tp = half;
      }
    }
    w = mosaic_size;
  } while (dst_end - dst != 0);
#undef READ_BITS
#undef GET_PIXEL
#undef GET_PIXEL_HFLIP
}

/* Os tiles da camada l (0-2) que cobrem as linhas y0..y1 da tela (0-223) e as colunas x0..x1-1,
   com o estado da chave. A linha y da tela usa a linha y + 1 + vScroll do mapa (ppu_runLine). */
static void tiles_camada(const Ppu *p, const Chave *k, unsigned l, unsigned y0, unsigned y1, int x0, int x1,
                         uint8_t zhi, uint8_t zlo, uint8_t tipo, uint8_t classe) {
  const bool four = l < 2;
  const unsigned sc_reg = k->bgXsc[l], wide = sc_reg & 1u, high = sc_reg & 2u;
  const unsigned mapadr = (sc_reg & 0xfcu) << 8;
  const unsigned base = ((k->bgTileAdr >> (l * 4)) & 0xfu) << 12;
  const int hs = k->hScroll[l], vs = k->vScroll[l];
  const int r0 = ((int)y0 + 1 + vs) >> 3, r1 = ((int)y1 + 1 + vs) >> 3;
  const int c0 = (hs + x0) >> 3, c1 = (hs + x1 - 1) >> 3;  /* >> de negativo: para baixo (gcc) */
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

static void passada_plano(PpuGsPlanos *pl, uint8_t plano, bool modo7, uint8_t tipo, uint8_t zh, uint8_t zl,
                          uint8_t classe, int x0, int x1) {
  if (pl->n >= PPU_GS_PASSADAS) return;
  PpuGsPlano *q = &pl->p[pl->n++];
  q->plano = plano, q->modo7 = modo7, q->tipo = tipo, q->z_lo = zl, q->z_hi = zh, q->classe = classe;
  q->x0 = (int16_t)x0, q->x1 = (int16_t)x1;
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
  static PpuGsPlanos pl;
  pl.n = 0;
  pl.linhas[0] = G.plano[0];
  pl.linhas[1] = G.plano[1];
  if (!apagada) {
    const uint8_t bg3hi = (k->bgmode & 8u) ? 0xF2 : 0x32;
    static const uint8_t hi[3] = {0xC0, 0xB1, 0}, lo[3] = {0x80, 0x71, 0x12};
    const int xa = cena_x0(p), xb = cena_x1(p);
    for (unsigned l = 0; l < 3; ++l) {
      const bool modo7 = (k->planos & PLANO_MODO7) != 0;
      if (modo7 && l) break;
      const uint8_t zh = modo7 ? 0x50 : l == 2 ? bg3hi : hi[l], zl = modo7 ? 0x50 : lo[l];
      /* (o modo 7 também nas colunas da cena: o PpuWindows_Clear da camada 1) */
      /* a camada 3 só na tela nativa (PpuWindows_Clear) */
      const int x0 = l == 2 ? 0 : xa, x1 = l == 2 ? 256 : xb;
      const bool plano = modo7 || (k->planos & (1u << l));
      if ((k->main & (1u << l)) && !escondida[l]) {
        if (plano) passada_plano(&pl, (uint8_t)l, modo7, PPU_GS_PALETA_NORMAL, zh, zl, classe[l], x0, x1);
        else tiles_camada(p, k, l, G.y0, G.y1, x0, x1, zh, zl, PPU_GS_PALETA_NORMAL, classe[l]);
      }
      if ((k->main & (1u << l)) && (k->mistura_bg & (1u << l))) {
        if (plano) passada_plano(&pl, (uint8_t)l, modo7, PPU_GS_PALETA_FIXA, zh, zl, classe[M_FIXA + l], x0, x1);
        else tiles_camada(p, k, l, G.y0, G.y1, x0, x1, zh, zl, PPU_GS_PALETA_FIXA, classe[M_FIXA + l]);
      }
      if (k->mistura == MISTURA_SECUNDARIA && (k->sub & (1u << l))) {
        if (plano)
          passada_plano(&pl, (uint8_t)l, modo7, PPU_GS_PALETA_FUNDO, z_sub(zh), z_sub(zl), classe[M_SUB + l], x0, x1);
        else
          tiles_camada(p, k, l, G.y0, G.y1, x0, x1, z_sub(zh), z_sub(zl), PPU_GS_PALETA_FUNDO, classe[M_SUB + l]);
      }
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
                (jan.n || jan.sem_mistura) ? &jan : NULL, c3.n ? &c3 : NULL, pl.n ? &pl : NULL);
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
    M7.feito_no_quadro = false;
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
  /* os planos desta linha, com os registros dela */
  if (!(k.inidisp & 0x80u) && L.planos) {
    const uint32_t tp = agora();
    if (L.planos & PLANO_MODO7) plano_modo7(p, y);
    else
      for (unsigned l = 0; l < 2u; ++l)
        if (L.planos & (1u << l)) plano_mosaico(p, l, y);
    G.info.linhas_plano++;
    G.info.t_planos += agora() - tp;
  }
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
    /* só as colunas que os OBJ tocaram (ppu_evaluateSprites), dentro das da cena */
    const int x0 = p->objX0 < cena_x0(p) ? cena_x0(p) : p->objX0;
    const int x1 = p->objX1 > cena_x1(p) ? cena_x1(p) : p->objX1;
    if (x0 < x1) {
      const PpuZbufType *o = p->objBuffer.data + kPpuExtraLeftRight;
      if (janela_obj) {  /* sem os pontos que a janela esconde */
        PpuZbufType *g = G.obj + PPU_GS_X0;
        for (int x = x0; x < x1; ++x) g[x] = bit(L.m[M_OBJ], x) ? 0 : o[x];
        o = g;
      }
      const uint32_t *cor_x = NULL;
      if (L.mistura_obj) {
        /* OBJ das paletas 4-7 (Z terminado em 4) com o ponto da secundária, onde a mistura
           vale: o caminho geral do PpuDrawWholeLine (com a secundária somada, o ponto dela ou
           a cor fixa sem metade; sem ela, a cor fixa com metade) */
        const bool half = (p->cgadsub & 0x40u) != 0, menos = (p->cgadsub & 0x80u) != 0, addsub = (p->cgwsel & 2u) != 0;
        static const PpuGsMascara nada = {0};
        const uint32_t *sem = (L.escritas & (1u << M_SEM_MISTURA)) ? L.m[M_SEM_MISTURA] : nada;
        uint32_t *c = G.obj_cor + PPU_GS_X0;
        for (int x = x0; x < x1; ++x) {
          const unsigned v = o[x], i = v & 0xffu;
          if (!i) continue;
          if (((v >> 8) & 0xfu) != 4u || bit(sem, x)) {
            c[x] = G.normal[i];
            continue;
          }
          const unsigned si = addsub ? ponto_secundaria(p, x, y) : 0;
          c[x] = PpuGsMistura(p, p->cgram[i], si ? p->cgram[si] : p->fixedColor, addsub ? (si && half) : half, menos);
        }
        cor_x = c;
      }
      G.alvo->obj(G.alvo->ctx, y, o, x0, x1, G.normal, cor_x);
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
  M7.valido = false;  /* o motor pode ter sido refeito */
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
