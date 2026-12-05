# Changelog — ps2-port-kit

## 0.22.0 — 04/12/2026 (qual PS2 está rodando; ideias das pesquisas de PS1/PS2/SNES)
Pedido do Guilherme: passar aos agentes o que as pesquisas de 04/12 acharam e melhorar o kit com isso.
- **`include/kit/console.h`** (novo, só cabeçalho): `kit_console_ler()` lê o `rom0:ROMVER` da BIOS e
  `kit_console_resumo()` dá a linha do log — "PS2: BIOS 2.20 E C 2006-09-05 (ROMVER …), IOP provavelmente PowerPC".
  Os PS2 Slim do SCPH-75000 em diante trocaram o IOP (o R3000A do PS1) por um PowerPC que o imita: som, CD e
  memory card podem mudar de tempo de um console para outro. Com o modelo no log fica fácil separar "erro do
  port" de "erro deste console". O tipo de IOP vem da versão da BIOS (2.20+) e é só **provável** (o PS2Ident
  confirma). `testes/console_pc.c` confere o texto no PC (com ASan/UBSan).
- Nada muda no build nem no ELF de quem não usa. Pendência em cada port: pôr a linha no log do começo.
- **Ideias anotadas para as próximas versões** (sem código ainda; estão em `ESTUDO_KIT_PS2_PORT.md`): vídeo do
  MDEC com a conversão de cor pelo IPU; mistura de cores do SNES no GS como no SNESticle (MIT); som e CD em
  streaming como nos jogos oficiais; MSU-1 opcional; depuração pela rede (ps2gdb) na bancada.

## 0.21.0 — 04/12/2026 (tema de cada jogo nas telas comuns)
Pedido do Guilherme: as telas antes do jogo (AJUSTES, teste do vídeo, trapaças, carregando, erro, o título e a
tela de apoio com o QR) com a cara de cada jogo, como no Super Mario World (cena do jogo atrás, caixas no estilo
das mensagens do jogo, a fonte do jogo, a moeda girando).
- **`include/kit/tema.h`** (novo): `KitTema` com as cores, o estilo das caixas (`KIT_CAIXA_LINHA` ou
  `KIT_CAIXA_DUPLA`, opacidade), moldura sim/não, títulos com contorno, e três ganchos do port: `fundo()` (a cena
  do jogo, escurecida pelo kit), `letra()` (a fonte do jogo, até 16 x 16, com cair na do PS2SDK onde faltar) e um
  ícone animado ao lado da linha marcada. `kit_tema_padrao()` dá as cores de sempre; `kit_tema()` passa a valer;
  `kit_tema_iris()` é a transição em círculo do Mario. A vinheta da Retrogames continua igual (com o fundo do jogo
  atrás só com `vinheta_com_fundo`).
- `ajustes.c` e `abertura.c` desenham pelo tema. **Sem `kit_tema()`, as telas saem ponto por ponto iguais às de
  antes** (`testes/telas_pc.c`: 22 telas, mesmo hash antes e depois).
- Nada muda no build dos ports: o desenho do tema (`src/tema_desenho.h`) entra no `kit_ajustes.o`, porque o
  Makefile do Tekken, o CMake do SOTN e o script do RnRR listam os arquivos do kit um a um.
- Arte do jogo só a dos arquivos do jogador, lida na hora; nunca no repositório nem no pacote.
- Revisão (ChatGPT + Gemini): a vinheta (marca da Retrogames) fica sempre na fonte do PS2SDK; ícone inválido
  zera as medidas; `letra_espaco` de 0 a 8; só C3 80..BF vira Latin-1 para a fonte do jogo; título com fundo que
  desistiu no meio volta ao preto.
- Fica com cada port (pendência em `docs/PENDENCIAS_KIT.md`): tirar a cena, a fonte e o ícone do jogo, os efeitos
  sonoros do jogo nos menus e a transição entre as telas.

## 0.20.0 — 04/12/2026 (AJUSTES: idioma só das telas; textos para os ports de PS1)
Pedido do Guilherme: a tela AJUSTES no SOTN, que ainda não tem tradução.
- **`KitAjustesJogo.idioma_so_telas`** (campo novo no fim; 0 = como antes): 1 = a linha Idioma diz "Telas do port em
  português/inglês" e "O jogo ainda é em inglês." no lugar de "Jogo e menus em ...". Quem inicia a struct na ordem
  com 4 valores continua igual (o 5º fica 0), mas com `-Wextra` o gcc avisa `missing initializer`: ponha `, 0`.
- Textos: o 240p dizia "O mais nítido, igual ao SNES." também nos ports de PS1 → "como no original." /
  "like the original."; "16:9: faixas pretas dos lados." passava da caixa do painel → "16:9: com faixas pretas." /
  "16:9: black side bars.".
- Testado no PC (as quatro telas em PPM, com a fonte msx): os textos cabem na caixa.

## 0.19.0 — 04/12/2026 (kit/ps1 conferido contra um PS1 de verdade: ps1-tests)
Pedido do Guilherme: a mesma conferência do SNES para o PS1. A referência são resultados gravados num console pelo
ps1-tests (github.com/JaCzekanski/ps1-tests, MIT). Relatório: `Playstation 2/_ESTUDO/estudos/teste-ps1-tests-2026-12-04.md`.
- **`ps1/testes/`** (novo, só PC; vai com a camada `ps1/`): `roda_testes_ps1.sh` baixa o ps1-tests e os cabeçalhos
  da PSn00bSDK (MPL, só tipos/macros) na pasta de trabalho e roda: `gte_fuzz_kit.c` (1100 comandos do GTE gravados
  num console), `mdec_kit.c` + `compara_mdec.py` (blocos 4/8 bits e quadro 15/24 bits), `gpu_pc/` (os 11 testes
  `gpu/` com foto da VRAM do console, rodados no desenho em software do `gpu.c` por um shim das funções da PSn00bSDK).
- Resultado: **GTE 1100/1100 igual ao console** (caminho rápido e completo). MDEC: dois desvios — o bloco não acabava
  no coeficiente 63 sem FE00h e o 15 bits cortava em vez de arredondar; nenhum aparece nos vídeos da Sony. GPU em
  software: perto do console (a maior parte 1 degrau de cor; semitransparência B/2+F/2 dá 30 onde o console dá 31).
- **`mdec.c`:** duas opções novas, **desligadas** (o ELF não muda): `-DKIT_MDEC_FIM_63` (o bloco acaba no coeficiente
  63, como o console) e `-DKIT_MDEC_ARREDONDA` (8 → 5 bits arredondando). Com as duas, o quadro de teste de 15 bits
  fica 94% igual ao console e nunca mais que 1 degrau. Desligadas porque o `tests/mdec_test.c` do Tekken compara com o
  jeito antigo: o agente do Tekken liga, acerta o teste e confere na bancada.
- Revisão (ChatGPT + Gemini): nome de teste validado no `roda_gpu.sh` (vai para um `rm -rf`), teste
  que não pinta nada, log do GTE sem casos e tabela/saída do MDEC de tamanho errado agora falham em vez de passar
  calados; `GetTimInfo` do shim aponta para o próprio TIM (como a PSn00bSDK); `w*h` ímpar no shim.
- Testado no PC: a suíte inteira (GTE, MDEC com e sem as opções, 11 testes de GPU); o `mdec_test` do Tekken com o
  `mdec.c` novo (opções desligadas) passa; a conferência do GTE pega um bit trocado de propósito.

## 0.18.0 — 04/12/2026 (logo 3D mais suave)
Pedido do Guilherme: deixar a logomarca 3D da abertura mais suave. A função e a animação são as mesmas
(`kit_logo3d_desenha`, `kit_logo3d_animacao`): nenhum port muda código, só sincroniza.
- **Beira arredondada (chanfro):** a borda das letras, do "play" e do contorno do controle virou um quarto de
  círculo de 2,6 texels, com luz própria e brilho especular (Blinn, e^32) que corre pela beira ao girar. A
  inclinação vem da distância até a borda (medida na imagem 2x, sem scipy), quantizada em 16 direções x 3
  inclinações; o .c faz uma tabela de cores (49 classes x 16 cores) uma vez por quadro, nada de luz por pixel.
