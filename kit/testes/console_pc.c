/* 0.22.0: kit/console.h no PC (o texto do ROMVER).
 *   gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude testes/console_pc.c -o /tmp/kc && /tmp/kc */
#include "kit/console.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* não usa CONFERE(): o teste vale também com -DNDEBUG */
#define CONFERE(x) do { if (!(x)) { printf("falhou: %s (linha %d)\n", #x, __LINE__); exit(1); } } while (0)

int main(void)
{
  KitConsole c;
  char linha[KIT_CONSOLE_RESUMO_TAM];
  CONFERE(kit_console_le_romver("0220EC20060905", &c));
  CONFERE(c.versao == 220 && c.regiao == 'E' && c.tipo == 'C' && c.iop_ppc && !strcmp(c.data, "2006-09-05"));
  puts(kit_console_resumo(&c, linha, sizeof linha));
  CONFERE(kit_console_le_romver("0200AC20040614\n", &c) && c.versao == 200 && !c.iop_ppc && c.regiao == 'A');
  puts(kit_console_resumo(&c, linha, sizeof linha));
  CONFERE(kit_console_le_romver("0160JD20011004", &c) && c.tipo == 'D' && c.versao == 160);
  /* texto ruim */
  CONFERE(!kit_console_le_romver(NULL, &c) && !c.ok);
  CONFERE(!kit_console_le_romver("", &c));
  CONFERE(!kit_console_le_romver("0220E", &c));
  CONFERE(!kit_console_le_romver("02x0EC20060905", &c));
  CONFERE(!kit_console_le_romver("0220ec20060905", &c));
  CONFERE(!kit_console_le_romver("0000EC20060905", &c));
  CONFERE(!c.ok && !c.versao && !c.romver[0]);
  puts(kit_console_resumo(&c, linha, sizeof linha));
  CONFERE(kit_console_resumo(NULL, linha, sizeof linha)[0] == 'P');
  CONFERE(kit_console_resumo(&c, NULL, 10)[0] == 0);
  puts("console_pc: ok");
  return 0;
}
