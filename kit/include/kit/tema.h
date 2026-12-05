/*
 * kit/tema.h — o visual das telas comuns de cada jogo (kit 0.21.0). Pedido do Guilherme: as telas antes do jogo
 * (AJUSTES, teste do vídeo, trapaças, carregando, erro, o título e a tela de apoio com o QR) com a cara de cada
 * jogo, como no port do Super Mario World (Fonte/ps2/formato.c): a cena do jogo atrás, as caixas no estilo das
 * caixas de mensagem do jogo, a fonte do jogo e um ícone animado dele (a moeda, no Mario).
 *
 * Sem kit_tema() as telas saem exatamente como antes (céu azul com estrelas, moldura dourada, fonte do PS2SDK).
 * O port chama kit_tema() uma vez, antes das telas, e pode chamar de novo quando a arte do jogo fica pronta
 * (ex.: depois de ler o disco); kit_tema(NULL) volta ao padrão.
 *
 * Arte do jogo: SÓ a dos arquivos do jogador (disco/ROM lidos na hora), nunca copiada para o repositório ou
 * para o pacote. Antes de achar o jogo, o fundo() devolve 0 e a tela usa o fundo padrão (ou um desenho do port,
 * feito por ele, sem nada do jogo, como a paisagem do Mario).
 *
 * Vai no kit_ajustes.o (as telas, $(KIT_TELAS_OBJS)): nada a mudar no build do port.
 *
 * O que fica com o port (o kit só desenha): os efeitos sonoros do jogo nos menus (cursor, confirmar: o port lê
 * os botões, ele toca) e chamar a transição (kit_tema_iris) entre as telas.
 */
#ifndef KIT_TEMA_H
#define KIT_TEMA_H
#include <stdint.h>

/* Uma letra da fonte do jogo: até 16 x 16, 1 bit por ponto; bit 15 de linhas[r] = coluna da esquerda. */
typedef struct {
  uint16_t linhas[16];
  uint8_t larg, alt;  /* pontos com tinta (larg 1..16, alt 1..16) */
} KitLetra;

enum {
  KIT_CAIXA_LINHA = 0,  /* padrão: caixa cheia com contorno de 1 ou 2 pontos */
  KIT_CAIXA_DUPLA = 1   /* como as caixas de mensagem dos jogos: contorno de 2 pontos e um de 1 ponto por dentro */
};

typedef struct {
  /* cores (0x00RRGGBB); kit_tema_padrao() põe as de sempre */
  uint32_t destaque;        /* títulos, linha marcada, contagem (dourado) */
  uint32_t texto;           /* texto comum (azul acinzentado) */
  uint32_t texto_forte;     /* texto importante, valor marcado (branco) */
  uint32_t rotulo;          /* nome das linhas da tela AJUSTES (azul claro) */
  uint32_t apagado;         /* o que não vale agora, rodapé (cinza) */
  uint32_t aviso;           /* avisos e erros (laranja) */
  uint32_t caixa, borda;    /* fundo e contorno das caixas */
  uint32_t marcado_fundo;   /* fundo do botão JOGAR marcado */
  uint32_t linha_marcada;   /* fundo da trapaça marcada */
  uint32_t moldura, moldura_escura;  /* moldura da tela e traço sob os títulos */
  uint32_t link;            /* endereços da tela de apoio */
  int caixa_estilo;         /* KIT_CAIXA_* */
  int caixa_opaca;          /* 0..256: 256 = caixa cheia; menos deixa a cena aparecer (Mario: 215) */
  int sem_moldura;          /* 1 = sem a moldura dourada da tela (com a cena do jogo atrás, ela sobra) */
  int contorno_texto;       /* 1 = títulos com contorno preto (para ler por cima da cena), no lugar da sombra */

  /* Fundo do jogo: desenha w x h (0x00RRGGBB) em px e devolve 1; 0 = ainda não tem (fica o padrão). Chamado a
     cada quadro: se for caro, o port guarda o quadro pronto e só copia. O kit escurece por cima (escurece). */
  int (*fundo)(void *ctx, uint32_t *px, int w, int h, int frame);
  int escurece;             /* 0..256 sobre o fundo do jogo nas telas com texto (Mario: 0 a 140) */
  int vinheta_com_fundo;    /* 1 = a vinheta da Retrogames também com o fundo do jogo atrás (bem escuro) */

  /* Fonte do jogo: preenche g para o código Latin-1 c e devolve 1; 0 = a letra não existe (vai a do PS2SDK).
     As telas do kit escrevem em português: dê as acentuadas (á à â ã é ê í ó ô õ ú ç), nem que desenhadas
     pelo port no estilo da fonte (o Mario faz assim). As linhas das telas são feitas para letras de ~8 pontos de
     altura (a do PS2SDK e a do Mario): letra muito mais alta encosta na de baixo. */
  int (*letra)(void *ctx, unsigned c, KitLetra *g);
  int letra_espaco;         /* pontos entre as letras do jogo (padrão 1; 0 a 8) */

  /* Ícone animado do jogo (a moeda do Mario), ao lado da linha marcada: icone_quadros quadros de
     icone_w x icone_h seguidos (0x00RRGGBB; 0 = transparente), cada um por icone_ritmo quadros de tela.
     icone_w e icone_h até 16. */
  const uint32_t *icone;
  int icone_w, icone_h, icone_quadros, icone_ritmo;

  void *ctx;                /* volta nas funções acima */
} KitTema;

/* As cores e opções de sempre (o visual sem tema). Comece daqui e troque o que o jogo pede. */
void kit_tema_padrao(KitTema *t);
/* Passa a valer nas telas seguintes (o kit guarda uma cópia). NULL = volta ao padrão. */
void kit_tema(const KitTema *t);
const KitTema *kit_tema_atual(void);

/* ---- o desenho do tema, para as telas do kit (e para o port, se tiver telas próprias) ---- */
/* O fundo do jogo, já escurecido em 'escurece'; 0 se o tema não tem fundo (ou ainda não). */
int kit_tema_fundo(uint32_t *px, int w, int h, int frame, int escurece);
/* Texto em UTF-8 na fonte do tema (a do PS2SDK, 'msx', onde faltar); devolve a largura em pontos. */
int kit_tema_texto(uint32_t *px, int w, int h, const unsigned char *msx, int x, int y, const char *s,
                   uint32_t rgb, int escala);
int kit_tema_largura(const unsigned char *msx, const char *s, int escala);
/* Quanto a próxima letra de *s anda (já com o espaço depois dela); avança *s. Para cortar texto comprido. */
int kit_tema_avanco(const char **s, int escala);
/* Caixa no estilo do tema; b = espessura do contorno (1 ou 2), cor = cor do contorno. */
void kit_tema_caixa(uint32_t *px, int w, int h, int x, int y, int cw, int ch, int b, uint32_t cor, uint32_t fundo);
/* O ícone (se o tema tem) com o canto de cima em x, y. */
void kit_tema_icone(uint32_t *px, int w, int h, int x, int y, int frame);
/* Transição em círculo (como no Mario): apaga o que fica fora do raio r em volta do centro. */
void kit_tema_iris(uint32_t *px, int w, int h, int r);

#endif
