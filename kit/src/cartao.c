/* kit/src/cartao.c — ver kit/cartao.h. Base: o files.c do port SMW PS2
 * (abrir/gravar/fechar pela libmc, como os jogos comerciais). */
#include "kit/cartao.h"
#include "kit/controle.h"   /* kit_controle_usa_x (0.9.1) */

#include <stdio.h>
#include <string.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <libmc.h>
#include "kit/saida.h"     /* 0.9.4: printf some com -DKIT_SEM_PRINTF */

/* flags do open do MCSERV (não os do newlib) e origem do mcSeek */
enum { O_LER = 0x0001, O_ESCREVER_CRIAR = 0x0002 | 0x0200 };
enum { DO_INICIO = 0, DO_FIM = 2 };
enum { PEDACO = 8192 };

static int pronto;

int kit_cartao_iniciar(void)
{
    int r;
    if (pronto) return 1;
    int x = kit_controle_usa_x();      /* 0.9.1: mesma escolha do controle (kit/controle.h) */
    if (x < 0) { printf("cartao: modulos X pedidos: inicie o controle antes do cartao\n"); return 0; }
    if (x) {
        r = SifLoadModule("rom0:XMCMAN", 0, NULL);
        if (r < 0) {                       /* o XMCMAN precisa do SECRMAN; carrega se o reset o deixou de fora */
            SifLoadModule("rom0:SECRMAN", 0, NULL);
            r = SifLoadModule("rom0:XMCMAN", 0, NULL);
        }
        if (r < 0) { printf("cartao: XMCMAN falhou (%d)\n", r); return 0; }
        r = SifLoadModule("rom0:XMCSERV", 0, NULL);
        if (r < 0) { printf("cartao: XMCSERV falhou (%d)\n", r); return 0; }
        r = mcInit(MC_TYPE_XMC);
    } else {
        r = SifLoadModule("rom0:MCMAN", 0, NULL);
        if (r < 0) { printf("cartao: MCMAN falhou (%d)\n", r); return 0; }
        r = SifLoadModule("rom0:MCSERV", 0, NULL);
        if (r < 0) { printf("cartao: MCSERV falhou (%d)\n", r); return 0; }
        r = mcInit(MC_TYPE_MC);
    }
    if (r < 0) { printf("cartao: mcInit falhou (%d)\n", r); return 0; }
    pronto = 1;
    return 1;
}

static int espera(void)
{
    int cmd = 0, r = -1;
    if (mcSync(MC_WAIT, &cmd, &r) < 0) return -1;
    return r;
}

/* ---- gravação em etapas (estado usado também para recusar leituras) ---- */
/* 0.15.0 (teste no RnRR, 04/12/2026): CONF_* relê o arquivo recém-gravado e compara com os dados (ideia do
 * zelda3-ps2: "grava e relê para conferir"). ~NOME é conferido antes de apagar NOME, e NOME antes de
 * apagar ~NOME: uma cópia que não confere nunca apaga a outra (KIT_CARTAO_NAO_CONFERE, kit/cartao.h).
 * Revisão: a cópia que não conferiu é APAGADA (APAGA_RUIM) antes de terminar: quem lê tenta NOME e, sem ele,
 * ~NOME; um NOME ruim que ficasse seria lido no lugar do ~NOME bom (e a próxima gravação apagaria o ~NOME). */
enum { PARADO, PASTA, APAGA_TMP, ABRIR, GRAVAR, FECHAR, APAGA_ANTIGO, LIMPA_TMP, FECHAR_ERRO,
       CONF_ABRIR, CONF_LER, CONF_FECHAR, APAGA_RUIM, VE_CARTAO };
/* 3ª revisão: antes de apagar a cópia ruim, VE_CARTAO pergunta (mcGetInfo) se o cartão é o mesmo: trocado no
 * meio (ou tirado), nada é apagado — o arquivo de mesmo nome no outro cartão pode ser bom. */
