/*
 * kit/ajustes.h — as telas de configuração iguais em todos os ports (kit 0.11.0; vieram da camada SNES,
 * snes/ajustes/formato.c, que veio do Mario): carregando, AJUSTES (vídeo, tela, idioma, trapaças), o teste do
 * modo de vídeo novo e a lista de trapaças. Desenhadas num quadro 320 x 224 (0x00RRGGBB) com a fonte 8x8 do
 * PS2SDK (msx, -ldebug); o port mostra o quadro, lê os botões e guarda as escolhas. Vídeo só 240p ou 480p;
 * 16:9 só no 480p. Entra com $(KIT_TELAS_OBJS) (kit.mk).
 */
#ifndef KIT_AJUSTES_H
#define KIT_AJUSTES_H
#include <stdbool.h>
#include <stdint.h>

/* O que muda de port para port. Chame uma vez antes das telas. */
typedef struct {
  const char *titulo;    /* nome do jogo na tela "carregando" (ex.: "ROCK N' ROLL RACING") */
  const char *pasta;     /* pasta do pendrive (APPS/<pasta>), para a mensagem das trapaças */
  const char *pasta_mc;  /* pasta do Memory Card */
  int sem_16_9;          /* 1 = o jogo não tem 16:9: a linha Tela fica 4:3, cinza, "Este jogo é só 4:3." */
  int idioma_so_telas;   /* 0.20.0: 1 = o jogo ainda não tem tradução: a linha Idioma diz que muda só as telas do
                            port e que o jogo fica em inglês (no lugar de "Jogo e menus em português") */
} KitAjustesJogo;
void kit_ajustes_jogo(const KitAjustesJogo *j);
enum { FORMATO_W = 320, FORMATO_H = 224 };

/* 16:9 só no 480p (kit 0.9.6, decisão do Guilherme para todos os ports, como no Mario v0.14.1): no 240p cada
   pixel do SNES no 16:9 fica com 1,5 ponto (largura 512, colunas de 1 e 2 pontos) ou 3,75 (1280). No 240p o jogo
   fica em 4:3 e a escolha 16:9 continua guardada, valendo de novo no 480p. A tela AJUSTES já mostra assim
   (linha Tela em cinza, sem setas, com o aviso); o port usa isto para o vídeo e para não trocar a opção. */
static inline int formato_16_9_vale(int video) { return video == 1; }

/* Linhas da tela AJUSTES, de cima para baixo. */
enum { AJUSTE_VIDEO, AJUSTE_TELA, AJUSTE_IDIOMA, AJUSTE_TRAPACAS, AJUSTE_JOGAR, AJUSTE_LINHAS };

typedef struct {
  int linha;     /* AJUSTE_* marcada */
  int video;     /* 0 = 240p, 1 = 480p (os mesmos numeros de files.h) */
  int tela;      /* 0 = 4:3, 1 = 16:9 (escolha guardada; só vale no 480p, ver formato_16_9_vale) */
  int idioma;    /* 0 = portugues, 1 = ingles (os textos da tela tambem) */
  int segundos;  /* comeca sozinho em tantos segundos; < 0 sem contagem */
  int trapacas, trapacas_total;  /* ligadas / no arquivo (0 = sem arquivo) */
  const char *aviso;     /* linha em laranja no rodape, ou NULL */
  const char *situacao;  /* linha cinza no rodape (onde fica o save), ou NULL */
} Ajustes;

void kit_ajustes(uint32_t *px, const unsigned char *fonte, const Ajustes *a, int frame);

/* Enquanto carrega o jogo: etapa passo de passos. */
void kit_ajustes_carregando(uint32_t *px, const unsigned char *fonte, const char *etapa, int passo,
                        int passos, int frame);

/* No modo de video novo: "A imagem apareceu?" com a contagem. */
void kit_ajustes_confirma(uint32_t *px, const unsigned char *fonte, int video, int idioma, int segundos,
                      int frame);

/* Lista de trapacas (TRAPACAS.TXT, como no Mario): uma por linha, ligada ou nao. */
typedef struct {
  const char *nome;
  bool ligada, valida;  /* valida = algum codigo foi aceito */
} FormatoTrapaca;

typedef struct {
  const FormatoTrapaca *itens;
  int n, marcada, idioma;
  const char *lugar;  /* de onde veio o arquivo, ou NULL se nao tem */
  bool no_jogo;       /* aberta com L2+R2+SELECT (o jogo esta pausado) */
} ListaTrapacas;

/* cena: o quadro do jogo (320 x 224, 0x00RRGGBB) para ficar escurecido atras, ou NULL (o fundo
   das outras telas). */
void kit_ajustes_trapacas(uint32_t *px, const unsigned char *fonte, const ListaTrapacas *l, int frame,
                      const uint32_t *cena);

/* 0.12.0: tela de erro (falta o disco, falta um arquivo...): título em laranja e até 6 linhas, no lugar de
   voltar ao navegador sem dizer nada. O port fica nela (mostra o quadro em laço) ou volta ao OSD com um botão. */
void kit_ajustes_erro(uint32_t *px, const unsigned char *fonte, const char *titulo, const char *const *linhas,
                      int n, int frame);
/* A mensagem igual em todos os ports para "não achei o jogo": onde pôr o arquivo (pasta do kit_ajustes_jogo)
   e qual o nome esperado ('arquivo', ex.: "TEKKEN3.BIN"); 'detalhe' é uma linha a mais (ou NULL). */
void kit_ajustes_erro_disco(uint32_t *px, const unsigned char *fonte, int idioma, const char *arquivo,
                            const char *detalhe, int frame);

#endif
