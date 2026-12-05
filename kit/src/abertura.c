/* kit/src/abertura.c — ver kit/abertura.h (0.11.0). Veio de snes/abertura/intro.c (que veio do port do
 * Yu-Gi-Oh!), separando o desenho (aqui, igual para todos) de mostrar na tela, ler os botões e mandar o som
 * (do port, pelas funções do KitAbertura). Mesmas cenas, tempos e textos; a logo 3D no lugar do cubo (0.10.0).
 * 0.21.0: o título e a tela de apoio com o tema do jogo (kit/tema.h: fundo, cores, caixas, fonte); a vinheta
 * continua a da Retrogames (com o fundo do jogo atrás só se o tema pedir). Sem tema, igual a antes. */
#include "kit/abertura.h"
#include "kit/logo3d.h"
#include "kit/tema.h"
#include "abertura_qr.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W KIT_ABERTURA_W
#define H KIT_ABERTURA_H

extern unsigned char msx[];  /* fonte 8x8 da libdebug do PS2SDK (scr_printf) */

static uint32_t canvas_px[W * H] __attribute__((aligned(64)));

/* ---- som: um "swell" grave que sobe e um acorde em arpejo ---- */
static int16_t *sound;
static unsigned sound_at, sound_frames;

static void synth(int taxa) {
  /* Osciladores por rotacao (sem sinf por amostra). */
  static const float notes[] = {329.63f, 493.88f, 659.25f, 830.61f, 987.77f, 1318.5f};
  const int chime_at = taxa * 3 / 2;
  float sw_c = 1, sw_s = 0;
  memset(sound, 0, sound_frames * 4);
  /* swell: 55 -> 110 Hz em 1,5 s, entrando e sumindo */
  for (int i = 0; i < chime_at + taxa / 2; i++) {
    float t = (float)i / taxa, f = 55.0f * (1.0f + t / 1.5f), a = 2 * 3.14159265f * f / taxa;
    float c = sw_c * cosf(a) - sw_s * sinf(a), s = sw_s * cosf(a) + sw_c * sinf(a);
    float env = t < 1.2f ? t / 1.2f : (t < 1.5f ? 1.0f : 1.0f - (t - 1.5f) * 2.0f);
    sw_c = c, sw_s = s;
    if (env < 0) env = 0;
    int16_t v = (int16_t)(s * env * 0.22f * 32767);
    sound[i * 2] = sound[i * 2 + 1] = v;
  }
  for (int n = 0; n < 6; n++) {
    int start = chime_at + n * taxa * 7 / 100;
    float a = 2 * 3.14159265f * notes[n] / taxa, ca = cosf(a), sa = sinf(a);
    float a2 = 2 * a, ca2 = cosf(a2), sa2 = sinf(a2);
    float c = 1, s = 0, c2 = 1, s2 = 0, env = 0.16f, decay = expf(-2.4f / taxa);
    float pan = 0.25f + 0.1f * n; /* da esquerda para a direita */
    for (int i = start; i < (int)sound_frames; i++) {
      float nc = c * ca - s * sa, ns = s * ca + c * sa, nc2 = c2 * ca2 - s2 * sa2, ns2 = s2 * ca2 + c2 * sa2;
      float attack = (float)(i - start) / (taxa / 200);
      c = nc, s = ns, c2 = nc2, s2 = ns2;
      float v = (s + 0.3f * s2) * env * (attack < 1 ? attack : 1);
      env *= decay;
      float l = sound[i * 2] / 32767.0f + v * (1 - pan), r = sound[i * 2 + 1] / 32767.0f + v * pan;
      if (l > 1) l = 1;
      if (l < -1) l = -1;
      if (r > 1) r = 1;
      if (r < -1) r = -1;
      sound[i * 2] = (int16_t)(l * 32767), sound[i * 2 + 1] = (int16_t)(r * 32767);
    }
  }
  /* sem estalo no fim */
  for (int i = (int)sound_frames - taxa / 4; i < (int)sound_frames; i++) {
    float f = (float)(sound_frames - i) / (taxa / 4);
    sound[i * 2] = (int16_t)(sound[i * 2] * f), sound[i * 2 + 1] = (int16_t)(sound[i * 2 + 1] * f);
  }
}

