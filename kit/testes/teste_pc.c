/* 0.15.0: fila do audsrv (kit/fila_som.h) e stick de 8 direções
 * (kit/controle.h) no PC, com ASan/UBSan:
 *   gcc -std=gnu11 -O1 -g -fsanitize=address,undefined,alignment -fno-sanitize-recover=all \
 *       -Iinclude testes/teste_pc.c -o /tmp/kit_teste_pc -lm && /tmp/kit_teste_pc */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "kit/fila_som.h"
#include "kit/controle.h"

/* Fila: produtor e consumidor sorteados, como o audsrv (escritor limitado ao livre; leitor só com
 * bloco inteiro, senão silêncio parado). Confere a ordem dos bytes, que nunca passa um pelo outro,
 * e que começa vazia. */
static void teste_fila(void)
{
    enum { BLOCO = 1364, TAM = BLOCO * 10 };
    static uint8_t anel[TAM];
    int ler = 0, esc = 0, faltas = 0;
    uint32_t prox_escrito = 0, prox_lido = 0;
    srand(1234);
    assert(kit_fila_na_fila(0, 0, TAM) == 0 && kit_fila_livre(0, 0, TAM) == TAM - 4);
    assert(!kit_fila_pode_ler(0, 0, TAM, BLOCO));
    for (int passo = 0; passo < 2000000; passo++) {
        if (rand() & 1) {   /* escritor (EE pelo RPC): manda até o livre */
            int quer = rand() % 4000, livre = kit_fila_livre(ler, esc, TAM);
            if (quer > livre) quer = livre;
            assert(livre >= 0);
            while (quer > 0) {
                int c = quer;
                if (esc >= ler && c > TAM - esc) c = TAM - esc;
                for (int i = 0; i < c; i++) anel[esc + i] = (uint8_t)(prox_escrito++ * 2654435761u >> 24);
                esc += c; if (esc >= TAM) esc = 0;
                quer -= c;
                assert(esc != ler || c == 0);   /* nunca alcança o leitor: cheio != vazio */
            }
        } else {             /* leitor (thread de tocar): um bloco inteiro ou silêncio */
            if (kit_fila_pode_ler(ler, esc, TAM, BLOCO)) {
                assert(ler + BLOCO <= TAM);   /* blocos contíguos: TAM múltiplo do bloco */
                for (int i = 0; i < BLOCO; i++) assert(anel[ler + i] == (uint8_t)(prox_lido++ * 2654435761u >> 24));
                ler += BLOCO; if (ler >= TAM) ler = 0;
            } else faltas++;
        }
        int q = kit_fila_na_fila(ler, esc, TAM);
        assert(q >= 0 && q <= TAM - 4 && q == (int)(prox_escrito - prox_lido));
    }
    printf("fila: ok (%u bytes passaram, %d blocos em silencio)\n", prox_lido, faltas);
}

static kit_controle_estado est(int x, int y)
{
    kit_controle_estado e; memset(&e, 0, sizeof(e));
    e.conectado = 1; e.analogico = 1; e.lx = (uint8_t)(128 + x); e.ly = (uint8_t)(128 + y);
    return e;
}
static void teste_stick(void)
{
    enum { E = KIT_BOTAO_ESQUERDA, D = KIT_BOTAO_DIREITA, C = KIT_BOTAO_CIMA, B = KIT_BOTAO_BAIXO };
    kit_stick_estado s = {0};
    kit_controle_estado e;
    /* zona redonda: (50,50) tem raio 70 > 64 e (60,0) não; a quadrada antiga via (50,50) como nada */
    e = est(60, 0); assert(kit_controle_stick_8dir(&e, &s, 64, 48) == 0);
    e = est(50, 50); assert(kit_controle_stick_8dir(&e, &s, 64, 48) == (D | B));
    /* histerese: raio 55 segura (>48), raio 40 solta */
    e = est(55, 0); assert(kit_controle_stick_8dir(&e, &s, 64, 48) == D);
    e = est(40, 0); assert(kit_controle_stick_8dir(&e, &s, 64, 48) == 0);
    e = est(55, 0); assert(kit_controle_stick_8dir(&e, &s, 64, 48) == 0);   /* não entra de novo abaixo de 64 */
    /* setores: 8 direções de 45° em volta do círculo de raio 120 */
    int conta[16] = {0};
    for (int g = 0; g < 3600; g++) {
        double a = g * M_PI / 1800.0;
        int x = (int)lround(120 * cos(a)), y = (int)lround(-120 * sin(a));
        kit_stick_estado t = {0};
        e = est(x > 127 ? 127 : x, y > 127 ? 127 : y);
        uint16_t m = kit_controle_stick_8dir(&e, &t, 64, 48);
        int setor = (int)lround(g / 450.0) % 8;   /* 0 = direita, 1 = direita+cima ... */
        static const uint16_t esperado[8] = {D, D | C, C, C | E, E, E | B, B, B | D};
        /* a 1° da borda do setor o arredondamento pode cair do outro lado */
        int borda = abs((g % 450) - 225) < 10;
        if (!borda) assert(m == esperado[setor]);
        conta[setor]++;
    }
    /* revisão: sai 0 (ou maior que entra) é preso; o centro solta */
    { kit_stick_estado z = {0};
      e = est(100, 0); assert(kit_controle_stick_8dir(&e, &z, 64, 0) == D);
      e = est(0, 0); assert(kit_controle_stick_8dir(&e, &z, 64, 0) == 0 && z.fora == 0);
      e = est(100, 0); assert(kit_controle_stick_8dir(&e, &z, 64, 200) == D);
      e = est(60, 0); assert(kit_controle_stick_8dir(&e, &z, 64, 200) == 0); }
    /* 2ª revisão: com entra 127 os quatro extremos entram (o eixo vai de -128 a +127) */
    { const int xs[4] = {127, -128, 0, 0}, ys[4] = {0, 0, 127, -128};
      const uint16_t m4[4] = {D, E, B, C};
      for (int k = 0; k < 4; k++) { kit_stick_estado z = {0}; e = est(xs[k], ys[k]);
        assert(kit_controle_stick_8dir(&e, &z, 127, 100) == m4[k]); } }
    /* opostos */
    assert(kit_controle_cancela_opostos(E | D | C) == C);
    assert(kit_controle_cancela_opostos(C | B | D) == D);
    assert(kit_controle_cancela_opostos(E | C) == (E | C));
    e = est(0, 0); e.analogico = 0; s.fora = 1;
    assert(kit_controle_stick_8dir(&e, &s, 64, 48) == 0 && s.fora == 0);   /* modo digital: nada */
    printf("stick: ok\n");
}

int main(void)
{
    teste_fila();
    teste_stick();
    return 0;
}
