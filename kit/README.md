# ps2-port-kit — bibliotecas compartilhadas dos ports para PS2

Módulos em C para ports nativos de jogos para o PlayStation 2 (ps2sdk).
Começou no port do Tekken 3; a ideia é reusar no Yu-Gi-Oh, no Mario e nos
próximos. **O kit não sabe nada de jogo nenhum**: nomes de arquivos, pastas
e versões ficam no projeto (no Tekken: `ps2/runtime/jogo.h`).

**Desde 02/12/2026 (0.4.0) este é o repositório próprio do kit**, em
`PORT RETROGAMES/PS2/ps2-port-kit` (histórico trazido do `kit/` do Tekken 3).
Plano completo: `ps2/docs/PLANO_KIT.md` do Tekken 3.

### Como os ports usam

**Decisão do Guilherme (02/12/2026): a base é de uso interno — não publicar
este repositório no GitHub nem transformá-lo em submódulo.** Cada port guarda
uma **cópia** em `Codigo/kit`, para o repositório dele compilar sozinho:

```sh
# corrigir AQUI, commitar, e copiar para cada port:
ferramentas/sincronizar.sh --sem-snes "../Playstation 1/Tekken 3/Codigo/kit"
# SNES: sem a camada ps1/ (não usam)
ferramentas/sincronizar.sh --sem-ps1 "../SNES/Rock n' Roll Racing/Codigo/kit"
# SOTN: sem a camada ps1/ (licença PolyForm NC não combina com a AGPL dele)
ferramentas/sincronizar.sh --sem-ps1 --sem-snes "../Playstation 1/Castlevania Symphony of the Night/Codigo/kit"
# Digimon (WonderSwan Color): só a base PS2 (03/12/2026; antes era cópia manual da 0.3.4)
ferramentas/sincronizar.sh --sem-ps1 --sem-snes "../wander sawn color/Digimon - Anode Tamer & Cathode Tamer - Veedramon Version/Codigo/kit"
# conferir que a cópia não foi editada (o check.sh dos ports roda isto):
ferramentas/sincronizar.sh --conferir [--sem-ps1] [--sem-snes] <kit do port>
```

`kit/ORIGEM.txt` em cada port diz de qual commit da base a cópia veio.
Nunca editar o `kit/` de um port direto.

### Novidades e erros: registrar sempre (regra do Guilherme, 02/12/2026)

Toda mudança no kit vai com o registro, no mesmo commit da base:
1. **novidade** → `CHANGELOG.md` (o que mudou, por quê, qual port usa);
2. **erro** achado ou corrigido → `ERROS.md` (problema, causa, correção, versão e
   onde foi testado: host, PCSX2 ou PS2);
3. o resumo datado também em
   `PORT RETROGAMES/PS2/Playstation 2/_ESTUDO/ESTUDO_KIT_PS2_PORT.md`;