static void feed_sound(const KitAbertura *ab) {
  if (!sound || sound_at >= sound_frames || !ab->som_livre || !ab->som_manda) return;
  int room = ab->som_livre(ab->ctx);
  if (room <= 0) return;
  unsigned frames = sound_frames - sound_at;
  if (frames > (unsigned)room) frames = (unsigned)room;
  if (frames > 2048) frames = 2048;
  ab->som_manda(ab->ctx, sound + sound_at * 2, (int)frames);
  sound_at += frames;
}

/* Depois da vinheta (ou ao pular com START): silencio no lugar livre do buffer. O
   IOP do audsrv repete o que ficou nele se nada novo chega (catalogo do Mario, N2). */
static void feed_silence(const KitAbertura *ab) {
  static const int16_t zeros[512 * 2];
  if (!ab->som_livre || !ab->som_manda) return;
  int room = ab->som_livre(ab->ctx);
  while (room > 0) {
    int frames = room > 512 ? 512 : room;
    ab->som_manda(ab->ctx, zeros, frames);
    room -= frames;
  }
}

/* ---- desenho (0x00RRGGBB) ---- */
static inline void add_px(int x, int y, unsigned r, unsigned g, unsigned b) {
  if ((unsigned)x >= W || (unsigned)y >= H) return;
  uint32_t p = canvas_px[y * W + x];
  uint32_t nr = ((p >> 16) & 255) + r, ng = ((p >> 8) & 255) + g, nb = (p & 255) + b;
  canvas_px[y * W + x] = (nr > 255 ? 255 : nr) << 16 | (ng > 255 ? 255 : ng) << 8 | (nb > 255 ? 255 : nb);
}

static void fill(int x, int y, int w, int h, uint32_t rgb) {
  for (int j = y; j < y + h; j++)
    if ((unsigned)j < H)
      for (int i = x; i < x + w; i++)
        if ((unsigned)i < W) canvas_px[j * W + i] = rgb;
}

static void glow_dot(int x, int y, unsigned r, unsigned g, unsigned b) {
  add_px(x, y, r, g, b);
  add_px(x + 1, y, r / 3, g / 3, b / 3), add_px(x - 1, y, r / 3, g / 3, b / 3);
  add_px(x, y + 1, r / 3, g / 3, b / 3), add_px(x, y - 1, r / 3, g / 3, b / 3);
}

static uint32_t scale_rgb(uint32_t rgb, int level) /* level 0..256 */ {
  if (level <= 0) return 0;
  if (level >= 256) return rgb;
  return ((((rgb >> 16) & 255) * level >> 8) << 16) | ((((rgb >> 8) & 255) * level >> 8) << 8) |
         ((rgb & 255) * level >> 8);
}

/* Texto na fonte 8x8 do PS2SDK, 6 pixels de avanco por letra. */
/* 0.21.0: pela fonte do tema (sem tema: a 8x8 do PS2SDK, como antes) */
static int so_marca;  /* na vinheta (marca da Retrogames): sempre a fonte do PS2SDK, sem o tema */
static int text_w(const char *s, int scale) {
  if (so_marca) return (int)strlen(s) * 6 * scale - scale;
  return kit_tema_largura(msx, s, scale);
}
static void text(int x, int y, const char *s, uint32_t rgb, int scale) {
  if (!rgb) return;
  if (so_marca) {
    for (; *s; s++, x += 6 * scale) {
      const unsigned char *g = msx + (unsigned char)*s * 8;
      for (int r = 0; r < 8; r++)
        for (int c = 0; c < 6; c++)
          if (g[r] & (0x80 >> c)) fill(x + c * scale, y + r * scale, scale, scale, rgb);
    }
    return;
  }
  kit_tema_texto(canvas_px, W, H, msx, x, y, s, rgb, scale);
}
static void text_c(int y, const char *s, uint32_t rgb, int scale) {
  text((W - text_w(s, scale)) / 2, y, s, rgb, scale);
}
/* Texto com sombra, para ler bem na TV. */
static void text_cs(int y, const char *s, uint32_t rgb, int scale) {
  int x = (W - text_w(s, scale)) / 2;
  if (!so_marca && rgb && kit_tema_atual()->contorno_texto) {  /* por cima da cena do jogo */
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++)
        if (dx || dy) text(x + dx, y + dy, s, 0x000001, scale);
  } else {
    text(x + 1, y + 1, s, 0x000001, scale);
  }
  text(x, y, s, rgb, scale);
}

