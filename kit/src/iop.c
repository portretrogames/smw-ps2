/* kit/src/iop.c — ver kit/iop.h. */
#include "kit/iop.h"

#include <stdint.h>
#include <stdio.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <sbv_patches.h>
#include "kit/diagnostico.h"     /* kit_relogio, kit_ms_desde */

/* Fracas de propósito: este objeto entra no KIT_OBJS e no KIT_MONITOR_OBJS; quem soma os dois
 * no EE_OBJS fica com o mesmo .o duas vezes, e com símbolos fracos o ld aceita (fica a 1ª cópia). */
#define FRACA __attribute__((weak))

static int preparado;            /* patches aplicados desde o último reinício */
static int ult_id, ult_res;
static char ultima[96] = "iop: nada carregado ainda";

#define PRAZO_MAX_MS 600000u     /* 10 min: evita a soma dar a volta com prazos absurdos */

/* Soma o tempo desde *ini em *passado (relendo a cada <1 s, sem estouro) e diz se o prazo
 * acabou (kit_ms_desde vale para menos de 14 s). Veio do armazenamento (0.2.1). */
static int prazo_esgotado(uint32_t *ini, unsigned *passado, unsigned prazo_ms)
{
    unsigned dt = kit_ms_desde(*ini);
    if (dt >= 1000u) { *passado += dt; *ini = kit_relogio(); dt = 0; }
    return *passado + dt >= prazo_ms;
}

FRACA void kit_iop_invalidar(void) { preparado = 0; }

FRACA int kit_iop_preparar(void)
{
    SifInitRpc(0);               /* não faz nada se já estiver iniciado */
    if (preparado) return 1;
    /* os dois sempre (como na 0.7.1); só marca se os dois deram certo: senão a próxima tenta de novo.
     * Como na 0.7.1, os patches rodam fora do prazo do reinício (o IOP já respondeu ao Sync). */
    int a = sbv_patch_enable_lmb();
    int b = sbv_patch_disable_prefix_check();
    if (a == 0 && b == 0) preparado = 1;
    return preparado;
}

FRACA int kit_iop_reiniciar(unsigned prazo_ms)
{
    unsigned passado = 0;
    uint32_t ini;
    if (prazo_ms > PRAZO_MAX_MS) prazo_ms = PRAZO_MAX_MS;
    SifInitRpc(0);
    ini = kit_relogio();
    preparado = 0;               /* a partir daqui o IOP pode já ter sido trocado */
    while (!SifIopReset("", 0))
        if (prazo_esgotado(&ini, &passado, prazo_ms)) {
            snprintf(ultima, sizeof ultima, "iop: SifIopReset sem resposta");
            return 0;
        }
    while (!SifIopSync())
        if (prazo_esgotado(&ini, &passado, prazo_ms)) {
            snprintf(ultima, sizeof ultima, "iop: SifIopSync sem resposta");
            return 0;
        }
    SifInitRpc(0);
    kit_iop_preparar();
    snprintf(ultima, sizeof ultima, "iop: reiniciado");
    return 1;
}

FRACA int kit_iop_carregar(const char *nome, const void *irx, unsigned tam, const char *args, int argl)
{
    int res = 0, id;
    kit_iop_preparar();
    id = SifExecModuleBuffer((void *)irx, tam, argl, args, &res);
    ult_id = id; ult_res = res;
    if (id < 0) {
        snprintf(ultima, sizeof ultima, "iop: %s não ligou (id %d)", nome, id);
        return KIT_IRX_NAO_LIGOU;
    }
    if (res == 1) {              /* MODULE_NO_RESIDENT_END */
        snprintf(ultima, sizeof ultima, "iop: %s recusou (já carregado ou falhou ao iniciar)", nome);
        return KIT_IRX_RECUSOU;
    }
    snprintf(ultima, sizeof ultima, "iop: %s carregado", nome);
    return KIT_IRX_CARREGOU;
}

FRACA void kit_iop_ultimo(int *id, int *res) { if (id) *id = ult_id; if (res) *res = ult_res; }
FRACA const char *kit_iop_ultima_msg(void) { return ultima; }