- **Borda sem serrilhado:** a face lê a textura em bilinear (4 texels, alfa e cor pesados pelo alfa) só onde há
  borda; no miolo (4 texels cheios) continua o texel mais perto e no vazio (4 texels vazios) pula o pixel —
  marcas que o gerador grava em cada texel. A lateral pega a normal do chanfro (mais lisa) e também brilha.
- **Lateral mais barata:** cada texel de borda é um segmento reto na tela da frente às costas (2 divisões por
  coluna e um ponto por pixel do segmento), no lugar de até 48 pontos projetados um a um. `/15` da mistura virou
  `* 4370 >> 16` (igual para 0..3825) e `65536 / n` virou tabela: divisão inteira no EE custa ~37 ciclos.
- **Dados, formato 2:** `logo3d_tex` de 16 bits (alfa, cor, chanfro, vazio, miolo) e `logo3d_chanfro[]`; o .c
  recusa o `logo3d_dados.h` antigo (`#error`). `previa_vinheta.gif` refeito.
- **Medido no PS2** (bancada, `rgforge console`, os 300 quadros da animação, EE, 320 x 224, largura 240), na
  mesma hora e com o mesmo teste: antes 8,1 ms/quadro em média e pior 15,1 ms (q = 48, lateral girando);
  agora **10,1 ms em média e pior 11,5 ms** (q = 56). O pior quadro, que é o que pode estourar os 16,7 ms, caiu
  3,6 ms; o quadro parado subiu de ~7,5 para ~10 ms (a borda bilinear e a textura em 16 bits).
- **Revisão (ChatGPT + Gemini, 2 rodadas):** corrigidos — o engrossamento de 1 pixel do gerador deixava pixel
  preto na borda (agora pega a cor do vizinho); a tabela `65536 / n` perdia até 6% no branco (agora `2^20 / n`
  com a soma `>> 4`); `w * h` podia estourar o int (agora `w > MAX / h`, mais `px` nulo e posição/tamanho
  limitados, o que também segura o 16.16 da lateral); quase de perfil, um trecho da face com uma ponta além do
  horizonte do plano ia inteiro fora (agora só vai pelo caminho rápido com 0 < w < 8 nas duas pontas, o que
  segura o 16.16, e o resto vai pixel a pixel, fora de linha); o gerador agora aceita logo encostada na
  margem, recusa imagem sem logo e completa paleta com menos de 16 cores; `_Static_assert` só com inteiros
  (`KIT_LOGO3D_PROPORCAO_X10000`). Descartado: interpolar 1/w na lateral (a diferença de profundidade entre as
  pontas é ~2,5% e o erro do w linear fica em ~0,02%, menor que qualquer distância entre superfícies da logo).
- **Achado no EE (fica de lição):** a mesma conta do pixel como função `static inline` chamada em dois
  lugares deixou o quadro parado 2,5 ms mais lento (12,2 ms); com `always_inline` 11,3; o certo foi deixar o
  laço quente como estava e pôr o caminho raro numa função `noinline` à parte. Mexer no laço quente do EE
  sempre se mede na bancada: no PC a diferença não aparece.
- Testado no PC: sem aviso com `-std=c11 -pedantic -Wall -Wextra -Wdouble-promotion -Wfloat-conversion`; a
  prévia antes e depois conferida quadro a quadro; o caminho lento não roda em nenhum quadro da animação
  (contado no PC); o gerador dá o mesmo `logo3d_dados.h` no container e no PC do Guilherme.

## 0.17.0 — 04/12/2026 (modos de vídeo padrão dos testes na bancada)
Decisão do Guilherme, para todos os ports: o teste na bancada roda em **480p 4:3, 480p 16:9 e 240p 4:3**.
A captura UGREEN da bancada não sincroniza 240p (catálogo de erros do RnRR), então o 240p é conferido **só pelo
log**, e o **480i 4:3** fica só para fotografar o que o 240p desenha (mesmo tempo de quadro, 224 linhas).
- **`kit/teste_video.h`** (novo): `-DKIT_TESTE_VIDEO=<n>` só no ELF de teste (0 = 480p 4:3, 1 = 480p 16:9,
  2 = 240p 4:3, 3 = 480i 4:3; outro número não compila). `kit_teste_video(&video, &tela, &entrelacado)` troca as
  escolhas salvas pelo modo do teste e devolve 1 (o port não confirma nem grava os ajustes); sem a definição
  devolve 0, não mexe nas escolhas e só zera `entrelacado` (ELF de verdade igual). `kit_teste_video_nome()` para o log.
- **`ferramentas/bancada/matriz_video.sh [-m modos] -- <comando do port>`** (novo): roda o teste do port uma vez
  por modo, com `KIT_TESTE_VIDEO`, `KIT_TESTE_VIDEO_NOME` e `KIT_SEM_FOTO=1` no 240p no ambiente, e mostra a
  tabela (sai com 1 se algum modo falhou).
- Cada port liga isso no ELF de teste e no script de bancada dele (agente de cada port; ver a documentação de
  cada port). Nenhum ELF de verdade muda.
- Testado no PC: `testes/teste_video_pc.c` sem a definição e com os 4 modos (ASan/UBSan, `-Werror`), o 5º modo
  não compila; o header compila no gcc do EE; `matriz_video.sh` com um comando de mentira (variáveis, resumo,
  saída 1 com um modo falhando, modo desconhecido recusado).
- Revisão (ChatGPT + Gemini): `matriz_video.sh` executável, lista de modos vazia e `-m` sem argumento recusados;
  `_Static_assert` (`static_assert` em C++) pega `-DKIT_TESTE_VIDEO=<nome de enum>` (o `#if` lia como 0); textos
  acertados. O header compila em C e C++ (gcc do PC e do EE).

## 0.16.0 — 04/12/2026 (estudos de SNES: suíte de testes de vídeo e som, VRAM conferida no build)
Pedido do Guilherme: montar no kit o que os estudos de SNES deram e deixar os ajustes de cada port na documentação
dele, para o agente de cada port fazer a sua parte. Nada aqui muda um ELF: são ferramentas de PC.
- **`snes/testes/`** (novo, só ports de SNES): `preparar.sh <engine/src do Mario>` monta a pasta de trabalho
  (`$SNES_TESTES`, fora dos repositórios) com uma cópia do `snes/` do Mario com ganchos de teste
  (`prepara_fonte.py`), baixa as referências (ROMs de teste undisbeliever e gilyon; `SPC_DSP`/`Snes_Spc` do blargg,
  LGPL, só para medir) e compila os programas. **Vídeo:** Mesen 2 sem janela como referência
  (`video/mesen_foto.sh`, 0,7 s por ROM), `roda_rom` (PPU nova e antiga do Mario), `roda_todas.sh` (109 ROMs em
  ~3,5 min). **Som:** `som/roda_teste_som.sh <rom do SMW>` (~1 min) compara o caminho do port (player C +
  `dsp.c`) com o driver de som original da ROM no `Snes_Spc`, e cenários sintéticos do `dsp.c` com o `SPC_DSP`;
  com e sem a correção proposta do KON (`-DCORRIGE_KON`). Os 64 bytes do IPL saem do `apu.c` da cópia, não ficam
  no kit; ROM nunca entra.
- **`ferramentas/vram_orcamento.py <declaração.py>`** (novo, qualquer port): modelo do gsKit (tela em páginas de
  64x32/64x64, textura em blocos de 256 bytes) que confere, no PC, se cada modo de vídeo cabe nos 4 MB do GS e se
  o medido na bancada bate com o modelo; sai com 1 se não. Exemplo: `ferramentas/vram_exemplo_rnrr.py` (os 4
  modos medidos do RnRR batem byte a byte).
- Achados que ficaram para os ports (cada agente faz a sua parte; ver a documentação de cada port):
  `dsp.c` do Mario com o KON sem zerar a fase (duas vozes na mesma nota se cancelam: −22 dB); a PPU nova do Mario
  só desenha modo 1 e modo 7 simples; o núcleo do Mario erra `ADDW` (flag H), o wrap da página direta no modo
  emulação e trava no `BRK`; nesse núcleo o relógio da APU fica errado (32 ciclos forçados por acesso às portas).
