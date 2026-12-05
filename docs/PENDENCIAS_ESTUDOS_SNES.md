# Pendências dos estudos de SNES — Super Mario World (04/12/2026)

Origem: estudos e testes de 04/12, que ficaram no kit 0.16.0 como ferramentas de PC (`ps2-port-kit/snes/testes/`).
Relatórios: `Playstation 2/_ESTUDO/estudos/teste-som-snes-2026-12-04.md` e `teste-melhorias-snes-2026-12-04.md`.
**Quem faz: o agente do Mario**, um item por vez, com teste na bancada.

**Situação (v0.18, 04/12/2026, pedido do Guilherme: "verifica as novidades e atualizações do kit e atualiza"):**
- **1 (KON): feito.** `dsp.c`/`dsp.h` como abaixo (campo `konPula`, zerado no `dsp_reset`). `roda_teste_som.sh`
  com o `dsp.c` antigo e o novo (pastas de trabalho `~/PROJETOS/_TESTES/snes-smw-antes` e `snes-smw-v018`): o novo
  dá exatamente os números da versão `_kon` (músicas 1–6 contra o driver original: nota de espectro 9,4 / 3,8 /
  10,5 / 6,1 / 9,8 / 13,0 dB, antes 8,9 / 3,8 / 9,0 / 4,5 / 7,6 / 8,8; duas vozes iguais 58,8 dB, antes 0,2). O
  percurso passou de 1594 para 1596 passos com som (a imagem, CRC d1ac4ce4, igual). Bancada: som gravado da placa.
- **2 (stick): feito.** `read_pad` (`Fonte/ps2/main.c`) pede o modo analógico (DualShock, sem trava) uma vez por
  conexão, como o `kit_controle_ler`, e usa `kit_controle_stick_8dir` (64/48) + `kit_controle_cancela_opostos`
  do `kit/controle.h`. Bancada: "modo analogico pedido" nas duas portas e o stick para a direita (`ps2ctl analog`)
  levou o Mario para fora da Casa do Yoshi, até o mapa.
- **3 e 4: nada a fazer no Mario** (como abaixo).
- **5 (VRAM): feito.** `testes/vram_declaracao.py` no `check.sh`; os modos medidos na bancada batem com o modelo.

## 1. Som: KON não zera a fase da nota (`Fonte/engine/src/snes/dsp.c`) — prioridade

**Problema.** No bloco `#if MY_CHANGES` do `case 0x4c` (`dsp_write`), o KON reinicia o ponteiro do BRR e zera o
`decodeBuffer`, mas não mexe no `pitchCounter`. O 1º bloco só é decodificado quando o contador estoura.

**Efeitos medidos contra o hardware** (`SPC_DSP` do blargg):
- cada nota começa com um atraso aleatório de 0 a 15 amostras-fonte, até ~7 ms em nota grave, e com fase aleatória;
- duas vozes na mesma nota se cancelam: −22 dB, quase mudas.

**Correção testada.** No KON, depois de `adsrState = ...`:
```c
          dsp_decodeBrr(dsp, ch);                    /* 1º bloco já na hora */
          dsp->channel[ch].pitchCounter = 0x0fff;    /* 1ª leitura = amostra 0, peso quase todo nela */
          dsp->channel[ch].konPula = true;           /* novo campo bool em Channel (dsp.h) */
```
E em `dsp_cycleChannel`, logo depois de `int newCounter = ... + pitch;`:
```c
  if(dsp->channel[ch].konPula) { dsp->channel[ch].konPula = false; newCounter = dsp->channel[ch].pitchCounter; }
```
`dsp_decodeBrr` já tem protótipo no topo do `dsp.c`.

**Resultado com a correção:**
- os cenários ficam praticamente iguais ao hardware (47–59 dB);
- duas vozes iguais: 58,8 dB (antes 0,2 dB);
- nas músicas 1–6 contra o driver original, a nota de espectro sobe até +4,2 dB.

**Ao aplicar:**
- conferir com `kit/snes/testes/som/roda_teste_som.sh` (a versão `_kon` mostra o esperado);
- revisar com `revisar`;
- testar na bancada: som e ritmo, músicas de fase e do mundo, efeitos.

## 2. Controle: stick esquerdo como direcional

O `read_pad` (`Fonte/ps2/main.c`) só lê os botões. O RnRR já usa `kit_controle_stick_8dir` (kit 0.15.0):
- 8 setores iguais;
- zona morta redonda com histerese, raios 64/48;
- estado zerado quando o controle some.

