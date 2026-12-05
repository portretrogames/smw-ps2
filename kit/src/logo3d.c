/*
 * logo3d.c — a logomarca da Retrogames em 3D (ver kit/logo3d.h).
 *
 * Como desenha (tudo na CPU, só float, sem malloc):
 *  - A logo é uma placa extrudada: a frente e as costas são a imagem (logo3d_tex), com espessura
 *    2 * ESP texels; a lateral nasce dos texels da borda da silhueta (logo3d_bordas, com a normal).
 *  - Frente/costas: mapeamento inverso. Para cada pixel da caixa da face na tela, acha onde o raio
 *    do olho corta o plano da face (divisão nas pontas de trechos de 16 pixels, linha reta no meio) e lê
 *    a textura. Só uma das duas faces fica virada para o olho em cada quadro.
 *  - 0.18.0 (mais suave): a beira da face é arredondada (chanfro, com normal própria e brilho especular,
 *    por uma tabela de cores feita uma vez por quadro) e a borda é lida em bilinear (4 texels), sem degrau
 *    ao girar; no miolo (4 texels cheios) continua o texel mais perto, que é o caminho rápido.
 *  - Lateral: cada texel de borda vira um segmento na tela, da frente às costas (2 divisões por coluna).
 *  - Um z-buffer (w = (z + D) / D, menor = mais perto) resolve quem fica na frente.
 * Luz vinda de cima, à esquerda e da frente; a lateral fica mais escura que a face, como metal.
 */
#include "kit/logo3d.h"
#include "logo3d_dados.h"
#include <math.h>
#include <stdint.h>

#define ESP 7.0f                       /* meia espessura, em texels (a logo tem 82 de altura) */
#define DIST (2.2f * LOGO3D_TW)        /* distância do olho ao centro, em texels: perspectiva leve */
#define PI_F 3.14159265f
/* luz da face (0.18.0): ambiente + difusa, e o brilho especular que corre pela beira arredondada */
#define LUZ_AMB 0.62f
#define LUZ_DIF 0.50f
#define LUZ_BRILHO 0.55f

#if !defined(LOGO3D_FORMATO) || LOGO3D_FORMATO != 2
#error "logo3d_dados.h antigo: gere de novo com ferramentas/logo3d/gerar_logo3d.py (formato 2, kit 0.18.0)"
#endif

static float zb[KIT_LOGO3D_MAX_PX];

typedef struct { float x, y, z; } v3;

static inline float dot3(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/* cor * k + b (brilho branco, 0..1), saturando */
static inline uint32_t tom_brilho(uint32_t rgb, float k, float b) {
  int bb = (int)(b * 255.0f);
  int r = (int)(((rgb >> 16) & 255) * k) + bb, g = (int)(((rgb >> 8) & 255) * k) + bb, bl = (int)((rgb & 255) * k) + bb;
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (bl > 255) bl = 255;
  if (r < 0) r = 0;
  if (g < 0) g = 0;
  if (bl < 0) bl = 0;
  return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)bl;
}

/* brilho especular (Blinn): e = normal . meio-caminho entre a luz e o olho; e^32 por quadrados */
static inline float brilho(float e) {
  if (e <= 0.0f) return 0.0f;
  e *= e, e *= e, e *= e, e *= e, e *= e;   /* e^32 */
  return LUZ_BRILHO * e;
}

/* texel com borda: fora da textura é vazio */
static inline uint16_t texel(int u, int v) {
  if (u < 0 || v < 0 || u >= LOGO3D_TW || v >= LOGO3D_TH) return 0;
  return logo3d_tex[v][u];
}

/* mistura c sobre o pixel, a = 0..15. 0.18.0: /15 virou * 4370 >> 16 (igual para 0..3825, conferido no
   PC): divisão inteira no EE custa ~37 ciclos e eram 3 por pixel de borda. */
static inline uint32_t mistura15(uint32_t velho, uint32_t c, int a) {
  uint32_t b = 15u - (uint32_t)a, ua = (uint32_t)a;
  uint32_t r = ((((c >> 16) & 255) * ua + ((velho >> 16) & 255) * b) * 4370u) >> 16;
  uint32_t g = ((((c >> 8) & 255) * ua + ((velho >> 8) & 255) * b) * 4370u) >> 16;
  uint32_t bl = (((c & 255) * ua + (velho & 255) * b) * 4370u) >> 16;
  return r << 16 | g << 8 | bl;
}