/* Um brilho que corre pela faixa [y0, y1): clareia o que nao e fundo preto. */
static void sweep(int y0, int y1, int at) {
  for (int y = y0; y < y1; y++)
    for (int x = at - 15; x < at + 15; x++) {
      if ((unsigned)x >= W || (unsigned)y >= H) continue;
      if (!(canvas_px[y * W + x] & 0xFFFFFF)) continue;
      int k = 15 - (x > at ? x - at : at - x);
      add_px(x, y, k * 10, k * 10, k * 8);
    }
}

/* ---- cena 1: a vinheta ---- */
#define PARTICLES 160
static float pa_[PARTICLES], pr_[PARTICLES];
static unsigned seed = 0x1234567u;
static float rnd(void) {
  seed = seed * 1103515245u + 12345u;
  return (float)((seed >> 8) & 0xFFFF) / 65535.0f;
}

/* ---- cena 3: apoie o projeto ---- */
static void support_screen(const KitAbertura *ab, int frame, int can_go) {
  const KitTema *t = kit_tema_atual();
  const int com_cena = kit_tema_fundo(canvas_px, W, H, frame, t->escurece);
  if (!com_cena) {  /* (o padrão pinta a tela toda: nada do gancho que desistiu sobra) */
    for (int y = 0; y < H; y++) {
      uint32_t c = (uint32_t)(10 + y * 14 / H) << 16 | (uint32_t)(12 + y * 6 / H) << 8 | (uint32_t)(40 + y * 30 / H);
      for (int x = 0; x < W; x++) canvas_px[y * W + x] = c;
    }
    /* estrelas lentas */
    seed = 777;
    for (int i = 0; i < 60; i++) {
      int sx = (int)(rnd() * W), sy = (int)(rnd() * H), tw = (int)(rnd() * 60);
      int k = 40 + (int)(40 * (1 + sinf((frame + tw * 7) * 0.05f)));
      add_px((sx + frame / 8) % W, sy, k, k, k + 20);
    }
  }
  if (!com_cena || !t->sem_moldura) {
    /* moldura dourada dupla */
    fill(10, 8, W - 20, 2, t->moldura), fill(10, H - 10, W - 20, 2, t->moldura);
    fill(10, 8, 2, H - 16, t->moldura), fill(W - 12, 8, 2, H - 16, t->moldura);
    fill(15, 13, W - 30, 1, t->moldura_escura), fill(15, H - 14, W - 30, 1, t->moldura_escura);
    fill(15, 13, 1, H - 27, t->moldura_escura), fill(W - 16, 13, 1, H - 27, t->moldura_escura);
  }
  /* 0.21.0: com a cena do jogo atrás, o texto fica numa caixa do tema */
  if (com_cena) kit_tema_caixa(canvas_px, W, H, 20, 48, W - 40, 145, 2, t->borda, t->caixa);

  text_cs(22, "APOIE O PROJETO", t->destaque, 2);
  fill(W / 2 - 95, 41, 190, 1, t->moldura);
  {
    const struct { const char *t; uint32_t c; } lines[] = {
        {"Este port e gratuito", t->texto_forte}, {"e sempre vai ser.", t->texto_forte}, {"", 0},
        {"Se ele te divertiu,", t->texto}, {"ajude a fazer os", t->texto},
        {ab->apoio3 ? ab->apoio3 : "proximos ports.", t->texto}, {ab->apoio4 ? ab->apoio4 : "", t->texto}, {"", 0},
        {"Pix: aponte a camera", t->destaque}, {"do celular para o QR.", t->destaque}};
    for (int i = 0; i < (int)(sizeof(lines) / sizeof(lines[0])); i++)
      if (lines[i].t[0]) text(26, 54 + i * 11, lines[i].t, lines[i].c, 1);
  }
  /* QR: 2 px por modulo, borda branca de 4 modulos */
  {
    const int m = 2, n = ABERTURA_QR_N, q = 4, size = (n + 2 * q) * m;
    int ox = W - 26 - size, oy = 52;
    fill(ox - 2, oy - 2, size + 4, size + 4, t->moldura);
    fill(ox, oy, size, size, 0xFFFFFF);
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++)
        if (abertura_qr[y][x] == '1') fill(ox + (q + x) * m, oy + (q + y) * m, m, m, 0x000000);
  }
  text_c(170, "Do exterior: ko-fi.com/guilhermesoti", t->link, 1);
  text_c(182, "portretrogames.github.io", t->link, 1);
  if (can_go && (frame / 30) % 2 == 0) text_cs(199, "Pressione X ou START para jogar", t->texto_forte, 1);
  else if (!can_go) text_cs(199, "Retrogames Patos de Minas", t->apagado, 1);
  if (com_cena) kit_tema_icone(canvas_px, W, H, 26, 199 - (t->icone_h - 8) / 2, frame);
}

