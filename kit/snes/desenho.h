/*
 * snes/desenho.h — nomes antigos (0.9.0) do kit/desenho.h, que passou para a base em 0.11.0.
 */
#ifndef KSNES_DESENHO_H
#define KSNES_DESENHO_H
#include "kit/desenho.h"

enum {
  KSNES_DOURADO = KIT_COR_DOURADO, KSNES_TEXTO = KIT_COR_TEXTO, KSNES_CINZA = KIT_COR_CINZA,
  KSNES_BRANCO = KIT_COR_BRANCO
};
#define KSNES_FILL_CORPO KIT_FILL_CORPO

/* Texto da tela "APOIE O PROJETO": o jogo pode trocar no jogo_snes.h (antes falava do Tekken 3 fixo). */
#ifndef JOGO_SNES_APOIO_L3
#define JOGO_SNES_APOIO_L3 "proximos ports."
#endif
#ifndef JOGO_SNES_APOIO_L4
#define JOGO_SNES_APOIO_L4 ""
#endif

#endif
