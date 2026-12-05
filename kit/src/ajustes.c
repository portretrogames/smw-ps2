/* kit/src/ajustes.c — ver kit/ajustes.h. Telas comuns a todos os ports (0.11.0; veio de
 * snes/ajustes/formato.c): carregando, AJUSTES, o teste do modo de video e a lista de trapacas.
 *
 * AJUSTES troca a antiga tela de texto do comeco: video (240p ou 480p),
 * tela (4:3 ou 16:9), idioma e trapacas (v4m), com o jogo comecando
 * sozinho quando os ajustes ja estao salvos. Mesmo visual da tela de apoio
 * (intro.c): fundo azul com estrelas e moldura dourada dupla.
 *
 * O circulo do teste da tela so fica redondo quando a TV esta no modo certo
 * para a opcao marcada: no 16:9 ele e desenhado espremido, e a TV em modo
 * Wide (que estica a imagem 4:3 em 4/3) o deixa redondo de novo.
 *
 * 0.21.0: as cores, o fundo, as caixas, a fonte e o ícone vêm do tema do jogo (kit/tema.h); sem tema, tudo sai
 * ponto por ponto como antes (testes/telas_pc.c confere). */
#include "kit/ajustes.h"
#include "kit/desenho.h"
#include "kit/tema.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define W FORMATO_W
#define H FORMATO_H

static uint32_t *px;
static const unsigned char *fonte;

/* 0.11.0: o que antes vinha do jogo_snes.h (titulo, pastas) e o que muda de port para port */
static KitAjustesJogo jogo = {"", "", "", 0, 0};
void kit_ajustes_jogo(const KitAjustesJogo *j) {
  if (j) jogo = *j;
}

/* 0.21.0: as cores são as do tema (padrão: as de sempre); T é lido no começo de cada tela */
static const KitTema *T;
#define DOURADO (T->destaque)
#define AZUL_CLARO (T->rotulo)
#define CINZA (T->apagado)
#define TEXTO (T->texto)
#define BRANCO (T->texto_forte)
#define CAIXA (T->caixa)
#define BORDA (T->borda)
#define LARANJA (T->aviso)
#define MOLDURA (T->moldura)
#define MOLDURA_ESCURA (T->moldura_escura)

/* Começo de cada tela: o quadro, a fonte e o tema. */
static void inicia(uint32_t *destino, const unsigned char *letras) {
  px = destino;
  fonte = letras;
  T = kit_tema_atual();
}

/* Caixa no estilo do tema (padrão: cheia, com contorno de b pontos). */
static void caixa(int x, int y, int w, int h, int b, uint32_t cor, uint32_t fundo_cor) {
  kit_tema_caixa(px, W, H, x, y, w, h, b, cor, fundo_cor);
}

static void fill(int x, int y, int w, int h, uint32_t rgb) {
  KIT_FILL_CORPO(px, W, H, x, y, w, h, rgb);
}

/* Pinta por cima com transparencia (a = 0..256). */
static void mistura(int x, int y, int w, int h, uint32_t rgb, int a) {
  for (int j = y; j < y + h; j++)
    if ((unsigned)j < H)
      for (int i = x; i < x + w; i++) {
        if ((unsigned)i >= W) continue;
        uint32_t p = px[j * W + i], out = 0;
        for (int s = 0; s < 24; s += 8) {
          int c = (int)((p >> s) & 255), n = (int)((rgb >> s) & 255);
          out |= (uint32_t)(c + (n - c) * a / 256) << s;
        }
        px[j * W + i] = out;
      }
}

static void contorno(int x, int y, int w, int h, int b, uint32_t rgb) {
  fill(x, y, w, b, rgb), fill(x, y + h - b, w, b, rgb);
  fill(x, y, b, h, rgb), fill(x + w - b, y, b, h, rgb);
}

/* ---- texto: fonte do tema (a 8x8 do PS2SDK, 6 pontos por letra, onde faltar; kit/tema.h) ---- */
static int largura(const char *s, int escala) { return kit_tema_largura(fonte, s, escala); }

static void texto(int x, int y, const char *s, uint32_t rgb, int escala) {
  kit_tema_texto(px, W, H, fonte, x, y, s, rgb, escala);
}

