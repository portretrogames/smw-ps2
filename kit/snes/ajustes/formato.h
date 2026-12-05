/* snes/ajustes/formato.h — as telas de configuração passaram para a base do kit em 0.11.0 (kit/ajustes.h, igual
   para todos os ports). Aqui ficam os nomes antigos da camada SNES, com o título e as pastas do jogo_snes.h. */
#ifndef KSNES_FORMATO_H
#define KSNES_FORMATO_H
#include "kit/ajustes.h"

void formato_ajustes(uint32_t *px, const unsigned char *fonte, const Ajustes *a, int frame);
void formato_carregando(uint32_t *px, const unsigned char *fonte, const char *etapa, int passo,
                        int passos, int frame);
void formato_confirma(uint32_t *px, const unsigned char *fonte, int video, int idioma, int segundos,
                      int frame);
void formato_trapacas(uint32_t *px, const unsigned char *fonte, const ListaTrapacas *l, int frame,
                      const uint32_t *cena);

#endif
