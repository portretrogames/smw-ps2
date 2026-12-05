#ifndef PPU_H
#define PPU_H

#include "../types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "saveload.h"

typedef struct Ppu Ppu;

#include "snes.h"

typedef struct BgLayer {
  uint16_t xhScroll;
  uint16_t xvScroll;
  bool xtilemapWider;
  bool xtilemapHigher;
  uint16_t xtilemapAdr;
  uint16_t xtileAdr;
  bool xxbigTiles;
  bool xxmosaicEnabled;
} BgLayer;

enum {
  kPpuXPixels = 448,
  kPpuExtraLeftRight = 96,
};

typedef uint16_t PpuZbufType;

typedef struct PpuPixelPrioBufs {
  // This holds the prio in the upper 8 bits and the color in the lower 8 bits.
  PpuZbufType data[kPpuXPixels];
} PpuPixelPrioBufs __attribute__((aligned(16)));

/* Keep 33 candidates to preserve the order of sprite/tile overflow checks. */
typedef struct PpuSpriteLine {
  uint8_t count;
  uint8_t sprite[128];
} PpuSpriteLine;

typedef struct PpuSprite {
  int16_t x;
  uint16_t attributes, tileAddress, z;
  uint8_t y, size;
} PpuSprite;

enum {
  kPpuRenderFlags_NewRenderer = 1,
  // Render mode7 upsampled by 4x4
  kPpuRenderFlags_4x4Mode7 = 2,
  // Use 240 height instead of 224
  kPpuRenderFlags_Height240 = 4,
  // Disable sprite render limits
  kPpuRenderFlags_NoSpriteLimits = 8,
};

typedef struct Layer {
  bool xmainScreenEnabled;
  bool xsubScreenEnabled;
  bool xmainScreenWindowed;
  bool xsubScreenWindowed;
} Layer;

typedef struct WindowLayer {
  bool xwindow1enabled;
  bool xwindow2enabled;
  bool xwindow1inversed;
  bool xwindow2inversed;
  uint8_t xmaskLogic;
} WindowLayer;

#define PPU_SAVESTATE_REGS_SIZE 0x40
#define PPU_SAVESTATE_MEM_SIZE 0x10420

typedef struct PpuWideTile {
  uint16_t tile;
  int x, y, run;
} PpuWideTile;

/* A contiguous source projection for one scanline band. */
typedef struct PpuWideSpan {
  int x, y, end;
  bool map16;
} PpuWideSpan;

struct Ppu {
  // Snes registers. Saved to snapshot. Need to be stable
  // -- START OF SNAPSHOT, 0x40 bytes
  uint8 inidisp;
  uint8 obsel;
  uint8 oamaddl;
  uint8 oamaddh;
  uint8 bgmode;
  uint8 mosaic;
  uint8 bgXsc[4];
  uint16 bgTileAdr;
  uint8 m7sel;
  uint8 setini;
  uint16 hScroll[4];
  uint16 vScroll[4];
  int16_t m7matrix[8]; // a, b, c, d, x, y, h, v
  uint16 fixedColor;
  uint32 windowsel;
  uint8 window1left;
  uint8 window1right;
  uint8 window2left;
  uint8 window2right;
  uint16 wbgobjlog;
  uint8 screenEnabled[2];
  uint8 screenWindowed[2];
  uint8 cgadsub;
  uint8 cgwsel;
  // -- END OF SNAPSHOT

  Snes *snes;

  // vram access
  uint16_t vramPointer;
  bool vramIncrementOnHigh;
  uint8_t vramRemapMode;
  uint8_t vramIncrement;
  uint16_t vramReadBuffer;
  // cgram access
  uint8_t cgramPointer;
  bool cgramSecondWrite;
  uint8_t cgramBuffer;
  // oam access
  uint8_t oamAdr;
  bool oamInHigh;
  bool oamSecondWrite;
  uint8_t oamBuffer;
  bool timeOver;
  bool rangeOver;
  uint8_t scrollPrev;
  uint8_t scrollPrev2;
  uint8_t mosaicStartLine;
  uint8_t m7prev;
  // mode 7 internal
  int32_t m7startX;
  int32_t m7startY;
  // settings
  bool evenFrame;
  bool frameOverscan; // if we are overscanning this frame (determined at 0,225)
  bool frameInterlace; // if we are interlacing this frame (determined at start vblank)
  // latching
  uint16_t hCount;
  uint16_t vCount;
  bool hCountSecond;
  bool vCountSecond;
  bool countersLatched;
  // pixel buffer (xbgr)
  // times 2 for even and odd frame

