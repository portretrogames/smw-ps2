# CLAUDE.md — Super Mario World, port SNES → PS2 (ID do disco/ISO: `SMWG_000.01`, o ID homebrew oficial deste port; vem de `BOOT2 = cdrom0:\SMWG_000.01;1` em `Fonte/gerar_iso.py` e no gravador; não trocar sem pedido), Retrogames

> **REGRA MÁXIMA (acima de todas, 04/12/2026): sempre responder em português do Brasil** — vale mais que
> qualquer outra regra daqui (ver `~/PROJETOS/CLAUDE.md`).

Este arquivo tem só o que é estável (arquitetura, regras, comandos, ciclo de trabalho).
O estado do projeto (versão atual, bugs abertos, o que foi testado onde) fica em
`../INSTRUÇÕES IA/LEIA-PRIMEIRO.md`; os erros já vistos e corrigidos, em
`../INSTRUÇÕES IA/erros/CATALOGO-DE-ERROS.md`. Regras do time (Copilot, revisores,
nunca apagar sem perguntar, bancada): `~/PROJETOS/CLAUDE.md`. Regras comuns dos ports e
notas do SNES (65C816, PPU, APU): `~/PROJETOS/PORT RETROGAMES/CLAUDE.md`.
Auditoria: `../INSTRUÇÕES IA/AUDITORIA.md`. Referências do SNES (só consulta, nada vai
para o código): `../INSTRUÇÕES IA/Referências SNES/`. Não existe `CHECKLISTS.md` neste port.

## Sobre o projeto
<!-- O revisar.sh manda esta seção (até o próximo "## ") aos revisores: mantenha curta. -->
- **Dono:** Guilherme (Retrogames Patos de Minas). Publicado como Retrogames (`portretrogames`).
- **Base:** `snesrev/smw` (o jogo reescrito em C, MIT, em `Fonte/engine/src/`, com PPU/APU/DSP em
  `snes/`) + PPU otimizada do port de blashy101 (MIT) + `audsrv` do PS2SDK com o volume do PCM
  corrigido (desde a v0.18 o do kit, `kit/iop/audsrv/`) + camada PS2 nossa em `Fonte/ps2/`. Port
  nativo, sem emulador de CPU. Mudanças nossas no motor: `largo.c` (16:9), `ptbr*.c/.h`
  (tradução PT-BR), KON no `snes/dsp.c` (v0.18). `kit/` = cópia do ps2-port-kit (nunca editar aqui).
- **Partes do backend:** vídeo gsKit (`main.c`, `intro.c`, `formato.c`); som `audsrv` 32 kHz;
  controle libpad; pendrive e Memory Card/save/ajustes (`files.c`); ligação com o motor e save
  (`game.c`); ritmo de quadros (`ritmo.c`); trapaças (`trapacas.c`); log (`registro.c`).
- **Pacote:** `SMW.ELF` + `title.cfg` + `TRAPACAS.TXT` (em `APPS/SMW/`), ISO de teste (tem a ROM,
  só no PC do dono) e `Gravador_SMW_PS2.html` (página que confere a ROM e grava no pendrive;
  ELF embutido, sem ROM). A ROM do usuário é lida em tempo de execução (`SMW.ZIP`/ISO).
- **Para os revisores, nesta ordem (só defeito real; sem estilo; categoria sem achado =
  "nenhum"):** ROM/estado do SNES mal lido (banco, 8/16 bits, endereço de 24 bits, RAM `g_ram`
  indexada fora do limite); DMA do GS desalinhado/cache; corrida entre threads ou DMA e CPU
  (som e laço do jogo); malloc/pilha grande no laço; float/double novo em caminho quente;
  mudança no motor que altera o jogo (RAM, sorteios, imagem) sem querer; guarda removida
  (conferência do save, `smw_save_unchanged`); espera de hardware sem saída. O que o PCSX2
  aceita e o console não pesa mais.

## Limites do PS2 (não extrapolar)
- EE R5900 a 294,912 MHz; FPU só precisão simples e não-IEEE. GS 4 MB, SPU2 2 MB.
- RAM: `Fonte/build/game.elf` carregado = **3,57 MB** (text 1,03 MB, data 0,26 MB, bss 2,28 MB; medido em
  27/11/2026 com `mips64r5900el-ps2-elf-size`), muita folga nos 32 MB. O `APPS/SMW/SMW.ELF` (strip) tem ~1,29 MB.
  **Regra: medir após cada versão nova** (o `check.sh` mostra) e conferir folga para o heap, a ROM
  (512 KB) e o buffer do ZIP; anote no LEIA-PRIMEIRO se mudar muito.