- Testado no PC: `preparar.sh` numa pasta nova e de novo por cima (os ganchos não repetem); `roda_teste_som.sh`
  com os mesmos números do estudo; `roda_rom` + `mesen_foto.sh` no `cputest-basic`; `vram_orcamento.py` com o
  exemplo do RnRR.
- Revisão (ChatGPT + Gemini): caminhos com espaço e `SNES_TESTES` relativo (`realpath`); referência baixada pela
  metade não conta como pronta (undisbeliever sem ROMs, gilyon só sai do temporário se descompactou);
  `prepara_fonte.py` para com mensagem se o fonte do Mario mudar (sem `assert`); `mesen_foto.sh` apaga a foto
  antiga antes e não deixa o caminho quebrar o Lua; `roda_todas.sh` aceita ROM com espaço no nome;
  `vram_orcamento.py` recusa tamanho negativo e declaração sem modos (e avisa que a declaração é código do port);
  `replay_blargg` com atraso negativo, `roda_rom` com ROM curta, `dsp_sintetico`/`toca_smw` com argumentos e
  ROM conferidos. Suíte inteira de novo: mesmos números (som), 109 ROMs em 3 min 21 s (vídeo).

## 0.15.0 — 04/12/2026 (ideias do zelda3-ps2, testadas no RnRR)
Pedido do Guilherme: estudar o port do Zelda (github.com/gogeta456/zelda3-ps2, MIT) e trazer o que serve; antes, um
teste com tudo num port (RnRR, branch `teste/zelda3-ideias`; relatório em
`Playstation 2/_ESTUDO/estudos/teste-zelda3-no-rnrr-2026-12-04.md`).
- **`kit/fila_som.h`** (novo): a regra da fila circular de um audsrv — uma palavra sempre vaga (cheia ≠ vazia sem
  marca "vazio"), o leitor só anda com um bloco inteiro. No RnRR substituiu a marca `vazio` com som e ritmo iguais.
  Base para o audsrv único do kit (item A); nenhum port muda sozinho.
- **`kit/controle.h`:** `kit_controle_stick_8dir(e, estado, entra, sai)` — stick como direcional de 8 direções, zona
  morta redonda com histerese e setores iguais de 45°; `kit_controle_cancela_opostos(m)` — Esquerda+Direita (ou
  Cima+Baixo) juntas se cancelam. O `kit_controle_stick_direcional` antigo continua igual.
- **`kit_cartao`:** cada arquivo gravado é relido e comparado antes de apagar a outra cópia (`~NOME` antes de apagar
  `NOME`; `NOME` antes de apagar `~NOME`); se não confere, `kit_cartao_resultado()` dá `KIT_CARTAO_NAO_CONFERE`
  (-100) e a outra cópia fica. Muda o comportamento de todos os ports que gravam pelo kit (só mais seguro).
- **`testes/`** (novo): `teste_pc.c` (fila e stick, ASan/UBSan/alinhamento), `cartao_ps2/` e `stick_ps2/` (ELFs da
  bancada). `sincronizar.sh` não leva os builds deles.
- Testado: PC (`testes/teste_pc.c`: 2 milhões de passos na fila, stick em volta do círculo); PS2 da bancada:
  `teste_cartao` (4 gravações relidas iguais, mesmo tempo da 0.14.0), `teste_stick` (direções, zona e histerese com o
  ps2bot) e o RnRR inteiro com a fila e o stick (59,6 quadros/s, igual à base).
- Revisão (ChatGPT + Gemini): a cópia que não confere agora é **apagada** (etapa `APAGA_RUIM`) — um `NOME` ruim
  que ficasse seria lido no lugar do `~NOME` bom; o buffer é trocado antes da releitura (arquivo de um pedaço não
  passa por igual sem ler); no stick, raios presos em 1..127 e `sai <= entra` (sai 0 nunca soltava). O
  `teste_cartao` força a releitura errada (`-DKIT_CARTAO_TESTE`): `~NOME` ruim apagado com o `NOME` antigo intacto;
  `NOME` ruim apagado com o `~NOME` novo pronto; recuperação direta. Tudo passou no PS2 da bancada.
- 2ª rodada da revisão: gravação que falha pela metade (arquivo aberto) também apaga o arquivo criado; pedido de
  apagar recusado tenta de novo até 10 quadros (e mesmo sem conseguir fechar); a releitura começa com o complemento
  do esperado byte a byte; recusa do mcOpen da releitura também apaga; stick entra com `>=` (com 127, Direita e
  Baixo puros entram). PC e `teste_cartao` no PS2 passaram de novo.
- 3ª rodada: antes de apagar a cópia ruim, `VE_CARTAO` confere (mcGetInfo) que o cartão é o mesmo — trocado ou
  tirado no meio, nada é apagado (o arquivo de mesmo nome no outro cartão pode ser bom); `FECHAR` recusado 10 vezes
  também apaga o arquivo sem conferir; recusas zeradas em cada etapa nova. `teste_cartao` no PS2: OK.

## 0.14.0 — 04/12/2026 (trapaças em port nativo, K14)
- **`kit/trapacas.h`:** `trapacas_aplica_cb(t, ler, escrever, ctx)` aplica as trapaças por funções do port, que
  traduzem o endereço do código (PS1 0–0x1FFFFF, SNES 0–0x1FFFF) para a variável dele: serve para port nativo, sem
  a RAM do console num bloco só (o SOTN é o primeiro). `trapacas_confere_cb(t, conhece, ctx)` tira inteira a
  trapaça com algum endereço que o port não sabe ler (condições) ou escrever (80/30); ela fica inválida na lista. Condição D0/D1/E0/E1 que o port não sabe ler pula o
  código seguinte. O `trapacas_aplica(t, ram)` de sempre virou o caso da RAM contígua (mesmo resultado; Tekken,
  Mario e RnRR não mudam nada).
- **`ferramentas/testar_trapacas.c`:** teste no PC (RAM contígua, port nativo, conferência, SNES).
- Testado: host (gcc, o teste novo) e EE (compilado sem aviso); no SOTN, ver o LEIA-PRIMEIRO de lá.

## 0.13.3 — 03/12/2026 (2ª rodada da revisão do criador)
- `nucleo.js`: `elf`, `title.cfg` e `leia_me` com nomes diferentes; nomes repetidos conferidos em cada destino (pasta
  APPS e raiz da ISO), não juntos; o campo de sistema do PVD também só em ASCII.
- `criar.js`: temporário curto na mesma pasta (nome longo passava de 255 bytes); `--data` só no formato
  `AAAA-MM-DDTHH:MM[:SS][Z|±HH:MM]` e dia que não existe é erro. Não rode dois `criar.js` na mesma pasta ao mesmo tempo.
- `montar_criador.py`: `elf`/`leia_me` com a mesma regra do `nomeSimples`.
- `sincronizar.sh`: `revisoes/` e `.equipe/` sem commit na base não marcam a cópia como `+mudanças`.
- Testado: host (`testar.js`, com a data do PVD em UTC e os casos novos) e Tekken (`make test`, build).

## 0.13.2 — 03/12/2026 (revisão da equipe do criador)
- `nucleo.js`: nomes de arquivo do `jogo.js` e do `criador.json` têm de ser simples (sem pasta, `..` ou letra que o
  FAT32 recusa) e não podem repetir (sem diferenciar maiúsculas); o limite de 4 GB do ZIP conta o diretório
  central, e o erro diz o que fazer; textos do PVD da ISO só em ASCII.
- `criar.js`: temporário com nome único (duas execuções no mesmo destino); `--data` inválida é erro e aceita `Z`
  (UTC); pede o Node 20+ (`fs.openAsBlob`) com mensagem.
- `modelo.html`: o `id` do `showDirectoryPicker` fica dentro de 32 letras. `montar_criador.py` valida `pasta`,
  `iso_nome` e `elf`. `ps2_cdrom_caminho` recusa variante negativa.
- Testado: host (`testar.js` com os casos novos) e Tekken (`make test`; `make iso` duas vezes com a mesma data = a
  mesma ISO; a ISO no PCSX2 como disco; página no Chrome sem janela).

