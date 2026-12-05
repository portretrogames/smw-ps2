# snes/ — camada SNES (telas, arquivos e som dos ports de Super Nintendo)

A parte de um port de SNES para PS2 que não depende do jogo nem do motor que roda
o jogo (snesrev, recompilação estática...). Veio do port do **Rock n' Roll Racing**
(02/12/2026, commit `01c5042`), que por sua vez tirou da `Biblioteca` do port do
Super Mario World v0.13.3 e melhorou. Na mudança o `RNRR.ELF` saiu **idêntico**,
byte a byte, ao de antes.

| arquivo | o que faz |
|---|---|
| `abertura/intro.c`, `intro.h` | a abertura comum do kit (0.11.0: `kit/abertura.h`, logo 3D e QR do Pix) mostrada pelo gsKit; bip e som dos menus, mostrar quadro com/sem suavização |
| `ajustes/formato.c`, `formato.h` | nomes antigos das telas comuns do kit (0.11.0: `kit/ajustes.h` — AJUSTES, "Carregando", "A IMAGEM APARECEU?", lista de trapaças) com o título e as pastas do `jogo_snes.h` |
| `arquivos/files.c`, `files.h` | pasta do ELF, ROM do jogador (também em .zip) conferida por tamanho e CRC32, ajustes `<ARQ>.CFG` (Gravador) e `<ARQ>.OPT` (gravado em etapas com `crc=`), Memory Card com ícone 3D, arquivos ilegíveis viram `.BAD` |
| `trapacas.h` | as trapaças são do kit (0.11.0: `kit/trapacas.h`, SNES e PS1); `trapacas_le` lê no formato do SNES |
| `reamostra.c`, `reamostra.h` | filtro FIR 32 → 48 kHz (polifásico, Q14) antes do audsrv |
| `compat/ints.h` | tipos inteiros para o minizip |
| `testes/` | (0.16.0) só PC: ROMs de teste contra o Mesen e som contra o hardware (`testes/README.md`) |

Os nomes públicos começam com `ksnes_` / `KSNES_` / `Ksnes` ("kit SNES"; `snes_` já
é usado pelo motor do Mario).

## O que o jogo fornece: `jogo_snes.h`

No include path do port (modelo: `ps2/jogo_snes.h` do Rock n' Roll Racing):

| macro | exemplo (RnRR) |
|---|---|
| `JOGO_SNES_PASTA` — pasta do pendrive `mass:/APPS/<PASTA>/` | `"RNRR"` |
| `JOGO_SNES_PASTA_MC` — pasta do Memory Card | `"RNRRPS2"` |
| `JOGO_SNES_ARQ` — prefixo de `.CFG`, `.OPT`, `.TMP`, `_O1.BAD` | `"RNRR"` |
| `JOGO_SNES_ROM_NOMES` — nomes procurados, na ordem (zip e cartucho) | `"RNRR.ZIP", "RNRR.SFC", ...` |
| `JOGO_SNES_ROM_BYTES`, `JOGO_SNES_ROM_CRC` | `1048576u`, `UINT32_C(0x7D06F473)` |
| `JOGO_SNES_INTRO_L1`, `JOGO_SNES_INTRO_L2` — título da abertura | `"Rock n' Roll"`, `"Racing"` |
| `JOGO_SNES_TITULO_AJUSTES` | `"ROCK N' ROLL RACING"` |
| `JOGO_SNES_ICONE_H`, `_ICONE`, `_ICONE_SYS`, `_ICONE_NOME` — ícone 3D | `"rnrr_icon.h"`, `kRnrrIcon`, ... |
| `JOGO_SNES_ICONE_ANTIGO` (opcional) — ícone velho a apagar | `"smwps2.icn"` |
| `KSNES_SOM_SPU2` (opcional) — som nas vozes do SPU2 | do `-DRNRR_SOM_SPU2` |
| `JOGO_SNES_APOIO_L3`, `_L4` (opcional, 0.9.0) — fim do texto da tela "APOIE O PROJETO" | `"proximos ports, como"`, `"o Tekken 3 para PS2."` (padrão: `"proximos ports."`, `""`) |

## Ainda em cada port (próximos passos)

- `main.c` (o laço), `gs_ps2.c` (vídeo) e a ponte com o motor (`jogo.c`): o vídeo
  do RnRR depende do desenho do PPU pelo GS dele (`gs/desenho_gs.c`), e o Mario tem
  outro (`ppu_gs.c`). Juntar os dois desenhos é um passo grande, à parte.
- `audsrv` com as vozes do SNES no SPU2 (`ps2/audsrv/src/snes.c` do RnRR): candidato
  a entrar no `iop/audsrv` da base, junto com o `ps1spu.c` (precisa testar o IRX novo
  no console).
- **Super Mario World:** ainda com a camada própria (`Fonte/ps2`), por decisão do
  Guilherme (02/12/2026): o Mario está publicado e testado no console; passa a usar
  esta camada depois de revisado e testado de novo.

## Como usar

```sh
-I kit/snes -I kit/snes/compat -I <pasta do jogo_snes.h> -I <pasta do ícone>
```
e compile `kit/snes/**/*.c` com as flags da camada do port (modelo:
`testes/compilar_port_ps2.sh` do RnRR, que mantém a mesma ordem de ligação de antes).
Precisa de gsKit, libpad, libmc, audsrv, minizip/zlib.

## Licença

Código da Retrogames: zlib (como o `LICENSE` do RnRR). Partes do port do Mario,
que veio do `snesrev/smw` e do port de blashy101: MIT. Avisos em `licencas/` de cada port.