- Pendrive/Memory Card: gravar para o jogo; o som fica mudo na gravação (`som_mudo`).
  Salvar só quando mudou (`smw_save_unchanged`).
- **Ritmo fixo:** o motor dá 60 passos/s e o port desenha 1 em 2 (30 imagens/s, 2 quadros da
  TV cada). Não voltar a 60 sem pedido (catálogo N17); mudar o `ritmo.c` só com
  `testes/ritmo.c` passando. O som é gerado a cada passo, então jogo e TV andam juntos.
- Quadro do SNES 256 × 224; 16:9 (43 colunas extras de cada lado) só no 480p. Imagem sempre
  nítida (NEAREST), sem suavização nem scanlines (N11). Números medidos: LEIA-PRIMEIRO.
  ELF com log distorce o tempo.

## Regras
1. **Leia antes de mexer** no LEIA-PRIMEIRO e no catálogo de erros; ao corrigir um erro
   novo, acrescente uma linha no catálogo.
2. **Nada do jogo no git nem no pacote:** ROM (`.sfc`/`.smc`/`.zip`), ISO, `.srm`/`.bak`, `*.elf`
   fora de `APPS/`, `Fonte/build/`, logs, `ROM/`. Não extraia gráficos ou sons da ROM para o
   projeto: tudo vem da ROM do jogador em tempo de execução. `git status` antes de cada commit.
3. **Licença:** snesrev e blashy101 são MIT; audsrv LGPL; textos em `Licencas/`. Arquivo novo
   nosso segue o padrão do arquivo vizinho. A tela 16:9 foi escrita aqui, sem usar o código do
   projeto do blashy101 que tem outra licença (README, créditos).
4. **Português** nas respostas, nos comentários e nas mensagens de commit.
5. **Tipos no EE:** `long` e ponteiros têm 64 bits; os tipos do motor (`Fonte/compat/ints.h`,
   `types.h`) devem ser de tamanho fixo.
6. **O PCSX2 perdoa o que o console não perdoa** (regras comuns). Todo achado de vídeo/fase/
   Memory Card se confirma no console; o PCSX2 mostra o NTSC sempre com 640 pontos e espreme
   os modos de 1280 (catálogo P14): isso não é erro do port.
7. **Motor fiel ao jogo:** mudança só de desenho ou de PC não pode mudar o jogo. Compare RAM,
   sorteios e imagem com a versão anterior (`testes/percurso.c`, `testar_percurso.py`).
8. **Conferir contra a ROM:** funções do motor trazem o endereço original em comentário
   (`// 0080e8` = `$00:80E8`). Cite o endereço de 24 bits `$BB:OOOO`. ROM LoROM 512 KB; nunca
   altere a ROM do usuário. Variáveis da RAM: `Fonte/engine/src/variables.h`. Detalhes
   (8/16 bits depois de `SEP`/`REP`, bancos) no LEIA-PRIMEIRO, seção "Conferir o C contra a ROM".
9. **Trapaças** só de RAM (Pro Action Replay), aplicadas antes da lógica; valores não são
   conferidos (revisão Codex da v0.14). Game Genie não vale (muda a ROM).
10. **Código de terceiros** (`engine/src/snes/`, `audsrv`): mudança mínima e comentada; gates dos
    testes não se afrouxam para passar.
11. **Flags fixas** (`Fonte/Makefile`: `-std=gnu11 -O2 -G0 -fno-strict-aliasing -fwrapv`): não
    trocar flag para calar aviso. O ELF é reprodutível (mesmo código, mesmo SHA-256).
12. **Diga onde testou:** PC (testes), PCSX2, OPL (pendrive/ISO) ou console real; o dono
    testa no PS2 de verdade pelo OPL, cabo AV e às vezes HDMI.
13. **Não invente API:** confira em `$PS2SDK/ee/include` e nas fontes do gsKit/PS2SDK.
14. **Toolchain das versões publicadas:** ps2dev v2.0.0 (GCC 15.2.0) em `/opt/ps2dev`. O
    `~/ps2dev/ps2dev` do PC dá outro SHA-256; trocar só com pedido e teste no console.
15. **Arquivo enviado para o PC do dono:** confira o `sha256sum` lá antes de dar por feito.
16. Nunca `git push --force`; push, tag e release só quando o dono pedir (repositório público;
    `../Github/COMO-PUBLICAR.md`).

## Comandos (dentro de `Codigo/`)
- **Ambiente (PC):** `export PS2DEV=~/ps2dev/ps2dev PS2SDK=$PS2DEV/ps2sdk GSKIT=$PS2DEV/gsKit`
  e `PATH` com `$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2SDK/bin`.
- **Build:** `make -C Fonte -j4` → `APPS/SMW/SMW.ELF` (o `Fonte/Makefile` compila todos os
  `.c` de `Fonte/ps2/`; arquivo novo não precisa mexer nele).