/* Centrado na faixa [x0, x0 + w). */
static void texto_em(int x0, int w, int y, const char *s, uint32_t rgb) {
  texto(x0 + (w - largura(s, 1)) / 2, y, s, rgb, 1);
}

static void texto_sombra(int y, const char *s, uint32_t rgb, int escala) {
  int x = (W - largura(s, escala)) / 2;
  if (T->contorno_texto) {  /* por cima da cena do jogo: contorno preto em volta */
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++)
        if (dx || dy) texto(x + dx, y + dy, s, 0x000001, escala);
  } else {
    texto(x + 1, y + 1, s, 0x000001, escala);
  }
  texto(x, y, s, rgb, escala);
}

/* ---- fundo: o mesmo da tela de apoio ---- */
static unsigned semente;
static float sorteio(void) {
  semente = semente * 1103515245u + 12345u;
  return (float)((semente >> 8) & 0xFFFF) / 65535.0f;
}

static void moldura(void) {
  contorno(10, 8, W - 20, H - 16, 2, MOLDURA);
  contorno(15, 13, W - 30, H - 26, 1, MOLDURA_ESCURA);
}

static void fundo(int frame) {
  if (kit_tema_fundo(px, W, H, frame, T->escurece)) {  /* 0.21.0: a cena do jogo */
    if (!T->sem_moldura) moldura();
    return;
  }
  for (int y = 0; y < H; y++) {
    uint32_t c = (uint32_t)(10 + y * 14 / H) << 16 | (uint32_t)(12 + y * 6 / H) << 8 | (uint32_t)(40 + y * 30 / H);
    for (int x = 0; x < W; x++) px[y * W + x] = c;
  }
  semente = 777;
  for (int i = 0; i < 60; i++) {
    int sx = (int)(sorteio() * W), sy = (int)(sorteio() * H), tw = (int)(sorteio() * 60);
    int k = 40 + (int)(40 * (1 + sinf((frame + tw * 7) * 0.05f)));
    mistura((sx + frame / 8) % W, sy, 1, 1, (uint32_t)k << 16 | (uint32_t)k << 8 | (uint32_t)(k + 20), 200);
  }
  moldura();
}

/* ---- desenhos ---- */
static void morro(int cx, int base, int meia, int alto, int x0, int x1, uint32_t cor) {
  for (int i = 0; i < alto; i++) {
    int w = meia * (i + 1) / alto, a = cx - w, b = cx + w + 1;
    if (a < x0) a = x0;
    if (b > x1) b = x1;
    if (b > a) fill(a, base - alto + i, b - a, 1, cor);
  }
}

/* TV pequena com uma paisagem simples. larga: tela 16:9, com as faixas a
   mais (43 colunas de cada lado) marcadas em dourado. */
static void tv(int x, int y, bool larga) {
  int sw = larga ? 44 : 33, sh = 24, tw = sw + 6, th = sh + 6;
  int sx = x + 3, sy = y + 3, base = sy + sh - 6;
  fill(x, y, tw, th, 0x5A6070);
  fill(x + 1, y + 1, tw - 2, th - 2, 0x2B2F3A);
  fill(sx, sy, sw, sh, 0x4A7FE0);
  fill(sx + sw / 4 - 4, sy + 5, 9, 2, BRANCO), fill(sx + sw / 4 - 2, sy + 4, 5, 1, BRANCO);
  morro(sx + sw / 4, base, 7, 8, sx, sx + sw, 0x2F8F4E);
  morro(sx + sw * 2 / 3, base, 9, 10, sx, sx + sw, 0x3AA35A);
  fill(sx, base, sw, 2, 0x5CC04A);
  fill(sx, base + 2, sw, sy + sh - base - 2, 0x8A5A2B);
  if (larga) {
    int faixa = sw * 43 / 342 + 1;
    mistura(sx, sy, faixa, sh, DOURADO, 90);
    mistura(sx + sw - faixa, sy, faixa, sh, DOURADO, 90);
  }
  fill(x + tw / 2 - 5, y + th, 10, 2, 0x2B2F3A);
}

