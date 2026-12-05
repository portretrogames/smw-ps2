/* Abertura do port SNES no PS2 (kit 0.11.0): a abertura em si (vinheta com a logomarca 3D, titulo e
 * "Apoie o projeto" com o QR do Pix) agora e a de todos os ports, kit/abertura.h (src/abertura.c). Aqui fica
 * so o que e do jeito da camada SNES: mostrar o quadro pelo gsKit (com a suavizacao do jogo), ler os botoes
 * pela libpad e mandar o som ao audsrv; mais o bip dos menus e o desenho de textura suavizado. */
#include "jogo_snes.h"   /* do jogo: títulos */
#include "intro.h"
#include "../desenho.h"
#include "kit/abertura.h"
#include <audsrv.h>
#include <kernel.h>
#include <libpad.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define W KIT_ABERTURA_W
#define H KIT_ABERTURA_H
/* RATE: a taxa que main.c configurou no audsrv (a vinheta vai direto a ele). v4l: no som exato o
   audsrv esta a 48 kHz; no SPU2 continua a 32 kHz. O bip dos menus e outra coisa: ele vai junto com
   o som do jogo por ksnes_som_menu (32 kHz, convertido em main.c), por isso usa BLIP_RATE. */
#ifdef KSNES_SOM_SPU2
#define RATE 32000
#else
#define RATE 48000
#endif
#define BLIP_RATE 32000

static unsigned read_buttons(void) {
  unsigned now = 0;
  for (int port = 0; port < 2; port++) {
    struct padButtonStatus status;
    int state = padGetState(port, 0);
    if ((state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) && padRead(port, 0, &status) > 0)
      now |= 0xFFFFu ^ status.btns;
  }
  return now;
}

/* Desenha a textura t na tela, de (x0, y0) a (x1, y1), usando u1 x v1 texels.
   suave 0: pixels nitidos; 2: filtro bilinear do GS; 1: metade de cada (o
   desenho nitido e, por cima, o suave com 50% de transparencia). */
void ksnes_sprite_suave(GSGLOBAL *gs, GSTEXTURE *t, float x0, float y0, float x1, float y1, float u1,
                      float v1, int suave) {
  u8 enabled = gs->PrimAlphaEnable;
  /* O filtro bilinear le o texel vizinho: na borda, repete a ultima coluna
     e a ultima linha usadas em vez de ler o que vem depois na VRAM. */
  gs->Clamp->MINU = 0, gs->Clamp->MAXU = (int)u1 - 1;
  gs->Clamp->MINV = 0, gs->Clamp->MAXV = (int)v1 - 1;
  gsKit_set_clamp(gs, GS_CMODE_REGION_CLAMP);
  t->Filter = suave >= 2 ? GS_FILTER_LINEAR : GS_FILTER_NEAREST;
  gs->PrimAlphaEnable = GS_SETTING_OFF;
  gsKit_prim_sprite_texture(gs, t, x0, y0, 0, 0, x1, y1, u1, v1, 1, GS_SETREG_RGBAQ(128, 128, 128, 128, 0));
  if (suave == 1) {
    /* Cor = metade da textura suave + metade do que ja esta na tela. */
    gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 2, 1, 0x40), 0);
    t->Filter = GS_FILTER_LINEAR;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    gsKit_prim_sprite_texture(gs, t, x0, y0, 0, 0, x1, y1, u1, v1, 2, GS_SETREG_RGBAQ(128, 128, 128, 128, 0));
  }
  gs->PrimAlphaEnable = enabled;
}

/* Converte o quadro para o GS (0xAABBGGRR) com o brilho 0..128 e mostra
   ocupando a tela (480p: 448 linhas centradas nas 480). */
void ksnes_mostra_quadro(GSGLOBAL *gs, GSTEXTURE *tex, uint32_t *quadro, bool p480, int bright, int suave) {
  unsigned k = (unsigned)bright * 2;
  const int n = (int)(tex->Width * tex->Height);
  for (int i = 0; i < n; i++) {
    uint32_t p = quadro[i], r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
    if (k < 256) r = r * k >> 8, g = g * k >> 8, b = b * k >> 8;
    quadro[i] = 0x80000000u | (b << 16) | (g << 8) | r;
  }
  SyncDCache(quadro, quadro + n);
  gs->PrimAlphaEnable = GS_SETTING_OFF;
  gsKit_clear(gs, GS_SETREG_RGBAQ(0, 0, 0, 0, 0));
  gsKit_texture_send_inline(gs, tex->Mem, tex->Width, tex->Height, tex->Vram, tex->PSM, tex->TBW, GS_CLUT_NONE);
  float top = p480 ? 16.0f : 0.0f, height = p480 ? 2.0f * tex->Height : (float)gs->Height;
  ksnes_sprite_suave(gs, tex, 0, top, gs->Width, top + height, tex->Width, tex->Height, suave);
  gsKit_queue_exec(gs);
  gsKit_finish();
  gsKit_sync_flip(gs);
}

