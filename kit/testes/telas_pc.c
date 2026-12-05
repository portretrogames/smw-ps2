/* 0.21.0: as telas comuns (kit/ajustes.h, kit/abertura.h) desenhadas no PC, para conferir o tema
 * (kit/tema.h) sem console. Sem tema elas têm de sair iguais às de antes (o "hash" de cada tela); com o
 * tema de teste (-t) saem com fundo, caixas, fonte e ícone do "jogo" de mentira. Grava cada tela em PPM
 * numa pasta, para olhar.
 *   gcc -std=gnu11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -Isrc \
 *       testes/telas_pc.c src/ajustes.c src/abertura.c src/logo3d.c -o /tmp/kit_telas -lm
 *   /tmp/kit_telas [-t] [pasta]       (sem pasta: só os hashes) */
#include "kit/abertura.h"
#include "kit/ajustes.h"
#ifdef KIT_TELAS_COM_TEMA
#include "kit/tema.h"
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char msx[256 * 8];   /* no PS2 vem da libdebug; aqui um desenho fixo qualquer */
static const char *pasta;
static uint32_t quadro[320 * 224];

static uint64_t fnv(const uint32_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) { h ^= p[i] & 0xFFFFFFu; h *= 1099511628211ull; }
    return h;
}

static void grava(const char *nome, const uint32_t *p, int w, int h)
{
    printf("%-22s %016llx\n", nome, (unsigned long long)fnv(p, (size_t)w * h));
    if (!pasta) return;
    char arq[512];
    snprintf(arq, sizeof arq, "%s/%s.ppm", pasta, nome);
    FILE *f = fopen(arq, "wb");
    if (!f) { perror(arq); exit(2); }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) { unsigned char c[3] = {p[i] >> 16, p[i] >> 8, p[i]}; fwrite(c, 1, 3, f); }
    fclose(f);
}

/* abertura: guarda alguns quadros (vinheta, título, apoio) */
static int quadro_n;
static void mostra(void *ctx, uint32_t *q, int brilho)
{
    (void)ctx; (void)brilho;
    char nome[32];
    if (quadro_n == 200 || quadro_n == 400 || quadro_n == 700) {
        snprintf(nome, sizeof nome, "abertura_%04d", quadro_n);
        grava(nome, q, KIT_ABERTURA_W, KIT_ABERTURA_H);
    }
    quadro_n++;
}

#ifdef KIT_TELAS_COM_TEMA
/* "jogo" de mentira: fundo em faixas que mexe, letras de 7 pontos (um quadrado vazado) só para maiúsculas,
 * ícone 12x12 em 2 quadros */
static int fundo_teste(void *ctx, uint32_t *px, int w, int h, int frame)
{
    (void)ctx;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) px[y * w + x] = (uint32_t)((x + frame) & 0xFF) << 16 | (uint32_t)(y & 0xFF) << 8 | 0x40;
    return 1;
}
static int letra_teste(void *ctx, unsigned c, KitLetra *g)
{
    (void)ctx;
    if (c < 'A' || c > 'Z') return 0;
    g->larg = 7, g->alt = 8;
    for (int r = 0; r < 8; r++) g->linhas[r] = r == 0 || r == 6 ? 0xFE00 : r == 7 ? 0 : 0x8200 | (uint16_t)(1u << (14 - (c % 5)));
    return 1;
}
static uint32_t icone[2][12 * 12];
#endif

int main(int argc, char **argv)
{
    int com_tema = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t")) com_tema = 1;
        else pasta = argv[i];
    }
    for (int i = 0; i < 256 * 8; i++) msx[i] = (unsigned char)((i * 37u) ^ (i >> 3) * 11u);
