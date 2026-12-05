/* Alvo do desenho pelo GS no PS2 (engine/src/snes/ppu_gs.h): os comandos viram pacotes
   do GIF no contexto 2 do GS (o gsKit desenha no contexto 1), e a imagem sai direto na
   textura que a apresentação já usa (256 x 224 no 4:3, 342 x 224 no 16:9, CT32). Adaptado
   do ps2/gs_ps2.c do port do Rock n' Roll Racing (v4l), que já roda no console. */
#ifndef SMW_GS_PS2_H
#define SMW_GS_PS2_H

#include <stdbool.h>
#include <stdint.h>
#include <gsKit.h>
#include "src/snes/ppu_gs.h"

/* Reserva a VRAM do GS (Z, caches de tiles, CLUTs, OBJ) depois de abrir o vídeo; alvo =
   endereço da textura do quadro (numa página de 8 KB) e linhas = os pontos dela (o
   renderBuffer da PPU), para as linhas do software. emprestada: uma área de 224 KB que só
   é usada fora do jogo (a textura das telas, FORMATO_W x FORMATO_H CT32), onde ficam os
   planos (modo 7 e mosaico) e as CLUTs de 256 deles. false: sem memória ou alvo
   desalinhado (o jogo fica no desenhador de software). Chamar de novo a cada troca de modo
   de vídeo (a VRAM é zerada). */
bool smw_gs_prepara(GSGLOBAL *gs, uint32_t alvo, const uint32_t *linhas, uint32_t emprestada);
/* 4:3 (extra 0, 256 pontos por linha) ou 16:9 (extra = as colunas de cada lado, linhas de
   pitch pontos): a largura do quadro do alvo e das linhas do software. */
void smw_gs_largura(unsigned extra, unsigned pitch);
const PpuGsAlvo *smw_gs_alvo(void);
/* preparado para o modo de vídeo atual e o GIF respondendo */
bool smw_gs_pronto(void);
/* Espera o envio do desenho ao GS e devolve o contexto ao gsKit; chamar antes de usar o gsKit. */
void smw_gs_devolve(void);
/* Sobe um retângulo de pontos (avisos e medidor) por cima do quadro; w múltiplo de 4. */
void smw_gs_sobe_ret(const uint32_t *pix, unsigned pitch, unsigned x, unsigned y, unsigned w, unsigned h);
/* Refaz caches e CLUTs no próximo quadro (o motor foi refeito ou a VRAM do GS mudou). */
void smw_gs_tudo_sujo(void);
/* Medidor: desde a última chamada, o Count do EE esperando a DMA do GIF (espera),
   comparando a VRAM do SNES e convertendo os tiles (sujos), montando os OBJ no fim do
   quadro (obj) e quantas vezes as CLUTs subiram (cluts). Zera ao ler. */
typedef struct SmwGsTempos {
  uint32_t espera, sujos, obj, cluts;
} SmwGsTempos;
void smw_gs_tempos(SmwGsTempos *t);

#endif
