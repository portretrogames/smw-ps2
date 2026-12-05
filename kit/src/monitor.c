/* monitor.c - ver include/kit/monitor.h */
#include <kernel.h>
#include <string.h>
#include <stdio.h>
#include <malloc.h>
#include <sifrpc.h>
#include "kit/monitor.h"
#include "kit/diagnostico.h"   /* kit_relogio */
#include "kit/iop.h"

extern unsigned char ps2dev9_irx[], netman_irx[], smap_irx[], ps2ip_nm_irx[], rgmon_irx[];
extern unsigned int size_ps2dev9_irx, size_netman_irx, size_smap_irx, size_ps2ip_nm_irx, size_rgmon_irx;

/* O anel fica numa linha de cache própria e é escrito SÓ pelo endereço não-cacheado (0x20000000 |):
 * o IOP lê a RAM por DMA e não enxerga a cache do EE. Sem FlushCache, sem custo extra. */
static kit_mon_anel_t s_anel_mem __attribute__((aligned(64)));
static volatile kit_mon_anel_t *s_anel;
static int s_ativo;
static u32 s_t_quadro, s_t_secao, s_secao_atual, s_heap;
static u32 s_acum[KIT_MON_SECOES];
static s32 s_valor[KIT_MON_VALORES];
static u32 s_seq;


/* Contadores de desempenho do R5900 (COP0 PCCR/PCR0/PCR1). Zerados a cada quadro: nunca chegam
 * ao bit 31 (que pediria exceção de estouro). */
static inline void pccr_escreve(u32 v) { __asm__ volatile("mtps %0, 0\n\tsync.p" :: "r"(v)); }
static inline u32 pcr0_le(void) { u32 r; __asm__ volatile("mfpc %0, 0" : "=r"(r)); return r; }
static inline u32 pcr1_le(void) { u32 r; __asm__ volatile("mfpc %0, 1" : "=r"(r)); return r; }
static inline void pcr_zera(void)
{
    __asm__ volatile("mtpc $zero, 0\n\tmtpc $zero, 1\n\tsync.p");
}

/* 0.8.0: kit_iop_carregar (kit/iop.h) — 1 carregou, 0 não ligou (sem ps2ip), -1 recusou */
static int carregar(const char *nome, void *irx, unsigned tam, const char *args, int argl)
{
    int id, r = kit_iop_carregar(nome, irx, tam, args, argl);
    kit_iop_ultimo(&id, NULL);          /* mesmo texto da 0.7.0 */
    if (r == KIT_IRX_NAO_LIGOU) printf("monitor: %s não ligou (id %d)\n", nome, id);
    if (r == KIT_IRX_RECUSOU) printf("monitor: %s recusou (já carregado ou falhou ao iniciar)\n", nome);
    return r;
}

/* "a\0b\0c\0" e o tamanho total */
static int juntar(char *dst, int max, const char **partes, int n)
{
    int k = 0;
    for (int i = 0; i < n; i++) {
        int l = strlen(partes[i]) + 1;
        if (k + l > max) return -1;
        memcpy(dst + k, partes[i], l);
        k += l;
    }
    return k;
}

