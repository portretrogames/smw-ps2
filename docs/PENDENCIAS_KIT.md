# Pendências do kit para este port

Cada item é do agente deste port: um por vez, com teste na bancada.

## Telas com o tema do jogo (kit 0.21.0, 04/12/2026)

**Nada a fazer no Mario.** O `kit/tema.h` deixa as telas comuns do kit (AJUSTES, apoio, erro...) com a cara de cada
jogo, no estilo das telas do Mario. O Mario continua com as telas próprias (`Fonte/ps2/formato.c`, escolha do
Guilherme na v0.18) e não compila `kit/src/abertura.c` nem `kit/src/ajustes.c` (do kit só o `logo3d.c` entra no
build); a cópia do kit foi só sincronizada na v0.18.1.

## Testes na bancada: modos de vídeo padrão (kit 0.17.0, 04/12/2026)

**Feito na v0.18 (04/12/2026).** O Mario passou a ter a cópia do kit (`kit/`, `sincronizar.sh --sem-ps1`; a camada
própria continua). ELF de teste: `KIT_TESTE_VIDEO=<n> make -C Fonte` → `Fonte/build/teste_video_<n>/SMW.ELF`
(`kit_teste_video` no `main.c`: sem AJUSTES, sem confirmar, sem gravar o SMW.OPT, log "Teste de video: <nome>";
no 3 o 240p sai em 480i FIELD). Script: `testes/bancada_video.sh` (compila ou usa `ELFS=<pasta>`, roda pelo
`testes/rodar_port_ps2.sh` com `KIT_SEM_FOTO` no 240p, confere log, medidor e fotos). Os quatro modos passaram no
PS2 da bancada (`matriz_video.sh -m "480p43 480p169 480i43 240p43"`; o 240p por último por causa da captura).

**Decisão do Guilherme para todos os ports:** o teste na bancada roda em
- **480p 4:3** e **480p 16:9**, com fotos;
- **240p 4:3**, conferido **só pelo log** (quadros/s, VRAM, erros), porque a captura UGREEN não sincroniza 240p;
- **480i 4:3**, só para **fotografar** o que o 240p desenha (mesmo tempo de quadro).

Não há 240p 16:9: o 16:9 só existe no 480p (kit 0.9.6). O ELF de verdade não muda nada.

**O que fazer neste port** (agente do port, com teste na bancada):
1. ELF de teste compilado com `-DKIT_TESTE_VIDEO=$KIT_TESTE_VIDEO` (vem do ambiente; 0 = 480p 4:3, 1 = 480p 16:9,
   2 = 240p 4:3, 3 = 480i 4:3).
2. No começo, antes de abrir o vídeo: `kit_teste_video(&video, &tela, &entrelacado)` de `kit/teste_video.h`.
   Se devolver 1:
   - usar esse modo;
   - não pedir "a imagem apareceu?";
   - não gravar os ajustes;
   - escrever `kit_teste_video_nome(KIT_TESTE_VIDEO)` no log.
3. Script de bancada: com `KIT_SEM_FOTO=1` (240p) não tirar foto, só guardar o log; usar
   `$KIT_TESTE_VIDEO_NOME` no rótulo da pasta de resultados.
4. Rodar tudo com:
   ```sh
   kit/ferramentas/bancada/matriz_video.sh -- <script de teste do port>
   ```
   Ele roda os 4 modos e mostra a tabela.

**No Mario:**
- O port ainda não usa o kit (decisão de 02/12). Copiar só `kit/teste_video.h` (um header, sem dependências)
  ou esperar a migração.
- Os testes de vídeo estão em `testes/video_pcsx2/rodar_modos.sh` (PCSX2) e no `testes/rodar_port_ps2.sh` (bancada).

## Kit 0.22.0 — modelo do PS2 no log + ideias das pesquisas de 04/12/2026

Relatórios: `Playstation 2/_ESTUDO/estudos/pesquisa-ps1-ps2-dev-2026-12-04.md` e `pesquisa-snes-dev-2026-12-04.md`.

**1. Pôr no log qual PS2 está rodando** (`kit/console.h`, só cabeçalho):
```c
#include "kit/console.h"
KitConsole pc; char linha[KIT_CONSOLE_RESUMO_TAM];
kit_console_ler(&pc);                       /* depois de iniciar o acesso a arquivos */
printf("%s\n", kit_console_resumo(&pc, linha, sizeof linha));
```
Sai, por exemplo: `PS2: BIOS 2.20 E C 2006-09-05 (ROMVER 0220EC20060905), IOP provavelmente PowerPC (SCPH-75000+)`.
Motivo: do SCPH-75000 em diante o IOP é um PowerPC imitando o processador do PS1; som, CD e memory card podem ter
tempo diferente. Com essa linha, um erro que só um jogador vê fica fácil de ligar ao modelo dele.

**2. SNES no GS:** ver `docs/PENDENCIAS_ESTUDOS_SNES.md` (SNESticle no PS2, MIT; widescreen e MSU-1 do SMW no
snesrecomp; SMWDisX com o som comentado).

**Feito (05/12/2026):** 1. a cópia do kit na 0.22.0 e o `log_console` do `main.c` com a linha do kit (commit de47816);
na bancada (SCPH-90001): `PS2: BIOS 2.30 H C 2008-02-20 (ROMVER 0230HC20080220), IOP provavelmente PowerPC
(SCPH-75000+)`. 2. Feito no ramo de estudo e o que deu certo no main: ver `docs/PENDENCIAS_ESTUDOS_SNES.md`.