void kit_abertura(const KitAbertura *ab) {
  enum { A_START = 20, LOCK = 110, A_FADE = 300, B_START = 330, B_FADE = 450, C_START = 480 };
  unsigned held = 0xFFFF;
  int leaving = -1, leave_at = 0, skip = 0;
  char line[64];

  sound_frames = ab->taxa_som > 0 ? (unsigned)ab->taxa_som * 9 / 2 : 0;
  sound = sound_frames && ab->som_manda ? malloc(sound_frames * 4) : NULL;
  sound_at = 0;
  if (sound) synth(ab->taxa_som);
  seed = 0x1234567u;  /* as mesmas particulas a cada abertura */
  for (int i = 0; i < PARTICLES; i++) pa_[i] = rnd() * 6.2831853f, pr_[i] = 130 + rnd() * 130;
  snprintf(line, sizeof(line), "versao %s  -  projeto de fa, gratuito", ab->versao ? ab->versao : "");

  /* Um quadro por chamada de mostra() (o port espera a TV). */
  for (int frame = 0;; frame++) {
    int f = frame + skip, bright = 128;
    unsigned now = ab->botoes ? ab->botoes(ab->ctx) : 0, pressed = now & ~held;
    held = now;  /* so vale botao apertado depois de solto */
    if (f < C_START && (pressed & KIT_ABERTURA_START)) skip += C_START - f, f = C_START;
    if (f >= C_START + 60 && leaving < 0 && (pressed & (KIT_ABERTURA_START | KIT_ABERTURA_X))) leaving = 0;
    if (f >= C_START + 60 * 20 && leaving < 0) leaving = 0;
    if (f >= A_START && f < C_START) feed_sound(ab);
    else if (f >= C_START && sound) feed_silence(ab);
    memset(canvas_px, 0, sizeof(canvas_px));
    const KitTema *tm = kit_tema_atual();
    /* 0.21.0: fundo do jogo atrás da vinheta (bem escuro) e do título, se o tema pedir/tiver */
    const int vinheta_cena = f >= A_START && f < B_START && tm->vinheta_com_fundo &&
                             kit_tema_fundo(canvas_px, W, H, f, 200);
    so_marca = f < B_START;
    if (f < A_START) {
      /* preto */
    } else if (f < B_START) {
      float t = (float)(f - A_START);
      /* particulas em espiral ate o centro */
      for (int i = 0; i < PARTICLES; i++) {
        if (f < LOCK) {
          float k = 1.0f - (float)(f - A_START) / (LOCK - A_START);
          float r = pr_[i] * k * k, a = pa_[i] + t * 0.04f + (1 - k) * 3.0f;
          glow_dot(W / 2 + (int)(r * cosf(a)), 80 + (int)(r * sinf(a) * 0.75f), 160, 120, 50);
        } else if (f < LOCK + 40) {
          /* estouro: as particulas saem de novo, sumindo */
          float e = (float)(f - LOCK) * 3.0f * (0.5f + pr_[i] / 260.0f);
          int fade = 200 - (f - LOCK) * 5;
          if (fade > 0)
            glow_dot(W / 2 + (int)(e * cosf(pa_[i])), 80 + (int)(e * sinf(pa_[i]) * 0.75f),
                     (unsigned)fade, (unsigned)fade * 3 / 4, (unsigned)fade / 3);
        }
      }
      if (f >= LOCK - 30) {
        /* a logomarca da Retrogames em 3D (kit/logo3d.h, 0.10.0), no lugar do cubo dourado: nasce
           das particulas girando, freia e para de frente; depois balanca de leve */
        int grow = f < LOCK ? (f - (LOCK - 30)) * 256 / 30 : 256;
        float ay, ax, larg = 240.0f * (0.4f + 0.6f * grow / 256.0f);
        kit_logo3d_animacao(f - (LOCK - 30), &ay, &ax);
        kit_logo3d_desenha(canvas_px, W, H, W / 2, 80, larg, larg * KIT_LOGO3D_PROPORCAO * 0.95f, ay, ax,
                           f < LOCK ? 64 + grow / 2 : 256);
      }
      if (f >= LOCK && f < LOCK + 12) {
        /* clarao */
        int k = (LOCK + 12 - f) * 20;
        for (int i = 0; i < W * H; i++) {
          uint32_t p = canvas_px[i];
          unsigned r = ((p >> 16) & 255) + k, g = ((p >> 8) & 255) + k, b = (p & 255) + k;
          canvas_px[i] = (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
        }
      }
      /* o nome ja esta na logo: embaixo dela, a linha de servicos da marca; o brilho corre na logo */
      if (f >= LOCK + 70 && f < LOCK + 160 && !vinheta_cena) sweep(36, 126, 20 + (f - (LOCK + 70)) * 3);
      if (f >= LOCK + 40)
        text_c(138, "MANUTENCAO . COMPRA . VENDA", scale_rgb(0xC8D0F0, (f - (LOCK + 40)) * 8), 1);
      if (f >= LOCK + 60) text_c(172, "Patos de Minas - MG", scale_rgb(0xC8D0F0, (f - (LOCK + 60)) * 8), 1);
      if (f >= LOCK + 100) text_c(192, "apresenta", scale_rgb(0x9098B8, (f - (LOCK + 100)) * 6), 1);
      if (f >= A_FADE) bright = 128 - (f - A_FADE) * 128 / (B_START - A_FADE);
    } else if (f < C_START) {
      int a = (f - B_START) * 6;
      if (tm->fundo && !kit_tema_fundo(canvas_px, W, H, f, tm->escurece))
        memset(canvas_px, 0, sizeof(canvas_px));  /* o gancho pode ter escrito pela metade antes de desistir */
      text_cs(56, ab->titulo1 ? ab->titulo1 : "", scale_rgb(tm->destaque, a), 4);
      text_cs(94, ab->titulo2 ? ab->titulo2 : "", scale_rgb(tm->texto_forte, a), 2);
      fill(W / 2 - 80, 116, 160, 1, scale_rgb(tm->moldura, a));
      text_c(132, "Port nativo para PlayStation 2", scale_rgb(tm->texto, a - 120), 1);
      text_c(156, line, scale_rgb(tm->apagado, a - 200), 1);
      if (f < B_START + 20) bright = (f - B_START) * 128 / 20;
      if (f >= B_FADE) bright = 128 - (f - B_FADE) * 128 / (C_START - B_FADE);
    } else {
      support_screen(ab, f - C_START, f >= C_START + 60);
      if (f < C_START + 20) bright = (f - C_START) * 128 / 20;
    }
    if (leaving == 0) leave_at = f, leaving = 1;
    if (leaving > 0) {
      bright = 128 - (f - leave_at) * 128 / 20;
      if (f - leave_at > 20) break;
    }
    if (bright < 0) bright = 0;
    ab->mostra(ab->ctx, canvas_px, bright);
  }
  memset(canvas_px, 0, sizeof(canvas_px));
  ab->mostra(ab->ctx, canvas_px, 0);
  free(sound);
  sound = NULL;
}
