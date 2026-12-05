/*
 * kit/abertura.h — a abertura igual em todos os ports (kit 0.11.0): a vinheta da Retrogames (partículas que
 * formam a logomarca em 3D, kit/logo3d.h, com um acorde sintetizado), o título do port e a tela "Apoie o
 * projeto" com o QR code do Pix. Antes só a camada SNES tinha (snes/abertura/intro.c); o Tekken 3, o Yu-Gi-Oh
 * e o Mario tinham cópias com o cubo dourado.
 *
 * Tudo é desenhado pela CPU num quadro 320 x 224 (0x00RRGGBB); o port só mostra o quadro (do jeito dele:
 * gsKit, GS próprio...), lê os botões e manda o som. START pula a vinheta; na tela de apoio X ou START (ou
 * 20 s) seguem para o jogo. Sem controle, a abertura segue sozinha.
 *
 * Precisa da fonte 8x8 da libdebug do PS2SDK (msx): -ldebug. Entra com $(KIT_TELAS_OBJS) (kit.mk).
 */
#ifndef KIT_ABERTURA_H_INCLUIDO
#define KIT_ABERTURA_H_INCLUIDO
#include <stdint.h>

#define KIT_ABERTURA_W 320
#define KIT_ABERTURA_H 224
enum { KIT_ABERTURA_START = 1, KIT_ABERTURA_X = 2 };   /* bits de botoes() */

typedef struct {
    const char *titulo1;   /* nome do jogo, grande (ex.: "Rock n' Roll") */
    const char *titulo2;   /* segunda linha, menor (ex.: "Racing"; "" se não tiver) */
    const char *versao;    /* "v0.5": aparece como "versao v0.5 - projeto de fa, gratuito" */
    const char *apoio3;    /* fim do pedido de apoio; NULL = "proximos ports." */
    const char *apoio4;    /* NULL = "" */
    void *ctx;             /* passado de volta às funções abaixo */
    /* Mostra o quadro na tela inteira com o brilho 0..128 e espera a TV (um quadro por chamada).
     * Pode converter o quadro no lugar: a abertura desenha tudo de novo a cada quadro. */
    void (*mostra)(void *ctx, uint32_t *quadro, int brilho);
    /* Botões apertados agora (KIT_ABERTURA_*), dos dois controles. NULL = sem controle. */
    unsigned (*botoes)(void *ctx);
    /* Som: taxa em Hz (0 = sem som), quantos quadros estéreo cabem agora e mandar (int16 L, R). Depois da
     * vinheta a abertura manda silêncio no lugar livre (o IOP do audsrv repete o que ficou se nada chega). */
    int taxa_som;
    int (*som_livre)(void *ctx);
    void (*som_manda)(void *ctx, const int16_t *estereo, int quadros);
} KitAbertura;

/* A abertura inteira. Volta com a tela em preto. */
void kit_abertura(const KitAbertura *a);

#endif
