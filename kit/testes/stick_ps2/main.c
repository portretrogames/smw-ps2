/* 0.15.0 (do teste no RnRR, 04/12/2026): o stick de 8 direções do kit no PS2 da bancada. Mostra no log, a cada
 * mudança, os valores crus do stick esquerdo e a máscara do kit_controle_stick_8dir, por 70 s. */
#include <stdio.h>
#include "kit/controle.h"
#include "kit/diagnostico.h"

int main(void)
{
    kit_controle_estado e;
    kit_stick_estado s = {0};
    int ultimo_lx = -1, ultimo_ly = -1, ultimo_an = -1;
    uint16_t ultima = 0xFFFF;
    uint32_t ini, q;
    printf("TESTE STICK: comeca\n");
    if (!kit_controle_iniciar(1)) { printf("TESTE STICK: controle falhou\n"); return 1; }
    ini = kit_relogio();
    for (q = 0; kit_ms_desde(ini) < 70000u; q++) {
        uint32_t t = kit_relogio();
        while (kit_ms_desde(t) < 16u) {}
        if (!kit_controle_ler(0, &e)) continue;
        uint16_t m = kit_controle_stick_8dir(&e, &s, 64, 48);
        if (e.analogico && ultimo_an != 1) printf("TESTE STICK: PRONTO\n");
        if (e.lx != ultimo_lx || e.ly != ultimo_ly || m != ultima || e.analogico != ultimo_an) {
            printf("stick: %6u ms lx %3d ly %3d analogico %d -> %04x\n", (unsigned)kit_ms_desde(ini), e.lx, e.ly, e.analogico, m);
            ultimo_lx = e.lx; ultimo_ly = e.ly; ultima = m; ultimo_an = e.analogico;
        }
    }
    printf("TESTE STICK: fim\n");
    return 0;
}
