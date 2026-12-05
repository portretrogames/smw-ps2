/* kit/monitor.h - monitor de desempenho pela rede (Retrogames, 03/12/2026)
 *
 * O jogo só ANOTA: uma vez por quadro grava 64 bytes num anel em memória não-cacheada
 * (tempo do quadro, tempo de cada seção marcada, dois contadores de desempenho do EE, heap).
 * Quem manda para o PC é o IOP (módulo rgmon.irx): lê o anel por DMA a cada 50 ms e envia por
 * UDP. O PC também pode pedir leituras da memória do EE ou do IOP sem o EE participar.
 * No PC: python3 kit/ferramentas/rgmon.py
 *
 * Uso (só nas versões de teste: compile com -DKIT_MONITOR; sem ele as macros somem e o custo é 0):
 *   KIT_MON_INICIAR(NULL);              // depois de carregar os módulos do kit (IOP pronto)
 *   KIT_MON_NOME(1, "física");          // nomes das seções (até 8, 11 letras)
 *   laço: KIT_MARCA(1); ...física...; KIT_MARCA(2); ...desenho...; KIT_MON_QUADRO();
 *   KIT_MON_VALOR(0, vram_usada);       // até 3 valores livres por quadro
 *
 * O tempo entre KIT_MON_QUADRO() e a primeira KIT_MARCA conta na seção 0 ("resto").
 * Rede: se o PS2LINK estiver residente (rodando por ps2run/host:), usa a rede dele; senão carrega
 * ps2dev9 + netman + smap + ps2ip-nm com o IP da configuração.
 * Licença: interno da Retrogames.
 */
#ifndef KIT_MONITOR_H
#define KIT_MONITOR_H
#include <tamtypes.h>

#define KIT_MON_SECOES 8
#define KIT_MON_VALORES 3
/* Padrões da bancada. O kit.mk passa os valores do ~/.config/retrogames/bancada.conf
 * (PS2_IP, PS2_MASCARA, PS2_GATEWAY, PC_IP, MONITOR_PORTA) quando o arquivo existe (0.7.1). */
#ifndef KIT_MON_IP_PS2
#define KIT_MON_IP_PS2  "192.168.18.250"
#endif
#ifndef KIT_MON_MASCARA
#define KIT_MON_MASCARA "255.255.255.0"
#endif
#ifndef KIT_MON_GATEWAY
#define KIT_MON_GATEWAY "192.168.18.1"
#endif
#ifndef KIT_MON_IP_PC
#define KIT_MON_IP_PC   "192.168.18.114"
#endif
#ifndef KIT_MON_PORTA
#define KIT_MON_PORTA 7700
#endif

typedef struct {
    const char *ip_ps2;     /* usado só se a rede não estiver carregada (padrão KIT_MON_IP_PS2) */
    const char *mascara;    /* padrão KIT_MON_MASCARA */
    const char *gateway;    /* padrão KIT_MON_GATEWAY */
    const char *ip_pc;      /* para onde vão os dados (padrão KIT_MON_IP_PC, o PC da bancada) */
    int porta;              /* UDP no PC e no PS2 (padrão KIT_MON_PORTA) */
    int evento0, evento1;   /* eventos dos contadores PCR0/PCR1 do EE (padrão 6 e 6: falhas de cache) */
} kit_monitor_cfg;

/* 0 = usou a rede que já estava no IOP (PS2LINK); 1 = carregou a rede; negativo = erro
 * (-1 módulo de rede, -2 rgmon.irx, -3 sem adaptador de rede, -4 configuração inválida).
 * Sem rede o jogo segue normal. Leituras de memória só são aceitas vindas do ip_pc. */
int  kit_monitor_iniciar(const kit_monitor_cfg *cfg);
void kit_monitor_quadro(void);
void kit_monitor_marca(int secao);
void kit_monitor_nome(int secao, const char *nome);
void kit_monitor_valor(int i, s32 v);
int  kit_monitor_ativo(void);

/* Use as macros: sem -DKIT_MONITOR (e sem $(KIT_MONITOR_OBJS)) somem e o jogo linka igual. */
#ifdef KIT_MONITOR
#define KIT_MON_INICIAR(cfg)  kit_monitor_iniciar(cfg)
#define KIT_MON_QUADRO()      kit_monitor_quadro()
#define KIT_MARCA(n)          kit_monitor_marca(n)
#define KIT_MON_NOME(n, s)    kit_monitor_nome((n), (s))
#define KIT_MON_VALOR(i, v)   kit_monitor_valor((i), (v))
#else
#define KIT_MON_INICIAR(cfg)  (-100)
#define KIT_MON_QUADRO()      ((void)0)
#define KIT_MARCA(n)          ((void)0)
#define KIT_MON_NOME(n, s)    ((void)0)
#define KIT_MON_VALOR(i, v)   ((void)0)
#endif

/* ---- formato do anel (compartilhado com iop/rgmon e ferramentas/rgmon.py) ---- */
#define KIT_MON_MAGICO 0x314E4F4Du   /* "MON1" */
#define KIT_MON_REGS   128
typedef struct {
    u32 seq;                        /* número do quadro */
    u32 ciclos;                     /* ciclos do EE no quadro (294,912 MHz) */
    u32 ev0, ev1;                   /* contadores PCR0 e PCR1 no quadro */
    u32 heap;                       /* bytes de heap em uso (atualizado a cada 30 quadros) */
    u32 secao[KIT_MON_SECOES];      /* ciclos por seção */
    s32 valor[KIT_MON_VALORES];
} kit_mon_quadro_t;                 /* 64 bytes */

typedef struct {
    u32 magico, versao, nregs, escrita;   /* escrita = quadros gravados até agora */
    u32 eventos;                          /* evento0 | evento1 << 8 */
    u32 heap_total;                       /* arena do malloc */
    u32 reservado[2];
    char nomes[KIT_MON_SECOES][12];
    kit_mon_quadro_t r[KIT_MON_REGS];
} kit_mon_anel_t;                         /* 128 + 128*64 = 8320 bytes */

#endif
