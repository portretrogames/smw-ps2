/* kit/src/tema_desenho.h — ver kit/tema.h (0.21.0). Sem tema, o texto e as caixas saem ponto por ponto como nas
 * telas de antes (ajustes.c, abertura.c): a fonte 8x8 do PS2SDK com 6 pontos por letra e as caixas cheias.
 *
 * Não é um .c à parte de propósito: entra no fim do ajustes.c (#include), e o kit_ajustes.o leva as funções
 * kit_tema_*. Os ports que listam os arquivos do kit um a um (Makefile do Tekken, CMake do SOTN, script do RnRR)
 * continuam compilando sem mudar nada; as telas sempre vão com o ajustes.c. Só o ajustes.c inclui isto. */
#include "kit/tema.h"
#include <stddef.h>
#include <string.h>

static KitTema tm;  /* o tema atual (cópia) */
static int tm_ok;

void kit_tema_padrao(KitTema *t)
{
  memset(t, 0, sizeof *t);
  t->destaque = 0xF2C14E, t->texto = 0xC8D0F0, t->texto_forte = 0xFFFFFF, t->rotulo = 0xA9C8FF;
  t->apagado = 0x8890B0, t->aviso = 0xFF9A4A, t->caixa = 0x080C26, t->borda = 0x34407A;
  t->marcado_fundo = 0x3A2A08, t->linha_marcada = 0x2A2410, t->moldura = 0xC8962E, t->moldura_escura = 0x7A5A1C;
  t->link = 0x9FE0FF, t->caixa_estilo = KIT_CAIXA_LINHA, t->caixa_opaca = 256, t->letra_espaco = 1;
  t->icone_ritmo = 8;
}

void kit_tema(const KitTema *t)
{
  if (!t) { tm_ok = 0; return; }
  tm = *t;
  if (tm.caixa_opaca < 0) tm.caixa_opaca = 0;
  if (tm.caixa_opaca > 256) tm.caixa_opaca = 256;
  if (tm.escurece < 0) tm.escurece = 0;
  if (tm.escurece > 256) tm.escurece = 256;
  if (tm.letra_espaco < 0) tm.letra_espaco = 0;
  if (tm.letra_espaco > 8) tm.letra_espaco = 8;
  if (tm.icone_ritmo <= 0) tm.icone_ritmo = 8;
  if (tm.icone_w < 1 || tm.icone_w > 16 || tm.icone_h < 1 || tm.icone_h > 16 || tm.icone_quadros < 1)
    tm.icone = NULL;
  if (!tm.icone) tm.icone_w = tm.icone_h = tm.icone_quadros = 0;  /* as telas usam as medidas para posicionar */
  tm_ok = 1;
}

const KitTema *kit_tema_atual(void)
{
  static KitTema padrao;
  static int padrao_ok;
  if (tm_ok) return &tm;
  if (!padrao_ok) kit_tema_padrao(&padrao), padrao_ok = 1;
  return &padrao;
}

static void tm_fill(uint32_t *px, int w, int h, int x, int y, int fw, int fh, uint32_t rgb)
{
  for (int j = y; j < y + fh; j++)
    if ((unsigned)j < (unsigned)h)
      for (int i = x; i < x + fw; i++)
        if ((unsigned)i < (unsigned)w) px[j * w + i] = rgb;
}

/* por cima com transparência a (0..256), a mesma conta do tm_mistura() das telas */
static void tm_mistura(uint32_t *px, int w, int h, int x, int y, int fw, int fh, uint32_t rgb, int a)
{
  for (int j = y; j < y + fh; j++)
    if ((unsigned)j < (unsigned)h)
      for (int i = x; i < x + fw; i++) {
        if ((unsigned)i >= (unsigned)w) continue;
        uint32_t p = px[j * w + i], out = 0;
        for (int s = 0; s < 24; s += 8) {
          int c = (int)((p >> s) & 255), n = (int)((rgb >> s) & 255);
          out |= (uint32_t)(c + (n - c) * a / 256) << s;
        }
        px[j * w + i] = out;
      }
}

int kit_tema_fundo(uint32_t *px, int w, int h, int frame, int escurece)
{
  if (!tm_ok || !tm.fundo || !tm.fundo(tm.ctx, px, w, h, frame)) return 0;
  if (escurece > 0) tm_mistura(px, w, h, 0, 0, w, h, 0x000000, escurece > 256 ? 256 : escurece);
  return 1;
}

/* ---- texto ---- */
/* Próxima letra: o código da fonte do PS2SDK (os acentos do português ficam na metade de cima dela, MSX; o
   mesmo mapa de antes) e o código Latin-1 para a fonte do jogo. */
static int tm_proxima(const char **p, unsigned *latin1)
{
  static const unsigned char tabela[][2] = {
      {0xA1, 0xA0}, {0xA0, 0x85}, {0xA2, 0x83}, {0xA3, 0xB1}, {0xA7, 0x87}, {0xA9, 0x82},
      {0xAA, 0x88}, {0xAD, 0xA1}, {0xB3, 0xA2}, {0xB4, 0x93}, {0xB5, 0xB5}, {0xBA, 0xA3},
      {0xBC, 0x81}, {0x87, 0x80}, {0x89, 0x90}, {0x83, 0xB0}, {0x95, 0xB4}};
  const unsigned char *s = (const unsigned char *)*p;
  int c = *s++;
  *latin1 = (unsigned)c;
  if (c == 0xC3 && *s) {
    int u = *s++;
    *latin1 = u >= 0x80 && u <= 0xBF ? (unsigned)u + 0x40u : (unsigned)'?';  /* só C3 80..BF é Latin-1 */
    c = '?';
    for (size_t i = 0; i < sizeof(tabela) / sizeof(tabela[0]); i++)
      if (tabela[i][0] == u) c = tabela[i][1];
  }
  *p = (const char *)s;
  return c;
}

