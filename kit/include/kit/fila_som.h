/* kit/fila_som.h — regra da fila circular de um servidor de som do IOP (0.15.0).
 * Ideia do zelda3-ps2 (gogeta456, ps2/iop/audsrv/src/ring_policy.h, MIT): uma palavra (4 bytes) fica
 * sempre vaga, então cheia e vazia nunca têm as cabeças na mesma posição e não precisa de marca
 * "vazio"; o leitor só anda com um bloco inteiro na fila (senão toca silêncio sem andar).
 * Sem nada do PS2 (serve no IOP, no EE e no PC). Testado no RnRR (fila do audsrv dele, 04/12/2026:
 * som e ritmo iguais à marca "vazio") e no PC (testes/teste_pc.c). Base para o audsrv único do kit.
 * Uso no audsrv: livre = kit_fila_livre(ler, escrever, tam) para o escritor (nunca grava mais que isso);
 * kit_fila_pode_ler(ler, escrever, tam, bloco) na thread de tocar; a fila começa com ler == escrever. */
#ifndef KIT_FILA_SOM_H
#define KIT_FILA_SOM_H
enum { KIT_FILA_VAGA = 4 };
/* bytes escritos e ainda não lidos */
static inline int kit_fila_na_fila(int ler, int escrever, int tam)
{
    return escrever >= ler ? escrever - ler : tam - (ler - escrever);
}
/* bytes que ainda cabem (a palavra vaga fica de fora) */
static inline int kit_fila_livre(int ler, int escrever, int tam)
{
    return tam - KIT_FILA_VAGA - kit_fila_na_fila(ler, escrever, tam);
}
/* 1 se há um bloco inteiro para o leitor */
static inline int kit_fila_pode_ler(int ler, int escrever, int tam, int bloco)
{
    return kit_fila_na_fila(ler, escrever, tam) >= bloco;
}
#endif
