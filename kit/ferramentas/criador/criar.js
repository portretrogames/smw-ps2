#!/usr/bin/env node
/* criar.js — o criador comum no PC (ps2-port-kit 0.13.0): o mesmo núcleo e o mesmo jogo.js da página
 * Criar_<Jogo>_PS2.html, pela linha de comando, para os agentes e o "make pacote".
 *
 *   node kit/ferramentas/criador/criar.js --config ps2/criador/criador.json --elf tekken3.elf \
 *        [--leia-me pacote/LEIA-ME.txt] [--modo app|iso|dois] --destino "../ELF OU ISO TESTE" \
 *        [--jogo-js ps2/criador/jogo.js ARQUIVOS_DO_JOGO...] [--data 2026-12-03T12:00:00-03:00]
 *
 * Sem --jogo-js (e sem arquivos): só o pacote do port (APPS/<PASTA> com ELF, title.cfg, LEIA-ME), o que
 * vai no GitHub. Com o jogo: a pasta APPS completa, a ISO para o OPL (CD/ ou DVD/) ou os dois, como a
 * página faz. Cada arquivo é gravado num temporário e trocado no fim (nada pela metade).
 * Saída: uma linha por arquivo e "CRIADOR: OK" (código 0); erro: "CRIADOR: ERRO ..." (código 1).
 */
'use strict';
const fs = require('fs');
const path = require('path');
const { Readable } = require('stream');
const { pipeline } = require('stream/promises');

const N = require('./nucleo.js');
globalThis.CriadorNucleo = N;      /* o jogo.js do port usa o mesmo nome que na página */

function args(v) {
  const a = { arquivos: [], modo: 'app' };
  for (let i = 0; i < v.length; i++) {
    const k = v[i];
    const valor = () => { if (i + 1 >= v.length) throw new Error('falta o valor de ' + k); return v[++i]; };
    if (k === '--config') a.config = valor();
    else if (k === '--elf') a.elf = valor();
    else if (k === '--leia-me') a.leiaMe = valor();
    else if (k === '--modo') a.modo = valor();
    else if (k === '--destino') a.destino = valor();
    else if (k === '--jogo-js') a.jogoJs = valor();
    else if (k === '--data') a.data = valor();
    else if (k === '-h' || k === '--help') a.ajuda = true;
    else if (k.startsWith('--')) throw new Error('opção desconhecida: ' + k);
    else a.arquivos.push(k);
  }
  return a;
}

/* Um arquivo do disco como o File do navegador ({name, size, slice}), sem ler tudo. */
async function arquivo(p) {
  if (typeof fs.openAsBlob !== 'function') throw new Error('precisa do Node 20 ou mais novo (fs.openAsBlob)');
  const blob = await fs.openAsBlob(p);
  return { name: path.basename(p), size: blob.size, slice: (a, b) => blob.slice(a, b) };
}

async function grava(destino, item) {
  const alvo = path.join(destino, ...item.caminho.split('/'));
  fs.mkdirSync(path.dirname(alvo), { recursive: true });
  /* revisão 0.13.2/0.13.3: temporário único e curto, na mesma pasta (duas execuções não escrevem no mesmo
     arquivo; o nome não passa de 255 bytes). Duas execuções no mesmo destino ainda trocam arquivo a arquivo:
     não rode duas ao mesmo tempo na mesma pasta. */
  const tmp = path.join(path.dirname(alvo), '.criando-' + process.pid + '-' + Math.random().toString(36).slice(2, 8));
  try {
    await pipeline(Readable.fromWeb(N.blobDoItem(item).stream()), fs.createWriteStream(tmp));
    fs.renameSync(tmp, alvo);
  } catch (e) { fs.rmSync(tmp, { force: true }); throw e; }
  return { alvo, bytes: fs.statSync(alvo).size };
}

async function main() {
  const a = args(process.argv.slice(2));
  if (a.ajuda || !a.config || !a.elf || !a.destino) {
    console.log('uso: criar.js --config criador.json --elf jogo.elf --destino PASTA [--leia-me LEIA-ME.txt]\n' +
                '                [--modo app|iso|dois] [--jogo-js jogo.js ARQUIVOS...] [--data ISO8601]');
    return a.ajuda ? 0 : 1;
  }
  const cfg = N.conferirCfg(JSON.parse(fs.readFileSync(a.config, 'utf8')));
  const elf = new Uint8Array(fs.readFileSync(a.elf));
  const leiaMe = a.leiaMe ? fs.readFileSync(a.leiaMe, 'utf8').replace(/\r\n/g, '\n').replace(/\n/g, '\r\n') : '';
  let jogo = null;
  if (a.jogoJs || a.arquivos.length) {
    if (!a.jogoJs || !a.arquivos.length) throw new Error('--jogo-js e os arquivos do jogo vão juntos');
    const J = require(path.resolve(a.jogoJs));
    const arqs = [];
    for (const p of a.arquivos) arqs.push(await arquivo(p));
    let ultimo = '';
    jogo = await J.conferir(arqs, (t) => { if (t !== ultimo) { ultimo = t; console.log('  ' + t + '...'); } });
    for (const i of jogo.itens || []) console.log((i.classe === 'warn' ? '  AVISO ' : '  ok    ') + i.html.replace(/<[^>]+>/g, ''));
  } else if (a.modo !== 'app') throw new Error('ISO sem o jogo não serve: passe --jogo-js e os arquivos');
  let quando;
  if (a.data) {   /* revisão 0.13.2/0.13.3: AAAA-MM-DDTHH:MM[:SS][Z|±HH:MM]; dia que não existe é erro; Z = UTC;
                     sem fuso = hora do computador */
    const m = a.data.match(/^(\d{4})-(\d{2})-(\d{2})T(\d{2}):(\d{2})(?::(\d{2}))?(Z|[+-]\d{2}:\d{2})?$/i);
    const t = m ? new Date(a.data).getTime() : NaN;
    const dia = m ? new Date(Date.UTC(+m[1], +m[2] - 1, +m[3])) : null;
    if (!Number.isFinite(t) || dia.getUTCMonth() !== +m[2] - 1 || dia.getUTCDate() !== +m[3] || +m[4] > 23 || +m[5] > 59 || +(m[6] || 0) > 59)
      throw new Error('--data inválida (use AAAA-MM-DDTHH:MM:SS-03:00): ' + a.data);
    quando = N.agora(new Date(t));
  }
  const mFuso = a.data && a.data.match(/(?:([+-])(\d\d):(\d\d)|Z)$/i);
  if (quando && mFuso) {
    const m = mFuso;
    const fuso = m[1] ? (m[1] === '-' ? -1 : 1) * (Number(m[2]) * 60 + Number(m[3])) : 0;
    const d = new Date(new Date(a.data).getTime() + fuso * 60000);
    Object.assign(quando, { ano: d.getUTCFullYear(), mes: d.getUTCMonth() + 1, dia: d.getUTCDate(),
                            hora: d.getUTCHours(), min: d.getUTCMinutes(), seg: d.getUTCSeconds(), fuso });
  }
  const lista = N.arquivosParaGravar({ cfg, modo: a.modo, elf, leiaMe, jogo, quando });
  for (const item of lista) {
    const r = await grava(a.destino, item);
    console.log(`  ${item.caminho} (${r.bytes} bytes)`);
  }
  console.log('CRIADOR: OK');
  return 0;
}

main().then((c) => process.exit(c), (e) => { console.log('CRIADOR: ERRO ' + (e.codigo ? e.codigo + ' ' : '') + e.message); process.exit(1); });
