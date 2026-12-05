/* kit/trapacas.h — trapaças iguais em todos os ports (kit 0.11.0; veio da camada SNES, que veio do Mario):
   o TRAPACAS.TXT, ligar/desligar, guardar as ligadas (TRAPACAS.LIG) e aplicar na RAM do jogo. Duas
   plataformas: SNES (Pro Action Replay na WRAM, abaixo) e PS1 (GameShark na RAM de 2 MB, KIT_TRAP_PS1).
   A lista na tela é kit_ajustes_trapacas (kit/ajustes.h). Entra com $(KIT_TELAS_OBJS). */
#ifndef KIT_TRAPACAS_H
#define KIT_TRAPACAS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Trapacas (v4m; copiado do port do Mario, v0.14, sem mudar o codigo):
   codigos de memoria no estilo Pro Action Replay, lidos do TRAPACAS.TXT. A
   RAM e a WRAM do SNES do nucleo ($7E0000-$7FFFFF, ksnes_jogo_wram), entao um
   codigo que escreve um valor na RAM a cada quadro funciona igual ao do
   cartucho. Codigos Game Genie mudam a ROM e nao entram aqui.

   Formato do arquivo (UTF-8, uma trapaca por linha):
     # comentario
     Nome da trapaca = 7E0DBE:62
     Outra = 7E0F31:09+7E0F32:09+7E0F33:09
   Cada codigo: 6 algarismos hexadecimais do endereco e 2 do valor, com um
   ':' ou '=' no meio, ou os 8 juntos (7E0DBE62). Separados por '+', ',' ou
   espaco. Enderecos aceitos: $7E0000-$7FFFFF e o espelho $0000-$1FFF dos
   bancos $00-$3F e $80-$BF. O resto (ROM, SRAM, registros) e recusado. */

/* TRAPACAS_BYTES: o port le no maximo isso do TRAPACAS.TXT (main.c). */
enum { TRAPACA_MAX = 64, TRAPACA_NOME = 28, TRAPACA_CODIGOS = 16, TRAPACAS_BYTES = 16384 };

/* PS1 (kit_trapacas_le com KIT_TRAP_PS1), como no Yu-Gi-Oh: GameShark, 8 algarismos do endereco e 4 do
   valor (com espaco, ':' ou nada no meio), separados por '+' ou ','. Tipos:
     80aaaaaa vvvv  escreve 16 bits (endereco par)   30aaaaaa 00vv  escreve 8 bits
     D0aaaaaa vvvv  so se os 16 bits forem iguais a vvvv (vale para o proximo codigo)
     D1aaaaaa vvvv  so se forem diferentes           E0/E1: o mesmo com 8 bits
   Enderecos fora dos 2 MB da RAM sao recusados. */
enum { KIT_TRAP_SNES = 0, KIT_TRAP_PS1 = 1 };

typedef struct {
  uint32_t ram;    /* SNES: posicao na WRAM (0 a 0x1FFFF); PS1: endereco na RAM (0 a 0x1FFFFF) */
  uint16_t valor;  /* SNES: 8 bits */
  uint8_t tipo;    /* SNES: 0; PS1: 0x80, 0x30, 0xD0, 0xD1, 0xE0, 0xE1 */
} TrapacaCodigo;

typedef struct {
  char nome[TRAPACA_NOME * 2 + 1];  /* ate TRAPACA_NOME letras, em UTF-8 */
  TrapacaCodigo codigo[TRAPACA_CODIGOS];
  int codigos;      /* aceitos */
  int recusados;    /* codigos da linha que nao deram */
  int linha;        /* no arquivo, a partir de 1 */
  bool ligada;
} Trapaca;

typedef struct {
  Trapaca t[TRAPACA_MAX];
  int n;
  int ignoradas;  /* linhas a mais que TRAPACA_MAX */
  int plataforma; /* KIT_TRAP_SNES ou KIT_TRAP_PS1 */
} Trapacas;

/* Quanto do texto lido usar: lido com ate TRAPACAS_BYTES + 1 bytes, se
   passou de TRAPACAS_BYTES o arquivo foi cortado e a linha cortada sai (uma
   trapaca de varios codigos nao pode ficar pela metade). */
size_t trapacas_corte(const char *texto, size_t n);

/* Le o texto do TRAPACAS.TXT (n bytes; nao precisa terminar em 0). Tudo
   desligado. */
void trapacas_le(Trapacas *t, const char *texto, size_t n);
/* 0.11.0: o mesmo para a plataforma escolhida (trapacas_le = KIT_TRAP_SNES). */
void kit_trapacas_le(Trapacas *t, int plataforma, const char *texto, size_t n);

/* Liga as trapacas do texto do TRAPACAS.LIG (que trapacas_texto_ligadas
   escreve): cada linha liga a primeira trapaca ainda desligada com o mesmo
   nome e os mesmos codigos. Volta quantas ligou. */
int trapacas_liga_salvas(Trapacas *t, const char *texto, size_t n);

/* O texto do TRAPACAS.LIG: as ligadas, uma por linha, no formato do
   TRAPACAS.TXT ("Nome = 7E0DBE:62+7E0F31:09"). Com o nome e os codigos,
   duas trapacas com o mesmo nome nao voltam ligadas juntas. */
int trapacas_texto_ligadas(const Trapacas *t, char *texto, size_t tamanho);

int trapacas_ligadas(const Trapacas *t);

/* Escreve na RAM do jogo os valores das ligadas (chamado a cada passo). SNES: ram = a WRAM (128 KB);
   PS1: ram = o comeco dos 2 MB da RAM do PS1, como o console a ve (little-endian). */
void trapacas_aplica(const Trapacas *t, uint8_t *ram);

/* 0.14.0 (K14): port NATIVO (o jogo recompilado ou decompilado em C, sem a RAM do PS1 num bloco so, ex.: o
   SOTN). O port traduz cada endereco do codigo (PS1: 0 a 0x1FFFFF; SNES: 0 a 0x1FFFF da WRAM) para a variavel
   dele. bytes = 1 ou 2 (little-endian, como o console). As duas devolvem 1 se fizeram, 0 se o port nao
   conhece o endereco (escrita ignorada; condicao D0/D1/E0/E1 nao lida = pula o codigo seguinte). */
typedef int (*TrapacaLer)(void *ctx, uint32_t endereco, int bytes, uint16_t *valor);
typedef int (*TrapacaEscrever)(void *ctx, uint32_t endereco, int bytes, uint16_t valor);
void trapacas_aplica_cb(const Trapacas *t, TrapacaLer ler, TrapacaEscrever escrever, void *ctx);
/* Depois de ler o TRAPACAS.TXT: a trapaca com algum endereco que o port nao conhece sai inteira (codigos = 0,
   desligada; a lista mostra como invalida). conhece(ctx, endereco, bytes, escrita) = 1 se o port sabe ler
   (escrita 0: condicoes D0/D1/E0/E1) ou escrever (escrita 1: 80/30) ali. Volta quantas sairam. */
typedef int (*TrapacaConhece)(void *ctx, uint32_t endereco, int bytes, int escrita);
int trapacas_confere_cb(Trapacas *t, TrapacaConhece conhece, void *ctx);

#endif