/* Contorno de elipse com 2 pixels de espessura. */
static void elipse(int cx, int cy, float rx, float ry, uint32_t cor) {
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < 720; i++) {
      float a = (float)i * 3.14159265f / 360.0f;
      fill(cx + (int)lroundf((rx - k) * cosf(a)), cy + (int)lroundf((ry - k) * sinf(a)), 1, 1, cor);
    }
}

/* Triangulo apontando para a esquerda (dir < 0) ou para a direita. */
static void seta(int x, int cy, int dir, uint32_t cor) {
  for (int i = 0; i < 4; i++) {
    int h = 2 * i + 1, cx = dir < 0 ? x + i : x + 3 - i;
    fill(cx, cy - i, 1, h, cor);
  }
}

/* ---- AJUSTES ---- */

typedef struct {
  const char *titulo, *jogar, *rotulo[4], *idioma[2], *rodape, *contagem, *video_txt[2][2],
      *tela_txt[2], *redondo[2], *so_480p[2], *so_43[2], *idioma_txt[2], *idioma_tela, *idioma_so_telas[2],
      *idioma_jogo, *trap_txt[3], *trap_nenhuma,
      *trap_ligadas, *trap_sem, *jogar_txt[3], *aplica;
} Textos;

static const Textos kTextos[2] = {
  {
    "AJUSTES", "JOGAR", {"Vídeo", "Tela", "Idioma", "Trapaças"}, {"Português", "English"},
    "Direcional: escolhe e muda  -  X: joga", "Começa em %d s. Aperte um botão para mudar.",
    {{"240p: cabo AV, em qualquer TV.", "O mais nítido, como no original."},
     {"480p: cabo componente ou adaptador HDMI.", "No cabo AV não aparece; volta sozinho."}},
    {"4:3: TV de tubo ou em 4:3.", "16:9: com faixas pretas."},
    {"O círculo fica redondo", "com a TV no modo certo."},
    {"O 16:9 é só no 480p.", "No 240p a imagem fica 4:3."},
    {"Este jogo é só 4:3.", "Use a TV em 4:3."},
    {"Jogo e menus em português.", "Jogo e menus em inglês."}, "Esta tela também muda.",
    {"Telas do port em português.", "Telas do port em inglês."}, "O jogo ainda é em inglês.",
    {"Códigos do arquivo TRAPACAS.TXT (ao lado", "do save). X abre a lista.",
     "No jogo: L2+R2+SELECT."},
    "nenhuma", "%d ligada%s", "sem arquivo",
    {"X ou START começa. Fica tudo salvo.", "No jogo: L2+R2+X troca 4:3/16:9 e",
     "L2+R2+SELECT abre as trapaças."},
    "Muda quando você apertar X.",
  },
  {
    "SETTINGS", "PLAY", {"Video", "Screen", "Language", "Cheats"}, {"Português", "English"},
    "D-pad: choose and change  -  X: play", "Starts in %d s. Press a button to change.",
    {{"240p: AV cable, any TV.", "The sharpest, like the original."},
     {"480p: component cable or HDMI adapter.", "Not on the AV cable; it comes back."}},
    {"4:3: CRT or TV set to 4:3.", "16:9: black side bars."},
    {"The circle is round", "in the right TV mode."},
    {"16:9 is only for 480p.", "On 240p the picture is 4:3."},
    {"This game is 4:3 only.", "Set the TV to 4:3."},
    {"Game and menus in Portuguese.", "Game and menus in English."}, "This screen changes too.",
    {"Port screens in Portuguese.", "Port screens in English."}, "The game is still in English.",
    {"Codes from the TRAPACAS.TXT file (next", "to the save). X opens the list.",
     "In game: L2+R2+SELECT."},
    "none", "%d on%s", "no file",
    {"X or START begins. Everything is saved.", "In game: L2+R2+X 4:3/16:9 and",
     "L2+R2+SELECT opens the cheats."},
    "Changes when you press X.",
  },
};

/* 16:9 só no 480p (0.9.6): no 240p a linha Tela fica em 4:3, cinza e sem setas */
static bool tela_fixa(const Ajustes *a) { return jogo.sem_16_9 || !formato_16_9_vale(a->video); }

