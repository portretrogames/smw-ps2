/* rgmon.irx - lado IOP do monitor da Retrogames (03/12/2026). Ver kit/include/kit/monitor.h.
 *
 * Argumentos: ip_do_pc porta endereço_físico_do_anel_no_EE (hex)
 * Uma linha de execução e um socket: a cada 50 ms lê o cabeçalho do anel na RAM do EE por DMA
 * (sceSifGetOtherData), pega os quadros novos e manda ao PC por UDP (a cada ~1 s também os nomes e
 * a memória livre do IOP). Entre uma ida e outra espera comandos do PC na mesma porta: leituras de
 * memória ('L' = RAM do EE, 'I' = RAM do IOP). O EE não participa (só atende o DMA no SIF).
 * Prioridade baixa: não disputa com o áudio nem com o resto dos módulos.
 *
 * Pacote (little-endian): "RGM1" tipo(u8) n(u8) tam(u16) iop_livre(u32) iop_maior(u32) extra(u32)
 *   tipo 1: n quadros de 64 bytes      tipo 2: cabeçalho do anel (128 bytes)
 *   tipo 3: resposta de leitura (extra = endereço) + dados    tipo 4: olá (extra = versão)
 */
#include "irx_imports.h"

#define MODNAME "rgmon"
IRX_ID(MODNAME, 1, 0);

/* Formato do anel: um só, o do kit/monitor.h (0.9.0, desembaraçar F). Caminho relativo para valer
 * com qualquer IOP_INCS (kit.mk, compilar_port_ps2.sh do RnRR). Só tipos e #define: nada do EE. */
#include "../../../include/kit/monitor.h"
#include <stddef.h>

#define VERSAO 1
#define MAGICO KIT_MON_MAGICO
#define REG ((int)sizeof(kit_mon_quadro_t))
#define CAB ((int)offsetof(kit_mon_anel_t, r))
_Static_assert(sizeof(kit_mon_quadro_t) == 64, "registro do monitor mudou: conferir rgmon.py");
_Static_assert(offsetof(kit_mon_anel_t, r) == 128, "cabeçalho do anel mudou: conferir rgmon.py");
#define MAX_POR_PACOTE 20
#define MAX_LEITURA 1024

typedef struct {
    u8 id[4];
    u8 tipo, n;
    u16 tam;
    u32 iop_livre, iop_maior, extra;
} cab_pacote_t;   /* 20 bytes */

static struct sockaddr_in s_pc;
static u32 s_anel;                         /* endereço físico na RAM do EE */
static int s_sock = -1;
static u32 s_ip_pc;                        /* só aceita comandos vindos daqui */
static u16 s_porta;

static u8 s_cab[CAB] __attribute__((aligned(64)));
static u8 s_regs[MAX_POR_PACOTE * REG] __attribute__((aligned(64)));
static u8 s_pac_env[sizeof(cab_pacote_t) + MAX_POR_PACOTE * REG] __attribute__((aligned(16)));
static u8 s_ler[MAX_LEITURA + 32] __attribute__((aligned(64)));
static u8 s_pac_cmd[sizeof(cab_pacote_t) + MAX_LEITURA + 16] __attribute__((aligned(16)));

static u16 troca16(u16 v) { return (u16)((v >> 8) | (v << 8)); }

#define RAM_EE 0x02000000u   /* 32 MB */

/* Lê da RAM do EE por DMA. src e tamanho alinhados a 16 (exigência do DMA do SIF); a faixa
 * inteira tem que caber nos 32 MB (revisão 03/12: endereço fora da RAM ia direto ao DMA). */
static int le_ee(u32 src, void *dst, int tam)
{
    SifRpcReceiveData_t rd;
    if (tam <= 0 || src >= RAM_EE || (u32)tam > RAM_EE - src) return -1;
    return sceSifGetOtherData(&rd, (void *)src, dst, tam, 0);
}

static void monta_cab(u8 *p, u8 tipo, u8 n, u16 tam, u32 extra)
{
    cab_pacote_t c;
    c.id[0] = 'R'; c.id[1] = 'G'; c.id[2] = 'M'; c.id[3] = '1';
    c.tipo = tipo; c.n = n; c.tam = tam;
    c.iop_livre = QueryTotalFreeMemSize();
    c.iop_maior = QueryMaxFreeMemSize();
    c.extra = extra;
    memcpy(p, &c, sizeof c);
}

