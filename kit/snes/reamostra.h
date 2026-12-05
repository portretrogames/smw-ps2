/* reamostra.h - PS2 v4l: som de 32 kHz (DSP do SNES) para 48 kHz (o SPU2), com filtro.
 * Veja reamostra.c. */
#ifndef KSNES_REAMOSTRA_H
#define KSNES_REAMOSTRA_H
#include <stdint.h>

#define REAM_TAPS 8    /* coeficientes por fase (4 de cada lado) */

typedef struct {
    int16_t hist[REAM_TAPS * 2];   /* ultimas REAM_TAPS amostras estereo de entrada (L,R) */
    unsigned fase;                  /* paridade do proximo centro (0 par: 2 saidas; 1 impar: 1) */
} Reamostra;

void ream_inicia(Reamostra *r);
/* Converte n amostras estereo de entrada; escreve as de saida em out (ate (n*3+1)/2 amostras
 * estereo) e devolve quantas. A saida atrasa REAM_TAPS/2 amostras de entrada. */
unsigned ream_converte(Reamostra *r, const int16_t *in, unsigned n, int16_t *out);

#endif