## 0.13.1 — 03/12/2026
- `ps2_cdrom_caminho` virou `static inline` no `ps1/cdrom.h`: o `som.c` usava e o teste do som do Tekken (que liga
  só o `som.c`) não achava a função. Sem mudança no que faz. Testado: Tekken `make test` e build.

## 0.13.0 — 03/12/2026 (criador comum: pasta APPS e ISO para o OPL)
Pedido do Guilherme: o criador da ISO e do ELF com as pastas APPS igual em todos os ports.
- **`ferramentas/criador/`** (ver o README de lá): `nucleo.js` (CRC32, ZIP e ISO9660 em Blob de fatias — os
  arquivos grandes do jogo não são lidos inteiros —, `arquivosParaGravar` nos modos `app`, `iso` e `dois`),
  `modelo.html` (a página do jogador: escolher a cópia, formato, gravar no pendrive ou baixar ZIP/ISO),
  `montar_criador.py` (um HTML só, com o ELF e o LEIA-ME), `criar.js` (o mesmo no PC, para os agentes e o
  `make pacote`) e `testar.js`. O port dá o `criador.json` (nomes, pasta, ID da ISO) e o `jogo.js` (reconhece e
  confere a cópia). Veio do Criador do Tekken 3 e do Gravador do Mario (ISO como a do pycdlib, testada no OPL).
- **`ps1/cdrom.c`, `ps1/som.c`:** com a pasta no disco (`cdrom...`, o ELF rodando de dentro da ISO), também
  tentam `NOME;1` (`ps2_cdrom_caminho`, `cdrom.h`).
- Testado: host (`testar.js`: pasta, ISO lida de volta e pelo pycdlib, ZIP pelo zipfile, criar.js com a mesma
  data = ISO igual byte a byte, HTML montado); Tekken V62: `make iso` com o disco de verdade (662 MB) e a ISO
  rodando no PCSX2 como disco (`rgforge pc arquivo.iso`) até o vídeo de abertura; a página no Chrome sem janela
  com o disco de verdade (os três modos, sem erro de JS). No console pelo OPL: falta (a ISO não passa pelo
  copiador da bancada).

## 0.12.1 — 03/12/2026 (revisão da equipe do 0.12.0)
- `ps1/exe.c`: o nome do `BOOT` do SYSTEM.CNF é comparado sem diferenciar maiúsculas (um `slus_004.02` em
  minúsculas não achava o arquivo na ISO, que guarda em maiúsculas).
- `ferramentas/comprimir_elf.sh`: recusa saída igual à entrada (o ELF com as seções originais se perdia).
- `ferramentas/gerar_icone.py`: título longo e `--nome` fora do ASCII viram erro com mensagem (antes: `assert`,
  que o `python3 -O` pula, e o nome era cortado pelo número de letras, não de bytes). Ícone do Tekken igual.
- `src/ajustes.c`: `kit_ajustes_erro` aceita `linhas` NULL.
- Descartados (não são erros nos usos de hoje): `ps2_cod_registrar` a cada carga sem liberar a
  cópia anterior e leitura curta que já escreveu parte da RAM — o EXE é carregado uma vez por boot e, se falhar,
  o port mostra a tela de erro e sai; um carregamento bom depois reescreve a faixa inteira.
- Testado: host (gerar_icone igual; saída = entrada recusada) e Tekken (build, `make test`, PCSX2).

## 0.12.0 — 03/12/2026 (o que o Tekken 3 tinha de genérico vem para a base)
Da verificação do Tekken 3 com as ferramentas novas (`_ESTUDO/estudos/desembaracar/tekken3-2026-12-03.md`).
- **`ps1/exe.c` + `ps1/exe.h`:** carregador do PS-X EXE que estava no `main.c` do Tekken:
  `ps1_exe_carregar_arquivo` (arquivo solto), `ps1_exe_carregar_do_disco` (ISO9660 da faixa 1: `BOOT` do
  `SYSTEM.CNF`, pastas, corpo a partir do 2º setor; `padrao` se não tiver SYSTEM.CNF) e
  `ps1_exe_registradores` (pc, gp, sp/fp como a BIOS deixa). Cabeçalho conferido num lugar só (assinatura,
  cabe na RAM, cabe no arquivo). Mesmo comportamento do Tekken V61.
- **`ps1/jogo_ganchos.h`:** a lista do que a camada PS1 chama e o port fornece (despacho, nativas de
  overlay, cartão), com quem fornece no Tekken. `interp.c` e `video_gs.c` incluem ele em vez de `extern`
  soltos; o compilador confere o protótipo nos dois lados. `ps1/README.md` lista tudo.
- **`kit_ajustes_erro` / `kit_ajustes_erro_disco`** (`kit/ajustes.h`): tela "JOGO NÃO ENCONTRADO" igual em
  todos os ports (onde pôr o arquivo, nome esperado, uma linha de detalhe; PT/EN). Antes o Tekken voltava ao
  navegador sem dizer nada.
- **`ferramentas/comprimir_elf.sh`:** o compressor do ELF (ps2-packer lzma, stub compilado do fonte) que o
  Tekken, o SOTN e o Digimon tinham copiado. Cache em `~/.cache/ps2-port-kit/` (usa o antigo do SOTN se já
  existir). Uso: `bash ../kit/ferramentas/comprimir_elf.sh entrada.elf saida.elf`.
- **`ferramentas/gerar_icone.py`:** o ícone 3D do save no Memory Card do PS2 (Tekken e Digimon tinham
  cópias), agora com rótulo, título, nome e prefixo pela linha de comando. Com os valores de cada port os
  dados saem iguais byte a byte (só muda a 1ª linha do comentário).
- **`sincronizar.sh`:** `.equipe/` e `revisoes/` (resultado do `revisar.sh` rodado na base) ficam fora da
  cópia: com eles o `--conferir` falhava em todos os ports (ERROS C13).
- `src/abertura.c`: dois avisos de sinal (`-Wsign-compare`) que impediam compilar no PC com `-Werror`
  (teste das telas do Tekken). Sem mudança no que faz.
- Testado: host (Tekken: `make test` com as telas do kit, abertura, erro e trapaças PS1), PCSX2 (Tekken V62:
  abertura → vídeo; sem o disco → tela de erro; com TRAPACAS.TXT → lista) e PS2 real pelo pendrive (Tekken V62
  comprimido por `ferramentas/comprimir_elf.sh`: abertura do kit, jogo, luta Xiaoyu x Jin).

## 0.11.0 — 03/12/2026 (telas iguais em todos os ports)
Pedido do Guilherme: abertura (com a logomarca 3D no lugar do cubo e o QR code), AJUSTES e trapaças iguais em
todos os ports. Antes só a camada SNES tinha (RnRR); o Tekken 3, o Yu-Gi-Oh e o Mario têm cópias próprias, e o
SOTN e o Digimon não têm.
- **`kit/abertura.h` + `src/abertura.c`** (base, para qualquer port): `kit_abertura(&KitAbertura)` faz a vinheta
  (partículas + logo 3D + "MANUTENCAO . COMPRA . VENDA" + "Patos de Minas - MG" + "apresenta"), o título do port e
  a tela "Apoie o projeto" com o QR do Pix (`src/abertura_qr.h`, que era `snes/abertura/intro_qr.h`). O port só dá
  `mostra(quadro 320 x 224, brilho)` (gsKit, GS próprio...), `botoes()` (START/X) e o som (`som_livre`,
  `som_manda`, taxa). Mesmas cenas, tempos e textos da camada SNES. `snes/abertura/intro.c` virou a ligação com o
  gsKit/libpad/audsrv (as funções `ksnes_*` continuam iguais para o RnRR).
- **`kit/ajustes.h` + `src/ajustes.c`** (era `snes/ajustes/formato.c`): `kit_ajustes`, `kit_ajustes_carregando`,
  `kit_ajustes_confirma`, `kit_ajustes_trapacas`, com `kit_ajustes_jogo(&KitAjustesJogo)` para o título, as
  pastas e `sem_16_9` (jogo só 4:3: linha Tela fixa, "Este jogo é só 4:3."). `snes/ajustes/formato.{c,h}` ficam
  com os nomes antigos (`formato_*`) e os valores do `jogo_snes.h`. Tela AJUSTES **idêntica pixel a pixel** à 0.9.6
  (renderizada no PC, 240p e 480p).