static void envia(int s, const void *p, int tam, struct sockaddr_in *para)
{
    lwip_sendto(s, (void *)p, tam, 0, (struct sockaddr *)para, sizeof(*para));
}

static u32 s_ultimo, s_volta;
static int s_primeiro = 1;

/* Telemetria: chamada a cada ~50 ms. Cada registro tem seq == posição global no anel (o EE
 * começa os dois em 0); depois do DMA só vai o que ainda tem a seq esperada: se o EE deu a volta
 * e sobrescreveu o registro durante a cópia, ele é descartado em vez de ir rasgado. */
static void envia_quadros(void)
{
    if (le_ee(s_anel, s_cab, CAB) < 0) return;
    u32 magico, nregs, escrita;
    memcpy(&magico, s_cab + 0, 4);
    memcpy(&nregs, s_cab + 8, 4);
    memcpy(&escrita, s_cab + 12, 4);
    if (magico != MAGICO || nregs < 8 || nregs > 1024) return;
    if ((++s_volta % 20) == 1) {   /* ~1 s: nomes, eventos e heap total */
        monta_cab(s_pac_env, 2, 0, sizeof(cab_pacote_t) + CAB, 0);
        memcpy(s_pac_env + sizeof(cab_pacote_t), s_cab, CAB);
        envia(s_sock, s_pac_env, sizeof(cab_pacote_t) + CAB, &s_pc);
    }
    if (s_primeiro) { s_ultimo = escrita; s_primeiro = 0; return; }
    if (escrita - s_ultimo > nregs / 2) s_ultimo = escrita - nregs / 2;   /* atrasou: pula, com folga */
    while (s_ultimo != escrita) {
        u32 ini = s_ultimo % nregs;
        u32 n = escrita - s_ultimo;
        if (n > MAX_POR_PACOTE) n = MAX_POR_PACOTE;
        if (ini + n > nregs) n = nregs - ini;                           /* não dá a volta no anel */
        if (le_ee(s_anel + CAB + ini * REG, s_regs, (int)(n * REG)) < 0) return;
        u32 bons = 0;
        while (bons < n) {
            u32 seq;
            memcpy(&seq, s_regs + bons * REG, 4);
            if (seq != s_ultimo + bons) break;
            bons++;
        }
        if (bons) {
            monta_cab(s_pac_env, 1, (u8)bons, (u16)(sizeof(cab_pacote_t) + bons * REG), 0);
            memcpy(s_pac_env + sizeof(cab_pacote_t), s_regs, bons * REG);
            envia(s_sock, s_pac_env, (int)(sizeof(cab_pacote_t) + bons * REG), &s_pc);
        }
        if (bons < n) { s_primeiro = 1; return; }   /* o EE passou na frente: recomeça do índice atual */
        s_ultimo += n;
    }
}

/* comando do PC: letra ('L' EE, 'I' IOP) + endereço u32 + tamanho u32 (máx. 1024) */
static void atende_comando(void)
{
    u8 cmd[16];
    struct sockaddr_in de;
    int dl = sizeof(de);
    int n = lwip_recvfrom(s_sock, cmd, sizeof cmd, 0, (struct sockaddr *)&de, &dl);
    if (n < 9 || de.sin_addr.s_addr != s_ip_pc) return;   /* só do PC configurado (revisão 03/12) */
    u32 end, tam;
    memcpy(&end, cmd + 1, 4);
    memcpy(&tam, cmd + 5, 4);
    if (tam == 0 || tam > MAX_LEITURA) tam = MAX_LEITURA;
    u8 *dados = s_pac_cmd + sizeof(cab_pacote_t);
    if (cmd[0] == 'L') {
        /* aceita 0x0xxxxxxx, 0x2xxxxxxx/0x3xxxxxxx (não-cacheado) e kseg0/1: vira físico */
        u32 fis = end & 0x1FFFFFFFu;
        if (fis >= RAM_EE || tam > RAM_EE - fis) tam = 0;
        else {
            u32 a0 = fis & ~15u, fim = (fis + tam + 15) & ~15u;
            if (fim > RAM_EE || fim - a0 > sizeof(s_ler) || le_ee(a0, s_ler, (int)(fim - a0)) < 0) tam = 0;
            else memcpy(dados, s_ler + (fis - a0), tam);
        }
    } else if (cmd[0] == 'I') {
        if (end >= 0x200000u || tam > 0x200000u - end) tam = 0;   /* só os 2 MB do IOP */
        else memcpy(dados, (void *)end, tam);
    } else {
        return;
    }
    monta_cab(s_pac_cmd, 3, cmd[0], (u16)(sizeof(cab_pacote_t) + tam), end);
    envia(s_sock, s_pac_cmd, (int)(sizeof(cab_pacote_t) + tam), &de);
}

