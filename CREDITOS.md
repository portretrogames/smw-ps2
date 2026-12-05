# Créditos

Este port é **gratuito** e sem fins lucrativos. Ele só existe por causa do trabalho de muita gente
antes dele: abaixo está quem fez cada parte.

## O port para PS2

| Quem | O que fez |
|---|---|
| **Guilherme Soti** — [Retrogames Patos de Minas](https://github.com/portretrogames) | Ideia e direção do projeto, todos os testes num PlayStation 2 de verdade (pelo OPL), relatos dos erros vistos no console e as escolhas da tradução (Princesa Peach, botões do PS2 nas dicas, "FIM DE JOGO") e do visual |
| **Claude** (Anthropic, pelo Claude Code) | Desenvolvimento do port: camada PS2 (vídeo 240p/480p no GS, áudio, controles, Memory Card, USB), correções a partir dos testes no console, tradução para português feita dentro do port, ícone do save, abertura, documentação na v0.9, a adaptação das partes do port de blashy101 e os testes de salas e da câmera; na v0.10, a tela 16:9 (colunas extras na PPU, cenário e objetos carregados mais longe) e os testes dela; na v0.11, o Gravador SMW PS2 e a tela FORMATO DA TELA; na v0.12, a auditoria e os efeitos nas colunas do 16:9; na v0.13, a tela AJUSTES, o 480i, a suavização em três níveis e a saída de 1280 pontos |

## O jogo em C (a base de tudo)

- **[snesrev/smw](https://github.com/snesrev/smw)** — por **snesrev** e contribuidores: a
  reimplementação de *Super Mario World* em C, de onde vem `Fonte/engine/`. Este port parte da revisão
  `bd80629bc968267239c4a2fb77fa96d0ed62da7b`. Licença em [Licencas/snesrev.txt](Licencas/snesrev.txt).
- **[LakeSnes](https://github.com/elzo-d/LakeSnes)** — por **elzo-d**: a emulação do PPU e do DSP
  de som do SNES usada pelo motor.

## Aproveitado de outro port para PS2 (v0.9)

- **[AI Super Mario World PS2 Native Port](https://github.com/blashy101/-AI-Super-Mario-World-PS2-Native-Port)**
  — por **blashy101** e "SMW PS2 contributors", commit `b2521e8`, licença MIT
  ([Licencas/SMW-PS2-blashy101-MIT.txt](Licencas/SMW-PS2-blashy101-MIT.txt)). Dele vêm:
  - a PPU otimizada (`Fonte/engine/src/snes/ppu.c`, `ppu.h`, `ppu_decode.h`), adaptada a este motor e à
    fonte com acentos;
  - os achados que viraram correções aqui: a volta da câmera do mapa, as leituras além do fim de tabelas
    (confirmadas e corrigidas lendo do cartucho, conferidas no
    [SMWDisX](https://github.com/IsoFrieze/SMWDisX)) e o volume do PCM no `audsrv`.

  A tela larga 16:9 desse port **não** foi trazida: o arquivo dela tem licença PolyForm Noncommercial.

## Tela 16:9 (v0.10)

Escrita do zero neste port (`Fonte/engine/src/largo.c`, `largo.h` e as mudanças marcadas com
`g_largo` no motor e na PPU), sem copiar código da tela larga de outros ports. Ela usa a estrutura de
colunas extras (`extraLeftRight`) que já existia na PPU do snesrev/smw.

## Desenho pelo GS (12/2026)

Escrito neste port (`Fonte/engine/src/snes/ppu_gs.c`, `Fonte/ps2/gs_ps2.c`), com a ideia do port do Rock n' Roll
Racing da Retrogames (tiles 8x8 com o Z da prioridade). A mistura de cor da camada 3 com a tela secundária consulta a
cor de cada ponto pelo número dela numa CLUT do GS, a ideia do **[SNESticle](https://github.com/iaddis/SNESticle)**
(emulador de SNES para o PS2, por **Icer Addis**, licença MIT); nenhum código dele foi copiado. O modo 7 e o mosaico
pelo GS (planos de 8 bits com uma CLUT de 256) seguem a mesma ideia; as linhas do plano são feitas como no desenhador
de software deste port (`ppu.c`, da PPU do blashy101/snesrev).

## Gravador SMW PS2 (v0.11)

Escrito neste port (`Gravador/`): as telas seguem o visual da abertura da Retrogames. Usa duas fontes
livres, embutidas sem mudanças:

- **[Press Start 2P](https://fonts.google.com/specimen/Press+Start+2P)** — por **CodeMan38** (Cody "CodeMan38"
  Boisclair), SIL Open Font License 1.1 ([Licencas/OFL-PressStart2P.txt](Licencas/OFL-PressStart2P.txt)).
- **[VT323](https://fonts.google.com/specimen/VT323)** — por **Peter Hull**, SIL Open Font License 1.1
  ([Licencas/OFL-VT323.txt](Licencas/OFL-VT323.txt)).

As letras acentuadas das telas da abertura no PS2 (carregando, AJUSTES) vêm da própria fonte 8x8 do PS2SDK.

## Ferramentas e bibliotecas do PlayStation 2

- **[ps2dev](https://github.com/ps2dev/ps2dev)** — o compilador (`ee-gcc`) e as ferramentas para o
  Emotion Engine e o IOP.
- **[PS2SDK](https://github.com/ps2dev/ps2sdk)** — o kernel e os drivers usados pelo port (USB,
  controle, Memory Card, `audsrv`) e a fonte 8x8 da abertura. O `audsrv` vai em código-fonte em
  `kit/iop/audsrv/` (LGPL-2; até a v0.17 em `Fonte/audsrv/`), com a mudança no volume e as correções do kit.
- **ps2-port-kit** (Retrogames) — o kit comum dos ports da Retrogames, em `kit/` desde a v0.18: a logomarca 3D
  da vinheta, o analógico como direcional, o `audsrv` e as ferramentas de teste (licença no `kit/README.md`).
- **[gsKit](https://github.com/ps2dev/gsKit)** — biblioteca gráfica do GS.
- **[zlib](https://zlib.net)**, **MiniZip** e **[FatFs](http://elm-chan.org/fsw/ff/)** — leitura do
  ZIP do jogo e do pendrive. As licenças de todos os componentes estão em [Licencas/](Licencas/).

## Para rodar

- **[Open PS2 Loader (OPL)](https://github.com/ps2homebrew/Open-PS2-Loader)** — para abrir o jogo pelo
  pendrive ou pela ISO no console.

## O jogo

*Super Mario World* © Nintendo. Este repositório **não** contém o jogo nem seus dados: é preciso ter a
sua própria cópia americana do cartucho. Projeto feito por fãs, sem ligação com a Nintendo.
