// Reproduz eventos.bin no SPC_DSP do blargg (referência) e grava blargg.raw (s16 estéreo, 32 kHz).
// uso: replay_blargg pasta
#include "SPC_DSP.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <cstdint>
#include <cstdlib>

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "uso: %s pasta\n", argv[0]); return 2; }
  char p[1024];
  snprintf(p, sizeof p, "%s/eventos.bin", argv[1]);
  FILE *f = fopen(p, "rb"); if (!f) { perror(p); return 1; }
  std::vector<uint8_t> ev;
  { uint8_t b[65536]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) ev.insert(ev.end(), b, b + k); }
  fclose(f);
  snprintf(p, sizeof p, "%s/mario.raw", argv[1]);
  f = fopen(p, "rb"); fseek(f, 0, SEEK_END); long total = ftell(f) / 4; fclose(f);

  static uint8_t aram[0x10000];
  static SPC_DSP dsp(aram);
  dsp.reset();
  if (!getenv("REGS_REAIS")) { uint8_t zerados[128] = {0}; zerados[0x6C] = 0xE0; dsp.load(zerados); } /* igual ao dsp_reset do Mario */
  snprintf(p, sizeof p, "%s/aram.bin", argv[1]);
  if ((f = fopen(p, "rb"))) { fread(aram, 1, 0x10000, f); fclose(f); fprintf(stderr, "aram.bin carregado\n"); }
  std::vector<short> saida(total * 2 + 64);
  size_t i = 0, nev = ev.size() / 8;
  short buf[2 * 4];
  int atraso = argc > 2 ? atoi(argv[2]) : 0;
  if (atraso) snprintf(p, sizeof p, "%s/blargg_atraso%d.raw", argv[1], atraso); else snprintf(p, sizeof p, "%s/blargg.raw", argv[1]);
  FILE *o = fopen(p, "wb");
  for (long a = 0; a < total; a++) {
    while (i < nev) {
      uint32_t n; memcpy(&n, &ev[i * 8], 4);
      if ((long long)n + atraso > (long long)a) break;
      uint8_t tipo = ev[i * 8 + 4]; unsigned adr = ev[i * 8 + 5] | (ev[i * 8 + 6] << 8); uint8_t v = ev[i * 8 + 7];
      if (tipo == 0) aram[adr] = v; else dsp.write(adr, v);
      i++;
    }
    dsp.set_output(buf, 4);
    dsp.run(32);
    int k = dsp.sample_count();
    if (k >= 2) fwrite(buf, 2, 2, o); else { short z[2] = {0, 0}; fwrite(z, 2, 2, o); }
  }
  fclose(o);
  snprintf(p, sizeof p, "%s/aram_final_blargg.bin", argv[1]); o = fopen(p, "wb"); fwrite(aram, 1, 0x10000, o); fclose(o);
  fprintf(stderr, "eventos %zu de %zu aplicados, %ld amostras\n", i, nev, total);
  return 0;
}
