/* Cenários sintéticos iguais para os dois DSPs: cada recurso isolado (ADSR, GAIN, tom, ruído, eco, PMON, volume negativo).
   Usa as amostras BRR do SMW (aram.bin do toca_smw). Grava eventos.bin, mario.raw, aram.bin e cenarios.txt.
   uso: dsp_sintetico aram.bin pasta */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "snes/dsp.h"

static FILE *g_ev, *g_am;
static uint32_t g_n;
static Dsp *g_dsp;
void teste_evento(int tipo, unsigned adr, unsigned val) {
  uint8_t b[8]; memcpy(b, &g_n, 4);
  b[4] = (uint8_t)tipo; b[5] = adr & 0xff; b[6] = (adr >> 8) & 0xff; b[7] = (uint8_t)val;
  fwrite(b, 1, 8, g_ev);
}
void teste_amostra(int l, int r) { int16_t s[2] = { (int16_t)l, (int16_t)r }; fwrite(s, 2, 2, g_am); g_n++; }
static void w(int r, int v) { dsp_write(g_dsp, r, v); }
static void roda(int amostras) { for (int i = 0; i < amostras; i++) dsp_cycle(g_dsp); g_dsp->sampleOffset = 0; }

static FILE *g_cen;
static void cenario(const char *nome) {
  w(0x5C, 0xFF); roda(800);                /* KOF em tudo e espera soltar */
  w(0x5C, 0x00);
  for (int v = 0; v < 8; v++) { w(v * 16 + 0, 0); w(v * 16 + 1, 0); w(v * 16 + 5, 0); w(v * 16 + 7, 0); }
  w(0x2D, 0); w(0x3D, 0); w(0x4D, 0); w(0x2C, 0); w(0x3C, 0); w(0x0D, 0);
  w(0x6C, 0x20); w(0x0C, 0x7F); w(0x1C, 0x7F); w(0x5D, 0x80);
  roda(64);
  fprintf(g_cen, "%u %s\n", g_n, nome);
}
static void voz(int v, int amostra, int tom, int vl, int vr, int adsr1, int adsr2, int gain) {
  w(v * 16 + 0, vl); w(v * 16 + 1, vr); w(v * 16 + 2, tom & 0xff); w(v * 16 + 3, tom >> 8);
  w(v * 16 + 4, amostra); w(v * 16 + 5, adsr1); w(v * 16 + 6, adsr2); w(v * 16 + 7, gain);
}

