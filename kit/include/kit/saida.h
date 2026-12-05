/*
 * kit/saida.h — INTERNO do kit (0.9.4): as mensagens dos módulos do kit (printf) somem com -DKIT_SEM_PRINTF.
 * Para o ELF de lançamento sem log (ex.: RNRR.ELF): kit.mk com KIT_SEM_PRINTF=1, ou -DKIT_SEM_PRINTF no script
 * que compila os fontes do kit. Os argumentos não são avaliados e o compilador ainda confere o formato.
 * Incluir DEPOIS de <stdio.h>, só nos .c do kit (não em cabeçalho público).
 */
#ifndef KIT_SAIDA_H
#define KIT_SAIDA_H
#include <stdio.h>
#ifdef KIT_SEM_PRINTF
#define printf(...) ((void)(0 && printf(__VA_ARGS__)))
#endif
#endif
