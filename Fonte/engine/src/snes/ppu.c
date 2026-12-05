/* PPU otimizada vinda do port "AI Super Mario World PS2 Native Port"
   (github.com/blashy101/-AI-Super-Mario-World-PS2-Native-Port, commit b2521e8,
   licença MIT em Licencas/SMW-PS2-blashy101-MIT.txt), que parte da PPU do
   snesrev/LakeSnes. Adaptações deste port: ponteiro snes e leitura de $2137
   como na PPU anterior, fonte de acentos PT-BR no BG3 (peças 0x3C0-0x3FF),
   cores no formato da textura CT32 (ppu.h) e código MMI só no R5900. Os
   ganchos de tela larga (wideTile etc.) ficam desligados (NULL). */
#include "ppu.h"
#include "../ptbr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "snes.h"
#include "snes_regs.h"
#include "ppu_decode.h"
#if defined(_EE) && defined(_MIPS_ARCH_R5900)  /* só no PS2; os testes no PC também usam _EE */
#include <tamtypes.h>
#include <malloc.h>
#endif


extern bool g_new_ppu;
void PpuDrawWholeLineOldPpu(Ppu *ppu, int line);
static void PpuDrawWholeLine(Ppu *ppu, uint y);

static bool ppu_evaluateSprites(Ppu* ppu, int line);
static uint16_t ppu_getVramRemap(Ppu* ppu);


Ppu* ppu_init(Snes* snes) {
#if defined(_EE) && defined(_MIPS_ARCH_R5900)  /* só no PS2; os testes no PC também usam _EE */
  Ppu* ppu = memalign(64, sizeof(Ppu));
  if (ppu) memset(ppu, 0, sizeof(Ppu));
#else
  Ppu* ppu = calloc(1, sizeof(Ppu));
#endif
  if (ppu) ppu->snes = snes;
  return ppu;
}

void ppu_free(Ppu* ppu) {
  free(ppu);
}

void ppu_copy(Ppu *ppu, Ppu *ppu_src) {
  Snes *snes = ppu->snes;
  size_t pitch = ppu->renderPitch;
  uint8_t *renderBuffer = ppu->renderBuffer;
  memcpy(ppu, ppu_src, sizeof(*ppu));
  ppu->renderBuffer = renderBuffer;
  ppu->renderPitch = (uint32_t)pitch;
  ppu->snes = snes;
}

void ppu_reset(Ppu* ppu) {
  {
    Snes *snes = ppu->snes;
    size_t pitch = ppu->renderPitch;
    uint8_t *renderBuffer = ppu->renderBuffer;
    memset(ppu, 0, sizeof(*ppu));
    ppu->renderBuffer = renderBuffer;
    ppu->renderPitch = (uint32_t)pitch;
    ppu->snes = snes;
  }
  ppu->vramIncrement = 1;
}

void ppu_saveload(Ppu *ppu, SaveLoadInfo *sli) {
  assert(offsetof(Ppu, cgwsel) + 1 - offsetof(Ppu, inidisp) == PPU_SAVESTATE_REGS_SIZE);
  assert(offsetof(Ppu, vram) + 0x10000 - offsetof(Ppu, cgram) == PPU_SAVESTATE_MEM_SIZE);
  uint32_t version[2] = {'P' | 'P' << 8 | 'U' << 16 | '0' << 24, PPU_SAVESTATE_REGS_SIZE + PPU_SAVESTATE_MEM_SIZE};
  sli->func(sli, version, 8);
  sli->func(sli, &ppu->inidisp, PPU_SAVESTATE_REGS_SIZE);
  sli->func(sli, &ppu->cgram, PPU_SAVESTATE_MEM_SIZE);
  ppu->paletteValid = false;
  ppu->spriteListsValid = false;
}

void PpuBeginDrawing(Ppu *ppu, uint8_t *pixels, size_t pitch, uint32_t render_flags) {
  ppu->renderPitch = (uint)pitch;
  ppu->renderBuffer = pixels;
}

bool ppu_checkOverscan(Ppu* ppu) {
  // called at (0,225)
  ppu->frameOverscan = PPU_overscan(ppu); // set if we have a overscan-frame
  return ppu->frameOverscan;
}

void ppu_handleVblank(Ppu* ppu) {
  // called either right after ppu_checkOverscan at (0,225), or at (0,240)
  if(!PPU_forcedBlank(ppu)) {
    ppu->oamAdr = ppu->oamaddl;
    ppu->oamInHigh = ppu->oamaddh & 1;
    ppu->oamSecondWrite = false;
  }
  ppu->frameInterlace = PPU_interlace(ppu); // set if we have a interlaced frame
}

/* Tela larga (16:9) do port: colunas extras à esquerda/direita da tela
   nativa de 256, lidas da VRAM como as demais (extraLeftCur/extraRightCur).
   A cena larga (largoCena) vale mesmo quando as pontas da fase deixam um
   lado ou os dois sem colunas: o limite de sprites por linha não muda. */
static inline bool PpuLargo(const Ppu *ppu) {
  return ppu->wideTile != NULL || ppu->largoCena != 0 || (ppu->extraLeftCur | ppu->extraRightCur) != 0;
}

/* Posição de x dentro da célula de mosaico, também para x negativo. */
static inline int PpuMosaicPhase(const Ppu *ppu, int x) {
  int m = PPU_mosaicSize(ppu);
  return x >= 0 ? x - ppu->mosaicModulo[x] : ((x % m) + m) % m;
}

static inline void ClearBackdrop(PpuPixelPrioBufs *buf, bool wide) {
  unsigned start=wide?0:kPpuExtraLeftRight;
  unsigned length=wide?kPpuXPixels:256;
#if defined(_EE) && defined(_MIPS_ARCH_R5900)  /* só no PS2; os testes no PC também usam _EE */
  static const uint32_t fill[4] __attribute__((aligned(16))) = {
    0x05000500,0x05000500,0x05000500,0x05000500
  };
  CASSERT(sizeof(buf->data)%64==0);
  uint8_t *dst=(uint8_t*)(buf->data+start);
  unsigned blocks=length*sizeof(buf->data[0])/64;
  __asm__ volatile(
      "lq $8,0(%2)\n"
      "1:\n"
      "sq $8,0(%0)\n"
      "sq $8,16(%0)\n"
      "sq $8,32(%0)\n"
      "sq $8,48(%0)\n"
      "addiu %0,%0,64\n"
      "addiu %1,%1,-1\n"
      "bnez %1,1b\n"
      "nop\n"
      : "+&r"(dst), "+&r"(blocks) : "r"(fill) : "$8","memory");
#else
  for (size_t i = start; i != start+length; i += 4)
    *(uint64_t*)&buf->data[i] = 0x0500050005000500;
#endif
}

void ppu_runLine(Ppu* ppu, int line) {
  if(line == 0) {
    if (PPU_mosaicSize(ppu) != ppu->lastMosaicModulo) {
      int mod = PPU_mosaicSize(ppu);
      ppu->lastMosaicModulo = mod;
      for (int i = 0, j = 0; i < countof(ppu->mosaicModulo); i++) {
        ppu->mosaicModulo[i] = i - j;
        j = (j + 1 == mod ? 0 : j + 1);
      }
    }


    // pre-render line
    // TODO: this now happens halfway into the first line
    ppu->mosaicStartLine = 1;
    ppu->rangeOver = false;
    ppu->timeOver = false;
    ppu->evenFrame = !ppu->evenFrame;
    /* Native OAM uploads happen before this point; skip frames build no list. */
    ppu->spriteListsValid = false;
    if (ppu->gsLinha) ppu->gsLinha(ppu, 0);  /* desenho pelo GS: começo do quadro */
  } else {  
    // Cache the brightness computation
    if (PPU_brightness(ppu) != ppu->lastBrightnessMult) {
      uint8_t ppu_brightness = PPU_brightness(ppu);
      ppu->lastBrightnessMult = ppu_brightness;
      for (int i = 0; i < 32; i++)
        ppu->brightnessMultHalf[i * 2] = ppu->brightnessMultHalf[i * 2 + 1] = ppu->brightnessMult[i] =
        ((i << 3) | (i >> 2)) * ppu_brightness / 15;
      // Store 31 extra entries to remove the need for clamping to 31.
      memset(&ppu->brightnessMult[32], ppu->brightnessMult[31], 31);
    }

    // evaluate sprites
    ClearBackdrop(&ppu->objBuffer,PpuLargo(ppu));
    ppu->lineHasSprites = !PPU_forcedBlank(ppu) && ppu_evaluateSprites(ppu, line - 1);

    /* Desenho pelo GS (snes/ppu_gs.c): true = a linha já foi. */
    if (ppu->gsLinha && ppu->gsLinha(ppu, line)) return;

    if (g_new_ppu) {
      PpuDrawWholeLine(ppu, line);
    } else {
      PpuDrawWholeLineOldPpu(ppu, line);
    }
  }
}

typedef struct PpuWindows {
  int16_t edges[6];
  uint8 nr;
  uint8 bits;
} PpuWindows;

static void PpuWindows_Clear(PpuWindows *win, Ppu *ppu, uint layer) {
  win->edges[0] = -(layer != 2 || ppu->wideTile ? ppu->extraLeftCur : 0);
  win->edges[1] = 256 + (layer != 2 || ppu->wideTile ? ppu->extraRightCur : 0);
  win->nr = 1;
  win->bits = 0;
}