static int ve_tipo, ve_livre, ve_formatado;   /* o mcGetInfo assíncrono escreve aqui */
#ifdef KIT_CARTAO_TESTE
/* só no teste da bancada (testes/cartao_ps2): 1 = a releitura do ~NOME "não confere", 2 = a do NOME */
int kit_cartao_teste_estraga;
#endif
static struct {
    int etapa, etapa_falha, porta, n, i, fd, feito, esperando, resultado, erro;
    int final;                  /* 0: gravando ~NOME; 1: NOME */
    int recusas;                /* mcClose recusado seguidas */
    int apagar_ruim;            /* revisão 0.15.0: depois do FECHAR_ERRO, apaga a cópia que não conferiu */
    char pasta[32], caminho[72], tmp[72];
    char nomes[4][32];
    kit_cartao_arquivo arqs[4];
} g;

int kit_cartao_tem(int porta)
{
    int tipo = 0, livre = 0, formatado = 0, r;
    if (!pronto || g.etapa != PARADO) return 0;     /* a libmc atende um pedido por vez */
    if (mcGetInfo(porta, 0, &tipo, &livre, &formatado) != 0) return 0;
    r = espera();
    /* 0 = o mesmo cartão, -1 = trocado (vale), -2 = não formatado */
    printf("cartao: porta %d: tipo %d, livre %d KB, formatado %d (r %d)\n", porta + 1, tipo, livre, formatado, r);
    return (r == 0 || r == -1) && tipo == MC_TYPE_PS2 && formatado;
}

/* (SOTN) Sem printf: chamado sempre que o jogo confere o cartão. */
int kit_cartao_info(int porta)
{
    int tipo = 0, livre = 0, formatado = 0, r;
    if (!pronto) return -1;
    if (g.etapa != PARADO) return -2;
    if (mcGetInfo(porta, 0, &tipo, &livre, &formatado) != 0) return -1;
    r = espera();
    if ((r != 0 && r != -1) || tipo != MC_TYPE_PS2 || !formatado) return -1;
    return r == -1;
}

static uint8_t buf_es[PEDACO] __attribute__((aligned(64)));

int kit_cartao_ler(int porta, const char *caminho, void *destino, int cap)
{
    int fd, tam, lido = 0;
    if (!pronto || g.etapa != PARADO || !caminho || cap < 0 || (!destino && cap > 0)) return -1;
    if (mcOpen(porta, 0, caminho, O_LER) != 0) return -1;
    fd = espera();
    if (fd < 0) return fd;
    tam = -1;
    if (mcSeek(fd, 0, DO_FIM) == 0) tam = espera();
    if (tam >= 0 && mcSeek(fd, 0, DO_INICIO) == 0 && espera() == 0) {
        int quer = tam < cap ? tam : cap;
        while (lido < quer) {
            int parte = quer - lido < PEDACO ? quer - lido : PEDACO, r = -1;
            if (mcRead(fd, buf_es, parte) == 0) r = espera();
            if (r <= 0) { if (r < 0) lido = r; break; }
            memcpy((uint8_t *)destino + lido, buf_es, (size_t)r);
            lido += r;
        }
    } else {
        lido = tam < 0 ? tam : -1;
    }
    if (mcClose(fd) == 0) espera();
    return lido;
}

int kit_cartao_gravar(int porta, const char *pasta, const kit_cartao_arquivo *arqs, int n)
{
    int i;
    if (!pronto || g.etapa != PARADO || !pasta || !arqs || n < 1 || n > 4) return 0;
    while (*pasta == '/') pasta++;
    if (!*pasta || strchr(pasta, '/') || strlen(pasta) >= sizeof(g.pasta)) return 0;
    for (i = 0; i < n; i++)
        if (!arqs[i].nome || !arqs[i].nome[0] || arqs[i].nome[0] == '~' || strchr(arqs[i].nome, '/') ||
            strlen(arqs[i].nome) + 1 >= sizeof(g.nomes[0]) || !arqs[i].dados || arqs[i].tam <= 0) return 0;
    g.porta = porta; g.n = n; g.i = 0; g.fd = -1; g.feito = 0; g.esperando = 0; g.erro = 0;
    g.recusas = 0; g.etapa_falha = 0; g.apagar_ruim = 0;
    strcpy(g.pasta, pasta);
    for (i = 0; i < n; i++) {           /* o nome é copiado; os dados ficam com quem chamou */
        g.arqs[i] = arqs[i];
        strcpy(g.nomes[i], arqs[i].nome);
        g.arqs[i].nome = g.nomes[i];
    }
    g.etapa = PASTA;
    return 1;
}

