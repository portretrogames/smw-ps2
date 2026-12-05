/* reamostra.c - PS2 v4l: som de 32 kHz (DSP do SNES) para 48 kHz (o SPU2), com filtro.
 *
 * Antes o audsrv fazia essa conversao repetindo amostras (up_32000_lut: 0,0,1,2,2,3,...): o padrao
 * irregular cria copias do som em 16 kHz - f, dentro do audivel. Medido contra uma reamostragem com
 * filtro: 22,5 dB de relacao sinal/ruido, e de 12 a 16 kHz o erro ficava 16 dB acima do proprio som
 * do jogo nessa faixa (um chiado agudo que o SNES e o Mesen nao tem). Agora o EE converte com um FIR
 * polifasico (seno cardinal com janela de Blackman, corte em 14 kHz, 8 coeficientes por fase, ganho
 * 1 em cada fase) e o audsrv recebe 48 kHz, que ele toca sem converter: 50,5 dB contra uma
 * reamostragem de alta qualidade (soxr), contra 22,5 dB da repeticao (16 coeficientes davam 61 dB
 * pelo dobro da conta).
 *
 * Entrada x[n] a 32 kHz, saida y[m] a 48 kHz na posicao t = 2m/3 da entrada: centro c = piso(t) e
 * fracao 0, 2/3 (c par) ou 1/3 (c impar). Cada entrada nova w fecha a janela de 8 com centro w - 4
 * (atraso fixo de 4 amostras de entrada): centro par da 2 saidas, impar da 1 (3 a cada 2 entradas).
 * Coeficientes em Q14 (gerados por um script de uma vez: h(t) = fn sinc(fn t) blackman(t/4),
 * fn = 2*14000/32000, cada fase normalizada para somar 16384). */
#include <string.h>
#include "reamostra.h"

static const int16_t k_fase[3][REAM_TAPS] = {
    /* fracao 0 */   {107, -627, 1544, 14336, 1544, -627, 107, 0},
    /* fracao 1/3 */ {11, 65, -1232, 12066, 6748, -1489, 220, -5},
    /* fracao 2/3 */ {-5, 220, -1489, 6748, 12066, -1232, 65, 11},
};

void ream_inicia(Reamostra *r) { memset(r, 0, sizeof(*r)); }

static inline int16_t ream_satura(int32_t v) {
    v = (v + 8192) >> 14;
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}
/* uma saida estereo da janela j[0..REAM_TAPS-1] (estereo intercalado) com a fase f (somas desenroladas) */
#define REAM_T(k) l += (int32_t)j[2 * (k)] * f[k]; d += (int32_t)j[2 * (k) + 1] * f[k];
static inline void ream_um(const int16_t *j, const int16_t *f, int16_t *o) {
    int32_t l = 0, d = 0;
    REAM_T(0) REAM_T(1) REAM_T(2) REAM_T(3) REAM_T(4) REAM_T(5) REAM_T(6) REAM_T(7)
    o[0] = ream_satura(l);
    o[1] = ream_satura(d);
}
#undef REAM_T
_Static_assert(REAM_TAPS == 8, "ream_um desenrola 8 taps: mude os dois juntos");

/* v4l: a historia (REAM_TAPS amostras estereo) e a entrada ficam seguidas num buffer de trabalho; a janela de
 * cada entrada e um ponteiro nele (antes a historia andava uma amostra por vez com memmove). */
#define REAM_MAX 2048u   /* entradas por chamada (KSNES_MAX_AMOSTRAS); mais que isso vai em partes */
static int16_t g_ream_buf[(REAM_TAPS + REAM_MAX) * 2];

unsigned ream_converte(Reamostra *r, const int16_t *in, unsigned n, int16_t *out) {
    unsigned m = 0;
    while (n) {
        const unsigned p = n < REAM_MAX ? n : REAM_MAX;
        unsigned i;
        memcpy(g_ream_buf, r->hist, sizeof(r->hist));
        memcpy(g_ream_buf + REAM_TAPS * 2u, in, (size_t)p * 2u * sizeof(int16_t));
        for (i = 0; i < p; i++) {
            const int16_t *j = g_ream_buf + (i + 1u) * 2u;   /* as REAM_TAPS ate a entrada i (inclusive) */
            if (r->fase == 0u) {   /* centro par: fracoes 0 e 2/3 */
                ream_um(j, k_fase[0], out + m * 2u); m++;
                ream_um(j, k_fase[2], out + m * 2u); m++;
            } else {               /* centro impar: fracao 1/3 */
                ream_um(j, k_fase[1], out + m * 2u); m++;
            }
            r->fase ^= 1u;
        }
        memcpy(r->hist, g_ream_buf + p * 2u, sizeof(r->hist));   /* as ultimas REAM_TAPS */
        in += p * 2u;
        n -= p;
    }
    return m;
}