/* 2^20 / n para n = 1..15 * 256 (a soma dos pesos da leitura bilinear): tabela feita na 1ª chamada, no lugar
   de uma divisão inteira por pixel de borda. Revisão 0.18.0: era 2^16 / n, que perdia até 6% no branco
   (65536 / 3641 = 17,99 -> 17) e fazia degrau entre o miolo e a borda; a soma vai >> 4 para caber em 32 bits. */
static uint32_t recip[15 * 256 + 1];

/* Um pixel da face fora do laço quente: só para o caminho raro (face quase de perfil). O laço quente tem a
   mesma conta escrita no lugar; aqui ela fica fora de linha para não pesar no código quente (no EE, juntar as
   duas numa função inline deixava o quadro parado mais lento, medido). */
static __attribute__((noinline)) void pinta_face_lento(uint32_t (*cor)[16], uint32_t *lp, float *zp, int32_t ui,
                                                       int32_t vi, float wv) {
  if (ui < -65536 || vi < -65536 || wv >= *zp) return;
  int tu = ui >> 16, tv = vi >> 16;
  if (tu >= LOGO3D_TW || tv >= LOGO3D_TH) return;
  int fu = (ui >> 12) & 15, fv = (vi >> 12) & 15;
  uint16_t t00 = texel(tu, tv), t10 = texel(tu + 1, tv), t01 = texel(tu, tv + 1), t11 = texel(tu + 1, tv + 1);
  int p00 = (16 - fu) * (16 - fv) * (t00 & 15), p10 = fu * (16 - fv) * (t10 & 15);
  int p01 = (16 - fu) * fv * (t01 & 15), p11 = fu * fv * (t11 & 15);
  int at = p00 + p10 + p01 + p11;
  if (at < 128) return;
  uint32_t c00 = cor[(t00 >> 8) & 63][(t00 >> 4) & 15], c10 = cor[(t10 >> 8) & 63][(t10 >> 4) & 15];
  uint32_t c01 = cor[(t01 >> 8) & 63][(t01 >> 4) & 15], c11 = cor[(t11 >> 8) & 63][(t11 >> 4) & 15];
  uint32_t rec = recip[at];
  uint32_t r = (((((c00 >> 16) & 255) * p00 + ((c10 >> 16) & 255) * p10 + ((c01 >> 16) & 255) * p01 +
                  ((c11 >> 16) & 255) * p11) >> 4) * rec) >> 16;
  uint32_t g = (((((c00 >> 8) & 255) * p00 + ((c10 >> 8) & 255) * p10 + ((c01 >> 8) & 255) * p01 +
                  ((c11 >> 8) & 255) * p11) >> 4) * rec) >> 16;
  uint32_t bl = ((((c00 & 255) * p00 + (c10 & 255) * p10 + (c01 & 255) * p01 + (c11 & 255) * p11) >> 4) * rec) >> 16;
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (bl > 255) bl = 255;
  uint32_t c = r << 16 | g << 8 | bl;
  int a = (at + 128) >> 8;
  if (a >= 15) *lp = c;
  else *lp = mistura15(*lp, c, a);
  if (a >= 8) *zp = wv;
}

/* um trecho da face pixel a pixel (uma divisão cada), só quando a face está quase de perfil; fora de linha para
   não pesar no laço quente. r = den, dden, num, au, ad, dad, av, bd, dbd do começo do trecho. */
static __attribute__((noinline)) void trecho_lento(uint32_t (*cor)[16], uint32_t *lp, float *zp, int n,
                                                   const float r[9]) {
  const float u0 = LOGO3D_TW * 0.5f, v0 = LOGO3D_TH * 0.5f;
  for (int i = 0; i < n; i++) {
    float dn = r[0] + r[1] * (float)i;
    if (dn > -1e-3f && dn < 1e-3f) continue;
    float wl = r[2] / dn;
    if (wl <= 0.0f) continue;
    float u = r[3] + wl * (r[4] + r[5] * (float)i) + u0 - 0.5f, v = r[6] + wl * (r[7] + r[8] * (float)i) + v0 - 0.5f;
    if (!(u > -2.0f && v > -2.0f && u < (float)LOGO3D_TW + 1.0f && v < (float)LOGO3D_TH + 1.0f)) continue;
    pinta_face_lento(cor, lp + i, zp + i, (int32_t)(u * 65536.0f), (int32_t)(v * 65536.0f), wl);
  }
}