O Mario não usa o kit (decisão de 02/12). Dá para trazer só essa função (pequena, sem dependências), ou esperar a
migração para o kit. Testar com o ps2bot (`ps2ctl analog`).

## 3. Vídeo: nada a fazer no Mario

A PPU nova (a do PS2) só desenha modo 1 e modo 7 simples. O SMW só usa esses, e as ROMs de teste confirmaram
imagem igual à de referência. Só importa se este `snes/` for base de outro jogo: rodar a suíte
(`kit/snes/testes/video/roda_todas.sh`) antes.

## 4. Núcleo emulado: não afeta o jogo

As ROMs gilyon pegaram três erros no 65816/SPC700 emulado (o jogo roda recompilado em C):
- flag H do `ADDW`;
- wrap da página direta no modo emulação;
- trava no `BRK`.

Também: nesse núcleo cada leitura/escrita nas portas $2140–$2143 força 32 ciclos de APU, o que deixa o relógio da
APU errado. Só importa em modo de comparação ou depuração com o núcleo.

## 5. Ferramenta: VRAM conferida no build (opcional)

`kit/ferramentas/vram_orcamento.py` + uma declaração do que o Mario põe na VRAM em cada modo. O modelo é do RnRR:
`ferramentas/vram_exemplo_rnrr.py`. Avisa no PC, antes do console, se um modo não cabe.

## Pesquisa de SNES de 04/12/2026 (relatório: `Playstation 2/_ESTUDO/estudos/pesquisa-snes-dev-2026-12-04.md`)

Cópias no PC, só leitura: `~/estudos/iaddis_SNESticle`, `~/estudos/RetroPortingToolKit_snesrecomp`,
`~/estudos/fulalas_RNRR`. O agente deste port decide o que vale; antes de copiar código, ver a licença.

- **SNESticle** (MIT, emulador de SNES feito para o PS2, 2004): em `SNESticle/Source/ps2/` está como o autor
  fez a **mistura de cores do SNES no GS** (`snppublend_gs.cpp`), a mesma mistura com as instruções de 128 bits
  do EE (`snppublend_mm.cpp`), as janelas com 128 bits (`snmask128.cpp`) e uma conversão de formato no **VU1**
  (`convert_vu1.dsm`). É a única referência pronta de PPU do SNES no hardware do PS2; MIT deixa reaproveitar
  código com o aviso de copyright.
- **snesrecomp** (mesmo autor do psxrecomp; PolyForm Noncommercial) já tem o **Super Mario World** jogável
  com **widescreen adaptativo** e **MSU-1**: comparar com o nosso 16:9 (o que eles fazem nas bordas das fases) e
  ver o MSU-1 como opção de música.
- **SMWDisX** (github.com/IsoFrieze/SMWDisX): desmontagem do SMW com o **driver de som SPC700 comentado** —
  ajuda no som (o problema do KON e o modo SPU2).

### Situação (05/12/2026)

Pedido do Guilherme: "pode fazer o 1, o 2 faz em sequência e testa e vai me avisando sobre os detalhes mas faz o 2
separado pra comparação depois dos teste o resultado por positivo aplicados no principal". Os três itens foram feitos
no ramo `estudo-snes` (pasta `Codigo-estudo-snes`, worktree do git, ao lado do `Codigo`); só o do SNESticle foi
para o main.

- **SNESticle → feito e aplicado no main** (desenho pelo GS, que era um teste no L2+R2+L1 e virou o padrão na
  segunda leva de 05/12/2026, veja abaixo):
  - camadas BG1-3 com mistura da cor fixa (sem a tela secundária): paleta pré-misturada (`PPU_GS_PALETA_FIXA`);
    salas escuras do castelo do Bowser (1BD, 10E) de 0% para 95% das linhas pelo GS, bancada 18,8 → 8,1 ms;
  - camada 3 com a tela secundária (salas alagadas, `$2131` 0x24 e 0x34): a secundária vira índices no alfa da
    área dos OBJ e, para cada cor da camada 3, um sprite lê os índices como PSMT8H com a CLUT de 256 daquela cor
    (a ideia do SNESticle: a cor pelo número numa CLUT do GS); Soda Lake (011) DESENHO+ENVIO 13,9 → 9,7 ms. A
    primeira tentativa (redesenhar a secundária inteira para cada cor) ficou mais lenta (10,4 ms; catálogo P43);
  - modelo no PC: 0 linhas diferentes nas 235 salas; linhas pelo GS 21.179.457 → 22.006.010; mistura de camadas
    no software 941 mil → 115 mil linhas. Sobram a mistura com janela de cor (`cgwsel 22`) e com OBJ na
    secundária (`TM 04 TS 13`).
  - Não foram usados os outros arquivos dele (`snppublend_mm.cpp`, `snmask128.cpp`, `convert_vu1.dsm`): as janelas
    já são máscaras de 256 bits no `ppu_gs.c` e a conversão de cor do quadro não é o gargalo.
