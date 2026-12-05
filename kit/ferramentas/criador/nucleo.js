/* Criador comum dos ports (ps2-port-kit 0.13.0) — núcleo.
 *
 * Monta, a partir da cópia do jogo que a pessoa tem, o que vai no pendrive:
 *   - a pasta APPS/<PASTA> (o ELF, title.cfg, LEIA-ME e os arquivos do jogo), para o OPL (aba Aplicativos)
 *     ou o wLaunchELF;
 *   - a ISO para o OPL (CD/ ou DVD/<ID>.<Nome>.iso): SYSTEM.CNF + o ELF + os arquivos do jogo;
 *   - ou os dois.
 * Roda no navegador (dentro do Criar_<Jogo>_PS2.html, montado por montar_criador.py) e no Node
 * (criar.js, para os agentes, e os testes). Nada sai do computador. Arquivos grandes nunca são copiados
 * inteiros para a memória: ZIP e ISO são Blobs feitos de fatias (Blob.slice) dos arquivos escolhidos.
 *
 * Veio do Criador do Tekken 3 (pasta + ZIP por fatias) e do Gravador do Super Mario World (ISO do jogo,
 * com a arrumação do pycdlib que foi testada no OPL). O que muda de port para port fica fora daqui:
 *   - criador.json do port (cfg): nomes, pasta, ID da ISO, textos;
 *   - jogo.js do port: reconhece e confere a cópia do jogo (JogoCriador.conferir).
 */