void kit_logo3d_animacao(int q, float *ay, float *ax) {
  if (q < 0) q = 0;
  if (q < KIT_LOGO3D_PARADA) {
    /* duas voltas, freando (saída cúbica): para de frente, com velocidade zero */
    float s = (float)q / KIT_LOGO3D_PARADA, r = 1.0f - s;
    *ay = 4.0f * PI_F * (1.0f - r * r * r);
    *ax = 0.30f * r * r + 0.08f * sinf((float)q * 0.021f);
  } else {
    float d = (float)(q - KIT_LOGO3D_PARADA), entra = d < 60.0f ? d / 60.0f : 1.0f;
    *ay = 0.22f * entra * entra * sinf(d * 0.025f);
    *ax = 0.08f * sinf((float)q * 0.021f);
  }
}

void kit_logo3d_desenha(uint32_t *px, int w, int h, float cx, float cy, float largura, float altura,
                        float ay, float ax, int nivel) {
  /* revisão 0.18.0: w * h sem estourar int, px nulo, e posição/tamanho num intervalo sensato (NaN também cai
     fora: toda comparação com NaN é falsa). Com isto, nenhuma ponta da lateral passa de ~10000 pixels, e o
     16.16 com o deslocamento de 1024 da lateral não estoura. */
  if (!px || nivel <= 0 || w <= 0 || h <= 0 || w > KIT_LOGO3D_MAX_PX / h) return;
  if (!(largura > 0.0f && largura < 4096.0f && altura > 0.0f && altura < 4096.0f)) return;
  if (!(cx > -4096.0f && cx < 4096.0f && cy > -4096.0f && cy < 4096.0f)) return;
  if (nivel > 256) nivel = 256;
  if (!recip[1])
    for (int i = 1; i <= 15 * 256; i++) recip[i] = (1u << 20) / (uint32_t)i;
  const float kx = largura / LOGO3D_TW, ky = altura / LOGO3D_TH, D = DIST;
  const float niv = (float)nivel / 256.0f;
  const float cya = cosf(ay), sya = sinf(ay), cxa = cosf(ax), sxa = sinf(ax);
  /* colunas da rotação (giro em y, depois inclinação em x): eixo u, eixo v e normal da placa */
  const v3 A = {cya, sya * sxa, -sya * cxa};
  const v3 B = {0.0f, cxa, sxa};
  const v3 N = {sya, -cya * sxa, cya * cxa};
  const v3 L = {-0.42f, -0.52f, -0.74f};  /* para a luz (o olho fica em z negativo) */
  const v3 H = {-0.2253f, -0.2790f, -0.9335f}; /* meio-caminho entre L e o olho (0, 0, -1), normalizado */
  const float u0 = LOGO3D_TW * 0.5f, v0 = LOGO3D_TH * 0.5f;

  /* caixa da logo inteira na tela, para limpar só ali o z-buffer */
  int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
  float s_max = 0.0f;
  for (int i = 0; i < 8; i++) {
    float x = (i & 1) ? u0 : -u0, y = (i & 2) ? v0 : -v0, z = (i & 4) ? ESP : -ESP;
    float X = A.x * x + B.x * y + N.x * z, Y = A.y * x + B.y * y + N.y * z, Z = A.z * x + B.z * y + N.z * z;
    float s = D / (Z + D);
    if (s > s_max) s_max = s;
    int sx = (int)floorf(cx + X * s * kx), sy = (int)floorf(cy + Y * s * ky);
    if (sx < bx0) bx0 = sx;
    if (sx + 1 > bx1) bx1 = sx + 1;
    if (sy < by0) by0 = sy;
    if (sy + 1 > by1) by1 = sy + 1;
  }
  if (bx0 < 0) bx0 = 0;
  if (by0 < 0) by0 = 0;
  if (bx1 > w - 1) bx1 = w - 1;
  if (by1 > h - 1) by1 = h - 1;
  if (bx0 > bx1 || by0 > by1) return;
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) zb[y * w + x] = 1e30f;

  /* ---- frente ou costas ---- */
  float zf = 0.0f;
  if (D * N.z - ESP > 0.5f) zf = -ESP;        /* frente virada para o olho */
  else if (-D * N.z - ESP > 0.5f) zf = ESP;   /* costas */
  if (zf != 0.0f) {
    /* 0.18.0: tabela de cores do quadro. Cada classe de chanfro (a beira arredondada, normal própria; a classe
       0 é a face plana) x as 16 cores, já com luz difusa e brilho especular. Calculada aqui, uma vez por
       quadro (~800 cores), em vez de luz por pixel. */
    static uint32_t cor[LOGO3D_NCHANFRO][16];
    const float oz_sinal = zf < 0 ? -1.0f : 1.0f;    /* normal para fora: frente -z, costas +z */
    const float escuro = zf < 0 ? 1.0f : 0.80f;
    for (int c = 0; c < LOGO3D_NCHANFRO; c++) {
      float ox = logo3d_chanfro[c][0] * (1.0f / 127.0f), oy = logo3d_chanfro[c][1] * (1.0f / 127.0f);
      float oz = logo3d_chanfro[c][2] * (1.0f / 127.0f) * oz_sinal;
      v3 n = {A.x * ox + B.x * oy + N.x * oz, A.y * ox + B.y * oy + N.y * oz, A.z * ox + B.z * oy + N.z * oz};
      float dif = dot3(n, L), k = (LUZ_AMB + LUZ_DIF * (dif > 0 ? dif : 0)) * niv * escuro;
      float b = brilho(dot3(n, H)) * niv;
      for (int i = 0; i < 16; i++) cor[c][i] = tom_brilho(logo3d_pal[i], k, b);
    }
    /* caixa da face: os 4 cantos dela */
    int fx0 = w, fy0 = h, fx1 = -1, fy1 = -1;
    for (int i = 0; i < 4; i++) {
      float x = (i & 1) ? u0 : -u0, y = (i & 2) ? v0 : -v0;
      float X = A.x * x + B.x * y + N.x * zf, Y = A.y * x + B.y * y + N.y * zf, Z = A.z * x + B.z * y + N.z * zf;
      float s = D / (Z + D);
      int sx = (int)floorf(cx + X * s * kx), sy = (int)floorf(cy + Y * s * ky);
      if (sx < fx0) fx0 = sx;
      if (sx + 1 > fx1) fx1 = sx + 1;
      if (sy < fy0) fy0 = sy;
      if (sy + 1 > fy1) fy1 = sy + 1;
    }
    if (fx0 < bx0) fx0 = bx0;
    if (fy0 < by0) fy0 = by0;
    if (fx1 > bx1) fx1 = bx1;
    if (fy1 > by1) fy1 = by1;
    /* raio do pixel: Dir = (dx, dy, D); w = num / (N . Dir); u = -D A.z + w (A . Dir) */
    const float num = zf + N.z * D, au = -D * A.z, av = -D * B.z;
    const float ix = 1.0f / kx, iy = 1.0f / ky;
    for (int y = fy0; y <= fy1; y++) {
      float dy = ((float)y + 0.5f - cy) * iy, dx = ((float)fx0 + 0.5f - cx) * ix;
      float den = N.x * dx + N.y * dy + N.z * D;
      float ad = A.x * dx + A.y * dy + A.z * D;
      float bd = B.x * dx + B.y * dy + B.z * D;
      const float dden = N.x * ix, dad = A.x * ix, dbd = B.x * ix;
      uint32_t *linha = px + y * w;
      float *zl = zb + y * w;
      /* 0.10.0 (medido no PS2: 11 ms/quadro com uma divisão por pixel): a divisão só nas pontas de
         trechos de SPAN pixels; dentro do trecho u, v (16.16) e w andam em linha reta. A perspectiva é
         leve (DIST = 2,2 larguras), então o erro no meio de 16 pixels fica abaixo de 1/10 de texel. */
      enum { SPAN = 16 };
      for (int x = fx0; x <= fx1; x += SPAN) {
        int n = fx1 - x + 1;
        if (n > SPAN) n = SPAN;
        float den1 = den + dden * (float)n, ad1 = ad + dad * (float)n, bd1 = bd + dbd * (float)n;
        /* revisão 0.18.0: o trecho só vai pelo caminho rápido se as duas pontas cortam o plano perto da logo
           (0 < w < 8; a face fica em w ~ 1). Assim u e v cabem no 16.16 (|u| < ~9000). Senão (face quase de
           perfil: uma ponta passa do horizonte do plano enquanto o começo ainda acerta a face), pixel a pixel. */
        float w0 = 0.0f, w1 = 0.0f;
        if (!(den > -1e-3f && den < 1e-3f) && !(den1 > -1e-3f && den1 < 1e-3f)) w0 = num / den, w1 = num / den1;
        if (!(w0 > 0.0f && w0 < 8.0f && w1 > 0.0f && w1 < 8.0f)) {
          const float r[9] = {den, dden, num, au, ad, dad, av, bd, dbd};
          trecho_lento(cor, linha + x, zl + x, n, r);
          den = den1, ad = ad1, bd = bd1;
          continue;
        }
        /* - 0,5: a leitura bilinear pega os 4 texels em volta do ponto (centros nos meios dos texels) */
        float uA = au + w0 * ad + u0 - 0.5f, vA = av + w0 * bd + v0 - 0.5f;
        float uB = au + w1 * ad1 + u0 - 0.5f, vB = av + w1 * bd1 + v0 - 0.5f;
        float inv = 1.0f / (float)n;
        int32_t ui = (int32_t)(uA * 65536.0f), vi = (int32_t)(vA * 65536.0f);
        int32_t dui = (int32_t)((uB - uA) * inv * 65536.0f), dvi = (int32_t)((vB - vA) * inv * 65536.0f);
        float wv = w0, dwv = (w1 - w0) * inv;
        uint32_t *lp = linha + x;
        float *zp = zl + x;
        for (int i = 0; i < n; i++, ui += dui, vi += dvi, wv += dwv) {
          if (ui < -65536 || vi < -65536 || wv >= zp[i]) continue;
          int tu = ui >> 16, tv = vi >> 16;                    /* >> de negativo: -1 (chão) no gcc */
          if (tu >= LOGO3D_TW || tv >= LOGO3D_TH) continue;
          int fu = (ui >> 12) & 15, fv = (vi >> 12) & 15;
          if (tu >= 0 && tv >= 0) {
            uint16_t t0 = logo3d_tex[tv][tu];
            if (t0 & 0x4000) continue;   /* vazio: os 4 texels sem nada */
            /* miolo (os 4 texels cheios): sem borda para suavizar, lê o texel mais perto */
            if (t0 & 0x8000) {
              uint16_t t = logo3d_tex[tv + (fv >> 3)][tu + (fu >> 3)];
              lp[i] = cor[(t >> 8) & 63][(t >> 4) & 15];
              zp[i] = wv;
              continue;
            }
          }
          /* beira: bilinear de 4 texels (alfa e cor pesados pelo alfa) = borda sem serrilhado em
             qualquer ângulo; antes era o texel mais perto, com o degrau aparecendo ao girar */
          uint16_t t00 = texel(tu, tv), t10 = texel(tu + 1, tv), t01 = texel(tu, tv + 1), t11 = texel(tu + 1, tv + 1);
          int p00 = (16 - fu) * (16 - fv) * (t00 & 15), p10 = fu * (16 - fv) * (t10 & 15);
          int p01 = (16 - fu) * fv * (t01 & 15), p11 = fu * fv * (t11 & 15);
          int at = p00 + p10 + p01 + p11;                     /* 0 .. 15 * 256 */
          if (at < 128) continue;
          uint32_t c00 = cor[(t00 >> 8) & 63][(t00 >> 4) & 15], c10 = cor[(t10 >> 8) & 63][(t10 >> 4) & 15];
          uint32_t c01 = cor[(t01 >> 8) & 63][(t01 >> 4) & 15], c11 = cor[(t11 >> 8) & 63][(t11 >> 4) & 15];
          uint32_t rec = recip[at];
          uint32_t r = (((((c00 >> 16) & 255) * p00 + ((c10 >> 16) & 255) * p10 + ((c01 >> 16) & 255) * p01 +
                         ((c11 >> 16) & 255) * p11) >> 4) * rec) >> 16;
          uint32_t g = (((((c00 >> 8) & 255) * p00 + ((c10 >> 8) & 255) * p10 + ((c01 >> 8) & 255) * p01 +
                         ((c11 >> 8) & 255) * p11) >> 4) * rec) >> 16;
          uint32_t bl = ((((c00 & 255) * p00 + (c10 & 255) * p10 + (c01 & 255) * p01 + (c11 & 255) * p11) >> 4) * rec) >> 16;
          if (r > 255) r = 255;
          if (g > 255) g = 255;
          if (bl > 255) bl = 255;
          uint32_t c = r << 16 | g << 8 | bl;
          int a = (at + 128) >> 8;
          if (a >= 15) lp[i] = c;
          else lp[i] = mistura15(lp[i], c, a);
          if (a >= 8) zp[i] = wv;
        }
        den = den1, ad = ad1, bd = bd1;
      }
    }
  }

  /* ---- lateral ---- */
  {
    /* 0.18.0: cada texel de borda vira um segmento reto na tela, da frente às costas (a projeção leva reta em
       reta): só 2 divisões por coluna, e o número de pontos é o comprimento do próprio segmento. Antes eram
       até 48 pontos projetados um a um (uma divisão cada) — era o pior quadro do giro (15 ms no PS2). */
    const int grosso = (s_max * kx > 1.05f || s_max * ky > 1.05f); /* ampliada: ponto de 2 x 2 */
    const float esc = 0.85f * niv;
    for (int i = 0; i < LOGO3D_NBORDAS; i++) {
      const logo3d_borda_t *e = &logo3d_bordas[i];
      float x = (float)e->u + 0.5f - u0, y = (float)e->v + 0.5f - v0;
      float nx = e->nx * (1.0f / 127.0f), ny = e->ny * (1.0f / 127.0f);
      v3 n = {A.x * nx + B.x * ny, A.y * nx + B.y * ny, A.z * nx + B.z * ny};
      v3 p = {A.x * x + B.x * y, A.y * x + B.y * y, A.z * x + B.z * y};
      /* virada para o olho? (olho em (0, 0, -D)); um pouco de folga para não abrir furo na silhueta */
      v3 olho = {-p.x, -p.y, -D - p.z};
      float vis = dot3(n, olho);
      if (vis < -0.15f * sqrtf(dot3(olho, olho))) continue;
      float luz = dot3(n, L);
      uint32_t c = tom_brilho(logo3d_pal[e->cor], (0.28f + 0.62f * (luz > 0 ? luz : 0)) * esc,
                              0.8f * brilho(dot3(n, H)) * niv);
      /* as duas pontas: frente (-ESP) e costas (+ESP) */
      float w0 = (p.z - N.z * ESP + D) * (1.0f / D), w1 = (p.z + N.z * ESP + D) * (1.0f / D);
      if (w0 <= 0.0f || w1 <= 0.0f) continue;
      float s0 = 1.0f / w0, s1 = 1.0f / w1;
      float x0 = cx + (p.x - N.x * ESP) * s0 * kx, y0 = cy + (p.y - N.y * ESP) * s0 * ky;
      float x1 = cx + (p.x + N.x * ESP) * s1 * kx, y1 = cy + (p.y + N.y * ESP) * s1 * ky;
      float ddx = x1 - x0, ddy = y1 - y0;
      float comp = fabsf(ddx) > fabsf(ddy) ? fabsf(ddx) : fabsf(ddy);
      int pts = (int)comp + 1;
      if (pts > 64) pts = 64;
      float ip = 1.0f / (float)pts;
      /* 16.16, com 1024 somado para o >> não lidar com negativo */
      int32_t X = (int32_t)((x0 + 1024.0f) * 65536.0f), Y = (int32_t)((y0 + 1024.0f) * 65536.0f);
      int32_t dX = (int32_t)(ddx * ip * 65536.0f), dY = (int32_t)(ddy * ip * 65536.0f);
      float wv = w0, dw = (w1 - w0) * ip;
      for (int k = 0; k <= pts; k++, X += dX, Y += dY, wv += dw) {
        int sx = (X >> 16) - 1024, sy = (Y >> 16) - 1024;
        if (sx < bx0 || sy < by0 || sx > bx1 || sy > by1) continue;
        int o = sy * w + sx;
        if (wv < zb[o]) zb[o] = wv, px[o] = c;
        if (grosso) {
          if (sx + 1 <= bx1 && wv < zb[o + 1]) zb[o + 1] = wv, px[o + 1] = c;
          if (sy + 1 <= by1 && wv < zb[o + w]) zb[o + w] = wv, px[o + w] = c;
        }
      }
    }
  }
}

/* a proporção pública tem que bater com a textura gerada (gerar a logo de novo muda LOGO3D_TH) */
/* (revisão 0.18.0: só inteiros, que o C11 estrito aceita em _Static_assert; 0,3242 = 83 / 256) */
_Static_assert(LOGO3D_TH * 10000 / LOGO3D_TW == KIT_LOGO3D_PROPORCAO_X10000,
               "KIT_LOGO3D_PROPORCAO (kit/logo3d.h) diferente de LOGO3D_TH / LOGO3D_TW (logo3d_dados.h)");