static void PpuWindows_Calc(PpuWindows *win, Ppu *ppu, uint layer) {
  // Evaluate which spans to render based on the window settings.
  // There are at most 5 windows.
  // Algorithm from Snes9x
  uint32_t winflags = GET_WINDOW_FLAGS(ppu, layer);
  uint nr = 1;
  int window_right = 256 + (layer != 2 || ppu->wideTile ? ppu->extraRightCur : 0);
  win->edges[0] = - (layer != 2 || ppu->wideTile ? ppu->extraLeftCur : 0);
  win->edges[1] = window_right;
  uint i, j;
  int t;
  int w1_left = ppu->window1left, w1_right = ppu->window1right;
  int w2_left = ppu->window2left, w2_right = ppu->window2right;
  bool w1_ena = (winflags & kWindow1Enabled) && w1_left <= w1_right;
  bool w2_ena = (winflags & kWindow2Enabled) && w2_left <= w2_right;
  /* Tela larga: uma janela que encosta na borda da tela nativa (0 ou 255)
     continua pelas colunas extras, como se a tela fosse mais larga. */
  int ext_left = -win->edges[0], ext_right = window_right - 256;
  if (w1_left == 0) w1_left = -ext_left;
  if (w1_right == 255) w1_right = 255 + ext_right;
  if (w2_left == 0) w2_left = -ext_left;
  if (w2_right == 255) w2_right = 255 + ext_right;
  if (w1_ena) {
    /* The main map's centered submap iris stays enabled after it opens.
     * Project its 16..240 aperture into the widened map frame as it animates.
     * The native endpoints remain available to HDMA and to 4:3 rendering. */
    if (ppu->wideMapIris && w1_left >= 16 && w1_left + w1_right == 256) {
      int radius = 128 - w1_left, extra = ppu->extraLeftCur;
      w1_left -= (radius * extra + 56) / 112;
      w1_right += (radius * (extra - 1) + 56) / 112;
    }
    if (w1_left > win->edges[0]) {
      win->edges[nr] = w1_left;
      win->edges[++nr] = window_right;
    }
    if (w1_right + 1 < window_right) {
      win->edges[nr] = w1_right + 1;
      win->edges[++nr] = window_right;
    }
  }
  if (w2_ena) {
    for (i = 0; i <= nr && (t = w2_left) != win->edges[i]; i++) {
      if (t < win->edges[i]) {
        for (j = nr++; j >= i; j--)
          win->edges[j + 1] = win->edges[j];
        win->edges[i] = t;
        break;
      }
    }
    for (; i <= nr && (t = w2_right + 1) != win->edges[i]; i++) {
      if (t < win->edges[i]) {
        for (j = nr++; j >= i; j--)
          win->edges[j + 1] = win->edges[j];
        win->edges[i] = t;
        break;
      }
    }
  }
  win->nr = nr;
  // get a bitmap of how regions map to windows
  uint8 w1_bits = 0, w2_bits = 0;
  if (w1_ena) {
    for (i = 0; win->edges[i] != w1_left; i++);
    for (j = i; win->edges[j] != w1_right + 1; j++);
    w1_bits = ((1 << (j - i)) - 1) << i;
  }
  if ((winflags & (kWindow1Enabled | kWindow1Inversed)) == (kWindow1Enabled | kWindow1Inversed))
    w1_bits = ~w1_bits;
  if (w2_ena) {
    for (i = 0; win->edges[i] != w2_left; i++);
    for (j = i; win->edges[j] != w2_right + 1; j++);
    w2_bits = ((1 << (j - i)) - 1) << i;
  }
  if ((winflags & (kWindow2Enabled | kWindow2Inversed)) == (kWindow2Enabled | kWindow2Inversed))
    w2_bits = ~w2_bits;
  win->bits = w1_bits | w2_bits;
}

/* Decode once per tile row, then compose packed nibbles. The clipping,
   tilemap wrap, palette and per-pixel priority rules match the reference PPU. */
static void PpuDrawBackground_wide(Ppu *ppu,uint y,bool sub,uint layer,
                                    PpuZbufType zhi,PpuZbufType zlo,bool four_bpp) {
  PpuWindows win;
  if(IS_SCREEN_WINDOWED(ppu,sub,layer)) PpuWindows_Calc(&win,ppu,layer);
  else PpuWindows_Clear(&win,ppu,layer);
  unsigned base=PPU_bgTileAdr(ppu,layer);
  for(unsigned span=0;span<win.nr;span++) {
    if(win.bits&(1u<<span)) continue;
    int sx=win.edges[span], end=win.edges[span+1];
    PpuZbufType *dst=ppu->bgBuffers[sub].data+sx+kPpuExtraLeftRight;
    while(sx<end) {
      PpuWideTile sample={.run=8};
      bool valid=ppu->wideTile(ppu,layer,sx,y,&sample);
      unsigned count=UintMin(sample.run,end-sx);
      if(valid) {
        unsigned offset=sample.x&7, tile=sample.tile;
        count=UintMin(count,8-offset);
        unsigned row=sample.y&7;
        if(tile&0x8000) row=7-row;
        unsigned address=(base+(tile&1023)*(four_bpp?16:8)+row)&0x7fff;
        uint32_t bits=ppu->vram[address];
        if(four_bpp) bits|=(uint32_t)ppu->vram[(address+8)&0x7fff]<<16;
        if(bits) {
          uint32_t packed=four_bpp?PpuDecode4(bits,(tile&0x4000)!=0):PpuDecode2(bits,(tile&0x4000)!=0);
          packed>>=offset*4;
          PpuZbufType z=((tile&0x2000)?zhi:zlo)+((tile&0x1c00)>>(four_bpp?6:8));
          for(unsigned i=0;i<count;i++,packed>>=4) {
            unsigned color=packed&15;
            if(color && z>dst[i]) dst[i]=z+color;
          }
        }
      }
      assert(count>0);
      sx+=count; dst+=count;
    }
  }
}

/* Packed tile rows shared by regular and wide VRAM bands. */
static inline void PpuDrawVramSpan(Ppu *ppu,unsigned layer,PpuZbufType *dst,
                                 unsigned width,unsigned x,unsigned y,
                                 PpuZbufType zhi,PpuZbufType zlo,bool four_bpp) {
  int sc = PPU_bgTilemapAdr(ppu, layer) + (((y >> 3) & 31) << 5);
  if ((y & 256) && PPU_bgTilemapHigher(ppu, layer))
    sc += PPU_bgTilemapWider(ppu, layer) ? 0x800 : 0x400;
  const uint16_t *maps[2] = {
    ppu->vram + (sc & 0x7fff),
    ppu->vram + ((sc + (PPU_bgTilemapWider(ppu, layer) ? 0x400 : 0)) & 0x7fff)
  };
  int base = PPU_bgTileAdr(ppu, layer);
  int rows[2] = {base + (y & 7), base + 7 - (y & 7)};
    const uint16_t *tileptr = maps[x >> 8 & 1] + (x >> 3 & 31);
    const uint16_t *last = maps[x >> 8 & 1] + 31;
    const uint16_t *next = maps[(x >> 8 & 1) ^ 1];
    while (width) {
      uint16_t tile = *tileptr;
      if (tileptr != last) tileptr++;
      else { tileptr = next; next = last - 31; last = tileptr + 31; }
      unsigned offset = x & 7;
      unsigned count = UintMin(8 - offset, width);
      unsigned row = rows[tile >> 15] + (tile & 1023) * (four_bpp ? 16 : 8);
      /* BG3: as peças 0x3C0-0x3FF vêm da fonte com acentos (ptbr.h). */
      const uint16_t *planes = (!four_bpp && layer == 2 && (tile & 1023) >= 0x3C0)
          ? g_smw_extra_font + ((tile & 1023) - 0x3C0) * 8 + (rows[tile >> 15] - base)
          : ppu->vram + (row & 0x7fff);
      uint32_t bits = planes[0];
      if (four_bpp) bits |= (uint32_t)planes[8] << 16;
      if (bits) {
        uint32_t packed = four_bpp ? PpuDecode4(bits, (tile & 0x4000) != 0)
                                   : PpuDecode2(bits, (tile & 0x4000) != 0);
        packed >>= offset * 4;
        PpuZbufType z = ((tile & 0x2000) ? zhi : zlo) +
                        ((tile & 0x1c00) >> (four_bpp ? 6 : 8));
#define PIXEL(i) do { unsigned color = packed >> ((i) * 4) & 15; \
  if (color && z > dst[i]) dst[i] = z + color; } while (0)
        if (count == 8) {
          PIXEL(0); PIXEL(1); PIXEL(2); PIXEL(3);
          PIXEL(4); PIXEL(5); PIXEL(6); PIXEL(7);
        } else {
          for (unsigned i = 0; i < count; i++) {
            unsigned color = packed & 15;
            if (color && z > dst[i]) dst[i] = z + color;
            packed >>= 4;
          }
        }
#undef PIXEL
      }
      dst += count; x += count; width -= count;
    }
}

/* Resolve only side terrain through Map16. Geometry is computed per band;
 * HDMA/IRQ changes remain visible on each scanline. */
