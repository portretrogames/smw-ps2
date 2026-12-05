/* snes/ajustes/formato.c — os nomes antigos das telas de configuração (kit 0.11.0: o desenho está em
   kit/src/ajustes.c, igual para todos os ports). Passa o título e as pastas do jogo_snes.h. */
#include "jogo_snes.h"
#include "formato.h"

static void jogo(void) {
  static const KitAjustesJogo j = {JOGO_SNES_TITULO_AJUSTES, JOGO_SNES_PASTA, JOGO_SNES_PASTA_MC, 0};
  kit_ajustes_jogo(&j);
}

void formato_ajustes(uint32_t *px, const unsigned char *fonte, const Ajustes *a, int frame) {
  jogo();
  kit_ajustes(px, fonte, a, frame);
}

void formato_carregando(uint32_t *px, const unsigned char *fonte, const char *etapa, int passo, int passos,
                        int frame) {
  jogo();
  kit_ajustes_carregando(px, fonte, etapa, passo, passos, frame);
}

void formato_confirma(uint32_t *px, const unsigned char *fonte, int video, int idioma, int segundos, int frame) {
  jogo();
  kit_ajustes_confirma(px, fonte, video, idioma, segundos, frame);
}

void formato_trapacas(uint32_t *px, const unsigned char *fonte, const ListaTrapacas *l, int frame,
                      const uint32_t *cena) {
  jogo();
  kit_ajustes_trapacas(px, fonte, l, frame, cena);
}
