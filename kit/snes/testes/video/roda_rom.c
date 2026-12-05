/* roda_rom.c — roda uma ROM de SNES no "snes/" do port do Mario (LakeSnes/snesrev, com a PPU do port) no PC e
 * grava a tela de um quadro em PPM. Teste de 04/12/2026 (ROMs de teste da SNESdev contra o Mesen).
 * Uso: roda_rom <rom.sfc> <quadros> <saida.ppm> [velha]   ("velha": a PPU antiga, ppu_old.c) */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "snes/snes.h"
#include "snes/ppu.h"
#include "snes/cpu.h"
#include "snes/cart.h"
#include "snes/apu.h"

/* globais que o resto do port (RTL do Mario) define; aqui só o mínimo para o snes/ rodar sozinho */
bool g_new_ppu = true;
Snes *g_snes;
bool g_is_uploading_apu;
extern bool g_debug_apu_cycles;
bool g_fail;
uint8_t game_id = 0;
uint16_t g_smw_extra_font[64 * 8];
void RtlSetUploadingApu(bool u) { g_is_uploading_apu = u; }
int CpuOpcodeHook(uint32_t addr) { (void)addr; return 0; }
bool HookedFunctionRts(int is_long) { (void)is_long; return false; }
void RtlApuWrite(uint32_t adr, uint8_t val) { (void)adr; (void)val; }
void getProcessorStateCpu(Snes *s, char *line) { (void)s; line[0] = 0; }
void getProcessorStateSpc(Apu *a, char *line) { (void)a; line[0] = 0; }
void Die(const char *msg) { fprintf(stderr, "Die: %s\n", msg); exit(3); }

/* cabeçalho LoROM em $7FC0, HiROM em $FFC0: o que tiver o checksum e o complemento somando $FFFF */
static int nota(const uint8_t *r, long n, long base) {
  if (base + 0x40 > n) return -1;
  int sc = 0;
  unsigned ck = r[base + 0x1E] | r[base + 0x1F] << 8, cp = r[base + 0x1C] | r[base + 0x1D] << 8;
  if ((ck ^ cp) == 0xFFFF) sc += 4;
  unsigned vet = r[base + 0x3C] | r[base + 0x3D] << 8;   /* vetor de reset */
  if (vet >= 0x8000) sc += 2;
  if (((r[base + 0x15] & 1) != 0) == (base == 0xFFC0)) sc += 1;   /* modo do mapa */
  return sc;
}
bool snes_loadRom(Snes *s, const uint8_t *data, int length) {
  long off = (length % 1024) == 512 ? 512 : 0;   /* cabeçalho de copiador */
  const uint8_t *r = data + off; long n = length - off;
  int lo = nota(r, n, 0x7FC0), hi = nota(r, n, 0xFFC0);
  if (lo < 0 && hi < 0) { fprintf(stderr, "ROM curta demais (%ld bytes)\n", n); return false; }
  long base = hi > lo ? 0xFFC0 : 0x7FC0;
  int sram = r[base + 0x18] ? (0x400 << r[base + 0x18]) : 0;
  if (sram > 0x80000) sram = 0x80000;
  fprintf(stderr, "ROM %ld bytes, %s, SRAM %d\n", n, base == 0xFFC0 ? "HiROM" : "LoROM", sram);
  cart_load(s->cart, base == 0xFFC0 ? 2 : 1, (uint8_t *)r, (int)n, sram);
  return true;
}

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "uso: %s rom quadros saida.ppm [velha]\n", argv[0]); return 2; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 1; }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *rom = malloc(n); fread(rom, 1, n, f); fclose(f);
  if (argc > 4 && !strcmp(argv[4], "velha")) g_new_ppu = false;
  uint8_t *ram = calloc(1, 0x20000);
  Snes *s = snes_init(ram);
  g_snes = s;
  if (!snes_loadRom(s, rom, (int)n)) { fprintf(stderr, "loadRom falhou\n"); return 1; }
  snes_reset(s, true);
  static uint8_t pix[512 * 4 * 480];
  int quadros = atoi(argv[2]);
  for (int q = 0; q < quadros; q++) {
    memset(pix, 0, sizeof(pix));
    PpuBeginDrawing(s->ppu, pix, 256 * 4, kPpuRenderFlags_NewRenderer);
    snes_runFrame(s);
  }
  { Ppu *p = s->ppu;
    fprintf(stderr, "PPU: modo %d bgmode %02x tm %02x ts %02x cgwsel %02x cgadsub %02x fixa %04x bgTileAdr %04x bgXsc %02x %02x %02x %02x inidisp %02x\n",
            PPU_mode(p), p->bgmode, p->screenEnabled[0], p->screenEnabled[1], p->cgwsel, p->cgadsub, p->fixedColor,
            p->bgTileAdr, p->bgXsc[0], p->bgXsc[1], p->bgXsc[2], p->bgXsc[3], p->inidisp); }
  FILE *o = fopen(argv[3], "wb");
  fprintf(o, "P6\n256 224\n255\n");
  for (int y = 0; y < 224; y++)
    for (int x = 0; x < 256; x++) {
      uint32_t c; memcpy(&c, pix + (size_t)y * 256 * 4 + x * 4, 4);
      unsigned char rgb[3] = { (unsigned char)(c), (unsigned char)(c >> 8), (unsigned char)(c >> 16) };
      fwrite(rgb, 1, 3, o);
    }
  fclose(o);
  return 0;
}