static void PpuDrawPreparedWide(Ppu *ppu,uint y,bool sub,uint layer,
                              PpuZbufType zhi,PpuZbufType zlo,bool four_bpp) {
  PpuWindows win;
  if(IS_SCREEN_WINDOWED(ppu,sub,layer)) PpuWindows_Calc(&win,ppu,layer);
  else PpuWindows_Clear(&win,ppu,layer);
  unsigned base=PPU_bgTileAdr(ppu,layer);
  for(unsigned windex=0;windex<win.nr;windex++) {
    if(win.bits&(1u<<windex)) continue;
    int sx=win.edges[windex], end=win.edges[windex+1];
    while(sx<end) {
      PpuWideSpan span;
      bool visible=ppu->wideSpan(ppu,layer,sx,y,&span);
      int right=IntMin(end,span.end);
      assert(right>sx);
      if(!visible) { sx=right; continue; }
      unsigned width=right-sx;
      PpuZbufType *dst=ppu->bgBuffers[sub].data+sx+kPpuExtraLeftRight;
      if(!span.map16) {
        PpuDrawVramSpan(ppu,layer,dst,width,span.x,span.y,zhi,zlo,four_bpp);
      } else {
        int x=span.x;
        int logical=sx;
        unsigned row=span.y&7;
        while(width) {
          uint16_t tile;
          bool valid=ppu->wideMapTile(layer,x,span.y,&tile);
          unsigned offset=x&7;
          /* Retain v006's eight-pixel skip for a missing side tile. That
           * skip may straddle the native-band boundary; do not expose pixels
           * that the previous sampler skipped in a moving layer-2 scene. */
          unsigned count=valid?UintMin(8-offset,width):UintMin(8,end-logical);
          if(valid) {
            unsigned address=(base+(tile&1023)*(four_bpp?16:8)+((tile&0x8000)?7-row:row))&0x7fff;
            uint32_t bits=ppu->vram[address];
            if(four_bpp) bits|=(uint32_t)ppu->vram[(address+8)&0x7fff]<<16;
            if(bits) {
              uint32_t packed=four_bpp?PpuDecode4(bits,(tile&0x4000)!=0):PpuDecode2(bits,(tile&0x4000)!=0);
              packed>>=offset*4;
              PpuZbufType z=((tile&0x2000)?zhi:zlo)+((tile&0x1c00)>>(four_bpp?6:8));
#define PIXEL(i) do { unsigned color=packed>>((i)*4)&15; \
  if(color && z>dst[i]) dst[i]=z+color; } while(0)
              if(count==8) {
                PIXEL(0); PIXEL(1); PIXEL(2); PIXEL(3);
                PIXEL(4); PIXEL(5); PIXEL(6); PIXEL(7);
              } else {
                for(unsigned i=0;i<count;i++,packed>>=4) {
                  unsigned color=packed&15;
                  if(color && z>dst[i]) dst[i]=z+color;
                }
              }
#undef PIXEL
            }
          }
          dst+=count; x+=count; logical+=count;
          if(count>width) { right+=count-width; width=0; }
          else width-=count;
        }
      }
      sx=right;
    }
  }
}

static void PpuDrawBackground_tiles(Ppu *ppu,uint y,bool sub,uint layer,
                                    PpuZbufType zhi,PpuZbufType zlo,bool four_bpp) {
  if(!IS_SCREEN_ENABLED(ppu,sub,layer)) return;
  if(ppu->wideSpan) { PpuDrawPreparedWide(ppu,y,sub,layer,zhi,zlo,four_bpp); return; }
  if(ppu->wideTile) { PpuDrawBackground_wide(ppu,y,sub,layer,zhi,zlo,four_bpp); return; }
  PpuWindows win;
  if(IS_SCREEN_WINDOWED(ppu,sub,layer)) PpuWindows_Calc(&win,ppu,layer);
  else PpuWindows_Clear(&win,ppu,layer);
  for(unsigned i=0;i<win.nr;i++) {
    if(win.bits&(1u<<i)) continue;
    PpuDrawVramSpan(ppu,layer,ppu->bgBuffers[sub].data+win.edges[i]+kPpuExtraLeftRight,
      win.edges[i+1]-win.edges[i],win.edges[i]+ppu->hScroll[layer],
      y+ppu->vScroll[layer],zhi,zlo,four_bpp);
  }
}
static void PpuDrawBackground_4bpp(Ppu *ppu, uint y, bool sub, uint layer, PpuZbufType hi, PpuZbufType lo) {
  PpuDrawBackground_tiles(ppu, y, sub, layer, hi, lo, true);
}
static void PpuDrawBackground_2bpp(Ppu *ppu, uint y, bool sub, uint layer, PpuZbufType hi, PpuZbufType lo) {
  PpuDrawBackground_tiles(ppu, y, sub, layer, hi, lo, false);
}

/* Mosaic cells stay anchored at native logical X=0, including signed side
 * columns. Sample through the wide projection before repeating a pixel;
 * native mosaicModulo[] cannot be indexed with those negative columns. */
static void PpuDrawWideMosaic(Ppu *ppu,unsigned y,bool sub,unsigned layer,
                             PpuZbufType zhi,PpuZbufType zlo,bool four_bpp) {
  if(!IS_SCREEN_ENABLED(ppu,sub,layer)) return;
  PpuWindows win;
  if(IS_SCREEN_WINDOWED(ppu,sub,layer)) PpuWindows_Calc(&win,ppu,layer);
  else PpuWindows_Clear(&win,ppu,layer);
  int size=PPU_mosaicSize(ppu), sy=ppu->mosaicModulo[y];
  unsigned base=PPU_bgTileAdr(ppu,layer);
  for(unsigned w=0;w<win.nr;w++) {
    if(win.bits&(1u<<w)) continue;
    int sx=win.edges[w],end=win.edges[w+1];
    while(sx<end) {
      int phase=sx%size;
      if(phase<0) phase+=size;
      unsigned count=UintMin(size-phase,end-sx);
      PpuWideTile sample;
      if(ppu->wideTile(ppu,layer,sx-phase,sy,&sample)) {
        unsigned row=sample.y&7, tile=sample.tile;
        if(tile&0x8000) row=7-row;
        unsigned address=(base+(tile&1023)*(four_bpp?16:8)+row)&0x7fff;
        uint32_t bits=ppu->vram[address];
        if(four_bpp) bits|=(uint32_t)ppu->vram[(address+8)&0x7fff]<<16;
        uint32_t packed=four_bpp?PpuDecode4(bits,(tile&0x4000)!=0):PpuDecode2(bits,(tile&0x4000)!=0);
        unsigned color=(packed>>((sample.x&7)*4))&15;
        if(color) {
          PpuZbufType z=((tile&0x2000)?zhi:zlo)+((tile&0x1c00)>>(four_bpp?6:8));
          PpuZbufType *dst=ppu->bgBuffers[sub].data+sx+kPpuExtraLeftRight;
          for(unsigned i=0;i<count;i++) if(z>dst[i]) dst[i]=z+color;
        }
      }
      sx+=count;
    }
  }
}

// Draw a whole line of a 4bpp background layer into bgBuffers, with mosaic applied
static void PpuDrawBackground_4bpp_mosaic(Ppu *ppu, uint y, bool sub, uint layer, PpuZbufType zhi, PpuZbufType zlo) {
  if(ppu->wideTile) { PpuDrawWideMosaic(ppu,y,sub,layer,zhi,zlo,true); return; }
#define GET_PIXEL() pixel = (bits) & 1 | (bits >> 7) & 2 | (bits >> 14) & 4 | (bits >> 21) & 8
#define GET_PIXEL_HFLIP() pixel = (bits >> 7) & 1 | (bits >> 14) & 2 | (bits >> 21) & 4 | (bits >> 28) & 8
#define READ_BITS(ta, tile) (addr = &ppu->vram[((ta) + (tile) * 16) & 0x7fff], addr[0] | addr[8] << 16)
  enum { kPaletteShift = 6 };
  if (!IS_SCREEN_ENABLED(ppu, sub, layer))
    return;  // layer is completely hidden
  PpuWindows win;
  IS_SCREEN_WINDOWED(ppu, sub, layer) ? PpuWindows_Calc(&win, ppu, layer) : PpuWindows_Clear(&win, ppu, layer);
  y = ppu->mosaicModulo[y] + ppu->vScroll[layer];
  int sc_offs = PPU_bgTilemapAdr(ppu, layer) + (((y >> 3) & 0x1f) << 5);
  if ((y & 0x100) && PPU_bgTilemapHigher(ppu, layer))
    sc_offs += PPU_bgTilemapWider(ppu, layer) ? 0x800 : 0x400;
  const uint16_t *tps[2] = {
    &ppu->vram[sc_offs & 0x7fff],
    &ppu->vram[sc_offs + (PPU_bgTilemapWider(ppu, layer) ? 0x400 : 0) & 0x7fff]
  };
  int tileadr = PPU_bgTileAdr(ppu, layer), pixel;
  int tileadr1 = tileadr + 7 - (y & 0x7), tileadr0 = tileadr + (y & 0x7);
  const uint16_t *addr;
  for (size_t windex = 0; windex < win.nr; windex++) {
    if (win.bits & (1 << windex))
      continue;  // layer is disabled for this window part
    int sx = win.edges[windex];
    PpuZbufType *dstz = ppu->bgBuffers[sub].data + sx + kPpuExtraLeftRight;
    PpuZbufType *dstz_end = ppu->bgBuffers[sub].data + win.edges[windex + 1] + kPpuExtraLeftRight;
    uint x = sx + ppu->hScroll[layer];
    const uint16_t *tp = tps[x >> 8 & 1] + ((x >> 3) & 0x1f);
    const uint16_t *tp_last = tps[x >> 8 & 1] + 31, *tp_next = tps[(x >> 8 & 1) ^ 1];
    x &= 7;
    int mosaic_size = PPU_mosaicSize(ppu);
    int w = mosaic_size - PpuMosaicPhase(ppu, sx);
    do {
      w = IntMin(w, dstz_end - dstz);
      uint32_t tile = *tp;
      int ta = (tile & 0x8000) ? tileadr1 : tileadr0;
      PpuZbufType z = (tile & 0x2000) ? zhi : zlo;
      uint32_t bits = READ_BITS(ta, tile & 0x3ff);
      if (tile & 0x4000) bits >>= x, GET_PIXEL(); else bits <<= x, GET_PIXEL_HFLIP();
      if (pixel) {
        pixel += (tile & 0x1c00) >> kPaletteShift;
        int i = 0;
        do {
          if (z > dstz[i])
            dstz[i] = pixel + z;
        } while (++i != w);
      }
      dstz += w, x += w;
      /* Na tela larga a linha pode atravessar duas vezes a borda entre as
         duas metades do mapa de peças; troca as metades a cada travessia. */
      for (; x >= 8; x -= 8) {
        if (tp != tp_last) {
          tp++;
        } else {
          const uint16_t *half = tp_next;
          tp_next = tp_last - 31;
          tp_last = half + 31;
          tp = half;
        }
      }
      w = mosaic_size;
    } while (dstz_end - dstz != 0);
  }
#undef READ_BITS
#undef GET_PIXEL
#undef GET_PIXEL_HFLIP
}

