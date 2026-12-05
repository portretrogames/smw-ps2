/* 0.15.0 (do teste no RnRR, 04/12/2026): o kit_cartao com a releitura (CONF_*) no PS2 da bancada, aberto pelo
 * PS2LINK (host:, sem reiniciar o IOP). Grava na pasta RGTESTEZ do cartão da porta 1: um arquivo de
 * 20.000 bytes, dois juntos, um "direto" e um de 3 pedaços (8 KB + 8 KB + resto); confere cada um
 * pelo resultado (1 = gravado e relido igual) e lendo de volta. Termina com "TESTE CARTAO: OK". */
#include <stdio.h>
#include <string.h>
#include "kit/controle.h"
#include "kit/cartao.h"
#include "kit/diagnostico.h"

static unsigned char a[20000], b[10000], c[9000], d[8192 * 2 + 777], volta[20000];

static int grava(const kit_cartao_arquivo *arqs, int n, const char *rotulo)
{
    uint32_t ini = kit_relogio(); int passos = 0;
    if (!kit_cartao_gravar(0, "RGTESTEZ", arqs, n)) { printf("%s: gravar recusou\n", rotulo); return 0; }
    while (kit_cartao_ocupado()) { kit_cartao_passo(); passos++; }
    printf("%s: resultado %d (%d passos, %u ms)\n", rotulo, kit_cartao_resultado(), passos, (unsigned)kit_ms_desde(ini));
    return kit_cartao_resultado() == 1;
}

static int confere(const char *nome, const unsigned char *dados, int tam)
{
    char cam[64]; int r;
    snprintf(cam, sizeof(cam), "/RGTESTEZ/%s", nome);
    memset(volta, 0xAA, sizeof(volta));
    r = kit_cartao_ler(0, cam, volta, sizeof(volta));
    int ok = r == tam && memcmp(volta, dados, (size_t)tam) == 0;
    printf("  %s: lido %d de %d -> %s\n", nome, r, tam, ok ? "igual" : "DIFERENTE");
    /* o ~NOME não pode ter ficado */
    snprintf(cam, sizeof(cam), "/RGTESTEZ/~%s", nome);
    r = kit_cartao_ler(0, cam, volta, 4);
    if (r != -4) { printf("  ~%s ficou no cartao (%d)\n", nome, r); ok = 0; }
    return ok;
}

int main(void)
{
    int ok = 1, i;
    for (i = 0; i < (int)sizeof(a); i++) a[i] = (unsigned char)(i * 7 + (i >> 8));
    for (i = 0; i < (int)sizeof(b); i++) b[i] = (unsigned char)(i * 13 + 1);
    for (i = 0; i < (int)sizeof(c); i++) c[i] = (unsigned char)(255 - i);
    for (i = 0; i < (int)sizeof(d); i++) d[i] = (unsigned char)(i ^ (i >> 9));
    printf("TESTE CARTAO: comeca\n");
    if (!kit_controle_iniciar(1)) { printf("TESTE CARTAO: controle falhou\n"); return 1; }
    if (kit_cartao_iniciar() != 1) { printf("TESTE CARTAO: cartao falhou\n"); return 1; }
    if (!kit_cartao_tem(0)) { printf("TESTE CARTAO: sem cartao na porta 1\n"); return 1; }

    kit_cartao_arquivo um = {"A.BIN", a, sizeof(a), 0};
    ok &= grava(&um, 1, "1 arquivo");
    ok &= confere("A.BIN", a, sizeof(a));

    kit_cartao_arquivo dois[2] = {{"B.BIN", b, sizeof(b), 0}, {"C.BIN", c, sizeof(c), 0}};
    ok &= grava(dois, 2, "2 arquivos");
    ok &= confere("B.BIN", b, sizeof(b));
    ok &= confere("C.BIN", c, sizeof(c));

    kit_cartao_arquivo dir = {"C.BIN", b, sizeof(b), 1};   /* direto, por cima, com outro conteúdo */
    ok &= grava(&dir, 1, "direto");
    ok &= confere("C.BIN", b, sizeof(b));

    kit_cartao_arquivo tres = {"D.BIN", d, sizeof(d), 0};   /* 3 pedaços na gravação e na releitura */
    ok &= grava(&tres, 1, "3 pedacos");
    ok &= confere("D.BIN", d, sizeof(d));

    /* revisão 0.15.0: releitura que não confere (forçada por kit_cartao_teste_estraga, -DKIT_CARTAO_TESTE) */
    {
        extern int kit_cartao_teste_estraga;
        char cam[32]; int r;
        kit_cartao_arquivo e = {"E.BIN", a, sizeof(a), 0};
        ok &= grava(&e, 1, "E bom");                       /* E.BIN = a */
        /* 1: o ~E.BIN novo "não confere": ele é apagado e o E.BIN antigo (a) fica */
        kit_cartao_teste_estraga = 1;
        e.dados = b; e.tam = sizeof(b);
        grava(&e, 1, "E estraga ~NOME");
        ok &= kit_cartao_resultado() == KIT_CARTAO_NAO_CONFERE;
        ok &= confere("E.BIN", a, sizeof(a));               /* confere também que o ~E.BIN sumiu */
        /* 2: o E.BIN novo "não confere": ele é apagado e o ~E.BIN novo (b, conferido) fica para recuperar */
        kit_cartao_teste_estraga = 2;
        grava(&e, 1, "E estraga NOME");
        ok &= kit_cartao_resultado() == KIT_CARTAO_NAO_CONFERE;
        r = kit_cartao_ler(0, "/RGTESTEZ/E.BIN", volta, sizeof(volta));
        printf("  E.BIN depois: %d (esperado -4, apagado)\n", r);
        ok &= r == -4;
        snprintf(cam, sizeof(cam), "/RGTESTEZ/~E.BIN");
        r = kit_cartao_ler(0, cam, volta, sizeof(volta));
        printf("  ~E.BIN depois: %d de %d -> %s\n", r, (int)sizeof(b), r == (int)sizeof(b) && !memcmp(volta, b, sizeof(b)) ? "igual" : "DIFERENTE");
        ok &= r == (int)sizeof(b) && !memcmp(volta, b, sizeof(b));
        /* 3: recuperação, como o port faz: grava NOME direto com o ~NOME bom; depois o ~NOME some */
        kit_cartao_teste_estraga = 0;
        e.direto = 1;
        ok &= grava(&e, 1, "E recupera direto");
        ok &= confere("E.BIN", b, sizeof(b));
    }

    printf("TESTE CARTAO: %s\n", ok ? "OK" : "FALHOU");
    return ok ? 0 : 1;
}
