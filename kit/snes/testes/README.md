# snes/testes — conferir vídeo e som de SNES no PC (0.16.0, 04/12/2026)

Ferramentas de PC, só de teste: nada daqui entra no ELF de um port. Tudo roda numa pasta de trabalho
(`$SNES_TESTES`, padrão `~/PROJETOS/_TESTES/snes-testroms`), fora dos repositórios. ROM nunca vai para repositório.
Relatórios que deram origem: `Playstation 2/_ESTUDO/estudos/teste-melhorias-snes-2026-12-04.md` e
`teste-som-snes-2026-12-04.md`.

## Preparar (uma vez, e de novo quando o `snes/` do Mario mudar)

```sh
kit/snes/testes/preparar.sh "<SNES/Super Mario World/Codigo>/Fonte/engine/src"
```
Copia o `engine/src` do Mario para `$SNES_TESTES/fonte`, põe os ganchos de teste só na cópia (`prepara_fonte.py`),
baixa as referências (ROMs de teste undisbeliever e gilyon v1.4, `SPC_DSP` e `Snes_Spc` do blargg — LGPL, só para
medir) e compila os programas em `$SNES_TESTES/bin`. Os 64 bytes do IPL do SPC700 saem do `apu.c` da cópia
(não ficam no kit). Precisa: gcc/g++, git, curl, unzip, python3 com numpy e PIL, `xvfb-run` e o Mesen 2 (vídeo).

## Vídeo: ROMs de teste contra o Mesen

| Programa | O que faz |
|---|---|
| `video/mesen_foto.sh <rom> <quadro> <saida.png>` | tela do Mesen 2 sem janela (0,7 s por ROM); configuração só de teste em `$SNES_TESTES/mesen_home` |
| `bin/roda_rom <rom> <quadro> <saida.ppm> [velha]` | a mesma ROM no `snes/` do Mario: PPU nova (a do PS2) ou a antiga (`ppu_old.c`, sai em BGR) |
| `video/compara.py <folha.png> <rótulo> <mesen.png> <velha.ppm> <nova.ppm>` | folha lado a lado + % de pixels diferentes |
| `video/roda_todas.sh` | todas as ROMs (`roms/*.sfc` suas + as 108 do undisbeliever) → `resultados/tabela.tsv` (~3,5 min) |

Resultado de 04/12: a PPU nova só desenha modo 1 e modo 7 simples (modo 0 e EXTBG saem errados; a antiga acerta).
O núcleo falha os 22 testes `vmain-*` nas duas PPUs. Gilyon (`ref/gilyon/cputest/*.sfc`, e o `spctest` do zip):
o Mesen passa tudo; o núcleo do Mario erra a flag H do `ADDW` (SPC700), o wrap da página direta no modo emulação
(65816) e trava no `BRK`. Port novo de SNES que use esse `snes/`: rodar a suíte antes de confiar no desenho.

## Som: dsp.c / player C contra o hardware

```sh
kit/snes/testes/som/roda_teste_som.sh "<Super Mario World (USA).sfc>"    # ~1 min
```
1. **Caminho do port** (player C `smw_spc_player.c` + `dsp.c`) contra o **driver original da ROM** rodando no
   `Snes_Spc` do blargg (`bin/toca_smw`, `bin/ref_driver`; músicas 1–6 do banco de fase, 8 s cada).
   Mostra a energia por banda e a nota de espectro (`compara_bandas.py`). Banda dentro de ±1 dB = timbre igual.
2. **Cenários sintéticos** (`bin/dsp_sintetico`): ADSR, GAIN, tons, vozes iguais, saturação, ruído, PMON, eco/FIR.
   Os mesmos registradores no `dsp.c` e no `SPC_DSP` (`bin/replay_blargg`); 45+ dB = praticamente bit a bit
   (`compara_cenarios.py [atraso fixo]`).
3. Os dois rodam também com `-DCORRIGE_KON` (`_kon`): a correção proposta para o KON do `dsp.c` (a nota começa
   na amostra 0 do BRR com a fase zerada). Sem ela duas vozes na mesma nota se cancelam (−22 dB).

Outros: `bin/roda_som <rom> <segundos> <pasta>` (a ROM no núcleo com o SPC700 emulado, grava as escritas e o som);
`compara_som.py <pasta>` grava `mario.wav`/`blargg.wav`; `compara_espectro.py a.raw b.raw` (envelope e espectro).

Cuidados que o teste já trata: o `SPC_DSP::reset()` do blargg carrega registradores "lixo" de um SNES real (o
`replay_blargg` zera, como o `dsp_reset` do Mario); escritas do player agrupadas por amostra não servem de
referência de música (o KOF=0x20 seguido de KOF=0 some) — por isso a referência é o driver original.

## VRAM do GS (todos os ports): `ferramentas/vram_orcamento.py`
Não é só de SNES: fica em `ferramentas/`. Ver o cabeçalho dele e o exemplo `ferramentas/vram_exemplo_rnrr.py`.