  /* Wide hooks are presentation state; the hardware snapshot is unchanged. */
  bool (*wideTile)(struct Ppu *, unsigned, int, int, PpuWideTile *);
  int16_t wideOamX[128];
  bool wideOamValid[128];
  uint8_t extraLeftCur, extraRightCur, extraLeftRight;
  /* Port SMW PS2 (v0.13.5): colunas extras da cena (g_largo). extraLeftCur e
     extraRightCur dizem quanto desenhar de cada lado e podem ser 0 numa cena
     larga (pontas da fase); o resto do desenho largo segue largoCena. */
  uint8_t largoCena;
  uint8_t lastMosaicModulo;
  uint8_t lastBrightnessMult;
  bool lineHasSprites;
  PpuPixelPrioBufs bgBuffers[2];
  PpuPixelPrioBufs objBuffer;
  uint32_t renderPitch;
  uint8_t *renderBuffer;
  uint8_t brightnessMult[32 + 31];
  uint8_t brightnessMultHalf[32 * 2];
  uint8_t mosaicModulo[kPpuXPixels];

  void *pad2;

  // -- START OF SNAPSHOT, 0x10420 bytes
  uint16_t cgram[0x100] __attribute__((aligned(16)));
  uint16_t oam[0x100];
  uint8_t highOam[0x20];
  uint16_t vram[0x8000];
  // -- END OF SNAPSHOT

  /* Presentation caches, outside the emulated register/memory snapshot. */
  uint32_t paletteRgb[256];
  uint8_t paletteBrightness;
  bool paletteValid;
  uint32_t backdropMathRgb[2][256];
  uint8_t backdropMathControl, backdropMathValid;

  bool spriteListsValid;
  PpuSprite spriteCache[128];
  PpuSpriteLine spriteLines[256];

  /* Prepared once per contiguous band; legacy wideTile remains a reference
     fallback. Appended to keep the independent v006 oracle's field offsets. */
  bool (*wideSpan)(struct Ppu *,unsigned,int,int,PpuWideSpan *);
  bool (*wideMapTile)(unsigned,int,int,uint16_t *);
  /* Allow cached backdrop blends when OBJ math is also enabled. */
  bool wideBackdropMath;
  /* Presentation caches, outside the hardware snapshot and saved state. */
  uint32_t layer3MathRgb[32][256];
  uint32_t layer3MathValid;
  uint8_t layer3MathControl;
  bool wideMapIris;

  /* Port SMW PS2 (12/2026): desenho pelo GS (snes/ppu_gs.c). Chamado em cada
     ppu_runLine, depois dos sprites da linha: na linha 0 avisa o começo do
     quadro; nas outras, true = a linha foi pelo GS e o desenhador de software
     não roda. NULL = desligado (como sempre foi). */
  bool (*gsLinha)(struct Ppu *, int);
  /* Sobe a cada mudança na CGRAM ($2122 e RtlUpdatePalette). */
  uint32_t cgramVersao;
  /* Colunas que os OBJ da linha podem ter tocado no objBuffer (ppu_evaluateSprites):
     objX0..objX1-1, contadas da coluna 0 da tela nativa (as extras do 16:9 ficam fora
     de 0-255). Valem quando lineHasSprites. */
  int16_t objX0, objX1;
};

/* Para o desenho pelo GS (snes/ppu_gs.c): as cores prontas (com o brilho),
   como o desenhador de software usa. */
const uint32_t *PpuGsPaleta(Ppu *ppu);
/* Mistura do fundo com a tela secundária (o atalho do PpuDrawWholeLine para
   $2131 = 0x20): índice i = fundo + cor i; o 0 = fundo + cor fixa. */
const uint32_t *PpuGsPaletaFundo(Ppu *ppu);
/* A mistura de duas cores da CGRAM (a e b, 15 bits) como o desenhador faz
   (PpuBlendRgb): soma ou subtrai, metade se half, com o brilho. */
uint32_t PpuGsMistura(Ppu *ppu, unsigned a, unsigned b, bool half, bool subtract);
/* A cor `indice` (0-31, camada 3) misturada com cada cor da tela secundária (o atalho do
   PpuDrawWholeLine para $2131 = 0x24, PpuPrepareLayer3Palette): i = a cor + cor i (metade
   se pedida); o 0 = a cor + cor fixa, sem metade. Estudo do SNESticle, 12/2026. */
const uint32_t *PpuGsPaletaCamada3(Ppu *ppu, unsigned indice);
/* A mesma paleta (256 cores em saida) com o estado dado: a CGRAM, a cor fixa, $2131 & 0xC0 e o
   brilho de quando a faixa do desenho pelo GS abriu (ela fecha com a PPU já na linha seguinte;
   revisão de 05/12/2026). */
void PpuGsPaletaCamada3De(const uint16_t *cgram, unsigned fixa, unsigned controle, unsigned brilho,
                          unsigned indice, uint32_t *saida);

/* Port SMW PS2: textura CT32 do GS, R no byte baixo (como a PPU anterior). */
static inline uint32_t PpuPackRgb(uint32_t r, uint32_t g, uint32_t b) {
  return r | g << 8 | b << 16;
}