4. `ferramentas/sincronizar.sh` em **todos** os ports que usam a base (Tekken 3 com
   `--sem-snes`, SOTN e Digimon com `--sem-ps1 --sem-snes`, Rock n' Roll Racing com `--sem-ps1`)
   e commit da cópia em cada um, para o `check.sh` deles continuar passando.

### Um agente atualiza, os outros ficam sabendo

- **Mural** `PORT RETROGAMES/PS2/MURAL.md`: cada commit na base e nos ports acrescenta uma
  linha sozinho (gancho `post-commit` de `ferramentas/aviso/`, instalado em todos os
  repositórios por `ferramentas/instalar_aviso.sh`; repositório novo ou clone novo: rodar de
  novo). Quem começa uma tarefa lê o fim do mural.
- **`check.sh` dos ports:** com a cópia do kit mais velha que a base, o
  `sincronizar.sh --conferir` falha e lista os commits novos da base.

### Camadas
- `include/kit/abertura.h`, `ajustes.h`, `trapacas.h`, `logo3d.h` — **telas iguais em todos os ports**
  (0.11.0): abertura (vinheta com a logomarca 3D, título, "Apoie o projeto" com o QR do Pix), AJUSTES, carregando,
  teste do vídeo, lista de trapaças e as trapaças (SNES e PS1); 0.12.0: tela de erro ("JOGO NÃO ENCONTRADO"). Desenhadas num quadro 320 x 224; o port mostra,
  lê os botões e manda o som. Opcionais: `EE_OBJS += $(KIT_TELAS_OBJS)` e `EE_LIBS += -ldebug`.
- `include/kit/console.h` (0.22.0) — **qual PS2 está rodando** (versão e região da BIOS; IOP provável) para o log.
- `include/kit/tema.h` (0.21.0) — **o visual de cada jogo nas telas comuns**: cores, caixas, cena do jogo atrás,
  fonte do jogo e ícone (como no Mario). Sem tema, as telas de sempre.
- `include/kit/teste_video.h` + `ferramentas/bancada/matriz_video.sh` (0.17.0) — **modos de vídeo padrão dos testes na bancada**: 480p 4:3, 480p 16:9 e 240p 4:3 (240p só pelo log; 480i 4:3 só para a foto do 240p). Só no ELF de teste (`-DKIT_TESTE_VIDEO`).
- `include/`, `src/`, `iop/`, `kit.mk` — **base PS2** (qualquer port: PS1, SNES…).
  Inclui (0.10.0) `kit/logo3d.h`: a logomarca da Retrogames em 3D para a vinheta de abertura
  (dados gerados por `ferramentas/logo3d/gerar_logo3d.py`).
- `ferramentas/criador/` (0.13.0) — **o criador comum**: a página `Criar_<Jogo>_PS2.html` do jogador e o
  `criar.js` do PC montam a pasta `APPS/<PASTA>`, a ISO para o OPL ou os dois, com o `criador.json` e o `jogo.js`
  do port (ver `ferramentas/criador/README.md`).
- `ferramentas/comprimir_elf.sh`, `ferramentas/gerar_icone.py` (0.12.0) — ELF comprimido (lzma) e o ícone
  do save no Memory Card do PS2, iguais para todos os ports (antes cada port tinha a sua cópia).
- `ps1/` — **compatibilidade PS1** para ports recompilados (modelo psxrecomp):
  GPU→GS, CD, BIOS HLE, IRQ/timers/DMA, GTE, MDEC, SPU→SPU2, XA/CD-DA, controle,
  memória e memory card do PS1, carregador do PS-X EXE (0.12.0, `ps1/exe.h`); o jogo fornece o `jogo.h` e o que
  está em `ps1/jogo_ganchos.h`. Licença
  PolyForm Noncommercial (ver `ps1/README.md`). Usado pelo Tekken 3.
- `snes/` — **camada SNES** (0.6.0): abertura, AJUSTES, ROM/pendrive/Memory Card,
  trapaças, reamostragem do som; o jogo fornece o `jogo_snes.h`. zlib/MIT (ver
  `snes/README.md`). Usado pelo Rock n' Roll Racing.

## Módulos (etapa 1 — camada "base PS2")

| módulo | header | o que faz |
|---|---|---|
| controle | `kit/controle.h` | libpad: abre 1 ou 2 portas, lê botões (ativo em 0, layout PS1/PS2), estado de conexão; 0.3.3: DualShock em modo analógico (sem trava) e sticks `lx/ly/rx/ry`; 0.15.0: `kit_controle_stick_8dir` (8 direções, zona redonda com histerese) e `kit_controle_cancela_opostos` |
| cartao | `kit/cartao.h` | 0.3.3: memory card do PS2 (rom0:MCMAN/MCSERV + libmc): leitura síncrona; gravação em etapas sem travar o jogo, por `~NOME` (o rom0:MCSERV não renomeia); 0.15.0: relê cada arquivo gravado antes de apagar a outra cópia (`KIT_CARTAO_NAO_CONFERE`) |
| fila_som | `kit/fila_som.h` | 0.15.0: regra da fila circular de um audsrv (palavra vaga, leitor só com bloco inteiro); só cabeçalho, serve no IOP |
| armazenamento | `kit/armazenamento.h` | caminho `host:` (PCSX2) ou USB do console: reinicia o IOP, carrega iomanX, fileXio, usbd, bdm, bdmfs_fatfs (FAT32/exFAT) e usbmass_bd embutidos no ELF, espera o pendrive montar |
| diagnóstico | `kit/diagnostico.h` | log em arquivo no pendrive (printf → buffer na RAM, abre/acrescenta/fecha quando o jogo pede, no Tekken a cada ~30 s), estado curto para painel, relógio do EE |
| iop | `kit/iop.h` | 0.8.0: reiniciar o IOP com prazo, patches do sbv uma vez por reinício, carregar IRX embutido com 3 resultados (carregou / não ligou / recusou). Usado pelo armazenamento, som e monitor; o port pode usar também |
| monitor | `kit/monitor.h` | 0.7.0, **opcional**: desempenho pela rede. O jogo anota 64 bytes por quadro (tempo, seções `KIT_MARCA`, falhas de cache de instrução/dados, heap) num anel não-cacheado; o `iop/rgmon` manda ao PC por UDP; `ferramentas/rgmon.py` mostra o painel e lê memória do EE/IOP. Custo medido no PS2: 1,9 µs/quadro. Entra só com `EE_OBJS += $(KIT_MONITOR_OBJS)` e `-DKIT_MONITOR` |
| som | `kit/som.h` | PCM 16 bits estéreo pelo audsrv: carrega o freesd e o audsrv do kit (`iop/audsrv`, o do PS2SDK com o volume do PCM corrigido, vindo do port SMW PS2; LGPL-2) embutidos no ELF; envia sem nunca esperar o IOP e completa com silêncio (o IOP repete o buffer dele se ninguém mandar nada) |

Camada PS1 (`ps1/`, desde o 0.5.0): ver `ps1/README.md`. Pendências e erros
conhecidos: `ERROS.md`.

## Como usar

No Makefile do projeto (ps2sdk), antes de montar `EE_OBJS`:

```make
KIT_DIR := ../kit
KIT_BUILD := build
include $(KIT_DIR)/kit.mk
EE_OBJS += $(KIT_OBJS)
EE_INCS += $(KIT_INCS)
EE_LIBS += $(KIT_LIBS)
```

Exemplo mínimo (sem assets de jogo nenhum): `exemplo/main.c`.

```c
kit_arm_pasta_do_elf(argv[0], pasta, sizeof(pasta));
if (kit_arm_preparar(argv[0], 0) == KIT_ARM_OK)      /* console: USB */
    kit_arm_esperar(caminhos, 10000, NULL, 0);        /* espera montar */
kit_log_iniciar(caminho_do_log);                      /* printf -> log */
kit_controle_iniciar(1);
/* a cada quadro: */ kit_controle_ler(0, &estado);
/* de tempos em tempos (CD parado): */ kit_log_gravar();
```

### Monitor pela rede (0.7.0, opcional)

```make
EE_OBJS += $(KIT_MONITOR_OBJS)
EE_CFLAGS += -DKIT_MONITOR      # sem isto as macros KIT_MARCA etc. não geram código
EE_LIBS += -lpatches
```
```c
kit_monitor_iniciar(NULL);      /* depois do IOP pronto (kit_arm_preparar/kit_som...) */
KIT_MON_NOME(1, "fisica"); KIT_MON_NOME(2, "desenho");
/* a cada quadro: */ KIT_MON_QUADRO(); KIT_MARCA(1); ... KIT_MARCA(2); ...
```
No PC: `python3 kit/ferramentas/rgmon.py` (painel), `--sem-painel --por 20` (texto),
`ler 0x00100000 256`, `dump ini tam arquivo`. Padrão: PS2 192.168.18.250, PC 192.168.18.114,
porta 7700: vêm do `~/.config/retrogames/bancada.conf` (0.7.1; modelo em `ferramentas/bancada/`) ou de `kit_monitor_cfg`. Pela ps2run usa a rede do PS2LINK; pelo OPL/USB carrega a
rede (ps2dev9, netman, smap, ps2ip-nm: ~1,5 MB do IOP continuaram livres no teste).

## Dependências e limitações

- ps2sdk (libpad, libfileXio, libpatches, libaudsrv); os IRX vêm de `$(PS2SDK)/iop/irx`, menos o
  audsrv, compilado de `iop/audsrv` pelo `kit.mk` (precisa do toolchain do IOP, `mipsel-none-elf`).
- Controle: só digital (sem analógico/vibração).
- Armazenamento: só USB (sem HDD/MX4SIO); a espera é por polling de `fopen`.
- Log: buffer de 256 KB entre gravações (`KIT_LOG_BUF`); o excedente é descartado, contado e
  avisado no arquivo na gravação seguinte.
- Quem usa leitura assíncrona do fileXio deve registrar
  `kit_log_antes_de_gravar()` para terminar a leitura antes de o log usar o
  fileXio (o Tekken faz isso com o CD).

## Testes

Registrar sempre onde foi testado: **host** (gcc no PC), **PCSX2** e
**PS2 físico** — o PCSX2 não prova o console.

## Origem e licença

Código escrito para os ports da Retrogames (uso livre e não comercial, como
os projetos que o usam). Base dos exemplos do ps2sdk (`samples/rpc/pad`).
Não contém dump, código recompilado nem nada de jogo.
