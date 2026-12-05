# Declaração da VRAM do GS do Super Mario World para o kit/ferramentas/vram_orcamento.py (ps2-port-kit 0.16.0;
# pendência 5 dos estudos de SNES de 04/12/2026). Roda no check.sh:
#   python3 kit/ferramentas/vram_orcamento.py testes/vram_declaracao.py
# Confere, no PC, se cada modo de vídeo cabe nos 4 MB do GS e se o medido na bancada bate com o modelo do gsKit.
# tela() e textura() vêm do vram_orcamento.py. De onde vem cada número (mantenha junto com o código):
#   Fonte/ps2/main.c, video_abre: 2 telas (DoubleBuffering), a textura do jogo (SMW_MAX_PITCH 384 x 224, CT32)
#     e a das telas (FORMATO_W 256 x 224, CT32);
#   Fonte/ps2/gs_ps2.c, smw_gs_prepara: Z 336 KB, 2 bpp 128 KB, 4 bpp 64 KB, fonte extra 8 KB, CLUT 16 KB,
#     OBJ 336 KB (Z e OBJ com 384 colunas desde o 16:9 pelo GS, segunda leva de 12/2026), mais 8 KB para
#     alinhar à página (gsKit_vram_alloc(tam + 8192)); os planos do modo 7 e do mosaico ficam na textura das
#     telas (só usada fora do jogo);
#   Fonte/ps2/intro.c, smw_intro: a textura da abertura (256 x 224, CT32) também usa a das telas desde a
#     segunda leva de 12/2026 (antes era reservada e ficava até o próximo video_abre).
# Medido = "VRAM do gsKit ate ..." do log (o da abertura nos modos do jogo; o do video_abre na tela AJUSTES).
CACHE_GS = 344064 + 131072 + 65536 + 8192 + 16384 + 344064 + 8192
COMUM = [
    ("textura do jogo 384x224 CT32", textura(384, 224, 32)),
    ("textura das telas 256x224 CT32", textura(256, 224, 32)),
    ("desenho pelo GS (smw_gs_prepara)", CACHE_GS),
]
ABERTURA = ("textura da abertura (na das telas)", 0)
# Medidos na bancada em 04/12/2026 (v0.18, ELFs de teste dos modos do kit 0.17.0: resultados_video/
# port_2026-12-04_21*_video_*): AJUSTES 0x214000 nos quatro; 480p 4:3 e 16:9 0x3ec000; 240p e 480i 0x39c000.
# As larguras antigas (compat: 512 no 240p, 640 no 480p) não foram medidas.
# Segunda leva de 12/2026: o desenho pelo GS cresceu 224 KB e a abertura deixou de reservar 224 KB; nos modos do
# jogo o fim fica igual. AJUSTES: 0x214000 + 224 KB = 0x24C000 (a medir de novo na bancada).
MODOS = {
    "AJUSTES 512x224 480i CT32": ([("2 telas 512x224 CT32", 2 * tela(512, 224, "CT32"))], 0x24C000),
    "240p/480i 1280 CT32": ([("2 telas 1280x224 CT32", 2 * tela(1280, 224, "CT32")), ABERTURA], 0x39C000),
    "240p 512 (compat) CT32": ([("2 telas 512x224 CT32", 2 * tela(512, 224, "CT32")), ABERTURA], None),
    "480p 1280 CT16": ([("2 telas 1280x480 CT16", 2 * tela(1280, 480, "CT16")), ABERTURA], 0x3EC000),
    "480p 640 (compat) CT32": ([("2 telas 640x480 CT32", 2 * tela(640, 480, "CT32")), ABERTURA], None),
}