enum { LX = 28, LW = W - 56, LINHA_Y = 42, LINHA_H = 16, LINHA_PASSO = 18, VALOR_X = 152 };

static const char *valor(const Textos *t, const Ajustes *a, int linha) {
  static const char *const videos[] = {"240p", "480p"};
  static char trap[32];
  switch (linha) {
  case AJUSTE_VIDEO: return videos[a->video == 1];
  case AJUSTE_TELA: return a->tela && !tela_fixa(a) ? "16:9" : "4:3";
  case AJUSTE_TRAPACAS:
    if (a->trapacas_total <= 0) return t->trap_sem;
    if (a->trapacas <= 0) return t->trap_nenhuma;
    snprintf(trap, sizeof(trap), t->trap_ligadas, a->trapacas, a->idioma != 1 && a->trapacas > 1 ? "s" : "");
    return trap;
  default: return t->idioma[a->idioma];
  }
}

static void linha_ajuste(const Textos *t, const Ajustes *a, int linha, int frame) {
  int y = LINHA_Y + linha * LINHA_PASSO;
  bool marcada = a->linha == linha;
  caixa(LX, y, LW, LINHA_H, marcada ? 2 : 1, marcada ? DOURADO : BORDA, CAIXA);
  if (marcada) kit_tema_icone(px, W, H, LX - T->icone_w - 3, y + (LINHA_H - T->icone_h) / 2, frame);
  texto(LX + 9, y + 4, t->rotulo[linha], marcada ? DOURADO : AZUL_CLARO, 1);
  int fim = LX + LW - 8;
  bool sem = linha == AJUSTE_TELA && tela_fixa(a);
  texto_em(VALOR_X, fim - VALOR_X, y + 4, valor(t, a, linha), sem ? CINZA : marcada ? BRANCO : TEXTO);
  uint32_t cor = marcada ? DOURADO : BORDA;
  int pulo = marcada && (frame / 15) % 2 ? 1 : 0;
  if (sem) return;  /* sem setas: só 4:3 no 240p */
  if (linha != AJUSTE_TRAPACAS) seta(VALOR_X + 2 - pulo, y + LINHA_H / 2, -1, cor);
  seta(fim - 6 + pulo, y + LINHA_H / 2, 1, cor);
}

static void botao_jogar(const Textos *t, const Ajustes *a, int frame) {
  int w = 96, x = (W - w) / 2, y = LINHA_Y + 4 * LINHA_PASSO + 4;
  bool marcado = a->linha == AJUSTE_JOGAR;
  caixa(x, y, w, LINHA_H, marcado ? 2 : 1, marcado ? DOURADO : BORDA, marcado ? T->marcado_fundo : CAIXA);
  if (marcado) kit_tema_icone(px, W, H, x - T->icone_w - 14, y + (LINHA_H - T->icone_h) / 2, frame);
  texto_em(x, w, y + 4, t->jogar, marcado ? DOURADO : AZUL_CLARO);
  if (marcado && (frame / 20) % 2 == 0) seta(x - 9, y + LINHA_H / 2, 1, DOURADO), seta(x + w + 5, y + LINHA_H / 2, -1, DOURADO);
}

