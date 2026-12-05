/*
 * kit/som_spu1.h — INTERNO da camada ps1/ (0.9.0, desembaraçar E): só o ps1/spu.c usa.
 * Saiu do kit/som.h para não aparecer como API do port. Implementado em src/som.c.
 */
#ifndef KIT_SOM_SPU1_H
#define KIT_SOM_SPU1_H
#include <stdint.h>

/* SPU do PS1 tocada na SPU2 (0.3.0): pacotes de comandos (formato em
 * kit/iop/audsrv/src/ps1spu.c) por um canal RPC próprio, sem esperar. Um
 * pacote por vez; a resposta traz o ENDX e o ENVX das 24 vozes depois dele.
 * Depende de kit_som_iniciar(). Usa o canal 0 de transferência da SPU2, o
 * mesmo do ADPCM do audsrv (audsrv_load_adpcm...): não use os dois juntos. */
#define KIT_SPU1_PALAVRAS 4096u        /* palavras de 32 bits por pacote (16 KB) */
typedef struct {
    uint32_t endx;                     /* bit n = voz n terminou */
    uint16_t envx[24];                 /* envelope atual de cada voz */
    uint32_t pacotes;                  /* pacotes tratados pelo IOP */
    uint32_t erros;                    /* blocos de amostras que a SPU2 recusou (total) */
} kit_spu1_resposta;
int kit_spu1_pronto(void);
/* 1 = o pacote anterior ainda não voltou */
int kit_spu1_ocupado(void);
/* Manda p[0..palavras) (1 a KIT_SPU1_PALAVRAS; mais que isso é recusado).
 * 0 se ocupado, sem som ou tamanho inválido. */
int kit_spu1_enviar(const uint32_t *p, unsigned palavras);
/* Espera o pacote em voo voltar (até ~1 s). */
void kit_spu1_esperar(void);
/* Copia a resposta mais nova; 1 se chegou uma desde a última chamada. */
int kit_spu1_resposta_nova(kit_spu1_resposta *r);

#endif
