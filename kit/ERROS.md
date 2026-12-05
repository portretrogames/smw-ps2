# Erros do ps2-port-kit (em aberto, corrigidos, armadilhas)

**Regra (Guilherme, 02/12/2026):** toda novidade ou erro do kit é registrado AQUI, na base,
no mesmo commit da mudança: novidade no `CHANGELOG.md`, erro neste arquivo (achado, causa,
correção, versão, onde foi testado). Depois, o resumo vai também para
`PORT RETROGAMES/PS2/Playstation 2/_ESTUDO/ESTUDO_KIT_PS2_PORT.md`, e a cópia nos ports é
atualizada com `ferramentas/sincronizar.sh`. Erro que é do jogo (e não do kit) fica no
catálogo do port (no Tekken: `INSTRUÇÕES IA/erros/CATALOGO-DE-ERROS.md`).

Onde foi testado: **host** (gcc no PC), **PCSX2**, **PS2** (console real). O PCSX2 não prova
o console.

## 1. Em aberto

| ID | Módulo | Problema | Situação |
|---|---|---|---|
| K13 | `ferramentas/criador` (`criar.js`, `montar_criador.py`, `modelo.html`) | O criador leva **um ELF só**. O SOTN entrega o `sotn.elf` comprimido (3,3 MB, boot rápido do pendrive) e, ao lado, o `sotn_dados.elf` sem compressão (16,5 MB), de onde relê o `.data` dos overlays. O `nucleo.js` já aceita `extras`, mas o `criar.js` e a página não têm como passar um arquivo do port. | Proposta do SOTN (04/12): `--extra ARQ` no `criar.js` e no `montar_criador.py` (embutido como o ELF), indo para a pasta APPS e a raiz da ISO. Até lá o SOTN usa o ELF sem compressão sozinho (`ferramentas/ps2_criador.sh`): funciona, a página fica com 21 MB e o boot do pendrive é mais lento. |
| K12 | `src/controle.c` (módulos X) | BIOS com `rom0:XSIO2MAN` e sem `rom0:XPADMAN`: o controle para em "XPADMAN falhou" (não dá para cair no `rom0:PADMAN` com o XSIO2MAN carregado). O RnRR antes usava um padman embutido como reserva. | Aberto, sem BIOS conhecida assim (03/12). Se aparecer: embutir o padman do PS2SDK como reserva só com `kit_controle_modulos_x`. |
| K11 | `src/monitor.c` + `iop/rgmon` | Travamento intermitente (1 em ~10 no PS2 real, 03/12) logo depois de o `rgmon.irx` carregar: o EE não chega ao "monitor: ativo" e a tela fica no PS2LINK. | Aberto, intermitente: o laço de diagnóstico com marcas `printf` por passo rodou 10/10 sem travar (03/12) — não reproduziu. Se voltar, rodar com as marcas para ver o passo. |
| K1 | `ps1/gs_render.c`, `ps1/gpu.c` | Pendências da extração (PLANO_KIT, etapa 2): leitura VRAM→CPU só pela sombra em RAM; render-to-texture em páginas de 4/8 bits; sprites espelhados (bits 12/13 do E1 ignorados no caminho do GS; o caminho em software trata); custo por polígono (RGBAQ repetido em cada vértice de polígono de cor única). | Aberto. O Tekken 3 não depende disso; outro jogo pode depender. |
| K2 | `ps1/io.c` | O contador dos timers usa a diferença de ciclos em 32 bits (33,8688 MHz): dá a volta a cada 126,8 s. Um timer livre, com IRQ em modo repetir, que fique mais que isso sem ser reescrito pode receber uma rajada de até 64 IRQs e saltar de fase. | Aberto. O Tekken rearma o timer 2 todo quadro (não sente). Revisão da equipe, 01/12. |
| K3 | `ps1/io.c` | Pulo de quadro do orçamento da GPU: decide pelo 1º comando do nó da OT e descarta o nó inteiro; um comando de estado (E1–E6) que venha depois de um desenho no mesmo nó se perde. | Aberto. Só age com o EE acima do orçamento. Revisão 01/12. |
| K4 | `ps1/io.c` | Pulo do redesenho igual (dedup): uma lista curta (< 200 nós) entre duas listas grandes iguais não invalida a referência; a geração da VRAM é guardada depois da lista (transferência dentro da própria lista). | Aberto, sem efeito visto no Tekken. Revisão 01/12. |
| K5 | `ps1/bios_hle.c` | `WaitEvent` de timer/VBlank sem tratador registrado (`SysEnqIntRP`/saída própria) nunca termina; ponteiros do jogo no scratchpad (0x1F800000) passados à BIOS (cartão, `GPU_cwp`) caem na RAM baixa pela máscara. | Aberto. O Tekken não chega lá. Revisão 01/12. |
| K6 | `ps1/mdec.c` | DMA1 cancelado deixa a saída pendente no MDEC; pedido maior que `SAIDA_MAX` perde macroblocos. | Aberto. Revisão 01/12. |
| K7 | `ps1/cdrom.c` | Espera bloqueante (`fileXioWaitAsync(FXIO_WAIT)`) sem prazo: se o IOP parar de responder, o laço fica preso. | Aberto. Revisão 01/12. |
| K8 | `iop/audsrv` | Desde o 0.3.4 até um bloco pode ficar retido na fila (toca silêncio até chegar o bloco inteiro): `audsrv_wait_audio` com tamanho perto da fila inteira pode não voltar. | Aberto. Tekken e SOTN não chamam `audsrv_wait_audio` (usam `audsrv_available`). Revisão 01/12. |
| K9 | `src/cartao.c` + cartão dos jogos | Cartão trocado no meio de uma gravação em etapas: o kit continua na mesma porta e pode gravar no cartão novo. | Aberto, raro. Vale para o Tekken e o SOTN. Revisão 01/12. |