- **`kit/trapacas.h` + `src/trapacas.c`** (era `snes/trapacas.c`): ganhou o GameShark do PS1 (do Yu-Gi-Oh: 80, 30,
  D0, D1, E0, E1; RAM de 2 MB) com `kit_trapacas_le(t, KIT_TRAP_PS1, ...)`; `trapacas_le` continua no formato do
  SNES. TRAPACAS.LIG nos dois formatos. Testado no PC (ler, ligar, aplicar, condicionais, gravar e religar).
- **`kit/desenho.h`** (era `snes/desenho.h`; o de snes/ guarda os nomes `KSNES_*`).
- `kit.mk`: `KIT_TELAS_OBJS` (abertura, ajustes, trapaças, logo 3D) — opcional, com `-ldebug`. A logo 3D saiu do
  `KIT_OBJS` (300 KB de z-buffer na .bss só para quem usa a abertura).
- RnRR: o `compilar_port_ps2.sh` precisa de `src/abertura.c src/ajustes.c src/trapacas.c src/logo3d.c` no
  `KIT_FONTES` (feito na sincronização). PS2 real (RnRR, `host:`): abertura começou e terminou; a foto não sai
  (a UGREEN não pega o 240p deste jogo), quadros conferidos no PC.

## 0.10.0 — 03/12/2026 (logomarca 3D na abertura)
- **`kit/logo3d.h` + `src/logo3d.c`:** a logomarca da Retrogames (controle + "play" vermelho + RETRO GAMES)
  extrudada em 3D, com lateral iluminada, desenhada pela CPU no canvas 0x00RRGGBB das aberturas. Substitui o
  cubo dourado da vinheta. `kit_logo3d_desenha(px, w, h, cx, cy, largura, altura, ay, ax, nivel)` e
  `kit_logo3d_animacao(q, &ay, &ax)` (entra com duas voltas freando, para de frente em 90 quadros e balança de
  leve). Frente/costas por mapeamento inverso (uma divisão por pixel), lateral pelos texels de borda, z-buffer
  estático (`KIT_LOGO3D_MAX_PX` = 320 x 240 floats, 300 KB na .bss). Só float, sem malloc, sem double
  (conferido com `-Wdouble-promotion`).
- **Dados:** `src/logo3d_dados.h` é GERADO por `ferramentas/logo3d/gerar_logo3d.py` a partir de
  `ferramentas/logo3d/logo loja retrogames.jpg` (256 x 83 texels, 16 cores, 2134 texels de borda). A linha
  "MANUTENÇÃO . COMPRA . VENDA" fica fora da peça 3D (fina demais) e vira texto na abertura.
  `ferramentas/logo3d/previa.c` gera no PC os quadros da vinheta (para ver sem o console).
- **`snes/abertura/intro.c`:** cubo (e `glow_line`) saem; entra a logo 3D. O texto grande "RETROGAMES" saiu
  (o nome já está na logo); no lugar, "MANUTENCAO . COMPRA . VENDA" em y = 138, e o brilho (`sweep`) passa pela
  logo depois que ela para. "Patos de Minas - MG" e "apresenta" continuam.
- `kit.mk`: `kit_logo3d.o` no `KIT_OBJS`; a regra `kit_%.o` passa a depender também de `src/*.h` (regra de
  padrão: não vira alvo padrão de quem inclui o `kit.mk` antes do `all`).
- **Ports que listam os fontes do kit à mão** (RnRR pelo `compilar_port_ps2.sh`, SOTN pelo patch do psyz):
  somar `kit/src/logo3d.c` (e `-I kit/src` não é preciso: o .c inclui o `logo3d_dados.h` ao lado dele).
- **Ports de PS1 com abertura própria** (Tekken 3 `ps2/runtime/abertura.c`, Yu-Gi-Oh, SOTN): trocar a chamada
  `cubo(...)` por `kit_logo3d_animacao` + `kit_logo3d_desenha` (Tekken: canvas 256 x 224 com pixel largo, usar
  largura ~200 \* 0,8 e `V_CY`).
- Testado no PC (prévia, 0,16 ms/quadro) e **medido no PS2** (EE, 320 x 224, largura 240, os 300 quadros da
  animação): com uma divisão por pixel dava 12,6 ms/quadro (pior 19 ms) — passava do quadro de 16,7 ms. A face
  passou a dividir só a cada 16 pixels (u, v em 16.16 e w em linha reta no trecho; perspectiva leve, diferença
  invisível na prévia, < 250 pixels de borda por quadro): **8,1 ms/quadro, pior 15,0 ms** (o pior é a lateral
  girando, de q = 30 a 60). `-O3 -ffast-math` só ganhava 14%. Falta medir a abertura inteira com o monitor; se
  algum quadro passar de 16,7 ms na volta, a vinheta só anda mais devagar ali (o som segue pela fila).
- Compilado com o PS2SDK dentro do RnRR (abertura da camada snes/). A 0.10.0 foi feita por outro agente; fechada
  e commitada a pedido do Guilherme (03/12, 21h) para todos os ports usarem a mesma abertura.

## 0.9.6 — 03/12/2026 (16:9 só no 480p)
- Decisão do Guilherme para todos os ports (como no Mario v0.14.1; no RnRR em 765b707/6e816b5): **16:9 só no
  480p**. No 240p cada pixel do SNES no 16:9 fica com 1,5 ponto (largura 512, colunas de 1 e 2 pontos) ou 3,75
  (1280). `snes/ajustes/formato.h`: `formato_16_9_vale(video)`; `formato.c`: no 240p a linha Tela mostra 4:3 em
  cinza, sem setas, e o painel diz "O 16:9 é só no 480p. / No 240p a imagem fica 4:3." (EN também); a escolha
  16:9 fica guardada e volta no 480p. O port continua decidindo o vídeo e a troca da opção (use
  `formato_16_9_vale`). Conferido renderizando a AJUSTES no PC (240p e 480p).
- Ports de PS1 do kit (Tekken 3, SOTN, Digimon) não têm opção 16:9: nada a mudar. Fora do kit, o Yu-Gi-Oh tem.

## 0.9.5 — 03/12/2026 (relatório do RnRR depois da 0.9.4)
- `desligar_ps2.sh`: a prova principal de "ligado" passa a ser o contador de leituras dos controles da ps2bot
  (`ps2ctl status`, `p1/p2_leituras` sobe com o PS2 lendo os controles — OSD, uLaunchELF, jogos), mais o ping (o
  PS2LINK parado não lê os controles, mas responde na rede). A captura não decide mais (errou nos dois sentidos).
  Sem prova, olha de novo 6 s depois (pode estar ligando) e só então considera desligado; cada `off` a mais
  precisa de prova nova (o 1º `off` no navegador do sistema só volta ao menu). Ideia do agente do RnRR. PS2 real:
  já desligado (nada), uLaunchELF (desligou), PS2LINK (desligou pelo ping; o contador fica parado ali).
- `snes/abertura`: `ksnes_intro_em(gs, vram, ...)` desenha a abertura numa área de VRAM do port
  (`KSNES_INTRO_VRAM_BYTES`, 320 x 224 CT32); `ksnes_intro` chama com 0 (pede ao gsKit, como antes). No 480p do
  RnRR sobravam 80 KB e a abertura era pulada sem aviso.

## 0.9.4 — 03/12/2026 (pedidos do RnRR depois do item C)
- `desligar_ps2.sh` com duas provas: ping (rede do PS2LINK, testes por `host:`) e captura (`ps2tela --sinal`). Ligado
  = ping responde OU a captura tem imagem; sem prova de que está ligado, não manda o `off` (que liga um PS2
  desligado). Depois do off: se havia ping, espera o ping sumir (até 2 offs); senão, confere a captura e não manda
  outro off às cegas. No RnRR em 240p a UGREEN mostra "No Signal" com o PS2 ligado, e o ps2tela antigo ficava num
  quadro velho depois de desligar — por isso a captura sozinha errava. PS2 real: já desligado (nada feito),
  uLaunchELF sem rede (desligou pela captura) e PS2LINK (desligou pelo ping), os três certos.