#define SPRITE_PRIO_TO_PRIO(prio, level6) (((prio) * 4 + 2) * 16 + 4 + (level6 ? 2 : 0))
#define SPRITE_PRIO_TO_PRIO_HI(prio) ((prio) * 4 + 2)

#define IS_SCREEN_ENABLED(ppu, sub, layer) (ppu->screenEnabled[sub] & (1 << layer))
#define IS_SCREEN_WINDOWED(ppu, sub, layer) (ppu->screenWindowed[sub] & (1 << layer))
#define GET_WINDOW_FLAGS(ppu, layer) (ppu->windowsel >> (layer * 4))

#define PPU_brightness(ppu) (ppu->inidisp & 0xf)
#define PPU_forcedBlank(ppu) (ppu->inidisp & 0x80)

#define PPU_objSize(ppu) (ppu->obsel >> 5)
#define PPU_objTileAdr1(ppu) ((ppu->obsel & 7) << 13)
#define PPU_objTileAdr2(ppu) (PPU_objTileAdr1(ppu) + (((ppu->obsel & 0x18) + 8) << 9))

#define PPU_objPriority(ppu) (ppu->oamaddh & 0x80)

#define PPU_mode(ppu) (ppu->bgmode & 7)
#define PPU_bg3priority(ppu) (ppu->bgmode & 0x8)
#define PPU_bigTiles(ppu, layer) (ppu->bgmode >> layer & 0x10)

#define PPU_mosaicEnabled(ppu, layer) (ppu->mosaic & (1 << layer))
#define PPU_mosaicSize(ppu) ((ppu->mosaic >> 4) + 1)

#define PPU_bgTilemapWider(ppu, layer) (ppu->bgXsc[layer] & 0x1)
#define PPU_bgTilemapHigher(ppu, layer) (ppu->bgXsc[layer] & 0x2)
#define PPU_bgTilemapAdr(ppu, layer) ((ppu->bgXsc[layer] & 0xfc) << 8)
#define PPU_bgTileAdr(ppu, layer) ((ppu->bgTileAdr >> (layer * 4) & 0xf) << 12)

#define PPU_m7xFlip(ppu) (ppu->m7sel & 0x1)
#define PPU_m7yFlip(ppu) (ppu->m7sel & 0x2)
#define PPU_m7charFill(ppu) (ppu->m7sel & 0x40)
#define PPU_m7largeField(ppu) (ppu->m7sel & 0x80)

#define PPU_directColor(ppu) ((ppu->cgwsel & 0x1) != 0)
#define PPU_addSubscreen(ppu) ((ppu->cgwsel & 0x2) != 0)
#define PPU_preventMathMode(ppu) (ppu->cgwsel >> 4 & 0x3)
#define PPU_clipMode(ppu) (ppu->cgwsel >> 6 & 0x3)

#define PPU_mathEnabled(ppu) (ppu->cgadsub & 0x3f)
#define PPU_halfColor(ppu) ((ppu->cgadsub & 0x40) != 0)
#define PPU_subtractColor(ppu) ((ppu->cgadsub & 0x80) != 0)

#define PPU_fixedColorR(ppu) (ppu->fixedColor & 0x1f)
#define PPU_fixedColorG(ppu) (ppu->fixedColor >> 5 & 0x1f)
#define PPU_fixedColorB(ppu) (ppu->fixedColor >> 10 & 0x1f)

#define PPU_interlace(ppu) ((ppu->setini & 0x1) != 0)
#define PPU_objInterlace(ppu) ((ppu->setini & 0x2) != 0)
#define PPU_overscan(ppu) ((ppu->setini & 0x4) != 0)
#define PPU_pseudoHires(ppu) ((ppu->setini & 0x8) != 0)
#define PPU_m7extBg(ppu) ((ppu->setini & 0x40) != 0)


enum {
  kWindow1Inversed = 1,
  kWindow1Enabled = 2,
  kWindow2Inversed = 4,
  kWindow2Enabled = 8,
};


Ppu* ppu_init(Snes* snes);
void ppu_free(Ppu* ppu);
void ppu_copy(Ppu *ppu, Ppu *ppu_src);
void ppu_reset(Ppu* ppu);
bool ppu_checkOverscan(Ppu* ppu);
void ppu_handleVblank(Ppu* ppu);
void ppu_runLine(Ppu* ppu, int line);
uint8_t ppu_read(Ppu* ppu, uint8_t adr);
void ppu_write(Ppu* ppu, uint8_t adr, uint8_t val);
void ppu_saveload(Ppu *ppu, SaveLoadInfo *sli);
void PpuBeginDrawing(Ppu *ppu, uint8_t *pixels, size_t pitch, uint32_t render_flags);

int PpuGetCurrentRenderScale(Ppu *ppu, uint32_t render_flags);

#endif