const CriadorNucleo = (() => {
  'use strict';

  const enc = new TextEncoder();
  const texto = (s) => enc.encode(s);

  /* ---------------------------------------------------------------- CRC32 */
  const tabela = (() => {
    const t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
      let c = n;
      for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1;
      t[n] = c >>> 0;
    }
    return t;
  })();
  /* c: valor parcial (comece com 0 ou sem nada); devolve o CRC32 do que já passou. */
  function crc32(dados, c) {
    c = ((c || 0) ^ 0xFFFFFFFF) >>> 0;
    for (let i = 0; i < dados.length; i++) c = tabela[(c ^ dados[i]) & 0xFF] ^ (c >>> 8);
    return (c ^ 0xFFFFFFFF) >>> 0;
  }
  const hex8 = (n) => (n >>> 0).toString(16).toUpperCase().padStart(8, '0');

  /* ------------------------------------------------------------- pedaços
     Um pedaço é {arq, ini, fim}: uma faixa de um arquivo escolhido (File, Blob do Node ou {name, size,
     slice}). Os arquivos do jogo entram como pedaços: nunca são lidos inteiros. */
  const pedaco = (arq, ini, fim) => ({ arq, ini, fim, tamanho: fim - ini, nome: arq.name });
  const blobDe = (p) => p.arq.slice(p.ini, p.fim);
  async function ler(p, desloc, n) {
    const ini = p.ini + desloc;
    return new Uint8Array(await p.arq.slice(ini, Math.min(ini + n, p.fim)).arrayBuffer());
  }
  /* CRC32 de um pedaço, em fatias de 8 MB; progresso(feito, total). */
  async function crcPedaco(p, progresso) {
    const PASSO = 8 << 20;
    let c = 0;
    for (let i = 0; i < p.tamanho; i += PASSO) {
      c = crc32(await ler(p, i, PASSO), c);
      if (progresso) progresso(Math.min(i + PASSO, p.tamanho), p.tamanho);
    }
    return c;
  }

  /* Um item da lista de gravação: {caminho, dados (Uint8Array) | pedaco, crc?}. */
  const tamanhoDe = (a) => (a.dados ? a.dados.length : a.pedaco.tamanho);
  const parteDe = (a) => (a.dados ? a.dados : blobDe(a.pedaco));

  /* --------------------------------------------------------------- datas
     quando: {ano, mes, dia, hora, min, seg, fuso} (fuso em minutos a leste de UTC; Brasília = -180).
     Sem quando, o relógio do computador. Os testes passam uma data fixa (saída igual byte a byte). */
  function agora(d) {
    d = d || new Date();
    return { ano: d.getFullYear(), mes: d.getMonth() + 1, dia: d.getDate(), hora: d.getHours(),
             min: d.getMinutes(), seg: d.getSeconds(), fuso: -d.getTimezoneOffset() };
  }

  /* ----------------------------------------------------- textos do port */
  function conferirCfg(cfg) {
    const falta = ['titulo', 'pasta', 'elf', 'iso_id', 'iso_nome'].filter((k) => !cfg || !cfg[k]);
    if (falta.length) throw new Error('criador.json sem: ' + falta.join(', '));
    if (!/^[A-Z0-9_]{1,32}$/.test(cfg.pasta)) throw new Error('pasta: só A-Z, 0-9 e _ (ex.: TEKKEN3)');
    /* O OPL tira o ID do nome da ISO e do SYSTEM.CNF: 4 letras, _, 3 algarismos, ., 2 algarismos. */
    if (!/^[A-Z]{4}_[0-9]{3}\.[0-9]{2}$/.test(cfg.iso_id)) throw new Error('iso_id no formato ABCD_000.01');
    if (/[\\/:*?"<>|\x00-\x1f]/.test(cfg.iso_nome)) throw new Error('iso_nome com letra que o FAT32 não aceita');
    nomeSimples(cfg.elf, 'elf');
    if (cfg.leia_me) nomeSimples(cfg.leia_me, 'leia_me');
    /* 0.13.3: os nomes fixos da pasta APPS não podem coincidir entre si */
    const fixos = [cfg.elf, 'title.cfg', cfg.leia_me || 'LEIA-ME.txt'].map((n) => n.toUpperCase());
    if (new Set(fixos).size !== fixos.length) throw new Error('elf, title.cfg e leia_me precisam ter nomes diferentes');
    return cfg;
  }
  /* Nome de arquivo simples (sem pasta, sem "..", sem letra que o FAT32 recusa): revisão 0.13.2. */
  function nomeSimples(n, onde) {
    if (typeof n !== 'string' || !n || n === '.' || n === '..' || n.length > 120 ||
        /[\\/:*?"<>|\x00-\x1f]/.test(n) || /^\s|[\s.]$/.test(n))
      throw new Error('nome de arquivo ruim em ' + onde + ': ' + JSON.stringify(n));
    return n;
  }
  /* Texto ASCII para o PVD da ISO (os campos são a-characters/d-characters). */
  const ascii = (s, so) => String(s).toUpperCase().replace(so, '_');
  const titleCfg = (cfg) => 'title=' + (cfg.title_cfg || cfg.titulo) + '\nboot=' + cfg.elf + '\n';
  const systemCnf = (cfg) => 'BOOT2 = cdrom0:\\' + cfg.iso_id + ';1\r\nVER = 1.00\r\nVMODE = ' +
                             (cfg.iso_vmode || 'NTSC') + '\r\n';
  const pastaApp = (cfg) => 'APPS/' + cfg.pasta + '/';
  /* O OPL separa CD e DVD pela pasta; uma ISO maior que um CD (700 MB) vai para DVD/. */
  const CD_MAX = 700 * 1024 * 1024;
  const caminhoIso = (cfg, bytes) => (bytes > CD_MAX ? 'DVD/' : 'CD/') + cfg.iso_id + '.' + cfg.iso_nome + '.iso';

  /* ----------------------------------------------------------------- ISO
     ISO9660, só a pasta raiz, com a arrumação do pycdlib (a do Gravador do Mario, testada no OPL):
     setores 16 PVD, 17 terminador, 18 versão (vazio), 19 e 21 tabelas de caminho (L e M), 23 a raiz e os
     arquivos em ordem de nome a partir do 24. Os nomes seguem como o port pede (ex.: TEKKEN3_2.BIN;1):
     o cdvdman do PS2 e o do OPL não exigem o 8.3 do nível 1. Devolve um Blob (os dados do jogo não são
     copiados). arquivos: [{nome: 'SYSTEM.CNF;1', dados | pedaco}]. */
  function gerarIsoBlob(arquivos, opcoes) {
    opcoes = opcoes || {};
    const S = 2048;
    const q = opcoes.quando || agora();
    const lista = arquivos.map((a) => ({ ...a, nome: a.nome.toUpperCase() }))
      .sort((a, b) => (a.nome < b.nome ? -1 : a.nome > b.nome ? 1 : 0));
    for (let i = 1; i < lista.length; i++)
      if (lista[i].nome === lista[i - 1].nome) throw new Error('dois arquivos com o nome ' + lista[i].nome);
    let setor = 24;
    for (const a of lista) {
      if (!/^[A-Z0-9_.]+;1$/.test(a.nome) || a.nome.length > 32) throw new Error('nome ruim na ISO: ' + a.nome);
      a.tam = tamanhoDe(a);
      if (a.tam >= 2 ** 32) throw new Error(a.nome + ' passa de 4 GB');
      a.setor = setor;
      setor += Math.max(1, Math.ceil(a.tam / S));
    }
    const total = setor;
    const cab = new Uint8Array(24 * S);   /* setores 0 a 23; os arquivos vêm depois, por fatias */
    const dv = new DataView(cab.buffer);
    const ambos32 = (o, v) => { dv.setUint32(o, v, true); dv.setUint32(o + 4, v, false); };
    const ambos16 = (o, v) => { dv.setUint16(o, v, true); dv.setUint16(o + 2, v, false); };
    const escreve = (o, s, n, preenche) => {
      const b = texto(s);
      for (let i = 0; i < n; i++) cab[o + i] = i < b.length ? b[i] : preenche;
    };
    const fuso15 = Math.round(q.fuso / 15);
    const dataDir = (o) => { cab.set([q.ano - 1900, q.mes, q.dia, q.hora, q.min, q.seg, fuso15 & 0xFF], o); };
    const dataVol = (o) => {
      const p = (n, w) => String(n).padStart(w, '0');
      escreve(o, p(q.ano, 4) + p(q.mes, 2) + p(q.dia, 2) + p(q.hora, 2) + p(q.min, 2) + p(q.seg, 2) + '00', 16, 0);
      cab[o + 16] = fuso15 & 0xFF;
    };
    const registro = (o, setorDados, tamanho, flags, nome) => {
      const n = nome.length, len = 33 + n + (n % 2 === 0 ? 1 : 0);
      cab[o] = len;
      ambos32(o + 2, setorDados);
      ambos32(o + 10, tamanho);
      dataDir(o + 18);
      cab[o + 25] = flags;
      ambos16(o + 28, 1);
      cab[o + 32] = n;
      cab.set(nome, o + 33);
      return len;
    };
    /* PVD */
    const v = 16 * S;
    cab[v] = 1;
    escreve(v + 1, 'CD001', 5, 0);
    cab[v + 6] = 1;
    escreve(v + 8, ascii(opcoes.sistema || 'PLAYSTATION', /[^A-Z0-9_ ]/g).slice(0, 32), 32, 0x20);
    escreve(v + 40, ascii(opcoes.volume || 'PS2_PORT', /[^A-Z0-9_]/g).slice(0, 32), 32, 0x20);
    ambos32(v + 80, total);
    ambos16(v + 120, 1);
    ambos16(v + 124, 1);
    ambos16(v + 128, S);
    ambos32(v + 132, 10);
    dv.setUint32(v + 140, 19, true);
    dv.setUint32(v + 148, 21, false);
    registro(v + 156, 23, S, 2, [0]);
    escreve(v + 190, '', 128, 0x20);
    escreve(v + 318, '', 128, 0x20);
    escreve(v + 446, '', 128, 0x20);
    escreve(v + 574, ascii(opcoes.aplicativo || 'CRIADOR PS2-PORT-KIT - RETROGAMES', /[^A-Z0-9_ .-]/g).slice(0, 128), 128, 0x20);
    escreve(v + 702, '', 37, 0x20);
    escreve(v + 739, '', 37, 0x20);
    escreve(v + 776, '', 37, 0x20);
    dataVol(v + 813);
    dataVol(v + 830);
    escreve(v + 847, '0000000000000000', 16, 0);
    dataVol(v + 864);
    cab[v + 881] = 1;
    escreve(v + 883, '', 512, 0x20);
    /* terminador */
    const t = 17 * S;
    cab[t] = 0xFF;
    escreve(t + 1, 'CD001', 5, 0);
    cab[t + 6] = 1;
    /* tabelas de caminho: só a raiz */
    cab.set([1, 0, 23, 0, 0, 0, 1, 0, 0, 0], 19 * S);
    cab.set([1, 0, 0, 0, 0, 23, 0, 1, 0, 0], 21 * S);
    /* raiz */
    let o = 23 * S;
    o += registro(o, 23, S, 2, [0]);
    o += registro(o, 23, S, 2, [1]);
    for (const a of lista) {
      const nome = texto(a.nome);
      if (o + 34 + nome.length > 24 * S) throw new Error('arquivos demais para a pasta raiz da ISO');
      o += registro(o, a.setor, a.tam, 0, nome);
    }
    const partes = [cab];
    for (const a of lista) {
      partes.push(parteDe(a));
      const sobra = a.tam === 0 ? S : (S - (a.tam % S)) % S;
      if (sobra) partes.push(new Uint8Array(sobra));
    }
    return new Blob(partes, { type: 'application/octet-stream' });
  }

  const ZIP_GRANDE = 'o ZIP passaria de 4 GB: use "Gravar no pendrive" ou baixe um formato de cada vez';

  /* ----------------------------------------------------------------- ZIP
     ZIP sem compressão, Blob de fatias. Sem ZIP64: cada arquivo e o ZIP inteiro abaixo de 4 GB. Cada item
     com pedaço precisa do crc (o do jogo vem conferido por jogo.js); com dados, é calculado aqui. */
  function gerarZipBlob(lista, quando) {
    const q = quando || agora();
    const hora = (q.hora << 11) | (q.min << 5) | (q.seg >> 1);
    const dia = ((q.ano - 1980) << 9) | (q.mes << 5) | q.dia;
    const partes = [], central = [];
    let pos = 0;
    for (const a of lista) {
      const nome = texto(a.caminho);
      const n = tamanhoDe(a);
      const crc = a.dados ? crc32(a.dados) : a.crc;
      if (crc === undefined || crc === null) throw new Error('falta o CRC de ' + a.caminho);
      if (pos + 30 + nome.length + n >= 2 ** 32) throw new Error(ZIP_GRANDE);
      const l = new Uint8Array(30 + nome.length), dl = new DataView(l.buffer);
      dl.setUint32(0, 0x04034B50, true); dl.setUint16(4, 20, true); dl.setUint16(6, 0x0800, true);
      dl.setUint16(10, hora, true); dl.setUint16(12, dia, true); dl.setUint32(14, crc, true);
      dl.setUint32(18, n, true); dl.setUint32(22, n, true); dl.setUint16(26, nome.length, true);
      l.set(nome, 30);
      const c = new Uint8Array(46 + nome.length), dc = new DataView(c.buffer);
      dc.setUint32(0, 0x02014B50, true); dc.setUint16(4, 20, true); dc.setUint16(6, 20, true);
      dc.setUint16(8, 0x0800, true); dc.setUint16(12, hora, true); dc.setUint16(14, dia, true);
      dc.setUint32(16, crc, true); dc.setUint32(20, n, true); dc.setUint32(24, n, true);
      dc.setUint16(28, nome.length, true); dc.setUint32(42, pos, true);
      c.set(nome, 46);
      partes.push(l, parteDe(a));
      central.push(c);
      pos += l.length + n;
    }
    const tamCentral = central.reduce((s, c) => s + c.length, 0);
    if (pos + tamCentral + 22 >= 2 ** 32) throw new Error(ZIP_GRANDE);   /* revisão 0.13.2: o ZIP inteiro */
    const fim = new Uint8Array(22), df = new DataView(fim.buffer);
    df.setUint32(0, 0x06054B50, true); df.setUint16(8, lista.length, true); df.setUint16(10, lista.length, true);
    df.setUint32(12, tamCentral, true); df.setUint32(16, pos, true);
    return new Blob([...partes, ...central, fim], { type: 'application/zip' });
  }

  /* ------------------------------------------------------ o que gravar
     modo: 'app' (pasta APPS), 'iso' (ISO para o OPL) ou 'dois'.
     jogo: o resultado de JogoCriador.conferir: {arquivos: [{nome, pedaco | dados, crc?, naIso?}]}
           (nome = como fica na pasta e na ISO, ex.: TEKKEN3.BIN; naIso: false = só na pasta);
           null = pacote sem o jogo (make pacote).
     extras: [{nome, dados}] que vão junto nos dois (ex.: TRAPACAS.TXT).
     Devolve [{caminho, dados | pedaco | blob, crc?}] relativo à raiz do pendrive. Os arquivos grandes do
     jogo vêm primeiro: se o pendrive encher no meio, o ELF de uma instalação anterior continua inteiro. */
  function arquivosParaGravar({ cfg, modo, elf, leiaMe, jogo, extras, quando }) {
    conferirCfg(cfg);
    modo = modo || 'app';
    if (!['app', 'iso', 'dois'].includes(modo)) throw new Error('modo: app, iso ou dois');
    if (!elf || !elf.length) throw new Error('falta o ELF');
    const doJogo = (jogo && jogo.arquivos) || [];
    extras = extras || [];
    /* revisão 0.13.2/0.13.3: nomes simples e sem repetir (o FAT32 não diferencia maiúsculas), conferidos
       em cada destino: a pasta APPS (com o ELF, title.cfg e LEIA-ME) e a raiz da ISO (SYSTEM.CNF e o ELF). */
    const naApp = modo !== 'iso', naIsoTambem = modo !== 'app';
    const vApp = new Set([cfg.elf, 'title.cfg', cfg.leia_me || 'LEIA-ME.txt'].map((n) => n.toUpperCase()));
    const vIso = new Set(['SYSTEM.CNF', cfg.iso_id]);
    for (const a of [...doJogo.map((x) => ({ ...x, extra: false })), ...extras.map((x) => ({ ...x, extra: true }))]) {
      const k = nomeSimples(a.nome, 'jogo.js').toUpperCase();
      if (naApp) { if (vApp.has(k)) throw new Error('nome repetido na pasta APPS: ' + a.nome); vApp.add(k); }
      if (naIsoTambem && (a.extra || a.naIso !== false)) {
        if (vIso.has(k)) throw new Error('nome repetido na ISO: ' + a.nome);
        vIso.add(k);
      }
    }
    const lista = [];
    if (modo === 'app' || modo === 'dois') {
      const p = pastaApp(cfg);
      for (const a of doJogo) lista.push({ caminho: p + a.nome, dados: a.dados, pedaco: a.pedaco, crc: a.crc });
      lista.push({ caminho: p + cfg.elf, dados: elf });
      lista.push({ caminho: p + 'title.cfg', dados: texto(titleCfg(cfg)) });
      if (leiaMe) lista.push({ caminho: p + (cfg.leia_me || 'LEIA-ME.txt'), dados: texto(leiaMe) });
      for (const e of extras) lista.push({ caminho: p + e.nome, dados: e.dados });
    }
    if (modo === 'iso' || modo === 'dois') {
      const naIso = [
        { nome: 'SYSTEM.CNF;1', dados: texto(systemCnf(cfg)) },
        { nome: cfg.iso_id + ';1', dados: elf },
      ];
      for (const a of doJogo) if (a.naIso !== false) naIso.push({ nome: a.nome + ';1', dados: a.dados, pedaco: a.pedaco });
      for (const e of extras) naIso.push({ nome: e.nome + ';1', dados: e.dados });
      const blob = gerarIsoBlob(naIso, { volume: cfg.iso_volume || cfg.pasta, quando,
                                         aplicativo: 'CRIADOR ' + cfg.titulo.toUpperCase() + ' PS2 - RETROGAMES' });
      lista.push({ caminho: caminhoIso(cfg, blob.size), blob });
    }
    return lista;
  }

  /* ZIP de uma lista de gravação (download quando o navegador não grava na pasta). A ISO dentro do ZIP
     precisa do CRC: calculado aqui, por fatias (progresso(feito, total)). */
  async function zipDaLista(lista, quando, progresso) {
    const itens = [];
    for (const a of lista) {
      if (a.blob) {
        const p = pedaco(a.blob, 0, a.blob.size);
        itens.push({ caminho: a.caminho, pedaco: p, crc: await crcPedaco(p, progresso) });
      } else itens.push(a);
    }
    return gerarZipBlob(itens, quando);
  }

  const blobDoItem = (a) => (a.blob ? a.blob : a.dados ? new Blob([a.dados]) : blobDe(a.pedaco));
  const totalDaLista = (lista) => lista.reduce((s, a) => s + (a.blob ? a.blob.size : tamanhoDe(a)), 0);

  return { crc32, hex8, pedaco, blobDe, ler, crcPedaco, agora, conferirCfg, nomeSimples, titleCfg, systemCnf, pastaApp,
           caminhoIso, CD_MAX, gerarIsoBlob, gerarZipBlob, arquivosParaGravar, zipDaLista, blobDoItem,
           totalDaLista };
})();

if (typeof module !== 'undefined') module.exports = CriadorNucleo;
