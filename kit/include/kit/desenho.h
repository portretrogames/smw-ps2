/*
 * kit/desenho.h — o que as telas comuns desenham igual (kit 0.11.0; veio de snes/desenho.h, 0.9.0).
 */
#ifndef KIT_DESENHO_H
#define KIT_DESENHO_H
#include <stdint.h>

/* paleta comum (0x00RRGGBB) */
enum {
  KIT_COR_DOURADO = 0xF2C14E, KIT_COR_TEXTO = 0xC8D0F0, KIT_COR_CINZA = 0x8890B0, KIT_COR_BRANCO = 0xFFFFFF
};

/* Corpo do fill() de cada tela: retângulo cheio, recortado a W x H, no buffer PX (expressão
 * re-lida a cada pixel). Macro e não função para o código de máquina ficar idêntico ao de antes
 * (com função inline o gcc reordena os registradores na tela AJUSTES). */
#define KIT_FILL_CORPO(PX, W, H, x, y, w, h, rgb)            \
  do {                                                       \
    for (int j = (y); j < (y) + (h); j++)                    \
      if ((unsigned)j < (H))                                 \
        for (int i = (x); i < (x) + (w); i++)                \
          if ((unsigned)i < (W)) (PX)[j * (W) + i] = (rgb);  \
  } while (0)

#endif
