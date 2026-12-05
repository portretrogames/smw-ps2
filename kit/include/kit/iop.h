/*
 * kit/iop.h — preparar o IOP e carregar módulos (IRX) embutidos no ELF, num lugar só (0.8.0).
 *
 * Antes cada módulo do kit tinha o seu "carregar" e o seu SifInitRpc + patches do sbv
 * (armazenamento, som, monitor), com regras diferentes para o mesmo resultado
 * (desembaraçar A, 03/12/2026). Agora:
 *   - kit_iop_reiniciar(prazo): reinicia o IOP com prazo e já deixa pronto para carregar;
 *   - kit_iop_preparar(): SifInitRpc + patches do sbv, uma vez por reinício (pode chamar sempre);
 *     se o port reiniciar o IOP por conta própria (SifIopReset direto), chame kit_iop_invalidar();
 *   - kit_iop_carregar(): carrega um IRX e diz o que aconteceu em 3 resultados.
 * Não imprime nada: quem chama decide (log do armazenamento, estado do som, printf do monitor),
 * com kit_iop_ultima_msg() ou com id/res de kit_iop_ultimo() (para manter o texto antigo).
 * Nota: o som e o monitor antes só aplicavam o patch de LMB; agora aplicam também o de prefixo
 * (o mesmo que o armazenamento sempre aplicou). Inofensivo para carga por buffer.
 * As funções são fracas (weak): ver src/iop.c.
 */
#ifndef KIT_IOP_H
#define KIT_IOP_H

enum {
    KIT_IRX_CARREGOU = 1,    /* ficou residente */
    KIT_IRX_NAO_LIGOU = 0,   /* não carregou (faltou importação, sem memória, IRX ruim) */
    KIT_IRX_RECUSOU = -1     /* carregou mas voltou MODULE_NO_RESIDENT_END: já estava ou falhou ao iniciar */
};

/* 1 = IOP reiniciado e pronto; 0 = SifIopReset/SifIopSync sem resposta no prazo (máx. 10 min). */
int kit_iop_reiniciar(unsigned prazo_ms);
/* SifInitRpc + sbv_patch_enable_lmb + sbv_patch_disable_prefix_check, uma vez por reinício.
 * 1 = patches aplicados; 0 = algum falhou (tenta de novo na próxima chamada). */
int kit_iop_preparar(void);
/* Esquece que os patches foram aplicados (use se reiniciar o IOP sem kit_iop_reiniciar). */
void kit_iop_invalidar(void);
/* args no formato "a\0b\0" com argl bytes (ou NULL, 0). Chama kit_iop_preparar(). */
int kit_iop_carregar(const char *nome, const void *irx, unsigned tam, const char *args, int argl);
/* Texto do último resultado ("iop: audsrv carregado", "iop: rgmon não ligou (id -200)"...). */
const char *kit_iop_ultima_msg(void);
/* id e res do último SifExecModuleBuffer (qualquer um pode ser NULL). */
void kit_iop_ultimo(int *id, int *res);

#endif