- **snesrecomp → só estudo (licença PolyForm Noncommercial: ler, não copiar):**
  - 16:9: as 16 regras do `docs/WIDESCREEN_PATTERNS.md` comparadas com o nosso `largo.c`. Já temos o essencial:
    rolagem da própria PPU, colunas extras com o cenário verdadeiro (Map16), objetos criados e apagados pela área
    visível maior (`LargoNaTela`, teste `aparecer`), limite de sprites por linha pela cena, jogo do 4:3 intacto.
    Diferença de escolha: nas pontas da fase eles espelham o cenário; nós deixamos preto (N7, N9). Abertos de
    antes: A3 e A10.
  - MSU-1: lá o SMW toca MSU-1 aplicando um patch (o driver MSU-1 em código de SNES) numa cópia da ROM antes de
    recompilar. Aqui seria escrito em C: trocar a música do SPC por um PCM do pendrive (44,1 kHz estéreo, cabeçalho
    `MSU1` + ponto de volta) quando o arquivo existir, ler ~176 KB/s sem travar o laço e escolher a numeração das
    faixas (cada pacote de SMW usa a sua). Não feito: é função nova de jogador (opção nos AJUSTES), decisão do
    Guilherme.
- **SMWDisX → só estudo (não foi para o main):** `testes/estudo_som/` no ramo de estudo. O driver de som original
  (SPC700) rodando no nosso núcleo sai igual ao do blargg (bandas ±0,3 dB, 0,4 ms de atraso, sem deriva): o
  SPC700 e o `dsp.c` estão fiéis. O player em C (`smw_spc_player.c`) toca as mesmas notas, mas começa 2-31 ms
  antes e, em 3 das 6 músicas do banco de fase, tem deriva de andamento de até 0,37% (o driver original junta os
  tiques do contador quando o laço demora e perde o vai-um; o player conta um por vez): nada que se ouça. O driver
  original no lugar do player (`SMW_SOM_DRIVER=1`, ramo de estudo) funciona, mas no PS2 custa +6,2 ms por passo
  (LOGICA 2,8 → 9,0 ms) e o jogo cai para 20 imagens por segundo: não compensa. Pendente: no teste sintético do kit,
  o `dsp.c` ainda difere do SPC_DSP numa nota no pitch máximo (`tom_3fff`, 5,8 dB), e o player chega a 0x37DE.

### Segunda leva (05/12/2026): GS e 60 por padrão, 16:9, modo 7 e mosaico pelo GS

Pedido do Guilherme: "faz as 3 de uma vez pra verificar tudo e ja testar" (ramo `gs-60`).
- **GS e 60 imagens por padrão:** os atalhos de teste L2+R2+L1/R1 saíram. Sem o GS (sem VRAM, GIF parado, lista de
  trapaças aberta), o jogo volta ao EE com 30 imagens. O desenho pelo GS só liga com o motor de pé (na primeira
  bancada a tela AJUSTES travou: o `gs_aplica` tentava ligar a PPU antes do `smw_start`).
- **16:9 pelo GS:** as colunas extras saem da VRAM como no desenhador; a camada 3 só na tela nativa; janelas que
  encostam na borda continuam pelas colunas extras; o que passa da cena é preto. Z e OBJ do GS com 384 colunas
  (+224 KB); a abertura passou a usar a VRAM da textura das telas (−224 KB), então o fim da VRAM nos modos do jogo
  não mudou (AJUSTES: 0x214000 → 0x24C000).
- **Modo 7 e mosaico pelo GS:** o motor faz cada linha (com os registros dela) num plano de 8 bits, como o
  desenhador; o GS desenha com uma CLUT de 256 (no mosaico das camadas 1 e 2, o bit 7 é a prioridade). Ficam no
  software: mosaico na camada 3 ou com janela na linha, mosaico com a camada 3 misturada com a secundária.
- **Modelo no PC:** 0 linhas diferentes nas 235 salas, no 4:3 e no 16:9; linhas pelo GS 22,01 → 24,85 milhões no
  4:3 (99,6%) e 24,61 milhões no 16:9 (99,6%). Sobram no software: salas alagadas com OBJ na secundária (`TM 04 TS
  13`), a camada 3 misturada com janela de cor (`cgwsel 22`) e o mosaico nas salas alagadas.

