/* Teste no PC das trapaças do kit (0.14.0, K14): a aplicação na RAM contígua e por funções do port.
   gcc -std=c99 -Wall -Wextra -Iinclude src/trapacas.c ferramentas/testar_trapacas.c -o /tmp/testar_trapacas \
     && /tmp/testar_trapacas */
#include "kit/trapacas.h"
#include <stdio.h>
#include <string.h>

static int falhas;
#define OK(c, msg) do { if (!(c)) { ++falhas; printf("FALHOU: %s\n", msg); } } while (0)

static uint8_t ram[0x200000];

/* um "port nativo" de mentira: só conhece 0x097BA0..0x097BAF, guardados num vetor próprio */
static uint8_t var[16];
static int escritas_ignoradas;
static int nat_ler(void *ctx, uint32_t a, int bytes, uint16_t *v) {
  (void)ctx;
  if (a < 0x097BA0 || a + (uint32_t)bytes > 0x097BB0) return 0;
  a -= 0x097BA0;
  *v = bytes == 2 ? (uint16_t)(var[a] | var[a + 1] << 8) : var[a];
  return 1;
}
static int nat_escrever(void *ctx, uint32_t a, int bytes, uint16_t v) {
  (void)ctx;
  if (a < 0x097BA0 || a + (uint32_t)bytes > 0x097BB0) { ++escritas_ignoradas; return 0; }
  a -= 0x097BA0;
  var[a] = (uint8_t)v;
  if (bytes == 2) var[a + 1] = (uint8_t)(v >> 8);
  return 1;
}

/* só deixa escrever de 0x097BA0 a 0x097BAD: 0x097BAE-0x097BAF são só de leitura */
static int nat_conhece(void *ctx, uint32_t a, int bytes, int escrita) {
  (void)ctx;
  uint32_t fim = escrita ? 0x097BAE : 0x097BB0;
  return a >= 0x097BA0 && a + (uint32_t)bytes <= fim;
}

int main(void) {
  static Trapacas t;
  const char *txt =
      "Vida = 80097BA0 270F\n"                       /* 16 bits */
      "Byte = 30097BA2 0063\n"                       /* 8 bits */
      "Se = D0097BA4 0001 + 80097BA6 1234\n"         /* condição 16 bits */
      "Fora = 800A0000 0001\n"                       /* endereço que o port nativo não conhece */
      "Metade = 80097BA8 0005 + 800A0002 0006\n";    /* um conhecido e um não: sai inteira */
  kit_trapacas_le(&t, KIT_TRAP_PS1, txt, strlen(txt));
  OK(t.n == 5, "5 trapacas lidas");
  for (int k = 0; k < t.n; ++k) t.t[k].ligada = true;

  /* 1. RAM contígua: igual ao de antes */
  memset(ram, 0, sizeof(ram));
  trapacas_aplica(&t, ram);
  OK(ram[0x097BA0] == 0x0F && ram[0x097BA1] == 0x27, "80 escreve 16 bits");
  OK(ram[0x097BA2] == 0x63, "30 escreve 8 bits");
  OK(ram[0x097BA6] == 0 && ram[0x097BA7] == 0, "D0 falso pula o seguinte");
  ram[0x097BA4] = 1;
  trapacas_aplica(&t, ram);
  OK(ram[0x097BA6] == 0x34 && ram[0x097BA7] == 0x12, "D0 verdadeiro aplica o seguinte");
  OK(ram[0x0A0000] == 1, "RAM contigua escreve em qualquer endereco");

  /* 2. port nativo: as mesmas escritas onde ele conhece */
  memset(var, 0, sizeof(var));
  var[4] = 1;
  escritas_ignoradas = 0;
  trapacas_aplica_cb(&t, nat_ler, nat_escrever, NULL);
  OK(var[0] == 0x0F && var[1] == 0x27 && var[2] == 0x63, "cb: 80 e 30");
  OK(var[6] == 0x34 && var[7] == 0x12, "cb: condicao lida");
  OK(escritas_ignoradas == 2, "cb: escritas fora ignoradas");

  /* 3. confere: Fora e Metade saem inteiras; as outras ficam ligadas */
  int saiu = trapacas_confere_cb(&t, nat_conhece, NULL);
  OK(saiu == 2, "confere: 2 trapacas sairam");
  OK(t.t[3].codigos == 0 && !t.t[3].ligada && t.t[4].codigos == 0 && t.t[4].recusados == 2, "confere: inteiras");
  OK(t.t[0].codigos == 1 && t.t[2].codigos == 2 && t.t[0].ligada, "confere: as conhecidas ficam");
  OK(trapacas_ligadas(&t) == 3, "ligadas: 3");

  /* 3b. condição pode ler onde não se escreve; escrita não */
  static Trapacas w;
  const char *txtw = "LeSo = D0097BAE 0001 + 80097BA0 0001\nEscreveSo = 80097BAE 0001\n";
  kit_trapacas_le(&w, KIT_TRAP_PS1, txtw, strlen(txtw));
  OK(trapacas_confere_cb(&w, nat_conhece, NULL) == 1 && w.t[0].codigos == 2 && w.t[1].codigos == 0,
     "confere: leitura e escrita separadas");
  OK(trapacas_confere_cb(NULL, nat_conhece, NULL) == 0, "confere: NULL");
  memset(var, 0, sizeof(var));
  w.t[0].ligada = true;
  trapacas_aplica_cb(&w, NULL, nat_escrever, NULL);  /* sem ler: não cai, a condição pula o seguinte */
  OK(var[0] == 0, "cb sem ler: condicao pula");

  /* 4. condição que o port não sabe ler pula o código seguinte */
  static Trapacas u;
  const char *txt2 = "Cond = D00A0000 0000 + 80097BAA 00AA\n";
  kit_trapacas_le(&u, KIT_TRAP_PS1, txt2, strlen(txt2));
  u.t[0].ligada = true;
  memset(var, 0, sizeof(var));
  trapacas_aplica_cb(&u, nat_ler, nat_escrever, NULL);
  OK(var[10] == 0, "cb: condicao desconhecida pula o seguinte");

  /* 5. SNES pelo cb: 1 byte, como antes */
  static Trapacas s;
  const char *txt3 = "Vidas = 7E0DBE:62\n";
  trapacas_le(&s, txt3, strlen(txt3));
  s.t[0].ligada = true;
  memset(ram, 0, 0x20000);
  trapacas_aplica(&s, ram);
  OK(ram[0x0DBE] == 0x62 && ram[0x0DBF] == 0, "SNES: 1 byte");

  printf(falhas ? "trapacas: %d falha(s)\n" : "trapacas: testes OK\n", falhas);
  return falhas != 0;
}
