/* 0.17.0: kit/teste_video.h no PC — sem a definição e com cada um dos 4 modos:
 *   for d in "" -DKIT_TESTE_VIDEO=0 -DKIT_TESTE_VIDEO=1 -DKIT_TESTE_VIDEO=2 -DKIT_TESTE_VIDEO=3; do
 *     gcc -std=gnu11 -Wall -Wextra -Werror $d -Iinclude testes/teste_video_pc.c -o /tmp/kit_tv && /tmp/kit_tv || break; done
 * (-DKIT_TESTE_VIDEO=4 tem de dar erro de compilação) */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "kit/teste_video.h"

int main(void)
{
    /* tabela fixa: 16:9 só no 480p; 480i só no modo de foto do 240p */
    static const struct { int video, tela, entr; const char *nome; } esp[KIT_TV_QUANTOS] = {
        {1, 0, 0, "480p43"}, {1, 1, 0, "480p169"}, {0, 0, 0, "240p43"}, {0, 0, 1, "480i43"}};
    for (int m = 0; m < KIT_TV_QUANTOS; m++) {
        int v = -1, t = -1, e = -1;
        kit_teste_video_modo(m, &v, &t, &e);
        assert(v == esp[m].video && t == esp[m].tela && e == esp[m].entr);
        assert(!strcmp(kit_teste_video_nome(m), esp[m].nome));
        assert(!(t == 1 && v != 1));   /* nunca 16:9 fora do 480p */
    }
    assert(!strcmp(kit_teste_video_nome(-1), "?") && !strcmp(kit_teste_video_nome(KIT_TV_QUANTOS), "?"));
    int v = 7, t = 7, e = 7;
    int r = kit_teste_video(&v, &t, &e);
#ifdef KIT_TESTE_VIDEO
    assert(r == 1 && KIT_TESTE_VIDEO_ATIVO == 1);
    assert(v == esp[KIT_TESTE_VIDEO].video && t == esp[KIT_TESTE_VIDEO].tela && e == esp[KIT_TESTE_VIDEO].entr);
    printf("teste_video: KIT_TESTE_VIDEO=%d (%s) ok\n", KIT_TESTE_VIDEO, kit_teste_video_nome(KIT_TESTE_VIDEO));
#else
    assert(r == 0 && KIT_TESTE_VIDEO_ATIVO == 0 && v == 7 && t == 7 && e == 0);   /* ELF normal: escolhas intactas */
    printf("teste_video: sem KIT_TESTE_VIDEO ok\n");
#endif
    return 0;
}