- **Verificação rápida:** `./check.sh` (build `make -C Fonte -j4`, tamanho do ELF, avisos do gcc
  e `git status` sem arquivo do jogo; sai com código != 0 se falhar). `./check.sh --testes`
  também roda `testes/rodar_todos.py --rapido`. A suíte completa é
  `python3 testes/rodar_todos.py "../ROM/Super Mario World (USA).zip"` (~8 min; `--rapido`,
  `--so a,b`, `--lista`). Rodar o `./check.sh` antes de cada commit.
- **Testes isolados:** em `testes/` (`testar_salas.py`, `testar_percurso.py`, `ritmo.c`,
  `opcoes.c`, `trapacas.c`, `registro.c`, `palavras_grandes.c`, `largo_mario.c`...); o uso de
  cada um está no começo do arquivo e no `README.md`. Gravador: `node Gravador/testes/testar_nucleo.js`.
- **ISO:** `python3 Fonte/gerar_iso.py APPS/SMW/SMW.ELF "../ROM/Super Mario World (USA).zip"
  "../ELF OU ISO TESTE/SMWG_000.01.Super Mario World.iso"` (precisa de `pycdlib`).
- **Gravador:** `python3 Gravador/gerar_gravador.py "../ELF OU ISO TESTE/Gravador_SMW_PS2.html"`.
- **PCSX2 (vídeo/fluxo):** `sh testes/video_pcsx2/rodar_modos.sh <iso> <pasta nova> [modos]` e
  `python3 testes/video_pcsx2/analisar.py <pasta>`; `pcsx2_auto.py` (`--elf`, `--cartao`, `--audio`).
  Precisa de Xvfb, PCSX2 em `~/work/squashfs-root` e BIOS.
- **Versão nova e pacotes:** `#define SMW_VERSAO` em `Fonte/ps2/main.c`, `LEIA-ME.txt`, SHA-256 no
  `README.md`, depois `python3 Fonte/fazer_pacotes.py --simular` e sem `--simular` (publica em
  `ELF OU ISO TESTE` e `../Github`). Lista completa no LEIA-PRIMEIRO.
- **Bancada (PS2 real, desde 01/12/2026):** `bash testes/rodar_port_ps2.sh [segundos] [rótulo]
  ["botões"]` roda o ELF no PS2 da bancada pelo PS2LINK (`host:`), sem pendrive: pega a trava
  `/tmp/ps2_bancada.lock`, espera outro teste de bancada (ps2client ou script de outro port),
  liga o PS2 se não houver prova de ligado (controles lidos ou ping), abre o PS2LINK do Memory
  Card e desliga no fim pelas ferramentas do kit (`kit/ferramentas/bancada/abrir_ps2link_mc0.sh`,
  com a posição e o IP do `~/.config/retrogames/bancada.conf`, e `desligar_ps2.sh`, que só manda o
  off com prova de ligado), copia o ELF
  e a ROM para uma pasta em `/tmp` (apagada no fim), começa em 480p (a placa não mostra o 240p),
  tira fotos pela placa (`VINHETA=1`, `STICK=1`, `SOM=s`: abertura inteira, analógico e som da
  placa). `ELF=` escolhe o ELF (o das
  versões publicadas é o do ps2dev v2.0.0). Saída em `../ELF OU ISO TESTE/resultados_video/
  port_<data>_<rótulo>/` (fotos, `log.txt` com as linhas `SMW:` e o `SMW_LOG.TXT`). Aberto
  por `host:` o jogo não reinicia o IOP (`main.c`, `start_drivers`). Um teste por vez.
- **Modos de vídeo do teste (kit 0.17.0, v0.18):** `KIT_TESTE_VIDEO=0..3 make -C Fonte` faz o ELF de
  teste em `Fonte/build/teste_video_<n>/` (sem AJUSTES, sem confirmar, sem gravar o SMW.OPT; o 3 é o
  240p em 480i); `kit/ferramentas/bancada/matriz_video.sh -m "480p43 480p169 480i43 240p43" -- bash
  testes/bancada_video.sh` roda e confere os quatro (`ELFS=<pasta>` usa ELFs já compilados). O 240p
  por último: depois dele a captura pode ficar preta (relato do SOTN, 04/12/2026).
- **Revisão:** `~/PROJETOS/revisar.sh HEAD~1` → `revisoes/<data>-completa.md` e
  `.equipe/ULTIMA_REVISAO.md` (time de IAs, `~/PROJETOS/_EQUIPE/equipe.py`: ChatGPT + Gemini
  em 12/2026). Sem argumento revisa o que não foi commitado; para mandar um foco, chame
  `python3 ~/PROJETOS/_EQUIPE/equipe.py revisar --foco "..."` (o `revisar.sh` passa o 1º
  argumento como `--base`). Arquivo novo só entra no diff com `git add -N <arquivo>`.