/* Painel de ajuda da linha marcada. */
static void painel(const Textos *t, const Ajustes *a) {
  const int x = LX, y = 140, w = LW, h = 42;
  caixa(x, y, w, h, 1, BORDA, CAIXA);
  int tx = x + 8, l1 = y + 6, l2 = y + 17, l3 = y + 28;
  switch (a->linha) {
  case AJUSTE_VIDEO:
    texto(tx, l1, t->video_txt[a->video == 1][0], BRANCO, 1);
    texto(tx, l2, t->video_txt[a->video == 1][1], TEXTO, 1);
    texto(tx, l3, t->aplica, CINZA, 1);
    break;
  case AJUSTE_TELA: {
    const bool larga = a->tela && !tela_fixa(a);
    tv(x + 6, y + 6, larga);
    /* Pixels do quadro: 320 colunas na largura de uma TV 4:3 e 224 linhas
       na altura, entao cada pixel e 0,93 vez mais estreito do que alto. Na
       TV em modo 16:9 a imagem e esticada 4/3 e ele passa a 1,24. */
    const float ry = 13.0f, rx = ry / (larga ? 0.9333f * 4.0f / 3.0f : 0.9333f);
    int cx = x + 76, cy = y + h / 2;
    elipse(cx, cy, rx, ry, DOURADO);
    fill(cx - 1, cy - 1, 3, 3, DOURADO);
    texto(x + 98, l1, t->tela_txt[larga], BRANCO, 1);
    const char *const *l = tela_fixa(a) ? (jogo.sem_16_9 ? t->so_43 : t->so_480p) : t->redondo;
    texto(x + 98, l2, l[0], tela_fixa(a) ? LARANJA : TEXTO, 1);
    texto(x + 98, l3, l[1], tela_fixa(a) ? LARANJA : TEXTO, 1);
    break;
  }
  case AJUSTE_IDIOMA:
    if (jogo.idioma_so_telas) {   /* 0.20.0: jogo sem tradução ainda */
      texto(tx, l1, t->idioma_so_telas[a->idioma == 1], BRANCO, 1);
      texto(tx, l2, t->idioma_jogo, TEXTO, 1);
    } else {
      texto(tx, l1, t->idioma_txt[a->idioma], BRANCO, 1);
      texto(tx, l2, t->idioma_tela, TEXTO, 1);
    }
    break;
  case AJUSTE_TRAPACAS:
    texto(tx, l1, t->trap_txt[0], BRANCO, 1);
    texto(tx, l2, t->trap_txt[1], TEXTO, 1);
    texto(tx, l3, t->trap_txt[2], CINZA, 1);
    break;
  default:
    texto(tx, l1, t->jogar_txt[0], BRANCO, 1);
    texto(tx, l2, t->jogar_txt[1], TEXTO, 1);
    texto(tx, l3, t->jogar_txt[2], TEXTO, 1);
    break;
  }
}

void kit_ajustes(uint32_t *destino, const unsigned char *letras, const Ajustes *a, int frame) {
  inicia(destino, letras);
  const Textos *t = &kTextos[a->idioma == 1];
  fundo(frame);
  texto_sombra(17, t->titulo, DOURADO, 2);
  fill(W / 2 - 80, 35, 160, 1, MOLDURA);
  for (int l = 0; l < 4; l++) linha_ajuste(t, a, l, frame);
  botao_jogar(t, a, frame);
  painel(t, a);
  texto_em(0, W, 188, t->rodape, BRANCO);
  char linha[64];
  if (a->aviso) {
    texto_em(0, W, 199, a->aviso, LARANJA);
  } else if (a->segundos >= 0) {
    snprintf(linha, sizeof(linha), t->contagem, a->segundos);
    texto_em(0, W, 199, linha, DOURADO);
  } else if (a->situacao) {
    texto_em(0, W, 199, a->situacao, CINZA);
  }
  if (a->segundos >= 0) {
    snprintf(linha, sizeof(linha), "%d", a->segundos % 100);
    texto(W - 24 - largura(linha, 1), 20, linha, CINZA, 1);
  }
}

/* ---- trapacas (v4m, como no Mario) ---- */

enum { T_LINHAS = 10, T_Y = 46, T_PASSO = 13 };

/* Texto ate a largura maxima (em pixels); o que passa vira "..". */
static void texto_ate(int x, int y, const char *s, uint32_t rgb, int max) {
  char buf[96];
  size_t n = 0;
  const char *p = s;
  int w = 0, reserva = largura("..", 1) + 1;  /* fonte do PS2SDK: 12 */
  while (*p && n + 3 < sizeof(buf)) {
    const char *antes = p;
    int anda = kit_tema_avanco(&p, 1);
    if (w + anda > max - reserva && *p) {  /* nao cabe esta e o "..": corta aqui */
      buf[n++] = '.', buf[n++] = '.';
      break;
    }
    while (antes < p && n + 1 < sizeof(buf)) buf[n++] = *antes++;
    w += anda;
  }
  buf[n] = '\0';
  texto(x, y, buf, rgb, 1);
}