/* Começo do arquivo g.i: caminhos e se passa por ~NOME. */
static void comeca_arquivo(void)
{
    snprintf(g.caminho, sizeof(g.caminho), "/%s/%s", g.pasta, g.arqs[g.i].nome);
    snprintf(g.tmp, sizeof(g.tmp), "/%s/~%s", g.pasta, g.arqs[g.i].nome);
    g.final = g.arqs[g.i].direto;
}

int kit_cartao_ocupado(void) { return g.etapa != PARADO; }
int kit_cartao_resultado(void) { return g.resultado; }

static void termina(int r)
{
    if (g.etapa != FECHAR_ERRO && g.etapa != APAGA_RUIM && g.etapa != VE_CARTAO) g.etapa_falha = g.etapa;   /* já veio de falha() */
    g.etapa = PARADO;
    g.fd = -1;
    g.resultado = r;
    if (r < 0) printf("cartao: gravacao falhou (%d) na etapa %d de %s\n", r, g.etapa_falha,
                      g.etapa_falha == PASTA ? g.pasta : (g.final ? g.caminho : g.tmp));
}

/* Erro com o arquivo aberto: fecha (também em etapas) e só então termina. 2ª revisão 0.15.0: o arquivo
 * aberto é o que esta gravação criou (gravação ou releitura pela metade): depois de fechar, ele é apagado
 * (APAGA_RUIM), para um NOME curto não ficar no lugar do ~NOME bom. */
static void falha(int r)
{
    g.etapa_falha = g.etapa;
    if (g.fd >= 0) { g.erro = r; g.etapa = FECHAR_ERRO; g.recusas = 0; g.apagar_ruim = 1; }
    else termina(r);
}

static void vai_apagar(void) { g.etapa = VE_CARTAO; g.recusas = 0; }

/* Revisão 0.15.0: a releitura não conferiu (ou não abriu): fecha, se aberto, e apaga a cópia que falhou. */
static void falha_conferencia(int r)
{
    g.etapa_falha = g.etapa;
    g.erro = r;
    g.apagar_ruim = 1;
    g.recusas = 0;
    if (g.fd >= 0) g.etapa = FECHAR_ERRO;
    else vai_apagar();
}

static void proximo_arquivo(void)
{
    if (++g.i == g.n) { termina(1); return; }
    comeca_arquivo();
    g.etapa = g.final ? APAGA_ANTIGO : APAGA_TMP;
}

