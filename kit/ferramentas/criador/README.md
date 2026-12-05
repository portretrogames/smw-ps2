# Criador comum dos ports (kit 0.13.0)

O padrão de todos os ports para entregar o jogo: **a mesma lógica** monta

- a pasta **`APPS/<PASTA>`** (ELF, `title.cfg`, LEIA-ME e os arquivos do jogo) — OPL, aba Aplicativos, ou wLaunchELF;
- a **ISO para o OPL** (`CD/<ID>.<Nome>.iso`, ou `DVD/` acima de 700 MB): `SYSTEM.CNF` + o ELF + os arquivos do jogo;
- ou os dois,

em dois lugares:

| onde | quem usa | como |
|---|---|---|
| `Criar_<Jogo>_PS2.html` (um arquivo só) | o jogador | escolhe a cópia dele, o formato, e grava no pendrive (Chrome/Edge) ou baixa ZIP/ISO |
| `criar.js` (Node) | os agentes, o `make pacote` | mesma coisa pela linha de comando; sem o jogo, só o pacote do port |

Veio do Criador do Tekken 3 (pasta + ZIP por fatias, arquivos grandes sem ler inteiros) e do Gravador do Super
Mario World (ISO com a arrumação do pycdlib, testada no OPL). Nada sai do computador.

## Arquivos

| arquivo | o que é |
|---|---|
| `nucleo.js` | CRC32, pedaços de arquivo, ZIP e ISO9660 em Blob de fatias, `arquivosParaGravar({cfg, modo, elf, leiaMe, jogo})` |
| `modelo.html` | a página (3 passos: escolher a cópia, formato + gravar/baixar, como jogar) |
| `montar_criador.py` | monta o HTML: núcleo + `jogo.js` do port + ELF (base64) + LEIA-ME + `criador.json` |
| `criar.js` | o criador no PC (`node criar.js --help`) |
| `testar.js` | testes sem jogo de verdade (pasta, ISO lida de volta e pelo pycdlib, ZIP pelo zipfile, criar.js, HTML) |

## O que o port fornece

**`criador.json`** (ex.: `ps2/criador/criador.json` do Tekken 3):

```json
{ "titulo": "Tekken 3", "title_cfg": "Tekken 3 (port nativo)", "nome_arquivo": "Tekken3",
  "pasta": "TEKKEN3", "elf": "tekken3.elf",
  "iso_id": "TEKN_003.01", "iso_nome": "Tekken 3 (port nativo)", "iso_volume": "TEKKEN3_PS2",
  "site": "https://...", "issues": "https://.../issues/new?template=erro.yml",
  "aviso_legal": "Tekken 3 © Bandai Namco ... Este arquivo não contém o jogo ..." }
```

Obrigatórios: `titulo`, `pasta` (A-Z, 0-9, _), `elf`, `iso_id` (`ABCD_000.01`: é o nome do ELF dentro da ISO e o
ID que o OPL mostra; um por port, nunca o ID do jogo original), `iso_nome`. Opcionais: `title_cfg`,
`nome_arquivo`, `iso_volume`, `iso_vmode` (`NTSC`), `leia_me`, `site`, `issues`, `aviso_legal`.

**`jogo.js`** — define `JogoCriador` (e `module.exports` para o Node) com:

- `conferir(arquivos, progresso)` → `{arquivos: [{nome, pedaco | dados, crc, naIso?}], itens: [{classe: 'ok'|'warn', html}]}`.
  Recebe `File`s (ou `{name, size, slice}`), reconhece a cópia, confere (CRC, SYSTEM.CNF, tamanho...) e diz o
  nome de cada arquivo como o runtime procura (ex.: `TEKKEN3.BIN`). Use `CriadorNucleo.pedaco/ler/crcPedaco`
  para não ler o arquivo inteiro. Erro: `throw` com `codigo`;
- `explicaErro(e, esc)` → HTML da mensagem;
- `textoEscolha` (HTML do passo 1) e `aceitar` (ex.: `.bin,.cue`).

Exemplo: `ps2/criador/jogo.js` do Tekken 3 (faixas do disco PS1). Para SNES: um ZIP/.sfc com CRC (o Gravador do Mario
tem o `conferirRom` que dá para trazer).

## O runtime precisa achar o jogo nos dois lugares

- **pasta APPS:** ao lado do ELF (`mass:/APPS/<PASTA>/`), como já era;
- **ISO:** o ELF roda como `cdrom0:\<iso_id>;1` e acha os arquivos em `cdrom0:\NOME;1`. A camada PS1 (`ps1/cdrom.c`,
  `ps1/som.c`) já tenta `NOME;1` quando a pasta é `cdrom...` (0.13.0); a camada SNES lê a ROM do `cdrom0:` desde o
  0.6.0. O OPL refaz a emulação do disco quando o ELF reinicia o IOP (`kit_arm_preparar`). Não espere o pendrive
  quando `argv[0]` começa com `cdrom` (o Tekken V62 faz assim).

## Uso no port

```make
CRIADOR := ../kit/ferramentas/criador
pacote: all
	node $(CRIADOR)/criar.js --config criador/criador.json --elf build/jogo.elf --leia-me pacote/LEIA-ME.txt \
	    --modo app --destino build/pacote
	python3 $(CRIADOR)/montar_criador.py --config criador/criador.json --jogo-js criador/jogo.js \
	    --elf build/jogo.elf --leia-me pacote/LEIA-ME.txt --versao V1 --saida build/pacote/Criar_Jogo_PS2.html
iso: pacote   # teste: a ISO tem o jogo, nunca no git nem no GitHub
	node $(CRIADOR)/criar.js --config criador/criador.json --elf build/jogo.elf --modo iso \
	    --destino "../../ELF OU ISO TESTE" --jogo-js criador/jogo.js ../../ROM/<arquivos do jogo>
```

Testes: `node kit/ferramentas/criador/testar.js` (kit) e um teste do `jogo.js` no port (o do Tekken:
`ps2/criador/testar_jogo.js`, com o disco de verdade se houver). A ISO roda no PCSX2 com `rgforge pc arquivo.iso`.