#ifdef KIT_TELAS_COM_TEMA
    if (com_tema) {
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < 144; i++) icone[k][i] = (i / 12 + i % 12 + k) % 3 ? 0xFFD000 + k : 0;
        KitTema t;
        kit_tema_padrao(&t);
        t.destaque = 0xFF4040, t.moldura = 0xA02020, t.moldura_escura = 0x501010;
        t.fundo = fundo_teste, t.escurece = 140, t.letra = letra_teste;
        t.caixa_estilo = KIT_CAIXA_DUPLA, t.caixa_opaca = 200, t.sem_moldura = 1;
        t.icone = &icone[0][0], t.icone_w = 12, t.icone_h = 12, t.icone_quadros = 2;
        kit_tema(&t);
    }
#else
    if (com_tema) { fprintf(stderr, "compilado sem -DKIT_TELAS_COM_TEMA\n"); return 2; }
#endif
    KitAjustesJogo j = {"JOGO DE TESTE", "TESTE", "BXXXX-TESTE", 0, 0};
    kit_ajustes_jogo(&j);
    char nome[32];
    for (int idioma = 0; idioma < 2; idioma++)
        for (int linha = 0; linha < AJUSTE_LINHAS; linha++) {
            Ajustes a = {linha, linha & 1, 1, idioma, linha == 4 ? 7 : -1, 2, 5,
                         linha == 2 ? "Aviso em laranja" : NULL, linha == 3 ? "Save: mc0:/BXXXX" : NULL};
            kit_ajustes(quadro, msx, &a, 33 + linha);
            snprintf(nome, sizeof nome, "ajustes_%d_%d", idioma, linha);
            grava(nome, quadro, 320, 224);
        }
    j.sem_16_9 = 1, j.idioma_so_telas = 1;
    kit_ajustes_jogo(&j);
    { Ajustes a = {AJUSTE_TELA, 1, 1, 0, -1, 0, 0, NULL, NULL}; kit_ajustes(quadro, msx, &a, 5); grava("ajustes_so43", quadro, 320, 224); }
    { Ajustes a = {AJUSTE_IDIOMA, 1, 1, 1, -1, 0, 0, NULL, NULL}; kit_ajustes(quadro, msx, &a, 5); grava("ajustes_idioma", quadro, 320, 224); }
    j.sem_16_9 = 0, j.idioma_so_telas = 0;
    kit_ajustes_jogo(&j);
    kit_ajustes_carregando(quadro, msx, "Lendo o disco", 3, 7, 12); grava("carregando", quadro, 320, 224);
    kit_ajustes_confirma(quadro, msx, 1, 0, 9, 20); grava("confirma_pt", quadro, 320, 224);
    kit_ajustes_confirma(quadro, msx, 0, 1, 3, 21); grava("confirma_en", quadro, 320, 224);
    {
        static FormatoTrapaca it[14];
        static char nomes[14][96];
        for (int i = 0; i < 14; i++) {
            snprintf(nomes[i], sizeof nomes[i], "Trapaça número %d com um nome bem comprido que não cabe", i);
            it[i] = (FormatoTrapaca){nomes[i], i % 3 == 0, i % 5 != 4};
        }
        ListaTrapacas l = {it, 14, 6, 0, "mass:/APPS/TESTE/TRAPACAS.TXT", false};
        kit_ajustes_trapacas(quadro, msx, &l, 40, NULL); grava("trapacas", quadro, 320, 224);
        static uint32_t cena[320 * 224];
        for (int i = 0; i < 320 * 224; i++) cena[i] = (uint32_t)i * 2654435761u;
        l.no_jogo = true, l.idioma = 1, l.marcada = 13;
        kit_ajustes_trapacas(quadro, msx, &l, 41, cena); grava("trapacas_jogo", quadro, 320, 224);
        l.n = 0;
        kit_ajustes_trapacas(quadro, msx, &l, 42, NULL); grava("trapacas_sem", quadro, 320, 224);
    }
    kit_ajustes_erro_disco(quadro, msx, 0, "TESTE.BIN", "detalhe a mais", 50); grava("erro_disco", quadro, 320, 224);
    KitAbertura ab = {"Jogo de", "Teste", "v1.0", NULL, NULL, NULL, mostra, NULL, 0, NULL, NULL};
    kit_abertura(&ab);
    return 0;
}
