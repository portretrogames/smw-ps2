/* Teste de som pelo caminho do port: o player C do SMW (smw_spc_player.c) + dsp.c do Mario.
   Envia motor + amostras + banco de música da ROM, toca as músicas pedidas e grava:
   - aram.bin (RAM de som logo depois dos envios), eventos.bin (escritas no DSP com nº da amostra), mario.raw
   uso: toca_smw rom pasta banco(nivel|mundo) segundos_por_musica musica...   */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "smw_spc_player.h"
#include "snes/dsp.h"

static FILE *g_ev, *g_am;
static uint32_t g_n_amostra;
void teste_evento(int tipo, unsigned adr, unsigned val) {
  if (!g_ev) return;
  uint8_t b[8];
  memcpy(b, &g_n_amostra, 4);
  b[4] = (uint8_t)tipo; b[5] = adr & 0xff; b[6] = (adr >> 8) & 0xff; b[7] = (uint8_t)val;
  fwrite(b, 1, 8, g_ev);
}
void teste_amostra(int l, int r) {
  if (g_am) { int16_t s[2] = { (int16_t)l, (int16_t)r }; fwrite(s, 2, 2, g_am); }
  g_n_amostra++;
}

static uint8_t *g_rom;
static const uint8_t *rom_ptr(uint32_t a) { return g_rom + ((a >> 16) & 0x7f) * 0x8000 + (a & 0x7fff); }

static void quadro(SpcPlayer *p) {
  if (getenv("SEM_ECO")) { p->dsp->echoVolumeL = p->dsp->echoVolumeR = 0; }
  p->gen_samples(p);
  p->dsp->sampleOffset = 0;
}

int main(int argc, char **argv) {
  if (argc < 6) { fprintf(stderr, "uso: %s rom pasta nivel|mundo segundos musica...\n", argv[0]); return 2; }
  FILE *f = fopen(argv[1], "rb"); if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  if (n < 0x80000) { fprintf(stderr, "%s: esperado o SMW de 512 KB (sem cabeçalho)\n", argv[1]); return 1; }
  g_rom = malloc(n); if (fread(g_rom, 1, n, f) != (size_t)n) { fprintf(stderr, "leitura falhou\n"); return 1; } fclose(f);
  char c[1024];
  SpcPlayer *p = SmwSpcPlayer_Create();
  snprintf(c, sizeof c, "%s/eventos.bin", argv[2]); g_ev = fopen(c, "wb");
  p->initialize(p);
  p->upload(p, rom_ptr(0x0e8000));                                   /* motor */
  p->upload(p, rom_ptr(0x0f8000));                                   /* amostras */
  p->upload(p, rom_ptr(strcmp(argv[3], "mundo") ? 0x0eaed6 : 0x0e98b1)); /* banco de música */
  snprintf(c, sizeof c, "%s/aram.bin", argv[2]);
  f = fopen(c, "wb"); fwrite(p->ram, 1, 0x10000, f); fclose(f);
  snprintf(c, sizeof c, "%s/mario.raw", argv[2]); g_am = fopen(c, "wb");
  int seg = atoi(argv[4]);
  for (int i = 5; i < argc; i++) {
    int m = (int)strtol(argv[i], 0, 0);
    p->input_ports[2] = (uint8_t)m;          /* porta 2 = música (APUI02) */
    for (int q = 0; q < 60 * seg; q++) {
      quadro(p);
      if (q == 1) p->input_ports[2] = 0;
    }
    fprintf(stderr, "musica %02x: ate amostra %u\n", m, g_n_amostra);
  }
  fclose(g_ev); fclose(g_am);
  return 0;
}