// Draw a whole line of a 2bpp background layer into bgBuffers, with mosaic applied
static void PpuDrawBackground_2bpp_mosaic(Ppu *ppu, int y, bool sub, uint layer, PpuZbufType zhi, PpuZbufType zlo) {
  if(ppu->wideTile) { PpuDrawWideMosaic(ppu,y,sub,layer,zhi,zlo,false); return; }
#define GET_PIXEL() pixel = (bits) & 1 | (bits >> 7) & 2
#define GET_PIXEL_HFLIP() pixel = (bits >> 7) & 1 | (bits >> 14) & 2
/* BG3 tiles 0x3C0-0x3FF come from the PT-BR accent font (see ptbr.h). */
#define READ_BITS(ta, tile) ((layer == 2 && (tile) >= 0x3C0) ? \
    (addr = &g_smw_extra_font[((tile) - 0x3C0) * 8 + ((ta) - tileadr)], addr[0]) : \
    (addr = &ppu->vram[((ta) + (tile) * 8) & 0x7fff], addr[0]))
  enum { kPaletteShift = 8 };
  if (!IS_SCREEN_ENABLED(ppu, sub, layer))
    return;  // layer is completely hidden
  PpuWindows win;
  IS_SCREEN_WINDOWED(ppu, sub, layer) ? PpuWindows_Calc(&win, ppu, layer) : PpuWindows_Clear(&win, ppu, layer);
  y = ppu->mosaicModulo[y] + ppu->vScroll[layer];
  int sc_offs = PPU_bgTilemapAdr(ppu, layer) + (((y >> 3) & 0x1f) << 5);
  if ((y & 0x100) && PPU_bgTilemapHigher(ppu, layer))
    sc_offs += PPU_bgTilemapWider(ppu, layer) ? 0x800 : 0x400;
  const uint16_t *tps[2] = {
    &ppu->vram[sc_offs & 0x7fff],
    &ppu->vram[sc_offs + (PPU_bgTilemapWider(ppu, layer) ? 0x400 : 0) & 0x7fff]
  };
  int tileadr = PPU_bgTileAdr(ppu, layer), pixel;
  int tileadr1 = tileadr + 7 - (y & 0x7), tileadr0 = tileadr + (y & 0x7);
  const uint16_t *addr;
  for (size_t windex = 0; windex < win.nr; windex++) {
    if (win.bits & (1 << windex))
      continue;  // layer is disabled for this window part
    int sx = win.edges[windex];
    PpuZbufType *dstz = ppu->bgBuffers[sub].data + sx + kPpuExtraLeftRight;
    PpuZbufType *dstz_end = ppu->bgBuffers[sub].data + win.edges[windex + 1] + kPpuExtraLeftRight;
    uint x = sx + ppu->hScroll[layer];
    const uint16_t *tp = tps[x >> 8 & 1] + ((x >> 3) & 0x1f);
    const uint16_t *tp_last = tps[x >> 8 & 1] + 31, *tp_next = tps[(x >> 8 & 1) ^ 1];
    x &= 7;
    int mosaic_size = PPU_mosaicSize(ppu);
    int w = mosaic_size - PpuMosaicPhase(ppu, sx);
    do {
      w = IntMin(w, dstz_end - dstz);
      uint32_t tile = *tp;
      int ta = (tile & 0x8000) ? tileadr1 : tileadr0;
      PpuZbufType z = (tile & 0x2000) ? zhi : zlo;
      uint32_t bits = READ_BITS(ta, tile & 0x3ff);
      if (tile & 0x4000) bits >>= x, GET_PIXEL(); else bits <<= x, GET_PIXEL_HFLIP();
      if (pixel) {
        pixel += (tile & 0x1c00) >> kPaletteShift;
        uint i = 0;
        do {
          if (z > dstz[i])
            dstz[i] = pixel + z;
        } while (++i != w);
      }
      dstz += w, x += w;
      /* Na tela larga a linha pode atravessar duas vezes a borda entre as
         duas metades do mapa de peças; troca as metades a cada travessia. */
      for (; x >= 8; x -= 8) {
        if (tp != tp_last) {
          tp++;
        } else {
          const uint16_t *half = tp_next;
          tp_next = tp_last - 31;
          tp_last = half + 31;
          tp = half;
        }
      }
      w = mosaic_size;
    } while (dstz_end - dstz != 0);
  }
#undef READ_BITS
#undef GET_PIXEL
#undef GET_PIXEL_HFLIP
}


// Assumes it's drawn on an empty backdrop
static void PpuDrawBackground_mode7(Ppu *ppu, uint y, bool sub, PpuZbufType z) {
  int layer = 0;
  if (!IS_SCREEN_ENABLED(ppu, sub, layer))
    return;  // layer is completely hidden
  PpuWindows win;
  IS_SCREEN_WINDOWED(ppu, sub, layer) ? PpuWindows_Calc(&win, ppu, layer) : PpuWindows_Clear(&win, ppu, layer);

  // expand 13-bit values to signed values
  int hScroll = ((int16_t)(ppu->m7matrix[6] << 3)) >> 3;
  int vScroll = ((int16_t)(ppu->m7matrix[7] << 3)) >> 3;
  int xCenter = ((int16_t)(ppu->m7matrix[4] << 3)) >> 3;
  int yCenter = ((int16_t)(ppu->m7matrix[5] << 3)) >> 3;
  int clippedH = hScroll - xCenter;
  int clippedV = vScroll - yCenter;
  clippedH = (clippedH & 0x2000) ? (clippedH | ~1023) : (clippedH & 1023);
  clippedV = (clippedV & 0x2000) ? (clippedV | ~1023) : (clippedV & 1023);
  uint8 mosaic_enabled = PPU_mosaicEnabled(ppu, 0);
  if (mosaic_enabled)
    y = ppu->mosaicModulo[y];
  uint32_t ry = PPU_m7yFlip(ppu) ? 255 - y : y;
  uint32_t m7startX = (ppu->m7matrix[0] * clippedH & ~63) + (ppu->m7matrix[1] * ry & ~63) +
    (ppu->m7matrix[1] * clippedV & ~63) + (xCenter << 8);
  uint32_t m7startY = (ppu->m7matrix[2] * clippedH & ~63) + (ppu->m7matrix[3] * ry & ~63) +
    (ppu->m7matrix[3] * clippedV & ~63) + (yCenter << 8);
  for (size_t windex = 0; windex < win.nr; windex++) {
    if (win.bits & (1 << windex))
      continue;  // layer is disabled for this window part
    int x = win.edges[windex], x2 = win.edges[windex + 1], tile;
    PpuZbufType *dstz = ppu->bgBuffers[sub].data + x + kPpuExtraLeftRight;
    PpuZbufType *dstz_end = ppu->bgBuffers[sub].data + x2 + kPpuExtraLeftRight;
    uint32_t rx = PPU_m7xFlip(ppu) ? 255 - x : x;
    uint32_t xpos = m7startX + ppu->m7matrix[0] * rx;
    uint32_t ypos = m7startY + ppu->m7matrix[2] * rx;
    uint32_t dx = PPU_m7xFlip(ppu) ? -ppu->m7matrix[0] : ppu->m7matrix[0];
    uint32_t dy = PPU_m7xFlip(ppu) ? -ppu->m7matrix[2] : ppu->m7matrix[2];
    uint32_t outside_value = PPU_m7largeField(ppu) ? 0x3ffff : 0xffffffff;
    bool char_fill = PPU_m7charFill(ppu);
    if (mosaic_enabled) {
      int w = PPU_mosaicSize(ppu) - PpuMosaicPhase(ppu, x);
      do {
        w = IntMin(w, dstz_end - dstz);
        if ((uint32_t)(xpos | ypos) > outside_value) {
          if (!char_fill)
            continue;
          tile = 0;
        } else {
          tile = ppu->vram[(ypos >> 11 & 0x7f) * 128 + (xpos >> 11 & 0x7f)] & 0xff;
        }
        uint8 pixel = ppu->vram[tile * 64 + (ypos >> 8 & 7) * 8 + (xpos >> 8 & 7)] >> 8;
        if (pixel) {
          int i = 0;
          do dstz[i] = pixel + z; while (++i != w);
        }
      } while (xpos += dx * w, ypos += dy * w, dstz += w, w = PPU_mosaicSize(ppu), dstz_end - dstz != 0);
    } else {
      do {
        if ((uint32_t)(xpos | ypos) > outside_value) {
          if (!char_fill)
            continue;
          tile = 0;
        } else {
          tile = ppu->vram[(ypos >> 11 & 0x7f) * 128 + (xpos >> 11 & 0x7f)] & 0xff;
        }
        uint8 pixel = ppu->vram[tile * 64 + (ypos >> 8 & 7) * 8 + (xpos >> 8 & 7)] >> 8;
        if (pixel)
          dstz[0] = pixel + z;
      } while (xpos += dx, ypos += dy, ++dstz != dstz_end);
    }
  }
}