/* A letra do jogo (1) ou nada (0, vai a do PS2SDK). */
static int tm_letra_jogo(unsigned c, KitLetra *g)
{
  if (!tm_ok || !tm.letra) return 0;
  memset(g, 0, sizeof *g);
  if (!tm.letra(tm.ctx, c, g)) return 0;
  if (g->larg < 1) g->larg = 1;
  if (g->larg > 16) g->larg = 16;
  if (g->alt < 1) g->alt = 1;
  if (g->alt > 16) g->alt = 16;
  return 1;
}

int kit_tema_avanco(const char **s, int escala)
{
  unsigned l;
  KitLetra g;
  if (!s || !*s || !**s) return 0;
  tm_proxima(s, &l);
  return tm_letra_jogo(l, &g) ? (g.larg + tm.letra_espaco) * escala : 6 * escala;
}

int kit_tema_largura(const unsigned char *msx, const char *s, int escala)
{
  (void)msx;
  int n = 0, ultimo = 0;
  while (*s) {
    unsigned l;
    KitLetra g;
    tm_proxima(&s, &l);
    if (tm_letra_jogo(l, &g)) n += (g.larg + tm.letra_espaco) * escala, ultimo = tm.letra_espaco * escala;
    else n += 6 * escala, ultimo = escala;
  }
  return n ? n - ultimo : 0;
}

int kit_tema_texto(uint32_t *px, int w, int h, const unsigned char *msx, int x, int y, const char *s,
                   uint32_t rgb, int escala)
{
  const int x0 = x;
  while (*s) {
    unsigned l;
    KitLetra g;
    int c = tm_proxima(&s, &l);
    if (tm_letra_jogo(l, &g)) {
      for (int r = 0; r < g.alt; r++)
        for (int k = 0; k < g.larg; k++)
          if (g.linhas[r] & (0x8000u >> k)) tm_fill(px, w, h, x + k * escala, y + r * escala, escala, escala, rgb);
      x += (g.larg + tm.letra_espaco) * escala;
    } else {
      const unsigned char *gl = msx + c * 8;
      for (int r = 0; r < 8; r++)
        for (int k = 0; k < 6; k++)
          if (gl[r] & (0x80 >> k)) tm_fill(px, w, h, x + k * escala, y + r * escala, escala, escala, rgb);
      x += 6 * escala;
    }
  }
  return x - x0;
}

/* ---- caixas, ícone, transição ---- */
void kit_tema_caixa(uint32_t *px, int w, int h, int x, int y, int cw, int ch, int b, uint32_t cor, uint32_t fundo)
{
  const KitTema *t = kit_tema_atual();
  if (t->caixa_opaca >= 256) tm_fill(px, w, h, x, y, cw, ch, fundo);
  else if (t->caixa_opaca > 0) tm_mistura(px, w, h, x, y, cw, ch, fundo, t->caixa_opaca);
  if (t->caixa_estilo == KIT_CAIXA_DUPLA) {
    b = 2;
    if (cw > 8 && ch > 8) {
      uint32_t dentro = (cor >> 1) & 0x7F7F7Fu;
      tm_fill(px, w, h, x + 3, y + 3, cw - 6, 1, dentro), tm_fill(px, w, h, x + 3, y + ch - 4, cw - 6, 1, dentro);
      tm_fill(px, w, h, x + 3, y + 3, 1, ch - 6, dentro), tm_fill(px, w, h, x + cw - 4, y + 3, 1, ch - 6, dentro);
    }
  }
  tm_fill(px, w, h, x, y, cw, b, cor), tm_fill(px, w, h, x, y + ch - b, cw, b, cor);
  tm_fill(px, w, h, x, y, b, ch, cor), tm_fill(px, w, h, x + cw - b, y, b, ch, cor);
}

void kit_tema_icone(uint32_t *px, int w, int h, int x, int y, int frame)
{
  if (!tm_ok || !tm.icone) return;
  int q = (int)(((unsigned)frame / (unsigned)tm.icone_ritmo) % (unsigned)tm.icone_quadros);
  const uint32_t *m = tm.icone + (size_t)q * tm.icone_w * tm.icone_h;
  for (int j = 0; j < tm.icone_h; j++)
    for (int i = 0; i < tm.icone_w; i++) {
      uint32_t p = m[j * tm.icone_w + i] & 0xFFFFFFu;
      if (p && (unsigned)(x + i) < (unsigned)w && (unsigned)(y + j) < (unsigned)h) px[(y + j) * w + x + i] = p;
    }
}

void kit_tema_iris(uint32_t *px, int w, int h, int r)
{
  if (r < 0) r = 0;
  if (r > 4096) r = 4096;
  const int cx = w / 2, cy = h / 2;
  const long r2 = (long)r * r;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      long dx = x - cx, dy = y - cy;
      if (dx * dx + dy * dy > r2) px[y * w + x] = 0;
    }
}