- `KIT_SEM_PRINTF`: `kit/saida.h` (interno) faz as mensagens `printf` do controle, cartão, som e armazenamento
  sumirem com `-DKIT_SEM_PRINTF` (no `kit.mk`: `KIT_SEM_PRINTF=1`) — para o ELF de lançamento sem log. Os textos de
  estado (`kit_som_estado`, `kit_arm_mensagens`) continuam.
- Fica como limitação conhecida (ERROS K12): BIOS com `XSIO2MAN` e sem `XPADMAN` (nenhuma conhecida) para em
  "PADMAN falhou"; antes o RnRR caía num padman embutido.

## 0.9.3 — 03/12/2026
- `desligar_ps2.sh`: o `off` da ps2bot segura o botão, e com o PS2 **já desligado** isso o **liga** (visto no PS2
  real). Agora confere primeiro pelo `ps2tela --sinal` e só manda o `off` se houver imagem. Pode ter sido a causa
  dos "não desligou" do RnRR (um `ps2ctl off` a mais depois do script já ter desligado). Regra: nunca mandar
  `ps2ctl off` às cegas; usar o `desligar_ps2.sh`.

## 0.9.2 — 03/12/2026 (revisão da 0.9.1)
- `desligar_ps2.sh`: só a resposta "nao" do `ps2tela --sinal` conta como desligado (erro ou demora do ps2tela = não
  deu para saber, tenta de novo); até 3 tentativas; sai 3 também quando o `ps2ctl off` falha e não dá para conferir.
  No PS2 real, num dos testes o console só desligou no 3º `off` — o defeito que o RnRR viu; agora o rgforge pega.
- `kit_controle_usa_x()` devolve -1 com X pedido e o controle ainda não iniciado, e o `kit_cartao_iniciar` recusa
  nesse caso (antes carregaria MCMAN comum com XSIO2MAN depois). Com o XPADMAN falhando, o cartão segue no X
  (combina com o XSIO2MAN).
- `confere_irx.py` confere o cabeçalho (ELF32 little-endian, tabela de programas dentro do arquivo).
- Revisão: o achado "o confere_irx.py não chega aos ports" não procede (o `sincronizar.sh` leva `ferramentas/`).
- PS2 real: teste com e sem módulos X de novo (as duas portas, cartão da porta 1 lido).

## 0.9.1 — 03/12/2026 (pedidos do relatório do RnRR)
- **Módulos X da BIOS:** `kit_controle_modulos_x(1)` antes de `kit_controle_iniciar` carrega `rom0:XSIO2MAN`/
  `XPADMAN`, e o `kit_cartao_iniciar` passa a usar `XMCMAN` (com `SECRMAN` se faltar)/`XMCSERV` e
  `mcInit(MC_TYPE_XMC)` — o arranjo dos jogos comerciais, que o modo ISO do OPL espera (exigência medida no RnRR).
  BIOS sem `XSIO2MAN` cai nos comuns. `kit_controle_usa_x()` diz o que ficou. Padrão 0: nada muda para quem não pede.
  PS2 real (teste à parte, `host:`): com e sem X, as duas portas abrem e o cartão da porta 1 é lido.
- **Monitor fora do kit.mk:** `make -s -f kit/kit.mk KIT_DIR=kit kit-lista-monitor` lista as fontes e os IRX do
  monitor; `ferramentas/confere_irx.py` faz a conferência do FileSiz múltiplo de 4 (o `kit.mk` passou a usá-lo; antes
  eram duas cópias em uma linha, e o script do RnRR tinha a terceira).
- **Bancada:** `ferramentas/bancada/abrir_ps2link_mc0.sh` — o ambiente vence o `bancada.conf` (`PS2LINK_POS=6 bash
  ...` usa 6; achado da revisão do RnRR). Novo `ferramentas/bancada/desligar_ps2.sh`: `ps2ctl off` e confere pela
  captura (`ps2tela --sinal`, "No Signal" da UGREEN) que desligou; tenta de novo; sai 3 se continuar ligado. O
  `rgforge` usa no fim. Pede o `ps2tela` novo (AUTOMACAO_PS2: `--sinal` e vigia que reabre a captura quando ela
  congela na troca de modo de vídeo) instalado pelo `instalar.sh` (sudo).

## 0.9.0 — 03/12/2026 (desembaraçar D, E, F)
- **D — camada SNES:** `snes/desenho.h` com a paleta comum (`KSNES_DOURADO`, `_TEXTO`, `_CINZA`, `_BRANCO`) e o
  corpo do `fill()` (`KSNES_FILL_CORPO`), antes copiados em `abertura/intro.c` e `ajustes/formato.c`. É macro e não
  função para o código de máquina ficar **idêntico** (com função inline o gcc reordenava registradores na AJUSTES;
  objdump de `intro.o` e `formato.o` igual antes/depois). A tela "APOIE O PROJETO" não fala mais do Tekken 3 fixo:
  `JOGO_SNES_APOIO_L3`/`_L4` do `jogo_snes.h` (padrão "proximos ports."); o RnRR define o texto de antes.
  Comentários do `snes/arquivos/files.c` sem `RNRR.OPT`/`RNRR.TMP` fixos.
- **E — API:** saiu `kit_controle_apertados` (ninguém usava). `kit_spu1_*` saiu do `kit/som.h` para
  `kit/som_spu1.h`, interno da camada `ps1/` (só o `ps1/spu.c` usa).
- **F — formato do monitor num lugar:** `iop/rgmon` inclui o `kit/monitor.h` (caminho relativo, vale com qualquer
  `IOP_INCS`) e tira dele `MAGICO`, o tamanho do registro e do cabeçalho, com `_Static_assert` (64 e 128).
  `rgmon.irx` **idêntico** byte a byte. `rgmon.py` confere o mágico e o tamanho do registro contra o `monitor.h`
  quando ele está ao lado (só avisa).
- Fora do kit, no mesmo dia: **G** (`recomp65816/harness.py`, parte em C comum aos dois testes; 17/17, 12/12,
  diferencial 0) e `rgforge console --pasta` (o `host:` é a pasta do ELF: jogos que leem o disco ao lado dele).
- Revisão da equipe (3 achados, corrigidos): dependência do `rgmon.irx` no `monitor.h` (`kit.mk` e
  `iop/rgmon/Makefile`); `rgmon.py` confere 8 seções e 3 valores, não só a soma; `KSNES_FILL_CORPO` em
  `do { } while (0)`. Tekken 3 com a 0.9.0: código e dados do ELF idênticos à 0.8.1 (só o `.debug_info` muda).
- `.gitignore` (saídas do `exemplo/` e `__pycache__`) e `sincronizar.sh` sem levar saídas de compilação aos ports
  (o primeiro commit da 0.9.0 tinha levado o `exemplo/build` para o git por engano; tirado do índice).

## 0.8.1 — 03/12/2026
- `ps1/io.c`: o `#include "kit/diagnostico.h"` da 0.7.1 (C) quebrou o `make test` do Tekken 3 (testes no PC
  compilam `io.c` sem `-I kit/include`). O include passou para dentro do `#ifdef _EE`, único lugar que usa
  `kit_relogio`. Achado ao sincronizar a 0.8.0; `make test` e `make` do Tekken OK.

## 0.8.0 — 03/12/2026 (desembaraçar A: IOP num lugar só)
- **`kit/iop.h` + `src/iop.c`:** reiniciar o IOP com prazo (`kit_iop_reiniciar`, máx. 10 min), preparar
  (`kit_iop_preparar`: `SifInitRpc` + patches do sbv **uma vez por reinício**, só marca se os dois deram certo),
  `kit_iop_invalidar` (para port que reinicia o IOP por conta própria), `kit_iop_carregar` com 3 resultados
  (`KIT_IRX_CARREGOU` / `NAO_LIGOU` / `RECUSOU`), `kit_iop_ultimo(id, res)` e `kit_iop_ultima_msg()`.
  Armazenamento, som e monitor deixam de ter cada um o seu `carregar` e o seu `SifInitRpc` + `sbv_patch_*`.
  **Mensagens e passos do log iguais à 0.7.1.**