void kit_cartao_passo(void)
{
    int cmd = 0, r = -1, s;
    if (g.etapa == PARADO) return;
    if (g.esperando) {
        s = mcSync(MC_NOWAIT, &cmd, &r);
        if (s == 0) return;                         /* ainda trabalhando */
        g.esperando = 0;
        if (s < 0) { printf("cartao: mcSync %d na etapa %d\n", s, g.etapa); r = -1; }   /* nada pendente: falha */
        switch (g.etapa) {
        case PASTA:                 /* -4: já existe */
            if (r < 0 && r != -4) { termina(r); return; }
            comeca_arquivo();
            g.etapa = g.final ? APAGA_ANTIGO : APAGA_TMP;
            break;
        case APAGA_TMP:             /* -4: não havia */
            if (r < 0 && r != -4) { termina(r); return; }
            g.etapa = ABRIR;
            break;
        case ABRIR:
            if (r < 0) { termina(r); return; }
            g.fd = r; g.feito = 0; g.recusas = 0; g.etapa = GRAVAR;
            break;
        case GRAVAR:
            if (r <= 0) { falha(r < 0 ? r : -1); return; }
            g.feito += r;
            if (g.feito >= g.arqs[g.i].tam) g.etapa = FECHAR;
            break;
        case FECHAR:
            g.fd = -1;
            if (r < 0) { termina(r); return; }
            g.etapa = CONF_ABRIR;   /* 0.15.0: relê antes de apagar a outra cópia */
            break;
        case CONF_ABRIR:
            if (r < 0) { falha_conferencia(r); break; }
            g.fd = r; g.feito = 0; g.recusas = 0; g.etapa = CONF_LER;
            break;
        case CONF_LER:
            if (r <= 0) { falha_conferencia(r < 0 ? r : KIT_CARTAO_NAO_CONFERE); break; }
#ifdef KIT_CARTAO_TESTE
            if (kit_cartao_teste_estraga == 1 + g.final) buf_es[r / 2] ^= 0x5Au;
#endif
            if (g.feito + r > g.arqs[g.i].tam ||
                memcmp(buf_es, (const uint8_t *)g.arqs[g.i].dados + g.feito, (size_t)r) != 0) {
                printf("cartao: %s nao confere depois de gravar (byte %d)\n", g.final ? g.caminho : g.tmp, g.feito);
                falha_conferencia(KIT_CARTAO_NAO_CONFERE); break;
            }
            g.feito += r;
            if (g.feito >= g.arqs[g.i].tam) g.etapa = CONF_FECHAR;
            break;
        case CONF_FECHAR:
            g.fd = -1;
            if (r < 0) { termina(r); return; }
            if (!g.final) { g.etapa = APAGA_ANTIGO; break; }
            g.etapa = LIMPA_TMP;    /* NOME inteiro: ~NOME não é mais preciso */
            break;
        case APAGA_ANTIGO:
            if (r < 0 && r != -4) { termina(r); return; }
            g.final = 1;
            g.etapa = ABRIR;
            break;
        case LIMPA_TMP:             /* falhar aqui não estraga nada: NOME está inteiro */
            proximo_arquivo();
            if (g.etapa == PARADO) return;
            break;
        case FECHAR_ERRO:
            g.fd = -1;
            if (g.apagar_ruim) { vai_apagar(); break; }
            termina(g.erro);
            return;
        case VE_CARTAO:             /* 0 = o mesmo cartão; -1 trocado, -2 sem formatar, outro: sem cartão */
            if (r != 0) {
                printf("cartao: cartao trocado ou tirado (%d): a copia ruim %s nao e apagada\n", r, g.final ? g.caminho : g.tmp);
                termina(g.erro);
                return;
            }
            g.etapa = APAGA_RUIM; g.recusas = 0;
            break;
        case APAGA_RUIM:            /* -4: já não estava; falhar aqui: o erro da gravação continua sendo o resultado */
            if (r < 0 && r != -4) printf("cartao: nao apagou a copia ruim %s (%d)\n", g.final ? g.caminho : g.tmp, r);
            termina(g.erro);
            return;
        }
    }
    if (g.etapa == PARADO) return;
    /* cada arquivo vai primeiro inteiro para ~NOME; depois NOME é apagado e
     * gravado de novo e, por fim, ~NOME apagado. Interrompida em ~NOME: NOME
     * (antigo) está inteiro; depois: NOME falta ou ficou curto e ~NOME está
     * inteiro. (O rom0:MCSERV não tem renomear: mcRename devolve -1.) */
    switch (g.etapa) {              /* manda a próxima etapa */
    case PASTA: {
        char p[40];
        snprintf(p, sizeof(p), "/%s", g.pasta);
        g.esperando = mcMkDir(g.porta, 0, p) == 0;
        break; }
    case APAGA_TMP:
        g.esperando = mcDelete(g.porta, 0, g.tmp) == 0;
        break;
    case ABRIR:
        g.esperando = mcOpen(g.porta, 0, g.final ? g.caminho : g.tmp, O_ESCREVER_CRIAR) == 0;
        break;
    case GRAVAR: {
        int parte = g.arqs[g.i].tam - g.feito;
        if (parte > PEDACO) parte = PEDACO;
        /* pelo buffer alinhado: quem chama não precisa alinhar */
        memcpy(buf_es, (const uint8_t *)g.arqs[g.i].dados + g.feito, (size_t)parte);
        g.esperando = mcWrite(g.fd, buf_es, parte) == 0;
        break; }
    case CONF_ABRIR:
        g.esperando = mcOpen(g.porta, 0, g.final ? g.caminho : g.tmp, O_LER) == 0;
        break;
    case CONF_LER: {
        int parte = g.arqs[g.i].tam - g.feito;
        if (parte > PEDACO) parte = PEDACO;
        /* revisão: o buffer ainda tem o que foi gravado (arquivo de um pedaço só); trocado antes, uma
         * leitura que não chegasse não passaria por igual */
        {   /* 2ª revisão: o complemento do esperado, byte a byte (nenhum byte não lido passa por igual) */
            const uint8_t *esperado = (const uint8_t *)g.arqs[g.i].dados + g.feito;
            int k;
            for (k = 0; k < parte; k++) buf_es[k] = (uint8_t)~esperado[k];
        }
        g.esperando = mcRead(g.fd, buf_es, parte) == 0;
        break; }
    case FECHAR:
    case CONF_FECHAR:
    case FECHAR_ERRO:
        g.esperando = mcClose(g.fd) == 0;
        /* recusado: tenta de novo nos próximos quadros (o arquivo continua aberto) */
        if (!g.esperando && ++g.recusas >= 10) {
            g.fd = -1;
            /* 2ª revisão: mesmo sem fechar, tenta apagar a cópia ruim. 3ª: o FECHAR (arquivo recém-gravado, sem
             * conferir) também; no CONF_FECHAR o arquivo já conferiu e fica. */
            if (g.etapa == FECHAR_ERRO && g.apagar_ruim) vai_apagar();
            else if (g.etapa == FECHAR) { g.etapa_falha = FECHAR; g.erro = -1; g.apagar_ruim = 1; vai_apagar(); }
            else { if (g.etapa != FECHAR_ERRO) g.etapa_falha = g.etapa; termina(g.etapa == FECHAR_ERRO ? g.erro : -1); }
        }
        return;
    case APAGA_ANTIGO:
        g.esperando = mcDelete(g.porta, 0, g.caminho) == 0;
        break;
    case VE_CARTAO:
        g.esperando = mcGetInfo(g.porta, 0, &ve_tipo, &ve_livre, &ve_formatado) == 0;
        if (!g.esperando && ++g.recusas >= 10) {
            printf("cartao: nao conferiu o cartao antes de apagar %s (pedido recusado)\n", g.final ? g.caminho : g.tmp);
            termina(g.erro);
        }
        return;
    case APAGA_RUIM:
        g.esperando = mcDelete(g.porta, 0, g.final ? g.caminho : g.tmp) == 0;
        /* recusado: tenta de novo nos próximos quadros, até 10 vezes (como o mcClose) */
        if (!g.esperando && ++g.recusas >= 10) {
            printf("cartao: nao apagou a copia ruim %s (pedido recusado)\n", g.final ? g.caminho : g.tmp);
            termina(g.erro);
        }
        return;
    case LIMPA_TMP:
        g.esperando = mcDelete(g.porta, 0, g.tmp) == 0;
        if (!g.esperando) proximo_arquivo();
        return;
    }
    if (!g.esperando) {             /* a libmc recusou mandar o pedido */
        if (g.etapa == CONF_ABRIR) falha_conferencia(-1);   /* 2ª revisão: a cópia sem conferir é apagada */
        else falha(-1);
    }
}
