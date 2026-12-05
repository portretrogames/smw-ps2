# Exemplo de declaração para ferramentas/vram_orcamento.py: o Rock n' Roll Racing em 04/12/2026
# (ps2/main.c: video_abre; ps2/gs_ps2.c: gs_ps2_prepara; telas do kit). O port mantém a própria cópia atualizada.
# tela() e textura() vêm do vram_orcamento.py.
CACHE_GS = 229376 + 131072 + 65536 + 65536 + 16384 + 229376 + 229376 + 8192   # z, 2/4/8 bpp, CLUT, OBJ, modo 7, folga
COMUM = [
    ("textura do jogo 256x224 CT32", textura(256, 224, 32)),
    ("textura das telas (AJUSTES/abertura) 320x224 CT32", textura(320, 224, 32)),
    ("caches do desenho pelo GS (gs_ps2_prepara)", CACHE_GS),
]
MODOS = {
    "AJUSTES 640x224 480i CT32": ([("2 telas 640x224 CT32", 2 * tela(640, 224, "CT32"))], 0x284000),
    "480i/240p 512 (compat) CT32": ([("2 telas 512x224 CT32", 2 * tela(512, 224, "CT32"))], 0x24C000),
    "240p 1280 CT32": ([("2 telas 1280x224 CT32", 2 * tela(1280, 224, "CT32"))], None),
    "480p 640 (compat) CT32": ([("2 telas 640x480 CT32", 2 * tela(640, 480, "CT32"))], 0x3C4000),
    "480p 1280 CT16": ([("2 telas 1280x480 CT16", 2 * tela(1280, 480, "CT16"))], 0x3EC000),
}
EXTRA = {"abertura com textura própria (kit < 0.9.5)": 286720}