/* ---- o port SNES para o kit_abertura ---- */
typedef struct {
  GSGLOBAL *gs;
  GSTEXTURE tex;
  bool p480;
  int suave;
} Saida;

static void mostra(void *ctx, uint32_t *quadro, int brilho) {
  Saida *s = ctx;
  s->tex.Mem = (u32 *)quadro;
  ksnes_mostra_quadro(s->gs, &s->tex, quadro, s->p480, brilho, s->suave);
}

static unsigned botoes(void *ctx) {
  (void)ctx;
  unsigned b = read_buttons(), r = 0;
  if (b & PAD_START) r |= KIT_ABERTURA_START;
  if (b & PAD_CROSS) r |= KIT_ABERTURA_X;
  return r;
}

static int som_livre(void *ctx) {
  (void)ctx;
  return audsrv_available() / 4;
}

static void som_manda(void *ctx, const int16_t *estereo, int quadros) {
  (void)ctx;
  audsrv_play_audio((const char *)estereo, quadros * 4);
}

/* Um "blip" curto ao trocar de opcao. Ele nao vai direto para o audsrv: o
   IOP le o buffer circular sem parar e, se nada novo chega, toca de novo o
   que ficou nele (o bip repetia a cada 0,1 s). ksnes_som_menu() manda o bip
   junto com o silencio de cada quadro dos menus. */
#define BLIP_FRAMES (BLIP_RATE / 25)
static int16_t blip_buf[BLIP_FRAMES];
static int blip_pos = BLIP_FRAMES;  /* amostras do bip que ja tocaram */
void ksnes_blip(bool audio_ok) {
  if (!audio_ok) return;
  if (!blip_buf[1]) {
    float a = 2 * 3.14159265f * 880.0f / BLIP_RATE;
    for (int i = 0; i < BLIP_FRAMES; i++) {
      float env = 1.0f - (float)i / BLIP_FRAMES;
      blip_buf[i] = (int16_t)(sinf(a * i) * env * env * 0.18f * 32767);
    }
  }
  blip_pos = 0;
}

void ksnes_som_menu(int16_t *stereo, int frames) {
  for (int i = 0; i < frames; i++) {
    int16_t v = 0;
    if (blip_pos < BLIP_FRAMES) v = blip_buf[blip_pos++];
    stereo[i * 2] = stereo[i * 2 + 1] = v;
  }
}

void ksnes_intro(GSGLOBAL *gs, bool p480, bool audio_ok, const char *version, int suave) {
  ksnes_intro_em(gs, 0, p480, audio_ok, version, suave);
}

/* 0.9.5: vram != 0 = usa essa área (do port, livre durante a abertura) em vez de pedir uma ao gsKit. No 480p do
   RnRR sobravam só 80 KB e a abertura era pulada (pedido do agente do RnRR, 03/12/2026). */
void ksnes_intro_em(GSGLOBAL *gs, u32 vram, bool p480, bool audio_ok, const char *version, int suave) {
  static Saida s;
  s.gs = gs, s.p480 = p480, s.suave = suave;
  s.tex.Width = W;
  s.tex.Height = H;
  s.tex.PSM = GS_PSM_CT32;
  s.tex.Filter = GS_FILTER_NEAREST;
  s.tex.TBW = W / 64;
  s.tex.Vram = vram ? vram : gsKit_vram_alloc(gs, gsKit_texture_size(W, H, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
  if (s.tex.Vram == GSKIT_ALLOC_ERROR) return;  /* sem VRAM: vai direto ao jogo */
  KitAbertura a = {
      .titulo1 = JOGO_SNES_INTRO_L1, .titulo2 = JOGO_SNES_INTRO_L2, .versao = version,
      .apoio3 = JOGO_SNES_APOIO_L3, .apoio4 = JOGO_SNES_APOIO_L4, .ctx = &s,
      .mostra = mostra, .botoes = botoes,
      .taxa_som = audio_ok ? RATE : 0, .som_livre = som_livre, .som_manda = som_manda,
  };
  kit_abertura(&a);
}