static void PpuDrawSprites(Ppu *ppu, uint y, uint sub, bool clear_backdrop) {
  int layer = 4;
  if (!IS_SCREEN_ENABLED(ppu, sub, layer))
    return;  // layer is completely hidden
  PpuWindows win;
  IS_SCREEN_WINDOWED(ppu, sub, layer) ? PpuWindows_Calc(&win, ppu, layer) : PpuWindows_Clear(&win, ppu, layer);
  for (size_t windex = 0; windex < win.nr; windex++) {
    if (win.bits & (1 << windex))
      continue;  // layer is disabled for this window part
    int left = win.edges[windex];
    int width = win.edges[windex + 1] - left;
    PpuZbufType *src = ppu->objBuffer.data + left + kPpuExtraLeftRight;
    PpuZbufType *dst = ppu->bgBuffers[sub].data + left + kPpuExtraLeftRight;
    if (clear_backdrop) {
      memcpy(dst, src, width * sizeof(uint16_t));
    } else {
      do {
        if (src[0] > dst[0])
          dst[0] = src[0];
      } while (src++, dst++, --width);
    }
  }
}

static void PpuDrawBackgrounds(Ppu *ppu, int y, bool sub) {
  // Top 4 bits contain the prio level, and bottom 4 bits the layer type.
  // SPRITE_PRIO_TO_PRIO can be used to convert from obj prio to this prio.
  //  15: BG3 tiles with priority 1 if bit 3 of $2105 is set
  //  14: Sprites with priority 3 (4 * sprite_prio + 2)
  //  12: BG1 tiles with priority 1
  //  11: BG2 tiles with priority 1
  //  10: Sprites with priority 2 (4 * sprite_prio + 2)
  //  8: BG1 tiles with priority 0
  //  7: BG2 tiles with priority 0
  //  6: Sprites with priority 1 (4 * sprite_prio + 2)
  //  3: BG3 tiles with priority 1 if bit 3 of $2105 is clear
  //  2: Sprites with priority 0 (4 * sprite_prio + 2)
  //  1: BG3 tiles with priority 0
  //  0: backdrop

  if (PPU_mode(ppu) == 1) {
    if (ppu->lineHasSprites)
      PpuDrawSprites(ppu, y, sub, true);

    bool mosaic_size = PPU_mosaicSize(ppu) > 1;
    if (mosaic_size && PPU_mosaicEnabled(ppu, 0))
      PpuDrawBackground_4bpp_mosaic(ppu, y, sub, 0, 0xc000, 0x8000);
    else
      PpuDrawBackground_4bpp(ppu, y, sub, 0, 0xc000, 0x8000);

    if (mosaic_size && PPU_mosaicEnabled(ppu, 1))
      PpuDrawBackground_4bpp_mosaic(ppu, y, sub, 1, 0xb100, 0x7100);
    else
      PpuDrawBackground_4bpp(ppu, y, sub, 1, 0xb100, 0x7100);

    uint bg3prio = PPU_bg3priority(ppu) ? 0xf200 : 0x3200;
    if (mosaic_size && PPU_mosaicEnabled(ppu, 2))
      PpuDrawBackground_2bpp_mosaic(ppu, y, sub, 2, bg3prio, 0x1200);
    else
      PpuDrawBackground_2bpp(ppu, y, sub, 2, bg3prio, 0x1200);
  } else {
    // mode 7
    PpuDrawBackground_mode7(ppu, y, sub, 0x5000);
    if (ppu->lineHasSprites)
      PpuDrawSprites(ppu, y, sub, false);
  }
}

static void PpuPreparePalette(Ppu *ppu);
static const uint32_t *PpuPrepareBackdropPalette(Ppu *ppu, bool unclipped);

const uint32_t *PpuGsPaleta(Ppu *ppu) {
  PpuPreparePalette(ppu);
  return ppu->paletteRgb;
}

const uint32_t *PpuGsPaletaFundo(Ppu *ppu) {
  PpuPreparePalette(ppu);
  return PpuPrepareBackdropPalette(ppu, true);
}

static inline uint32_t PpuBlendRgb(Ppu *ppu, unsigned a, unsigned b, bool half, bool subtract);
uint32_t PpuGsMistura(Ppu *ppu, unsigned a, unsigned b, bool half, bool subtract) {
  PpuPreparePalette(ppu);
  return PpuBlendRgb(ppu, a, b, half, subtract);
}

static void PpuPrepareLayer3Palette(Ppu *ppu, unsigned index);
const uint32_t *PpuGsPaletaCamada3(Ppu *ppu, unsigned indice) {
  PpuPreparePalette(ppu);
  PpuPrepareLayer3Palette(ppu, indice & 31u);
  return ppu->layer3MathRgb[indice & 31u];
}

/* As tabelas de brilho como as do ppu_runLine ("Cache the brightness computation") e a conta do
   PpuPrepareLayer3Palette/PpuBlendRgb, com o estado dado. */
void PpuGsPaletaCamada3De(const uint16_t *cgram, unsigned fixa, unsigned controle, unsigned brilho,
                          unsigned indice, uint32_t *saida) {
  uint8_t mult[32 + 31], meia[32 * 2];
  for (int i = 0; i < 32; i++)
    meia[i * 2] = meia[i * 2 + 1] = mult[i] = ((i << 3) | (i >> 2)) * brilho / 15;
  memset(&mult[32], mult[31], 31);
  const unsigned a = cgram[indice & 31u];
  const bool menos = (controle & 0x80u) != 0;
  for (unsigned i = 0; i < 256u; i++) {
    const unsigned b = i ? cgram[i] : fixa;  /* o 0: a cor fixa, sem metade */
    unsigned r = a & 31, g = a >> 5 & 31, bl = a >> 10 & 31;
    const unsigned r2 = b & 31, g2 = b >> 5 & 31, b2 = b >> 10 & 31;
    if (menos) {
      r = r >= r2 ? r - r2 : 0;
      g = g >= g2 ? g - g2 : 0;
      bl = bl >= b2 ? bl - b2 : 0;
    } else {
      r += r2; g += g2; bl += b2;
    }
    const uint8_t *map = (i && (controle & 0x40u)) ? meia : mult;
    saida[i] = PpuPackRgb(map[r], map[g], map[bl]);
  }
}

static void PpuPreparePalette(Ppu *ppu) {
  unsigned brightness = PPU_brightness(ppu);
  if (ppu->paletteValid && ppu->paletteBrightness == brightness) return;
  ppu->backdropMathValid = 0;
  ppu->layer3MathValid = 0;
  for (unsigned i = 0; i < 256; i++) {
    unsigned color = ppu->cgram[i];
    ppu->paletteRgb[i] = PpuPackRgb(ppu->brightnessMult[color & 31],
        ppu->brightnessMult[color >> 5 & 31], ppu->brightnessMult[color >> 10 & 31]);
  }
  ppu->paletteBrightness = brightness; ppu->paletteValid = true;
}

static inline uint32_t PpuBlendRgb(Ppu *ppu, unsigned a, unsigned b, bool half, bool subtract) {
  unsigned r = a & 31, g = a >> 5 & 31, blue = a >> 10 & 31;
  unsigned r2 = b & 31, g2 = b >> 5 & 31, b2 = b >> 10 & 31;
  if (subtract) {
    r = r >= r2 ? r - r2 : 0;
    g = g >= g2 ? g - g2 : 0;
    blue = blue >= b2 ? blue - b2 : 0;
  } else { r += r2; g += g2; blue += b2; }
  const uint8_t *map = half ? ppu->brightnessMultHalf : ppu->brightnessMult;
  return PpuPackRgb(map[r], map[g], map[blue]);
}

/* SMW commonly puts BG2 on the subscreen and blends it with the main
   backdrop. In that case the first operand is constant for the whole span.
   Cache the 255 possible subscreen colours; index zero uses fixed colour and
   deliberately bypasses halving, so is evaluated separately per span. */
