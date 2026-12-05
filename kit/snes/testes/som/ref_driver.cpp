// Referência de verdade: o driver de som ORIGINAL do SMW (código SPC700 da ROM) rodando no Snes_Spc do blargg (via libgme, só estudo).
// Usa a RAM de som depois dos envios (aram.bin do toca_smw), começa em $0500 e pede as mesmas músicas, 534 amostras por quadro.
// uso: ref_driver aram.bin saida.raw segundos musica...
#include "Snes_Spc.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ipl.h"   // gerado pelo preparar.sh a partir do apu.c do port (os 64 bytes do IPL não ficam no kit)

int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "uso: %s aram.bin saida.raw segundos musica...\n", argv[0]); return 2; }
  static uint8_t f[0x10200];
  memset(f, 0, sizeof f);
  memcpy(f, "SNES-SPC700 Sound File Data v0.30", 33); f[33] = 26; f[34] = 26; f[35] = 26; f[36] = 30;
  f[0x25] = 0x00; f[0x26] = 0x05;          // PC = $0500 (pulo do envio do motor)
  f[0x2A] = 0x02; f[0x2B] = 0xEF;          // PSW, SP como o IPL deixa
  FILE *a = fopen(argv[1], "rb"); fread(f + 0x100, 1, 0x10000, a); fclose(a);
  f[0x100 + 0xF1] = 0xB0;                  // CONTROL: ROM do IPL visível, portas limpas
  for (int i = 0xF4; i <= 0xF7; i++) f[0x100 + i] = 0;
  f[0x10100 + 0x6C] = 0xE0;                // FLG como no reset; o resto dos registradores do DSP zerado (igual ao Mario)
  memcpy(f + 0x101C0, ipl, 64);
  static Snes_Spc spc;
  spc.init();
  spc.init_rom(ipl);
  const char *e = spc.load_spc(f, sizeof f);
  if (e) { fprintf(stderr, "load_spc: %s\n", e); return 1; }
  if (getenv("SEM_ECO")) spc.disable_echo(true);
  FILE *o = fopen(argv[2], "wb");
  int seg = atoi(argv[3]);
  static short buf[534 * 2];
  for (int p = 0; p < 4; p++) spc.write_port(0, p, 0);
  for (int q = 0; q < 60; q++) spc.play(534 * 2, buf);   /* deixa o driver se iniciar (1 s) antes do 1o pedido */
  for (int i = 4; i < argc; i++) {
    int m = (int)strtol(argv[i], 0, 0);
    spc.write_port(0, 2, m);
    for (int q = 0; q < 60 * seg; q++) {
      spc.play(534 * 2, buf);
      fwrite(buf, 2, 534 * 2, o);
      if (q == 1) spc.write_port(0, 2, 0);
    }
  }
  fclose(o);
#ifdef REGS_FIM
  fprintf(stderr, "DSP no fim: ESA %02x EDL %02x EFB %02x EVOL %02x %02x EON %02x FLG %02x FIR", spc.dsp.read(0x6d), spc.dsp.read(0x7d), spc.dsp.read(0x0d), spc.dsp.read(0x2c), spc.dsp.read(0x3c), spc.dsp.read(0x4d), spc.dsp.read(0x6c));
  for (int k = 0; k < 8; k++) fprintf(stderr, " %02x", spc.dsp.read(k * 16 + 15));
  fprintf(stderr, "\n");
#endif
  return 0;
}