- Diferença: o som e o monitor agora também aplicam `sbv_patch_disable_prefix_check` (o armazenamento sempre
  aplicou); inofensivo para carga por buffer.
- `kit.mk`: `KIT_IOP_OBJ` (`kit_iop.o`) entra no `KIT_OBJS` **e** no `KIT_MONITOR_OBJS`; as funções são *weak*,
  então quem soma os dois não tem símbolo duplicado (testado). Não é `.a`: Makefiles que fazem
  `-include $(EE_OBJS:.o=.d)` leriam o `.a` como Makefile (visto no Tekken 3).
- **Ports que listam os fontes do kit à mão** (SOTN pelo patch do psyz, RnRR pelo `compilar_port_ps2.sh`):
  somar `kit/src/iop.c`.
- Testado num ramo à parte (`teste/iop-unico`) antes de entrar: compila o exemplo, o demo rg_vu1 (só monitor e
  monitor + armazenamento + som) e o Tekken 3 completo; PS2 real, demo com `kit_arm_preparar` + `kit_som_iniciar`
  + monitor: 5/5 iguais ao kit 0.7.1 (USB ok, som ok, monitor ok, 16,68 ms/quadro). Duas revisões da equipe
  (ChatGPT + Gemini): 11 + 3 achados, corrigidos (um fica documentado: os patches rodam fora do prazo do reset,
  como na 0.7.1).
- K11: 10/10 sem travar no laço de diagnóstico (marcas por passo); segue aberto como intermitente.

## 0.7.1 — 03/12/2026 (desembaraçar B e C)
Primeiras correções da verificação `rg-desembaracar` (`_ESTUDO/estudos/desembaracar/kit-e-ferramentas-2026-12-03.md`).
- **C — relógio do EE num lugar só:** `ps1/video_gs.c` (`agora_ee`), `ps1/io.c` (`ee_count`) e `src/monitor.c`
  (`relogio`) passam a usar `kit_relogio()` de `kit/diagnostico.h`; `294912000u / 30u` virou
  `KIT_CICLOS_POR_MS * 1000u / 30u`. **Código de máquina idêntico** (objdump de `video_gs.o`, `io.o` do Tekken 3 e de
  `monitor.o`, antes e depois).
- **B — configuração da bancada num lugar só:** `~/.config/retrogames/bancada.conf` (modelo em
  `ferramentas/bancada/bancada.conf.exemplo`: IP do PS2, máscara, gateway, IP do PC, porta do monitor, vídeo,
  posição do PS2LINK). Lido pelo `kit.mk` (padrões do monitor, só no `monitor.o`), pelo `rgmon.py`, pelo `rgforge` e
  pelo `ferramentas/bancada/abrir_ps2link_mc0.sh` — que veio do port do RnRR (o `rgforge` ia buscá-lo dentro do port).
  Sem o arquivo, valem os padrões de antes. Testado: `kit.mk` com o arquivo real e com um de teste (só os valores
  presentes mudam); `rgforge console` + `rgmon.py` no PS2 real (1.090 quadros, 0 perdidos).
- Achado no teste: o monitor **travou 1 vez em ~10 execuções** logo depois de carregar o `rgmon.irx` (antes da
  mensagem "monitor: ativo"). Não é do B/C (código idêntico). Em investigação: ver `ERROS.md` K11.

## 0.7.0 — 03/12/2026 (monitor pela rede)
- `kit/monitor.h` + `src/monitor.c` + `iop/rgmon` + `ferramentas/rgmon.py`: monitor de
  desempenho pela rede, **opcional** (`EE_OBJS += $(KIT_MONITOR_OBJS)` e `-DKIT_MONITOR`; sem
  isso nada entra no ELF e as macros somem). O jogo grava 64 bytes por quadro num anel não-cacheado
  (tempo do quadro, tempo por seção com `KIT_MARCA(n)`, contadores PCR0/PCR1 do EE, heap, 3 valores
  livres); o `rgmon.irx` (IOP) lê o anel por DMA a cada 50 ms e manda por UDP ao PC; o PC também lê
  memória do EE/IOP (`rgmon.py ler`/`dump`) sem o EE participar. Usa a rede do PS2LINK se ela
  estiver residente; senão carrega ps2dev9 + netman + smap + ps2ip-nm.
  **PS2 real** (cubo do rg_vu1): 1.463 quadros em ~1 min, 0 perdidos; custo **1,9 µs por quadro
  (0,011%)**, pior 18 µs (o quadro que mede o heap). Eventos 6: **PCR0 = falhas de cache de
  instrução, PCR1 = falhas de cache de dados** (leituras não-cacheadas também contam), medido
  com 16 passadas de 64 KB. O PCSX2 não conta falhas de cache (fica 0).
- `exemplo/Makefile`: `.DEFAULT_GOAL := all` (K10: `make` sem alvo só fazia o `audsrv.irx`).
- Revisão da equipe (ChatGPT + Gemini) do 0.7.0, corrigido no mesmo dia: D-cache do `.bss` escrita de
  volta antes de usar o anel não-cacheado; leitura `L` só dentro dos 32 MB da RAM (aceita os
  aliases não-cacheados); registro conferido pela `seq` depois do DMA (sem quadro "rasgado" quando o
  EE dá a volta no anel); telemetria por relógio a cada 50 ms mesmo com comandos chegando; comandos
  só do `ip_pc`; configuração e eventos validados (-4); `KIT_MON_INICIAR` some sem `-DKIT_MONITOR`;
  `heap_total` atualizado; IRX reprovado no teste do FileSiz é apagado (rgmon e audsrv); painel do PC
  ignora pacote truncado/repetido/atrasado e o `dump` usa um socket só e confere o endereço.
  **PS2 real, pelos dois caminhos** (rede do PS2LINK e rede carregada pelo kit depois de reiniciar o
  IOP): 0 quadros perdidos; dump de 256 KB igual ao `.text` do ELF; leitura que passa do fim da RAM
  recusada. Descartado (com prova): "o ps2ip-nm não aceita IP por argumento" — a fonte lê
  `argv[1..3]` e o teste com o IOP reiniciado funcionou.

## 0.6.0 — 02/12/2026 (camada SNES)
- `snes/` nova: abertura, AJUSTES, pendrive/Memory Card/ROM (`files.c`), trapaças,
  reamostragem 32→48 kHz e `compat/ints.h`, tirados do port do Rock n' Roll Racing
  (commit `01c5042`). Prefixo `rnrr_` → `ksnes_`; o que era do jogo virou
  `jogo_snes.h` do port (pastas, nomes/tamanho/CRC da ROM, títulos, ícone).
  `RNRR.ELF` e `RNRR_LOG.ELF` idênticos aos de antes. Ver `snes/README.md`.
- `sincronizar.sh --sem-snes` (ports de PS1). Ports de SNES usam `--sem-ps1`.
- O Super Mario World continua com a camada própria por enquanto (decisão de 02/12).

