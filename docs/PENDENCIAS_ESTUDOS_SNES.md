# Pendências dos estudos de SNES — Super Mario World (04/12/2026)

Origem: estudos e testes de 04/12, que ficaram no kit 0.16.0 como ferramentas de PC (`ps2-port-kit/snes/testes/`).
Relatórios: `Playstation 2/_ESTUDO/estudos/teste-som-snes-2026-12-04.md` e `teste-melhorias-snes-2026-12-04.md`.
**Quem faz: o agente do Mario**, um item por vez, com teste na bancada. Nada disto foi aplicado no port.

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