static const uint32_t *PpuPrepareBackdropPalette(Ppu *ppu, bool unclipped) {
  unsigned control = ppu->cgadsub & 0xc0;
  if (ppu->backdropMathControl != control) {
    ppu->backdropMathControl = control;
    ppu->backdropMathValid = 0;
  }
  uint32_t *colors = ppu->backdropMathRgb[unclipped];
  if (!(ppu->backdropMathValid & (1u << unclipped))) {
    unsigned main = unclipped ? ppu->cgram[0] : 0;
    for (unsigned i = 1; i < 256; i++)
      colors[i] = PpuBlendRgb(ppu, main, ppu->cgram[i], control & 0x40, control & 0x80);
    ppu->backdropMathValid |= 1u << unclipped;
  }
  colors[0] = PpuBlendRgb(ppu, unclipped ? ppu->cgram[0] : 0, ppu->fixedColor,
                          false, control & 0x80);
  return colors;
}

/* Flooded rooms put 2bpp BG3 on the main screen and scenery/sprites on the
 * subscreen. A BG3 colour is one of only 32 CGRAM entries. Build a palette
 * row when actually needed, retaining the exact native blend and clipping.
 * Entry zero is fixed colour, so refresh it without subscreen halving. */
static void PpuPrepareLayer3Palette(Ppu *ppu, unsigned index) {
  unsigned control = ppu->cgadsub & 0xc0;
  if (ppu->layer3MathControl != control) {
    ppu->layer3MathControl = control;
    ppu->layer3MathValid = 0;
  }
  uint32_t *colors = ppu->layer3MathRgb[index];
  unsigned main = ppu->cgram[index];
  if (!(ppu->layer3MathValid & (1u << index))) {
    for (unsigned i = 1; i < 256; i++)
      colors[i] = PpuBlendRgb(ppu, main, ppu->cgram[i], control & 0x40, control & 0x80);
    ppu->layer3MathValid |= 1u << index;
  }
  colors[0] = PpuBlendRgb(ppu, main, ppu->fixedColor, false, control & 0x80);
}

static NOINLINE void PpuDrawWholeLine(Ppu *ppu, uint y) {
  if (PPU_forcedBlank(ppu)) {
    uint8 *dst = &ppu->renderBuffer[(y - 1) * ppu->renderPitch];
    size_t n = sizeof(uint32_t) * (256 + ppu->extraLeftRight * 2);
    memset(dst, 0, n);
    return;
  }

  PpuPreparePalette(ppu);

  // Default background is backdrop
  ClearBackdrop(&ppu->bgBuffers[0],PpuLargo(ppu));

  // Render main screen
  PpuDrawBackgrounds(ppu, y, false);

  // Render also the subscreen?
  bool rendered_subscreen = false;
  if (PPU_preventMathMode(ppu) != 3 && PPU_addSubscreen(ppu) && PPU_mathEnabled(ppu)) {
    ClearBackdrop(&ppu->bgBuffers[1],PpuLargo(ppu));
    if (ppu->screenEnabled[1] != 0) {
      PpuDrawBackgrounds(ppu, y, true);
      rendered_subscreen = true;
    }
  }

  // Color window affects the drawing mode in each region
  PpuWindows cwin;
  PpuWindows_Calc(&cwin, ppu, 5);
  static const uint8 kCwBitsMod[8] = {
    0x00, 0xff, 0xff, 0x00,
    0xff, 0x00, 0xff, 0x00,
  };
  uint32_t cw_clip_math = ((cwin.bits & kCwBitsMod[PPU_clipMode(ppu)]) ^ kCwBitsMod[PPU_clipMode(ppu) + 4]) |
    ((cwin.bits & kCwBitsMod[PPU_preventMathMode(ppu)]) ^ kCwBitsMod[PPU_preventMathMode(ppu) + 4]) << 8;

  uint32_t *dst = (uint32_t*)&ppu->renderBuffer[(y - 1) * ppu->renderPitch], *dst_org = dst;

  if(!ppu->wideTile) {
    /* Quadro de 256 + 2*extraLeftRight colunas, com a tela nativa sempre no
       mesmo lugar. Desenha extraLeftCur colunas à esquerda e extraRightCur
       à direita (podem ser diferentes); o que sobrar de cada lado fica
       preto. */
    unsigned max = ppu->extraLeftRight, total = 256 + 2 * max;
    unsigned esq = ppu->extraLeftCur < max ? max - ppu->extraLeftCur : 0;
    unsigned dir = ppu->extraRightCur < max ? max - ppu->extraRightCur : 0;
    for (unsigned i = 0; i < esq; i++) dst[i] = PpuPackRgb(0, 0, 0);
    for (unsigned i = total - dir; i < total; i++) dst[i] = PpuPackRgb(0, 0, 0);
    dst += esq;
  }

  uint32_t windex = 0;
  do {
    uint32_t left = cwin.edges[windex] + kPpuExtraLeftRight, right = cwin.edges[windex + 1] + kPpuExtraLeftRight;
    // If clip is set, then zero out the rgb values from the main screen.
    uint32_t clip_color_mask = (cw_clip_math & 1) ? 0x1f : 0;
    uint32_t math_enabled_cur = PPU_mathEnabled(ppu) & ((cw_clip_math & 0x100) ? -1 : 0);
    uint32_t fixed_color = ppu->fixedColor;
    if (math_enabled_cur == 0 || fixed_color == 0 && !PPU_halfColor(ppu) && !rendered_subscreen) {
      // Math is disabled (or has no effect), so can avoid the per-pixel maths check
      uint32_t i = left;
      do {
        dst[0] = clip_color_mask ? ppu->paletteRgb[ppu->bgBuffers[0].data[i] & 0xff]
                                 : PpuPackRgb(0, 0, 0);
      } while (dst++, ++i < right);
    } else if ((math_enabled_cur == 0x20 ||
                (ppu->wideBackdropMath && math_enabled_cur == 0x30)) && PPU_addSubscreen(ppu)) {
      const uint32_t *blended = PpuPrepareBackdropPalette(ppu, clip_color_mask != 0);
      const uint32_t *plain = ppu->paletteRgb;
      const PpuZbufType *main = ppu->bgBuffers[0].data;
      const PpuZbufType *sub = ppu->bgBuffers[1].data;
      uint32_t black = PpuPackRgb(0, 0, 0);
      for (unsigned i = left; i < right; i++, dst++) {
        unsigned pixel = main[i];
        unsigned layer = pixel & 0xf00;
        if(layer == 0x500) dst[0] = blended[sub[i] & 255];
        else if(layer == 0x400 && (math_enabled_cur & 0x10)) {
          /* Only the uncommon OBJ pixels require a general two-color blend.
           * Terrain/backdrop pixels reuse the same palette lookup as levels. */
          unsigned other = sub[i] & 255;
          dst[0] = PpuBlendRgb(ppu, clip_color_mask ? ppu->cgram[pixel & 255] : 0,
              other ? ppu->cgram[other] : fixed_color,
              other && PPU_halfColor(ppu), PPU_subtractColor(ppu));
        } else dst[0] = clip_color_mask ? plain[pixel & 255] : black;
      }
    } else if (math_enabled_cur == 0x24 && PPU_addSubscreen(ppu) && PPU_mode(ppu) == 1) {
      const uint32_t *backdrop = PpuPrepareBackdropPalette(ppu, clip_color_mask != 0);
      const PpuZbufType *main = ppu->bgBuffers[0].data, *sub = ppu->bgBuffers[1].data;
      const uint32_t *plain = ppu->paletteRgb;
      uint32_t ready = 0, black = PpuPackRgb(0, 0, 0);
      for (unsigned i = left; i < right; i++, dst++) {
        unsigned pixel = main[i], layer = pixel & 0xf00;
        if (layer == 0x500 || (layer == 0x200 && !clip_color_mask)) dst[0] = backdrop[sub[i] & 255];
        else if (layer == 0x200) {
          unsigned index = pixel & 31, bit = 1u << index;
          if (!(ready & bit)) { PpuPrepareLayer3Palette(ppu, index); ready |= bit; }
          dst[0] = ppu->layer3MathRgb[index][sub[i] & 255];
        } else dst[0] = clip_color_mask ? plain[pixel & 255] : black;
      }
    } else {
      uint8 *half_color_map = PPU_halfColor(ppu) ? ppu->brightnessMultHalf : ppu->brightnessMult;
      // Store this in locals
      math_enabled_cur |= PPU_addSubscreen(ppu) << 8 | PPU_subtractColor(ppu) << 9;
      // Need to check for each pixel whether to use math or not based on the main screen layer.
      uint32_t i = left;
      do {
        uint16_t pixel_info=ppu->bgBuffers[0].data[i];
        uint8 main_layer = (pixel_info >> 8) & 0xf;
        if (!(math_enabled_cur & (1u << main_layer))) {
          dst[0]=clip_color_mask?ppu->paletteRgb[pixel_info&255]:PpuPackRgb(0,0,0);
          continue;
        }
        uint32_t color = ppu->cgram[pixel_info & 0xff], color2;
        uint32_t r = color & clip_color_mask;
        uint32_t g = (color >> 5) & clip_color_mask;
        uint32_t b = (color >> 10) & clip_color_mask;
        uint8 *color_map = ppu->brightnessMult;
        if (math_enabled_cur & (1 << main_layer)) {
          if (math_enabled_cur & 0x100) {  // addSubscreen ?
            if ((ppu->bgBuffers[1].data[i] & 0xff) != 0)
              color2 = ppu->cgram[ppu->bgBuffers[1].data[i] & 0xff], color_map = half_color_map;
            else  // Don't halve if PPU_addSubscreen(ppu) && backdrop
              color2 = fixed_color;
          } else {
            color2 = fixed_color, color_map = half_color_map;
          }
          uint32_t r2 = (color2 & 0x1f), g2 = ((color2 >> 5) & 0x1f), b2 = ((color2 >> 10) & 0x1f);
          if (math_enabled_cur & 0x200) {  // subtractColor?
            r = (r >= r2) ? r - r2 : 0;
            g = (g >= g2) ? g - g2 : 0;
            b = (b >= b2) ? b - b2 : 0;
          } else {
            r += r2;
            g += g2;
            b += b2;
          }
        }
        dst[0] = PpuPackRgb(color_map[r], color_map[g], color_map[b]);
      } while (dst++, ++i < right);
    }
  } while (cw_clip_math >>= 1, ++windex < cwin.nr);

}