int kit_monitor_iniciar(const kit_monitor_cfg *cfg)
{
    /* Padrões da bancada: vêm do ~/.config/retrogames/bancada.conf pelo kit.mk (0.7.1);
     * sem o arquivo, os valores de monitor.h. */
    static const kit_monitor_cfg padrao = { KIT_MON_IP_PS2, KIT_MON_MASCARA, KIT_MON_GATEWAY,
                                            KIT_MON_IP_PC, KIT_MON_PORTA, 6, 6 };
    if (s_ativo) return 0;
    if (!cfg) cfg = &padrao;
    /* Campos nulos ficam com o padrão; eventos fora de 1..15 seriam escritos fora do campo de
     * 5 bits do PCCR (revisão 03/12). */
    const char *ip_ps2 = cfg->ip_ps2 ? cfg->ip_ps2 : padrao.ip_ps2;
    const char *mascara = cfg->mascara ? cfg->mascara : padrao.mascara;
    const char *gateway = cfg->gateway ? cfg->gateway : padrao.gateway;
    const char *ip_pc = cfg->ip_pc ? cfg->ip_pc : padrao.ip_pc;
    int ev0 = cfg->evento0 ? cfg->evento0 : 6, ev1 = cfg->evento1 ? cfg->evento1 : 6;
    if (ev0 < 1 || ev0 > 15 || ev1 < 1 || ev1 > 15) return -4;

    /* O .bss foi zerado pelo endereço cacheado: escreve de volta e invalida a D-cache antes de
     * usar o alias não-cacheado, senão uma linha suja expulsa depois apagaria o anel (revisão 03/12). */
    FlushCache(0);

    s_anel = (volatile kit_mon_anel_t *)(0x20000000u | (u32)&s_anel_mem);
    for (u32 i = 0; i < sizeof(kit_mon_anel_t) / 4; i++) ((volatile u32 *)s_anel)[i] = 0;
    s_anel->magico = KIT_MON_MAGICO;
    s_anel->versao = 1;
    s_anel->nregs = KIT_MON_REGS;
    s_anel->eventos = (u32)ev0 | ((u32)ev1 << 8);
    strcpy((char *)s_anel->nomes[0], "resto");

    /* argumentos do rgmon: ip_pc porta endereço_físico_do_anel */
    char porta[8], ender[12], args[64];
    snprintf(porta, sizeof porta, "%d", cfg->porta ? cfg->porta : KIT_MON_PORTA);
    snprintf(ender, sizeof ender, "%x", (unsigned)((u32)&s_anel_mem & 0x0FFFFFFFu));
    const char *pa[] = { ip_pc, porta, ender };
    int al = juntar(args, sizeof args, pa, 3);
    if (al < 0) return -4;

    kit_iop_preparar();                 /* uma vez por reinício (kit/iop.h) */
    int ret = 0;
    /* 1ª tentativa: a rede do PS2LINK ainda está no IOP (rodando por ps2run). Se o ps2ip não
     * existir, o rgmon não liga (erro de importação) e carregamos a rede. */
    int k = carregar("rgmon", rgmon_irx, size_rgmon_irx, args, al);
    if (k < 0) return -2;               /* a rede existe, mas o rgmon não conseguiu socket/linha */
    if (k == 0) {                       /* sem ps2ip no IOP: carrega a rede (IOP reiniciado pelo jogo) */
        char rede[64];
        const char *pr[] = { ip_ps2, mascara, gateway };
        int rl = juntar(rede, sizeof rede, pr, 3);
        if (rl < 0) return -4;
        /* ps2dev9/netman "recusando" quase sempre é "já estava carregado" (o jogo usa HDD, p.ex.):
         * segue. smap recusando = sem adaptador. */
        if (carregar("ps2dev9", ps2dev9_irx, size_ps2dev9_irx, NULL, 0) == 0 ||
            carregar("netman", netman_irx, size_netman_irx, NULL, 0) == 0)
            return -1;
        if (carregar("smap", smap_irx, size_smap_irx, NULL, 0) <= 0) return -3;
        if (carregar("ps2ip-nm", ps2ip_nm_irx, size_ps2ip_nm_irx, rede, rl) <= 0) return -1;
        if (carregar("rgmon", rgmon_irx, size_rgmon_irx, args, al) <= 0) return -2;
        ret = 1;
    }

    /* PCCR: CTE (bit 31) + evento1 (bits 15-19) e evento0 (bits 5-9), contando em todos os modos
     * (EXL, K, S, U: bits 1-4 e 11-14). */
    pccr_escreve((1u << 31) | ((u32)ev1 << 15) | (0xFu << 11) | ((u32)ev0 << 5) | (0xFu << 1));
    pcr_zera();
    struct mallinfo mi = mallinfo();
    s_anel->heap_total = mi.arena;
    s_heap = mi.uordblks;
    s_t_quadro = s_t_secao = kit_relogio();
    s_secao_atual = 0;
    s_ativo = 1;
    printf("monitor: ativo (%s), dados para %s:%s\n", ret ? "rede carregada" : "rede do PS2LINK", ip_pc, porta);
    return ret;
}

int kit_monitor_ativo(void) { return s_ativo; }

void kit_monitor_nome(int secao, const char *nome)
{
    if (!s_ativo || secao < 0 || secao >= KIT_MON_SECOES || !nome) return;
    volatile char *d = s_anel->nomes[secao];
    int i = 0;
    for (; i < 11 && nome[i]; i++) d[i] = nome[i];
    for (; i < 12; i++) d[i] = 0;
}

void kit_monitor_marca(int secao)
{
    if (!s_ativo) return;
    u32 t = kit_relogio();
    s_acum[s_secao_atual] += t - s_t_secao;
    s_t_secao = t;
    s_secao_atual = (u32)secao < KIT_MON_SECOES ? (u32)secao : 0;
}

void kit_monitor_valor(int i, s32 v)
{
    if (s_ativo && (u32)i < KIT_MON_VALORES) s_valor[i] = v;
}

void kit_monitor_quadro(void)
{
    if (!s_ativo) return;
    u32 t = kit_relogio();
    u32 e0 = pcr0_le(), e1 = pcr1_le();
    pcr_zera();
    s_acum[s_secao_atual] += t - s_t_secao;
    if ((s_seq % 30) == 0) {   /* mallinfo percorre o heap: só às vezes */
        struct mallinfo mi = mallinfo();
        s_heap = mi.uordblks;
        s_anel->heap_total = mi.arena;   /* a arena cresce durante o jogo */
    }

    u32 w = s_anel->escrita;
    volatile kit_mon_quadro_t *r = &s_anel->r[w % KIT_MON_REGS];
    r->seq = s_seq++;
    r->ciclos = t - s_t_quadro;
    r->ev0 = e0;
    r->ev1 = e1;
    r->heap = s_heap;
    for (int i = 0; i < KIT_MON_SECOES; i++) { r->secao[i] = s_acum[i]; s_acum[i] = 0; }
    for (int i = 0; i < KIT_MON_VALORES; i++) r->valor[i] = s_valor[i];
    __asm__ volatile("sync.l" ::: "memory");   /* o registro inteiro antes do índice: o IOP lê pelo índice */
    s_anel->escrita = w + 1;

    s_t_quadro = s_t_secao = t;
    s_secao_atual = 0;
}