## 2. Corrigidos

| ID | Versão | Módulo | Problema → correção | Testado |
|---|---|---|---|---|
| C14 | 0.14.0 | `src/trapacas.c` | K14: o `trapacas_aplica` só servia para a RAM do PS1 (ou a WRAM do SNES) num bloco contíguo; port nativo (SOTN, sotn-decomp em C) não tem onde escrever um `80097BA0 ...`. → `trapacas_aplica_cb(t, ler, escrever, ctx)` (o port traduz o endereço para a variável dele) e `trapacas_confere_cb` (a trapaça com algum endereço desconhecido sai inteira); o `trapacas_aplica(t, ram)` virou o caso da RAM contígua, com o mesmo resultado. | host (`ferramentas/testar_trapacas.c`), EE (compilado sem aviso) |
| C13 | 0.12.0 | `ferramentas/sincronizar.sh` | A base tinha `.equipe/` (revisão da equipe rodada nela) e o `sincronizar.sh --conferir` via diferença com a cópia de todos os ports: o `check.sh` de cada port falhava. `.equipe` e `revisoes` no `FORA`. | host (`--conferir` no Tekken, 03/12) |
| C12 | 0.7.0 | `exemplo/Makefile` | K10: o `kit.mk` entra antes do `all:` e a regra do `audsrv.irx` virava o alvo padrão; `make` sem alvo não gerava o ELF. `.DEFAULT_GOAL := all` (o `rgforge` já fazia `make all`). | host (rgforge novo + compilar, 03/12) |
| C1 | Tekken V61 → kit 0.5.0 | `ps1/gs_render.c` | O autoteste do boot passava 3000 polígonos aleatórios pelo cache de texturas de verdade e descartava a fila sem limpar o estado: fatias "enviadas" sem envio (acerto falso) e `blocos_textura` cheio, anulando a economia da limpeza de tela desde a V29. Estado zerado no fim do autoteste. | PS2 (Tekken V61, pendrive) |
| C2 | Tekken V61 → 0.5.0 | `ps1/bios_hle.c` | Laço da espera do quadro conferia IRQs a cada 256 desvios quando não havia música (até ~0,8 ms de atraso no passo seguinte): agora a cada 4. | PS2 |
| C3 | Tekken V61 → 0.5.0 | `ps1/video_gs.c` | Exibição desligada pelo jogo com o GS = última imagem parada; agora tela preta (também depois de vídeo de 24 bits). | só compilado; a tela preta não foi conferida no console |
| C4 | Tekken V61 → 0.5.0 | `ps1/som.c` | CD-DA reamostrava sem calcular o ganho (mudo antes do 1º XA). | só compilado (o CD-DA tocando não foi conferido de novo) |
| C5 | Tekken V61 → 0.5.0 | `ps1/io.c`, `ps1/cdrom.c`, `ps1/cartao_ps1.c` | Bits 11/12 dos timers em 16 bits; FIFO do CD lida em 16/32 bits; `fileXioRead` que falha não colhe resultado velho; antecipação descartada invalida a posição; limite da transferência do cartão sem estouro; `sync.l` da fila do GS com clobber "memory". | host + PS2 (jogo normal: boot, abertura, luta, save/load) |
| C6 | 0.3.4 (do SOTN) | `iop/audsrv` | Fila com menos de um bloco passava o cursor de leitura do de escrita (som velho, falas e música picotando). Toca silêncio sem andar o cursor; 4 bytes sempre livres. | PS2 (SOTN e Tekken V61) |
| C7 | 0.3.4 (do SOTN) | `src/cartao.c` | `kit_cartao_info()`: o jogo sabe se o cartão foi trocado e nunca grava a imagem de um cartão em outro. | PS2 (SOTN; Tekken V61: save/load) |
| C8 | Tekken V60 | `ps1/spu.c` | `#if` com nome não definido vale 0 sem aviso: o canal da SPU2 nunca ligava (sem efeitos e vozes). Camada PS1 compila com `-Werror=undef`. | PS2 |
| C9 | 0.3.3 | `src/cartao.c` | `mcRename` devolve -1 com o `rom0:MCSERV`: gravação segura por `~NOME` inteiro, apaga e grava `NOME`, apaga o `~`. | PS2 |
| C10 | 0.3.2 | `iop/audsrv/ps1spu.c` | Memória do PS1 na SPU2 com lixo no console (o PCSX2 zera): zerada no início. ENVX de voz recém-ligada lido como 0 (o IOP lê logo depois do KON). | PS2 |
| C11 | 0.2.1 | vários | Achados da revisão do SOTN: log que se perdia com o buffer cheio, `host:` reconhecido pelo `:`, prazos no reset do IOP e no bind do RPC, bloco do reamostrador que passava do fim da fila. | PCSX2 |

Detalhes de cada versão: `CHANGELOG.md`. Histórico anterior ao kit: catálogo de erros do Tekken 3.

## 3. Armadilhas (o PCSX2 perdoa, o console não)

- **Rede do PS2LINK tem poucos sockets livres** (0.7.0, PS2): o `rgmon.irx` com dois sockets não abria o
  segundo; ficou com um socket e uma linha (`select` de 50 ms).
- **`dma_channel_fast_waits` em mais de um canal trava** (03/12, demo do rg_vu1 no PS2): o
  `dma_wait_fast()` só volta quando TODOS os canais marcados terminaram. Marcar só o GIF.
- **Contadores de desempenho no PCSX2**: falhas de cache não contam (ficam 0); medir no console.

- Memória do GS e da SPU2 vêm com lixo no console (o PCSX2 zera): zerar no início.
- Arredondamento de UV em sprite no GS: amostrar no centro do texel.
- IRX/ELF desalinhado roda no PCSX2 e não no console.
- Teste que passa pelo caminho de verdade (autoteste) tem de devolver o estado ao terminar (C1).
- Número de desempenho só do console: no PCSX2 serve para comparar versões entre si.