static void PpuPrepareSpriteLists(Ppu *ppu) {
  static const uint8 spriteSizes[8][2] = {
    {8, 16}, {8, 32}, {8, 64}, {16, 32},
    {16, 64}, {32, 64}, {16, 32}, {16, 32}
  };
  for (unsigned line = 0; line < 256; line++) ppu->spriteLines[line].count = 0;
  uint8_t index = PPU_objPriority(ppu) ? (ppu->oamaddl & 0xfe) : 0;
  for (unsigned i = 0; i < 128; i++, index += 2) {
    PpuSprite *s = &ppu->spriteCache[index >> 1];
    unsigned high = ppu->highOam[index >> 3] >> (index & 7);
    /* X tem 9 bits (0-511). Na tela larga, 256..255+extraRightCur ficam à
       direita da tela nativa; o resto acima de 255 é negativo, como no SNES. */
    s->x = (ppu->oam[index] & 255) | ((high & 1) << 8);
    if (s->x >= 256 + ppu->extraRightCur) s->x -= 512;
    if(ppu->wideTile && ppu->wideOamValid[index>>1]) s->x=ppu->wideOamX[index>>1];
    s->y = ppu->oam[index] >> 8;
    s->size = spriteSizes[PPU_objSize(ppu)][high >> 1 & 1];
    s->attributes = ppu->oam[index + 1];
    s->tileAddress = (s->attributes & 0x100) ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu);
    s->z = 0x80 + ((s->attributes & 0xe00) >> 5) +
      (SPRITE_PRIO_TO_PRIO((s->attributes & 0x3000) >> 12, (s->attributes & 0x800) == 0) << 8);
    if (s->x <= -(int)s->size-ppu->extraLeftCur) continue;
    if(s->x>=256+ppu->extraRightCur) continue;
    unsigned height = PPU_objInterlace(ppu) ? s->size / 2 : s->size;
    for (unsigned row = 0; row < height; row++) {
      PpuSpriteLine *list = &ppu->spriteLines[(s->y + row) & 255];
      if (list->count < (PpuLargo(ppu)?128:33)) list->sprite[list->count++] = index >> 1;
    }
  }
  ppu->spriteListsValid = true;
}

static bool ppu_evaluateSprites(Ppu* ppu, int line) {
  if (!ppu->spriteListsValid) PpuPrepareSpriteLists(ppu);
  const PpuSpriteLine *list = &ppu->spriteLines[line];
  int spritesFound = 0;
  int tilesFound = 0;
  int objX0 = 32767, objX1 = -32768;  /* port SMW PS2: colunas tocadas (ppu.h) */
  for(unsigned i = 0; i < list->count; i++) {
    const PpuSprite *s = &ppu->spriteCache[list->sprite[i]];
    uint8_t row = line - s->y;
    int spriteSize = s->size;
    int x = s->x;
    // break if we found 32 sprites already
    spritesFound++;
    if(spritesFound > 32 && !PpuLargo(ppu)) {
      ppu->rangeOver = true;
      break;
    }
    // update row according to obj-interlace
    if(PPU_objInterlace(ppu)) row = row * 2 + (ppu->evenFrame ? 0 : 1);
    // get some data for the sprite and y-flip row if needed
    int oam1 = s->attributes;
    int objAdr = s->tileAddress;
    if(oam1 & 0x8000) row = spriteSize - 1 - row;
    // fetch all tiles in x-range
    PpuZbufType z = s->z;

    for(int col = 0; col < spriteSize; col += 8) {
      if(col+x>-8-ppu->extraLeftCur && col+x<256+ppu->extraRightCur) {
        // break if we found 34 8*1 slivers already
        tilesFound++;
        if(tilesFound > 34 && !PpuLargo(ppu)) {
          ppu->timeOver = true;
          break;
        }
        // figure out which tile this uses, looping within 16x16 pages, and get it's data
        int usedCol = oam1 & 0x4000 ? spriteSize - 1 - col : col;
        int usedTile = ((((oam1 & 0xff) >> 4) + (row >> 3)) << 4) | (((oam1 & 0xf) + (usedCol >> 3)) & 0xf);
        uint16_t *addr = &ppu->vram[(objAdr + usedTile * 16 + (row & 0x7)) & 0x7fff];
        uint32_t plane = addr[0] | (uint32_t)addr[8] << 16;
        uint32_t packed_pixels = PpuDecode4(plane, (oam1 & 0x4000) != 0);
        // go over each pixel
        int px_left = IntMax(-(col+x+ppu->extraLeftCur),0);
        int px_right = IntMin(256+ppu->extraRightCur-(col+x),8);
        PpuZbufType *dst = ppu->objBuffer.data + col + x + px_left + kPpuExtraLeftRight;
        if (col + x + px_left < objX0) objX0 = col + x + px_left;
        if (col + x + px_right > objX1) objX1 = col + x + px_right;

        for (int px = px_left; px < px_right; px++, dst++) {
          int pixel = packed_pixels >> (px * 4) & 15;
          // draw it in the buffer if there is a pixel here, and the buffer there is still empty
          if (pixel != 0 && (dst[0] & 0xff) == 0)
            dst[0] = z + pixel;
        }

      }
    }
    if(tilesFound > 34 && !PpuLargo(ppu)) break;
  }
  ppu->objX0 = (int16_t)objX0;
  ppu->objX1 = (int16_t)objX1;
  return tilesFound != 0;
}

static uint16_t ppu_getVramRemap(Ppu* ppu) {
  uint16_t adr = ppu->vramPointer;
  switch(ppu->vramRemapMode) {
    case 0: return adr;
    case 1: return (adr & 0xff00) | ((adr & 0xe0) >> 5) | ((adr & 0x1f) << 3);
    case 2: return (adr & 0xfe00) | ((adr & 0x1c0) >> 6) | ((adr & 0x3f) << 3);
    case 3: return (adr & 0xfc00) | ((adr & 0x380) >> 7) | ((adr & 0x7f) << 3);
  }
  return adr;
}

uint8_t ppu_read(Ppu* ppu, uint8_t adr) {
  switch(adr) {
  case 0x34:
  case 0x35:
  case 0x36: {
    int result = ppu->m7matrix[0] * (ppu->m7matrix[1] >> 8);
    return (result >> (8 * (adr - 0x34))) & 0xff;
  }
    case 0x37: {
      // TODO: only when ppulatch is set
      ppu->hCount = ppu->snes->hPos / 4;
      ppu->vCount = ppu->snes->vPos;
      ppu->countersLatched = true;
      return ppu->snes->openBus;
    }
    case 0x38: {
      uint8_t ret = 0;
      if(ppu->oamInHigh) {
        ret = ppu->highOam[((ppu->oamAdr & 0xf) << 1) | ppu->oamSecondWrite];
        if(ppu->oamSecondWrite) {
          ppu->oamAdr++;
          if(ppu->oamAdr == 0) ppu->oamInHigh = false;
        }
      } else {
        if(!ppu->oamSecondWrite) {
          ret = ppu->oam[ppu->oamAdr] & 0xff;
        } else {
          ret = ppu->oam[ppu->oamAdr++] >> 8;
          if(ppu->oamAdr == 0) ppu->oamInHigh = true;
        }
      }
      ppu->oamSecondWrite = !ppu->oamSecondWrite;
      return ret;
    }
    case 0x39: {
      uint16_t val = ppu->vramReadBuffer;
      if(!ppu->vramIncrementOnHigh) {
        ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
        ppu->vramPointer += ppu->vramIncrement;
      }
      return val & 0xff;
    }
    case 0x3a: {
      uint16_t val = ppu->vramReadBuffer;
      if(ppu->vramIncrementOnHigh) {
        ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
        ppu->vramPointer += ppu->vramIncrement;
      }
      return val >> 8;
    }
    case 0x3b: {
      uint8_t ret = 0;
      if(!ppu->cgramSecondWrite) {
        ret = ppu->cgram[ppu->cgramPointer] & 0xff;
      } else {
        ret = ((ppu->cgram[ppu->cgramPointer++] >> 8) & 0x7f);
      }
      ppu->cgramSecondWrite = !ppu->cgramSecondWrite;
      return ret;
    }
    case 0x3c: {
      uint8_t val = 0;
      if(ppu->hCountSecond) {
        val = ((ppu->hCount >> 8) & 1);
      } else {
        val = ppu->hCount & 0xff;
      }
      ppu->hCountSecond = !ppu->hCountSecond;
      return val;
    }
    case 0x3d: {
      uint8_t val = 0;
      if(ppu->vCountSecond) {
        val = ((ppu->vCount >> 8) & 1);
      } else {
        val = ppu->vCount & 0xff;
      }
      ppu->vCountSecond = !ppu->vCountSecond;
      return val;
    }
    case 0x3e: {
      uint8_t val = 0x1; // ppu1 version (4 bit)
      val |= ppu->rangeOver << 6;
      val |= ppu->timeOver << 7;
      return val;
    }
    case 0x3f: {
      uint8_t val = 0x3; // ppu2 version (4 bit), bit 4: ntsc/pal
      val |= ppu->countersLatched << 6;
      val |= ppu->evenFrame << 7;
      ppu->countersLatched = false; // TODO: only when ppulatch is set
      ppu->hCountSecond = false;
      ppu->vCountSecond = false;
      return val;
    }
    default: {
      assert(0);
      return 0;
    }
  }
}