int main(int argc, char **argv) {
  static uint8_t ram[0x10000];
  if (argc < 3) { fprintf(stderr, "uso: %s aram.bin pasta [amostra]\n", argv[0]); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f || fread(ram, 1, 0x10000, f) != 0x10000) { fprintf(stderr, "%s: precisa de 64 KB\n", argv[1]); return 1; }
  fclose(f);
  char c[1024];
  snprintf(c, sizeof c, "%s/aram.bin", argv[2]); f = fopen(c, "wb"); fwrite(ram, 1, 0x10000, f); fclose(f);
  snprintf(c, sizeof c, "%s/eventos.bin", argv[2]); g_ev = fopen(c, "wb");
  snprintf(c, sizeof c, "%s/mario.raw", argv[2]); g_am = fopen(c, "wb");
  snprintf(c, sizeof c, "%s/cenarios.txt", argv[2]); g_cen = fopen(c, "w");
  g_dsp = dsp_init(ram);
  dsp_reset(g_dsp);
  const int S = 32000;
  int amostra = argc > 3 ? atoi(argv[3]) : 3;

  cenario("gain_direto_tom_1000");      voz(0, amostra, 0x1000, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S);
  cenario("tons_0800_2000_3fff");       voz(0, amostra, 0x0800, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S / 2);
                                        w(0x02, 0x00); w(0x03, 0x20); roda(S / 2); w(0x02, 0xff); w(0x03, 0x3f); roda(S / 2);
  cenario("tom_0800");                  voz(0, amostra, 0x0800, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S);
  cenario("tom_2000");                  voz(0, amostra, 0x2000, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S);
  cenario("tom_3fff");                  voz(0, amostra, 0x3FFF, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S);
  cenario("tom_0123_grave");            voz(0, amostra, 0x0123, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S);
  cenario("8_vozes_sem_saturar");       for (int v = 0; v < 8; v++) voz(v, amostra, 0x1000 + v * 0x123, 0x0C, 0x0C, 0, 0, 0x7F); w(0x4C, 0xFF); roda(S);
  cenario("2_vozes_iguais");            for (int v = 0; v < 2; v++) voz(v, amostra, 0x1000, 0x30, 0x30, 0, 0, 0x7F); w(0x4C, 0x03); roda(S);
  cenario("adsr_8f_e0");                voz(0, amostra, 0x1000, 0x40, 0x40, 0x8F, 0xE0, 0); w(0x4C, 1); roda(S); w(0x5C, 1); roda(S / 2);
  cenario("adsr_lento_a3_6a");          voz(0, amostra, 0x1000, 0x40, 0x40, 0xA3, 0x6A, 0); w(0x4C, 1); roda(S); w(0x5C, 1); roda(S / 2);
  cenario("gain_sobe_linear_dc");       voz(0, amostra, 0x1000, 0x40, 0x40, 0, 0, 0xDC); w(0x4C, 1); roda(S);
  cenario("gain_sobe_curva_fc");        voz(0, amostra, 0x1000, 0x40, 0x40, 0, 0, 0xFC); w(0x4C, 1); roda(S);
  cenario("gain_desce_linear_9a");      voz(0, amostra, 0x1000, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S / 4); w(0x07, 0x9A); roda(S);
  cenario("gain_desce_exp_ba");         voz(0, amostra, 0x1000, 0x40, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S / 4); w(0x07, 0xBA); roda(S);
  cenario("volume_negativo_c0_40");     voz(0, amostra, 0x1000, 0xC0, 0x40, 0, 0, 0x7F); w(0x4C, 1); roda(S);
  cenario("8_vozes_saturando");         for (int v = 0; v < 8; v++) voz(v, amostra, 0x1000 + v * 0x123, 0x7F, 0x7F, 0, 0, 0x7F); w(0x4C, 0xFF); roda(S);
  cenario("ruido_clock_1c");            voz(0, amostra, 0x1000, 0x40, 0x40, 0, 0, 0x7F); w(0x3D, 1); w(0x6C, 0x3C); w(0x4C, 1); roda(S);
  cenario("pmon_voz0_modula_voz1");     voz(0, amostra, 0x0400, 0x00, 0x00, 0, 0, 0x7F); voz(1, amostra, 0x1000, 0x40, 0x40, 0, 0, 0x7F);
                                        w(0x2D, 2); w(0x4C, 3); roda(S);
  cenario("eco_fir_passa_tudo");        voz(0, amostra, 0x1000, 0x40, 0x40, 0x8F, 0xE0, 0);
                                        w(0x0F, 0x7F); for (int k = 1; k < 8; k++) w(k * 16 + 0x0F, 0);
                                        w(0x6D, 0x60); w(0x7D, 2); w(0x0D, 0x60); w(0x2C, 0x40); w(0x3C, 0x40); w(0x4D, 1); w(0x6C, 0x00);
                                        w(0x4C, 1); roda(S / 2); w(0x5C, 1); roda(S);
  cenario("eco_fir_passa_baixa");       voz(0, amostra, 0x1000, 0x40, 0x40, 0x8F, 0xE0, 0);
                                        { int fir[8] = { 0x0C, 0x21, 0x2B, 0x2B, 0x13, 0xFE, 0xF3, 0xF9 }; for (int k = 0; k < 8; k++) w(k * 16 + 0x0F, fir[k]); }
                                        w(0x6D, 0x60); w(0x7D, 2); w(0x0D, 0x70); w(0x2C, 0x50); w(0x3C, 0xB0); w(0x4D, 1); w(0x6C, 0x00);
                                        w(0x4C, 1); roda(S / 2); w(0x5C, 1); roda(S);
  cenario("fim");
  fclose(g_ev); fclose(g_am); fclose(g_cen);
  return 0;
}
