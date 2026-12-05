/* Teste de som: roda a ROM no núcleo do Mario (APU de verdade) e grava
   - eventos.bin: (amostra u32, tipo u8, endereço u16, valor u8) para cada escrita na RAM de som / registrador do DSP
   - mario.raw:   amostras estéreo s16 que o dsp.c do Mario gerou
   uso: roda_som rom segundos pasta_saida */
#define main main_rom
#include "roda_rom.c"
#undef main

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

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "uso: %s rom segundos pasta\n", argv[0]); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *rom = malloc(n); fread(rom, 1, n, f); fclose(f);
  uint8_t *ram = calloc(1, 0x20000);
  Snes *s = snes_init(ram);
  g_snes = s;
  if (!snes_loadRom(s, rom, (int)n)) { fprintf(stderr, "loadRom falhou\n"); return 1; }
  char p[1024];
  snprintf(p, sizeof p, "%s/eventos.bin", argv[3]); g_ev = fopen(p, "wb");
  snprintf(p, sizeof p, "%s/mario.raw", argv[3]); g_am = fopen(p, "wb");
  snes_reset(s, true);
  static uint8_t pix[512 * 4 * 480];
  int quadros = atoi(argv[2]) * 60;
  for (int q = 0; q < quadros; q++) {
    PpuBeginDrawing(s->ppu, pix, 256 * 4, kPpuRenderFlags_NewRenderer);
    snes_runFrame(s);
    if (getenv("TRACO") && (q < 30 || q % 60 == 0)) fprintf(stderr, "q%d cpu %02x:%04x spc %04x in %02x %02x %02x %02x out %02x %02x %02x %02x\n", q, s->cpu->k, s->cpu->pc, s->apu->spc->pc, s->apu->inPorts[0], s->apu->inPorts[1], s->apu->inPorts[2], s->apu->inPorts[3], s->apu->outPorts[0], s->apu->outPorts[1], s->apu->outPorts[2], s->apu->outPorts[3]);
  }
  fclose(g_ev); fclose(g_am);
  fprintf(stderr, "amostras %u (%.2f s a 32000 Hz)\n", g_n_amostra, g_n_amostra / 32000.0);
  return 0;
}