void ppu_write(Ppu* ppu, uint8_t adr, uint8_t val) {
//  if (adr != 24 && adr != 25)
//    printf("ppu_write(%d, %d)\n", adr, val);
  switch(adr) {
    case INIDISP & 0xff:
      ppu->inidisp = val;
      break;
    case OBSEL & 0xff:
      ppu->spriteListsValid = false;
      ppu->obsel = val;
      break;
    case OAMADDL & 0xff:
      ppu->spriteListsValid = false;
      ppu->oamaddl = val;
      ppu->oamAdr = val;
      ppu->oamInHigh = ppu->oamaddh & 1;
      ppu->oamSecondWrite = false;
      break;
    case OAMADDH & 0xff:
      ppu->spriteListsValid = false;
      ppu->oamaddh = val;
      ppu->oamInHigh = val & 1;
      ppu->oamAdr = ppu->oamaddl;
      ppu->oamSecondWrite = false;
      break;
    case 0x04: {
      ppu->spriteListsValid = false;
      if(ppu->oamInHigh) {
        ppu->highOam[((ppu->oamAdr & 0xf) << 1) | ppu->oamSecondWrite] = val;
        if(ppu->oamSecondWrite) {
          ppu->oamAdr++;
          if(ppu->oamAdr == 0) ppu->oamInHigh = false;
        }
      } else {
        if(!ppu->oamSecondWrite) {
          ppu->oamBuffer = val;
        } else {
          ppu->oam[ppu->oamAdr++] = (val << 8) | ppu->oamBuffer;
          if(ppu->oamAdr == 0) ppu->oamInHigh = true;
        }
      }
      ppu->oamSecondWrite = !ppu->oamSecondWrite;
      break;
    }
    case BGMODE & 0xff:
      assert((val & 0xf0) == 0);
      ppu->bgmode = val;
      break;
    case MOSAIC & 0xff:
      ppu->mosaic = val;
      ppu->mosaicStartLine = 0;// ppu->snes->vPos;
      break;
    case BG1SC & 0xff:
    case BG2SC & 0xff:
    case BG3SC & 0xff:
    case BG4SC & 0xff:
      ppu->bgXsc[adr - 7] = val;
      break;
    case BG12NBA & 0xff:
      ppu->bgTileAdr = ppu->bgTileAdr & 0xff00 | val;
      break;
    case BG34NBA & 0xff:
      ppu->bgTileAdr = ppu->bgTileAdr & 0xff | val << 8;
      break;
    case 0x0d: {
      ppu->m7matrix[6] = ((val << 8) | ppu->m7prev) & 0x1fff;
      ppu->m7prev = val;
      // fallthrough to normal layer BG-HOFS
    }
    case 0x0f:
    case 0x11:
    case 0x13: {
      ppu->hScroll[(adr - 0xd) / 2] = ((val << 8) | (ppu->scrollPrev & 0xf8) | (ppu->scrollPrev2 & 0x7)) & 0x3ff;
      ppu->scrollPrev = val;
      ppu->scrollPrev2 = val;
      break;
    }
    case 0x0e: {
      ppu->m7matrix[7] = ((val << 8) | ppu->m7prev) & 0x1fff;
      ppu->m7prev = val;
      // fallthrough to normal layer BG-VOFS
    }
    case 0x10:
    case 0x12:
    case 0x14: {
      ppu->vScroll[(adr - 0xe) / 2] = ((val << 8) | ppu->scrollPrev) & 0x3ff;
      ppu->scrollPrev = val;
      break;
    }
    case 0x15: {
      if((val & 3) == 0) {
        ppu->vramIncrement = 1;
      } else if((val & 3) == 1) {
        ppu->vramIncrement = 32;
      } else {
        ppu->vramIncrement = 128;
      }
      ppu->vramRemapMode = (val & 0xc) >> 2;
      ppu->vramIncrementOnHigh = val & 0x80;
      break;
    }
    case 0x16: {
      ppu->vramPointer = (ppu->vramPointer & 0xff00) | val;
      ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
      break;
    }
    case 0x17: {
      ppu->vramPointer = (ppu->vramPointer & 0x00ff) | (val << 8);
      ppu->vramReadBuffer = ppu->vram[ppu_getVramRemap(ppu) & 0x7fff];
      break;
    }
    case 0x18: {
      // TODO: vram access during rendering (also cgram and oam)
      uint16_t vramAdr = ppu_getVramRemap(ppu);
      ppu->vram[vramAdr & 0x7fff] = (ppu->vram[vramAdr & 0x7fff] & 0xff00) | val;
      if(!ppu->vramIncrementOnHigh) ppu->vramPointer += ppu->vramIncrement;
      break;
    }
    case 0x19: {
      uint16_t vramAdr = ppu_getVramRemap(ppu);
      ppu->vram[vramAdr & 0x7fff] = (ppu->vram[vramAdr & 0x7fff] & 0x00ff) | (val << 8);
      if(ppu->vramIncrementOnHigh) ppu->vramPointer += ppu->vramIncrement;
      break;
    }
    case M7SEL & 0xff:
      ppu->m7sel = val;
      break;
    case 0x1b:
    case 0x1c:
    case 0x1d:
    case 0x1e:
      ppu->m7matrix[adr - 0x1b] = (val << 8) | ppu->m7prev;
      ppu->m7prev = val;
      break;
    case 0x1f:
    case 0x20:
      ppu->m7matrix[adr - 0x1b] = ((val << 8) | ppu->m7prev) & 0x1fff;
      ppu->m7prev = val;
      break;
    case 0x21:
      ppu->cgramPointer = val;
      ppu->cgramSecondWrite = false;
      break;
    case 0x22:
      if(!ppu->cgramSecondWrite) {
        ppu->cgramBuffer = val;
      } else {
        uint16_t color = (val << 8) | ppu->cgramBuffer;
        if (ppu->cgram[ppu->cgramPointer] != color) {
          ppu->cgram[ppu->cgramPointer] = color;
          ppu->paletteValid=false;
          ppu->cgramVersao++;
        }
        ppu->cgramPointer++;
      }
      ppu->cgramSecondWrite = !ppu->cgramSecondWrite;
      break;
    case 0x23:
      ppu->windowsel = (ppu->windowsel & ~0xff) | val;
      break;
    case 0x24:
      ppu->windowsel = (ppu->windowsel & ~0xff00) | (val << 8);
      break;
    case 0x25:
      ppu->windowsel = (ppu->windowsel & ~0xff0000) | (val << 16);
      break;
    case 0x26:
      ppu->window1left = val;
      break;
    case 0x27:
      ppu->window1right = val;
      break;
    case 0x28:
      ppu->window2left = val;
      break;
    case 0x29:
      ppu->window2right = val;
      break;
    case WBGLOG & 0xff:
      ppu->wbgobjlog = ppu->wbgobjlog & 0xff00 | val;
      break;
    case WOBJLOG & 0xff:
      ppu->wbgobjlog = ppu->wbgobjlog & 0xff | val << 8;
      break;
    case TM & 0xff:
      ppu->screenEnabled[0] = val;
      break;
    case TS & 0xff:
      ppu->screenEnabled[1] = val;
      break;
    case TMW & 0xff:
      ppu->screenWindowed[0] = val;
      break;
    case TSW & 0xff:
      ppu->screenWindowed[1] = val;
      break;
    case CGWSEL & 0xff:
      ppu->cgwsel = val;
      break;
    case CGADSUB & 0xff:
      ppu->cgadsub = val;
      break;
    case COLDATA & 0xff:
      if (val & 0x80) ppu->fixedColor = (ppu->fixedColor & ~(0x1f << 10)) | (val & 0x1f) << 10; // blue
      if (val & 0x40) ppu->fixedColor = (ppu->fixedColor & ~(0x1f <<  5)) | (val & 0x1f) << 5;  // green
      if (val & 0x20) ppu->fixedColor = (ppu->fixedColor & ~(0x1f <<  0)) | (val & 0x1f) << 0;  // red
      break;
    case SETINI & 0xff:
      ppu->spriteListsValid = false;
      ppu->setini = val;
      break;
    default:
      break;
  }
}

int PpuGetCurrentRenderScale(Ppu *ppu, uint32_t render_flags) {
  return 1;
}