/* Triangulo apontando para cima (dir < 0) ou para baixo. */
static void seta_v(int cx, int y, int dir, uint32_t cor) {
  for (int i = 0; i < 4; i++) {
    int w = 2 * i + 1, ly = dir < 0 ? y + i : y + 3 - i;
    fill(cx - i, ly, w, 1, cor);
  }
}

void kit_ajustes_trapacas(uint32_t *destino, const unsigned char *letras, const ListaTrapacas *l, int frame,
                      const uint32_t *cena) {
  inicia(destino, letras);
  const bool en = l->idioma == 1;
  if (cena) {  /* o jogo parado atras, escurecido */
    for (int i = 0; i < W * H; i++) px[i] = (cena[i] >> 2) & 0x3F3F3Fu;
  } else {
    fundo(frame);
  }
  caixa(20, 8, W - 40, 190, 2, MOLDURA, CAIXA);
  texto_sombra(15, en ? "CHEATS" : "TRAPAÇAS", DOURADO, 2);
  fill(W / 2 - 60, 33, 120, 1, MOLDURA);
  const char *l1 = en ? (l->no_jogo ? "X: on/off  O: back to game" : "X: on/off  O: back")
                      : (l->no_jogo ? "X: liga/desliga  O: volta ao jogo" : "X: liga/desliga  O: volta");
  if (l->n <= 0) {
    char onde[80];
    snprintf(onde, sizeof(onde), en ? "(APPS/%s or %s on the Memory Card)." : "(APPS/%s ou %s no Memory Card).",
             jogo.pasta, jogo.pasta_mc);
    const char *const pt[] = {"Nenhum TRAPACAS.TXT achado.", "Ponha o arquivo ao lado do save", onde,
                              "Formato e lista: LEIA-ME."};
    const char *const in[] = {"No TRAPACAS.TXT found.", "Put the file next to the save", onde,
                              "Format and list: LEIA-ME."};
    for (int i = 0; i < 4; i++) texto_em(0, W, 60 + i * 14, en ? in[i] : pt[i], i ? BRANCO : LARANJA);
    texto_em(0, W, 202, en ? "O: back" : "O: volta", BRANCO);
    return;
  }
  int primeira = l->marcada - T_LINHAS / 2;
  if (primeira > l->n - T_LINHAS) primeira = l->n - T_LINHAS;
  if (primeira < 0) primeira = 0;
  for (int i = 0; i < T_LINHAS && primeira + i < l->n; i++) {
    const FormatoTrapaca *it = &l->itens[primeira + i];
    int y = T_Y + i * T_PASSO;
    bool marcada = primeira + i == l->marcada;
    if (marcada) {
      caixa(28, y - 2, W - 56, 12, 1, DOURADO, T->linha_marcada);
      kit_tema_icone(px, W, H, 28 - T->icone_w - 2, y + 4 - T->icone_h / 2, frame);
    }
    contorno(34, y, 8, 8, 1, it->valida ? BRANCO : CINZA);
    if (it->ligada && it->valida) fill(36, y + 2, 4, 4, 0x60E060);
    texto_ate(48, y, it->nome, !it->valida ? LARANJA : it->ligada ? DOURADO : BRANCO, W - 40 - 48);
  }
  uint32_t pisca = (frame / 20) % 2 ? DOURADO : BRANCO;
  if (primeira > 0) seta_v(W - 34, 38, -1, pisca);
  if (primeira + T_LINHAS < l->n) seta_v(W - 34, T_Y + T_LINHAS * T_PASSO - 4, 1, pisca);
  const FormatoTrapaca *m = &l->itens[l->marcada];
  texto_em(0, W, 184, l1, BRANCO);
  if (!m->valida) texto_em(0, W, 202, en ? "No valid code on this line." : "Nenhum código válido nesta linha.", LARANJA);
  else if (l->lugar) texto_em(0, W, 202, l->lugar, CINZA);
}

/* ---- carregando ---- */