/* Uma linha e UM socket (teste no PS2 real, 03/12/2026: com a rede do PS2LINK o segundo socket
 * não abria). Espera comando com select até o próximo envio; a telemetria sai a cada 50 ms por
 * relógio, mesmo com comandos chegando sem parar (revisão 03/12: um dump longo a atrasava). */
#define PRAZO_US 50000u
static void linha_unica(void *arg)
{
    (void)arg;
    iop_sys_clock_t clk;
    u32 seg, us, agora, ultimo_envio;
    monta_cab(s_pac_env, 4, 0, sizeof(cab_pacote_t), VERSAO);
    envia(s_sock, s_pac_env, sizeof(cab_pacote_t), &s_pc);
    GetSystemTime(&clk); SysClock2USec(&clk, &seg, &us); ultimo_envio = seg * 1000000u + us;
    for (;;) {
        GetSystemTime(&clk); SysClock2USec(&clk, &seg, &us); agora = seg * 1000000u + us;
        u32 passou = agora - ultimo_envio;
        if (passou >= PRAZO_US) {
            envia_quadros();
            ultimo_envio = agora;
            passou = 0;
        }
        fd_set fs;
        struct timeval tv;
        FD_ZERO(&fs);
        FD_SET(s_sock, &fs);
        tv.tv_sec = 0;
        tv.tv_usec = PRAZO_US - passou;
        if (lwip_select(s_sock + 1, &fs, NULL, NULL, &tv) > 0)
            atende_comando();
    }
}

static u32 le_hex(const char *s)
{
    u32 v = 0;
    for (; *s; s++) {
        char c = *s;
        v = (v << 4) | (u32)(c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0');
    }
    return v;
}

static u32 le_dec(const char *s)
{
    u32 v = 0;
    for (; *s >= '0' && *s <= '9'; s++) v = v * 10 + (u32)(*s - '0');
    return v;
}

static int nova_linha(void (*f)(void *))
{
    iop_thread_t t;
    t.attr = TH_C;
    t.option = 0;
    t.thread = f;
    t.stacksize = 0x1000;
    t.priority = 100;   /* baixa */
    int id = CreateThread(&t);
    if (id < 0) return id;
    int r = StartThread(id, NULL);
    if (r < 0) DeleteThread(id);
    return r;
}

int _start(int argc, char *argv[])
{
    if (argc < 4) {
        printf("rgmon: uso: rgmon.irx ip_pc porta endereco_anel\n");
        return MODULE_NO_RESIDENT_END;
    }
    s_porta = (u16)le_dec(argv[2]);
    s_anel = le_hex(argv[3]) & 0x1FFFFFFFu;

    memset(&s_pc, 0, sizeof s_pc);
    s_pc.sin_family = AF_INET;
    s_pc.sin_port = troca16(s_porta);
    s_pc.sin_addr.s_addr = inet_addr(argv[1]);
    s_ip_pc = s_pc.sin_addr.s_addr;

    sceSifInitRpc(0);
    s_sock = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (s_sock < 0) { printf("rgmon: lwip_socket falhou (%d)\n", s_sock); return MODULE_NO_RESIDENT_END; }
    struct sockaddr_in eu;
    memset(&eu, 0, sizeof eu);
    eu.sin_family = AF_INET;
    eu.sin_port = troca16(s_porta);
    eu.sin_addr.s_addr = 0;   /* INADDR_ANY */
    int b = lwip_bind(s_sock, (struct sockaddr *)&eu, sizeof eu);
    if (b < 0) printf("rgmon: bind na porta %d falhou (%d): sem comandos, só telemetria\n", s_porta, b);
    int t = nova_linha(linha_unica);
    if (t < 0) {
        printf("rgmon: linha de execução falhou (%d)\n", t);
        lwip_close(s_sock);   /* não deixa o socket preso no IOP (revisão 03/12) */
        return MODULE_NO_RESIDENT_END;
    }
    printf("rgmon: anel em %08x, enviando para %s:%d\n", (unsigned)s_anel, argv[1], s_porta);
    return MODULE_RESIDENT_END;
}