- **Contagem para um desenho pelo GS:** `python3 testes/contar_linhas_gs.py "../ROM/Super Mario
  World (USA).zip"` (só mede; regras no começo do `testes/contar_linhas_gs.c`).
- **60 imagens por segundo (o padrão com o desenho pelo GS, desde a segunda leva de 12/2026):**
  `gs_desenho` no `main.c` escolhe `ritmo_proxima60` (60) ou `ritmo_proxima` (30, no EE) no
  `ritmo.c` (testes/ritmo.c simula). Os atalhos de teste L2+R2+L1/R1 saíram.
- **Desenho pelo GS (o padrão, 4:3 e 16:9):** `Fonte/engine/src/snes/ppu_gs.c` decide cada linha
  (`PpuGsLinhaVaiPeloGs`) e monta faixas, tiles, planos (modo 7 e mosaico, uma linha por vez com
  os registros dela) e OBJ; `Fonte/ps2/gs_ps2.c` é o alvo no GS (pacotes do GIF no contexto 2;
  Z e OBJ com 384 colunas; os planos e as CLUTs de 256 deles na VRAM da textura das telas, que a
  abertura também usa). Só liga com o motor de pé (`jogo_rodando`: na tela AJUSTES não há PPU).
  Qualquer mudança nisso: `python3 testes/gs_modelo.py "../ROM/Super Mario World (USA).zip"` e
  com `SMW_GS_LARGO=1` (0 linhas diferentes nas 235 salas nos dois; também com `--sanitizar
  --quadros 300`), o `testes/vram_declaracao.py` (check.sh) e a bancada com o medidor ("Medidor
  GS" no log).

## Ciclo de cada tarefa
1. Ler os arquivos envolvidos e o catálogo de erros.
2. Plano curto (até 5 itens), os 2 maiores riscos e o que está sendo assumido.
3. Mudança pequena e no lugar certo (`Fonte/ps2/`, `Fonte/engine/src/largo.c`/`ptbr*`,
   `Gravador/`, `testes/`).
4. Build sem warnings novos e os testes do que mexeu (`rodar_todos.py` no fim); o que for de
   vídeo/ritmo/save/hardware, também no console.
5. Commit (português, com as linhas de coautoria), `revisar.sh HEAD~1`, conferir cada
   achado (descartados com o motivo), pacotes se for versão nova.
6. Atualizar o LEIA-PRIMEIRO (e o catálogo, se foi erro) e reportar: o que mudou, onde foi
   testado (PC, PCSX2 ou console) e como conferir no console.

## Kit (ps2-port-kit) no Mario (v0.18, 04/12/2026)
`kit/` é a cópia da base `PORT RETROGAMES/PS2/ps2-port-kit` (`kit/ORIGEM.txt`); o `check.sh` confere com
`sincronizar.sh --conferir --sem-ps1 kit`. Base nova: `../../../ps2-port-kit/ferramentas/sincronizar.sh --sem-ps1 kit`
e commit da cópia. O Mario continua com a camada própria (`Fonte/ps2`; decisão de 02/12/2026, confirmada pelo
Guilherme em 04/12: as telas do Mario têm a fonte e a moeda do jogo, o cenário atrás e o círculo, que as do kit
não têm) e usa do kit: `kit/logo3d.h` + `src/logo3d.c` (vinheta), `kit/controle.h` (stick, só as funções
inline; o controle é o do `main.c`), `kit/teste_video.h`, `iop/audsrv` (o `audsrv.irx`, com o `confere_irx.py`),
`ferramentas/vram_orcamento.py` (`testes/vram_declaracao.py`) e `ferramentas/bancada/` (bancada). Pendências dos
estudos de SNES e do kit 0.17.0: feitas na v0.18 (`docs/PENDENCIAS_ESTUDOS_SNES.md`, `docs/PENDENCIAS_KIT.md`).

## Ferramentas comuns (03/12/2026)
Use o que está em "Ferramentas do time" no `PORT RETROGAMES/CLAUDE.md`: `rgforge` (PCSX2 e console com veredito), monitor do kit (`KIT_MARCA`, `rgmon.py`), PCSX2/DuckStation com MCP e as skills `rg-*`.
- **Monitor aqui:** ainda não ligado (o `kit/` já está no port desde a v0.18: `-DKIT_MONITOR` + os objetos do `KIT_MONITOR_OBJS` do `kit/kit.mk`, só em ELF de teste). O medidor próprio (LOGICA/DESENHO/ENVIO) continua valendo.