void kit_ajustes_carregando(uint32_t *destino, const unsigned char *letras, const char *etapa, int passo,
                        int passos, int frame) {
  inicia(destino, letras);
  fundo(frame);
  texto_sombra(64, jogo.titulo, DOURADO, 2);
  fill(W / 2 - 100, 83, 200, 1, MOLDURA);
  texto_em(0, W, 90, "Port nativo para PlayStation 2", TEXTO);
  const int bx = 70, by = 124, bw = W - 140, bh = 6;
  fill(bx - 1, by - 1, bw + 2, bh + 2, BORDA);
  fill(bx, by, bw, bh, CAIXA);
  if (passos > 0) fill(bx, by, bw * passo / passos, bh, DOURADO);
  if (etapa) texto_em(0, W, by + 14, etapa, BRANCO);
  texto_em(0, W, 196, "Retrogames Patos de Minas", CINZA);
}

/* ---- teste do modo novo ---- */

void kit_ajustes_confirma(uint32_t *destino, const unsigned char *letras, int video, int idioma, int segundos,
                      int frame) {
  static const char *const videos[] = {"240p", "480p", "480i"};
  inicia(destino, letras);
  fundo(frame);
  char linha[64];
  if (idioma == 1) {
    texto_sombra(46, "CAN YOU SEE THIS?", DOURADO, 2);
    snprintf(linha, sizeof(linha), "Press X to keep %s.", videos[video]);
    texto_em(0, W, 80, linha, BRANCO);
    texto_em(0, W, 92, "No answer: back to the settings.", TEXTO);
  } else {
    texto_sombra(46, "A IMAGEM APARECEU?", DOURADO, 2);
    snprintf(linha, sizeof(linha), "Aperte X para ficar com o %s.", videos[video]);
    texto_em(0, W, 80, linha, BRANCO);
    texto_em(0, W, 92, "Sem resposta, volta para os ajustes.", TEXTO);
  }
  fill(W / 2 - 80, 65, 160, 1, MOLDURA);
  snprintf(linha, sizeof(linha), "%d", segundos < 0 ? 0 : segundos % 100);
  int lw = largura(linha, 5);
  texto((W - lw) / 2 + 1, 116, linha, 0x000001, 5);
  texto((W - lw) / 2, 115, linha, DOURADO, 5);
}

/* ---- erro (0.12.0) ---- */

void kit_ajustes_erro(uint32_t *destino, const unsigned char *letras, const char *titulo, const char *const *linhas,
                      int n, int frame) {
  inicia(destino, letras);
  fundo(frame);
  texto_sombra(40, titulo ? titulo : "ERRO", LARANJA, 2);
  fill(W / 2 - 100, 59, 200, 1, MOLDURA);
  if (n > 6) n = 6;
  for (int i = 0; linhas && i < n; i++)
    if (linhas[i]) texto_em(0, W, 74 + i * 14, linhas[i], i ? TEXTO : BRANCO);
  if (jogo.titulo) texto_em(0, W, 184, jogo.titulo, DOURADO);
  texto_em(0, W, 196, "Retrogames Patos de Minas", CINZA);
}

void kit_ajustes_erro_disco(uint32_t *destino, const unsigned char *letras, int idioma, const char *arquivo,
                            const char *detalhe, int frame) {
  static char l1[64], l2[64];
  const char *pasta = jogo.pasta && *jogo.pasta ? jogo.pasta : "?";
  const int en = idioma == 1;
  snprintf(l1, sizeof(l1), en ? "Put %s in" : "Coloque %s em", arquivo ? arquivo : (en ? "the game" : "o jogo"));
  snprintf(l2, sizeof(l2), "mass:/APPS/%s/", pasta);
  const char *linhas[5] = {
    l1, l2,
    en ? "(USB drive) and turn the console off and on." : "(pendrive) e desligue e ligue o console.",
    en ? "The game disc image is not part of this port." : "A imagem do jogo não vem com este port.",
    detalhe,
  };
  kit_ajustes_erro(destino, letras, en ? "GAME NOT FOUND" : "JOGO NÃO ENCONTRADO", linhas, detalhe ? 5 : 4, frame);
}

/* 0.21.0: o desenho do tema (kit_tema_*) vai junto no kit_ajustes.o; ver o começo de tema_desenho.h */
#include "tema_desenho.h"
