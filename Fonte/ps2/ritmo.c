#include "ritmo.h"

void ritmo_inicia(Ritmo *r) { r->divida = 0; }

int ritmo_proxima(Ritmo *r, int quadros, int passos) {
  if (quadros > RITMO_PAUSA) {  /* pausa longa: segue sem correr para alcancar */
    r->divida = 0;
    return 1;
  }
  r->divida += quadros - passos;
  if (r->divida < 0) r->divida = 0;
  if (r->divida > RITMO_DIVIDA_MAX) r->divida = RITMO_DIVIDA_MAX;
  return r->divida > 0 ? 2 : 1;
}

int ritmo_proxima60(Ritmo *r, int quadros, int passos) {
  if (quadros > RITMO_PAUSA) {
    r->divida = 0;
    return 0;
  }
  const int antes = r->divida;
  r->divida += quadros - passos;
  /* a volta com dois passos a mais pode caber num quadro e passar um: fica de credito,
     pago na proxima volta que atrasar (revisao 2: sem isso o jogo se adiantava a TV) */
  if (r->divida < -1) r->divida = -1;
  if (r->divida > RITMO_DIVIDA_MAX) r->divida = RITMO_DIVIDA_MAX;
  if (r->divida <= 0) return 0;
  /* uma volta com divida que nao baixou (o passo a mais tambem levou o troca para o
     quadro seguinte): dois passos a mais, ate pagar (revisao 1) */
  return antes > 0 && r->divida >= antes ? 2 : 1;
}