## Aviso entre agentes — 02/12/2026
- `ferramentas/aviso/post-commit` + `ferramentas/instalar_aviso.sh`: cada commit na
  base e nos ports acrescenta uma linha no mural `PORT RETROGAMES/PS2/MURAL.md`
  (instalado na base, Tekken 3, SOTN, Yu-Gi-Oh, Mario, Rock n' Roll Racing e Digimon).
- `sincronizar.sh --conferir`: quando a cópia de um port está velha, lista os commits
  novos da base desde a cópia (o `check.sh` do port já mostra o que mudou).

## Registro — 02/12/2026
- `ERROS.md`: erros do kit em aberto (K1–K9, vindos da revisão da equipe de
  01/12 e das pendências do PLANO_KIT), corrigidos (com versão e onde foi
  testado) e armadilhas do console. README com a regra de registro: novidade no
  CHANGELOG, erro no ERROS.md, resumo em `_ESTUDO/ESTUDO_KIT_PS2_PORT.md`,
  sincronizar todos os ports. Só documentação.

## 0.5.0 — 02/12/2026 (camada PS1 completa)
- `ps1/` recebe o resto do runtime de PS1 do Tekken 3 V61: GPU→GS
  (`gpu.c`, `gs_render.c`), tela (`video_gs.c`), CD (`cdrom.c`), XA/CD-DA
  (`som.c`), BIOS HLE (`bios_hle.c`), IRQ/timers/DMA (`io.c`), RAM
  (`ram.c`, `janela.h`, `fast_memory.h`), interpretador de overlays
  (`interp.c`, `nativo_overlay.h`), `stubs.c` e `quente.h`.
- O que era do Tekken virou configuração no `jogo.h` do projeto:
  `JOGO_DISCO_NOMES`, `JOGO_DISCO_RESERVA(_PASTA)`, `JOGO_CDDA_NOMES`,
  `JOGO_PC_ESPERA_A/B/C` (além do `JOGO_PAD_VBLANK` que já existia).
- No Tekken o ELF sem depuração continua idêntico.
- Depois (02/12): comentários de `ram.h`, `som.h` e `spu.h` com os caminhos
  novos (`ps1/`, não mais `runtime/` do Tekken). Só comentário.

## 0.4.0 — 02/12/2026 (repositório próprio + camada PS1)
- O kit sai de dentro do Tekken 3 e vira repositório próprio
  (`PORT RETROGAMES/PS2/ps2-port-kit`), com o histórico do `kit/` do Tekken
  (`git subtree split`). Os ports guardam uma cópia em `Codigo/kit`, feita por
  `ferramentas/sincronizar.sh` (com `kit/ORIGEM.txt`); `--conferir` acusa
  cópia editada fora da base.
- `ps1/` (etapa 2 do PLANO_KIT, primeira parte): GTE, MDEC, SPU do PS1,
  controle SIO, memória, código sujo, memory card do PS1, `ram.h`, `io.h`,
  trazidos sem mudança do runtime do Tekken 3 V61. PolyForm Noncommercial.
- Módulos da base PS2 sem mudança em relação ao 0.3.4.

## 0.3.4 — 01/12/2026 (Tekken 3 V61: o que o port do SOTN corrigiu)
- audsrv (IOP), do 0.3.1+sotn: fila com menos de um bloco toca silêncio e não
  anda o cursor de leitura (antes passava do de escrita: som velho e
  `audsrv_available/queued` errados depois de qualquer atraso do EE; no
  console do SOTN, falas e música picotando). 4 bytes sempre livres na fila,
  para escrita == leitura ser só "vazia".
- cartao: `kit_cartao_info()` (do SOTN) diz se o cartão da porta foi trocado
  desde a consulta anterior. O Tekken 3 usa para nunca gravar a imagem de um
  cartão em outro e para ler de novo quando o cartão é trocado ou posto.

## 0.3.3 — 22/11/2026
- controle: analógico. DualShock posto em modo analógico sem trava, uma vez por
  conexão (padSetMainMode assíncrono, só com o controle estável); sticks em
  `lx/ly/rx/ry` e `analogico` no `kit_controle_estado`;
  `kit_controle_stick_direcional()` dá a máscara (ativa em 1) do direcional do
  stick esquerdo. Pedido recusado pela libpad tentado de novo (até 3 vezes);
  pedido refeito depois de DISCONN, FINDPAD ou ERROR.
- cartao (novo): memory card do PS2 por rom0:MCMAN/MCSERV + libmc (combina
  com o rom0:SIO2MAN/PADMAN do controle). Leitura síncrona; gravação em
  etapas, uma por quadro (`kit_cartao_passo`), sem travar o jogo.
- Usado pelo Tekken 3 V59 (stick esquerdo como direcional nos dois controles;
  save do cartão do PS1 no memory card do PS2, com ícone 3D).

## 0.3.2 — 21/11/2026
- ps1spu: memória do PS1 na SPU2 zerada no início (no console vem com lixo; o
  PCSX2 zera); último bloco limitado ao fim; bloco recusado conta em `erros`.
- ps1spu: a espera de uma amostra entre gravações de KON/KOFF vale também entre
  pacotes (o port pode mandar um pacote na hora do KON).
- Usado pelo Tekken 3 V54.

## 0.3.1 — 21/11/2026
- audsrv: `static u16` com valor inicial deixava o FileSiz do IRX não múltiplo
  de 4 e o IOP do console travava ao carregar (o PCSX2 aceita). Inicializado em
  tempo de execução, e o `kit.mk` recusa IRX com FileSiz desalinhado.

## 0.3.0 — 21/11/2026
- SPU do PS1 tocada na SPU2 (`kit_spu1_*` em `kit/som.h`, `iop/audsrv/src/ps1spu.c`):
  o port manda, uma vez por quadro, um pacote com as escritas do jogo nos
  registradores da SPU e as amostras ADPCM; o audsrv aplica no núcleo 0 da SPU2
  (vozes 0-23, memória do PS1 a partir de 0x80000, afinação × 44100/48000) e
  devolve ENDX/ENVX. Servidor RPC próprio (0x8708850) numa thread e fila
  próprias: o SIF RPC aguenta uma chamada em andamento por servidor, e com os
  dois servidores na mesma fila a resposta do PCM se perdia (PCSX2).
- Reverberação ainda não (os registradores ficam guardados no IOP).
- Usado pelo Tekken 3 (V53): efeitos e vozes. Testado no PCSX2; PS2 físico: pendente.

## 0.2.1 — 21/11/2026
Correções achadas na revisão do port do Castlevania SOTN (que copiou o kit 0.2.0) e
conferidas no Tekken 3 (V52):
- diagnóstico: aviso de bytes descartados gravado direto no arquivo (antes ficava
  preso, porque só há perda com o buffer cheio); escrita parcial continua em vez de
  dar erro; erros com o `errno`; caminho do log longo demais recusado.
- armazenamento: `host:`/`hostN:` reconhecido pelo `:` (antes qualquer "host...");
  reset e sincronização do IOP com prazo de 10 s (antes laços sem fim); sem a espera
  de 100 ms depois da última volta de `kit_arm_esperar`.
- controle: `kit_controle_iniciar` chamado de novo não recarrega o PADMAN.
- som: ligação ao servidor RPC do audsrv com prazo de 2 s.
- audsrv (IOP): bloco do reamostrador que passa do fim da fila circular montado
  contíguo (taxas abaixo de 48 kHz liam além do fim; a 48 kHz nada muda); falha da
  thread de reprodução desfaz e devolve erro; `audsrv_quit` permite iniciar de novo;
  `alloc_new_sample` sem memória devolve erro; pacote PCM sem cabeçalho não liga a
  reprodução; faixas do CDDA: a faixa N toca de `tracks[N-1]` a `tracks[N]` (a faixa 1
  não tocava).
- Fica para depois: avanço fracionário do reamostrador (11025 Hz estéreo avança 470
  bytes, meio quadro); IRX lançado de `mc0:`/`hdd0:` (o reset deixa só o USB).
- Testado: PCSX2 (host e USB forçado, música XA a 48 kHz sem faltas). PS2 físico: pendente.

## 0.2.0 — 20/11/2026
- Módulo som (`kit/som.h`): saída PCM pelo audsrv (freesd + audsrv embutidos;
  o audsrv é compilado de `iop/audsrv`, cópia do port SMW PS2 com o volume do
  PCM corrigido). Usado pela música XA do Tekken 3 (V47).
- Envio sem esperar o IOP (`kit_som_concluir` / `kit_som_mandar`, cliente RPC
  próprio com `SIF_RPC_M_NOWAIT`): no PCSX2 o VBlank do Tekken foi de ~210 us
  (2 RPCs que esperam a resposta) para ~19 us.
- Testado: PCSX2 (host e captura do SPU2 em WAV). PS2 físico: pendente.

## 0.1.0 — 15/11/2026
- Primeira versão, extraída do port do Tekken 3 (V17):
  controle (libpad, 2 portas), armazenamento (host:/USB, IRX embutidos,
  espera do pendrive), diagnóstico (log em arquivo, relógio do EE).
- Testado: host (compilação), PCSX2 (caminho USB forçado com FORCAR_IOP).
  PS2 físico: pendente.
