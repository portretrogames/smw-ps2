#!/usr/bin/env node
/* Testes do criador comum (node ferramentas/criador/testar.js), sem jogo de verdade: um jogo falso com
 * dois arquivos (um "grande", em pedaços), um ELF falso. Confere a pasta APPS, a ISO (lida de volta por um
 * leitor de ISO9660 daqui e, se houver, pelo pycdlib do Python), o ZIP (zipfile do Python), a página
 * montada e o criar.js de ponta a ponta (duas vezes com a mesma data = ISO igual byte a byte). */
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const N = require('./nucleo.js');

const TMP = fs.mkdtempSync(path.join(os.tmpdir(), 'criador-'));
const CFG = { titulo: 'Jogo Teste', pasta: 'JOGOTESTE', elf: 'jogoteste.elf', iso_id: 'TSTE_000.01',
              iso_nome: 'Jogo Teste', title_cfg: 'Jogo Teste (port nativo)', nome_arquivo: 'JogoTeste' };
const QUANDO = { ano: 2026, mes: 12, dia: 3, hora: 23, min: 30, seg: 0, fuso: -180 };
const elf = new Uint8Array(100000); elf.set([0x7f, 0x45, 0x4c, 0x46]); for (let i = 4; i < elf.length; i++) elf[i] = (i * 7) & 255;
const grande = new Uint8Array(5 * 1048576 + 123); for (let i = 0; i < grande.length; i++) grande[i] = (i * 31 + (i >> 11)) & 255;
const arqGrande = { name: 'faixa1.bin', size: grande.length, slice: (a, b) => new Blob([grande.subarray(a, b)]) };

/* Lê uma ISO9660 de volta: {NOME;1: Uint8Array} da raiz. */
function lerIso(b) {
  const S = 2048, u32 = (o) => b.readUInt32LE(o);
  assert.strictEqual(b.toString('latin1', 16 * S + 1, 16 * S + 6), 'CD001');
  assert.strictEqual(u32(16 * S + 80) * S, b.length, 'tamanho do volume = tamanho da ISO');
  const raiz = u32(16 * S + 156 + 2), out = {};
  for (let o = raiz * S; b[o];) {
    const len = b[o], n = b[o + 32], nome = b.toString('latin1', o + 33, o + 33 + n);
    if (!(n === 1 && b[o + 33] < 2)) out[nome] = b.subarray(u32(o + 2) * S, u32(o + 2) * S + u32(o + 10));
    o += len;
  }
  return out;
}
const blobBuf = async (bl) => Buffer.from(await bl.arrayBuffer());

(async () => {
  /* 1. lista do modo app, sem e com o jogo */
  let l = N.arquivosParaGravar({ cfg: CFG, modo: 'app', elf, leiaMe: 'oi\r\n' });
  assert.deepStrictEqual(l.map((a) => a.caminho), ['APPS/JOGOTESTE/jogoteste.elf', 'APPS/JOGOTESTE/title.cfg', 'APPS/JOGOTESTE/LEIA-ME.txt']);
  assert.strictEqual(new TextDecoder().decode(l[1].dados), 'title=Jogo Teste (port nativo)\nboot=jogoteste.elf\n');
  const p = N.pedaco(arqGrande, 0, grande.length);
  const jogo = { arquivos: [{ nome: 'JOGO.BIN', pedaco: p, crc: await N.crcPedaco(p) },
                            { nome: 'JOGO_2.BIN', dados: new Uint8Array([1, 2, 3]) },
                            { nome: 'SO_PASTA.TXT', dados: new Uint8Array([9]), naIso: false }] };
  assert.strictEqual(jogo.arquivos[0].crc, N.crc32(grande));
  l = N.arquivosParaGravar({ cfg: CFG, modo: 'dois', elf, leiaMe: 'oi', jogo, quando: QUANDO });
  assert.deepStrictEqual(l.map((a) => a.caminho), ['APPS/JOGOTESTE/JOGO.BIN', 'APPS/JOGOTESTE/JOGO_2.BIN',
    'APPS/JOGOTESTE/SO_PASTA.TXT', 'APPS/JOGOTESTE/jogoteste.elf', 'APPS/JOGOTESTE/title.cfg',
    'APPS/JOGOTESTE/LEIA-ME.txt', 'CD/TSTE_000.01.Jogo Teste.iso']);
  console.log('lista app/dois: ok');

  /* 2. ISO */
  const iso = await blobBuf(l[6].blob);
  assert.strictEqual(iso.length % 2048, 0);
  const f = lerIso(iso);
  assert.deepStrictEqual(Object.keys(f).sort(), ['JOGO.BIN;1', 'JOGO_2.BIN;1', 'SYSTEM.CNF;1', 'TSTE_000.01;1']);
  assert.strictEqual(f['SYSTEM.CNF;1'].toString(), 'BOOT2 = cdrom0:\\TSTE_000.01;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n');
  assert.ok(Buffer.from(elf).equals(f['TSTE_000.01;1']));
  assert.ok(Buffer.from(grande).equals(f['JOGO.BIN;1']));
  assert.ok(Buffer.from([1, 2, 3]).equals(f['JOGO_2.BIN;1']));
  fs.writeFileSync(path.join(TMP, 't.iso'), iso);
  let py = 'sem pycdlib';
  try {
    py = execFileSync('python3', ['-c', `
import pycdlib, sys, io
i = pycdlib.PyCdlib(); i.open(sys.argv[1])
nomes = sorted(c.file_identifier().decode() for c in i.list_children(iso_path='/') if c.is_file())
b = io.BytesIO(); i.get_file_from_iso_fp(b, iso_path='/JOGO.BIN;1'); i.close()
print(','.join(nomes), len(b.getvalue()))`, path.join(TMP, 't.iso')]).toString().trim();
    assert.strictEqual(py, `JOGO.BIN;1,JOGO_2.BIN;1,SYSTEM.CNF;1,TSTE_000.01;1 ${grande.length}`);
  } catch (e) { if (!/No module named/.test(String(e.stderr || e.message))) throw e; }
  console.log('ISO: ok (' + py + ')');
  assert.strictEqual(N.caminhoIso(CFG, N.CD_MAX + 1), 'DVD/TSTE_000.01.Jogo Teste.iso');

  /* 3. ZIP de tudo (com a ISO dentro) */
  const zip = await blobBuf(await N.zipDaLista(l, QUANDO));
  fs.writeFileSync(path.join(TMP, 't.zip'), zip);
  const z = execFileSync('python3', ['-c', `
import zipfile, sys
z = zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
print(len(z.namelist()), z.getinfo('APPS/JOGOTESTE/JOGO.BIN').file_size)`, path.join(TMP, 't.zip')]).toString().trim();
  assert.strictEqual(z, `7 ${grande.length}`);
  console.log('ZIP: ok');

  /* 4. erros de configuração */
  assert.throws(() => N.arquivosParaGravar({ cfg: { ...CFG, iso_id: 'TST_1' }, elf }), /iso_id/);
  assert.throws(() => N.arquivosParaGravar({ cfg: { ...CFG, pasta: 'a/b' }, elf }), /pasta/);
  assert.throws(() => N.gerarIsoBlob([{ nome: 'A;1', dados: elf }, { nome: 'a;1', dados: elf }]), /dois arquivos/);
  /* revisão 0.13.2: nomes com pasta ou repetidos (sem diferenciar maiúsculas) */
  const um = (nome) => ({ arquivos: [{ nome, dados: new Uint8Array([1]) }] });
  assert.throws(() => N.arquivosParaGravar({ cfg: CFG, elf, jogo: um('../X.BIN') }), /nome de arquivo ruim/);
  assert.throws(() => N.arquivosParaGravar({ cfg: CFG, elf, jogo: um('a/b.bin') }), /nome de arquivo ruim/);
  assert.throws(() => N.arquivosParaGravar({ cfg: CFG, elf, jogo: um('TITLE.CFG') }), /repetido/);
  assert.throws(() => N.arquivosParaGravar({ cfg: { ...CFG, elf: '../x.elf' }, elf }), /nome de arquivo ruim/);
  assert.throws(() => N.arquivosParaGravar({ cfg: { ...CFG, elf: 'title.cfg' }, elf }), /nomes diferentes/);
  /* 0.13.3: cada destino tem os seus nomes: SYSTEM.CNF do jogo só conflita na ISO */
  assert.ok(N.arquivosParaGravar({ cfg: CFG, modo: 'app', elf, jogo: um('SYSTEM.CNF') }).length === 3);
  assert.throws(() => N.arquivosParaGravar({ cfg: CFG, modo: 'iso', elf, jogo: um('SYSTEM.CNF') }), /repetido na ISO/);
  assert.ok(N.arquivosParaGravar({ cfg: CFG, modo: 'iso', elf, jogo: um('TITLE.CFG') }).length === 1);
  console.log('erros: ok');

  /* 5. criar.js de ponta a ponta, com um jogo.js falso */
  const dir = path.join(TMP, 'port');
  fs.mkdirSync(dir);
  fs.writeFileSync(path.join(dir, 'criador.json'), JSON.stringify(CFG));
  fs.writeFileSync(path.join(dir, 'jogo.elf'), elf);
  fs.writeFileSync(path.join(dir, 'faixa1.bin'), grande);
  fs.writeFileSync(path.join(dir, 'jogo.js'), `
const JogoCriador = { conferir: async (arqs) => {
  const N = CriadorNucleo, a = arqs[0], p = N.pedaco(a, 0, a.size);
  return { arquivos: [{ nome: 'JOGO.BIN', pedaco: p, crc: await N.crcPedaco(p) }], itens: [{ classe: 'ok', html: 'teste' }] };
} };
if (typeof module !== 'undefined') module.exports = JogoCriador;`);
  const criar = (destino) => execFileSync('node', [path.join(__dirname, 'criar.js'), '--config', path.join(dir, 'criador.json'),
    '--elf', path.join(dir, 'jogo.elf'), '--modo', 'dois', '--destino', destino, '--data', '2026-12-03T23:30:00-03:00',
    '--jogo-js', path.join(dir, 'jogo.js'), path.join(dir, 'faixa1.bin')]).toString();
  const s1 = criar(path.join(TMP, 'd1')), s2 = criar(path.join(TMP, 'd2'));
  assert.match(s1, /CRIADOR: OK/);
  const i1 = fs.readFileSync(path.join(TMP, 'd1/CD/TSTE_000.01.Jogo Teste.iso'));
  const i2 = fs.readFileSync(path.join(TMP, 'd2/CD/TSTE_000.01.Jogo Teste.iso'));
  assert.ok(i1.equals(i2), 'mesma data = mesma ISO');
  assert.ok(fs.readFileSync(path.join(TMP, 'd1/APPS/JOGOTESTE/JOGO.BIN')).equals(Buffer.from(grande)));
  assert.ok(Buffer.from(grande).equals(lerIso(i1)['JOGO.BIN;1']));
  assert.ok(!fs.readdirSync(path.join(TMP, 'd1/APPS/JOGOTESTE')).some((n) => n.endsWith('.criando')));
  const so = execFileSync('node', [path.join(__dirname, 'criar.js'), '--config', path.join(dir, 'criador.json'),
    '--elf', path.join(dir, 'jogo.elf'), '--destino', path.join(TMP, 'd3')]).toString();
  assert.match(so, /CRIADOR: OK/);
  assert.deepStrictEqual(fs.readdirSync(path.join(TMP, 'd3/APPS/JOGOTESTE')).sort(), ['jogoteste.elf', 'title.cfg']);
  const base = ['--config', path.join(dir, 'criador.json'), '--elf', path.join(dir, 'jogo.elf'), '--modo', 'iso',
    '--jogo-js', path.join(dir, 'jogo.js'), path.join(dir, 'faixa1.bin')];
  execFileSync('node', [path.join(__dirname, 'criar.js'), ...base, '--destino', path.join(TMP, 'z1'), '--data', '2026-12-04T02:30:00Z']);
  execFileSync('node', [path.join(__dirname, 'criar.js'), ...base, '--destino', path.join(TMP, 'z2'), '--data', '2026-12-04T02:30:00Z']);
  const zi = fs.readFileSync(path.join(TMP, 'z1/CD/TSTE_000.01.Jogo Teste.iso'));
  assert.ok(zi.equals(fs.readFileSync(path.join(TMP, 'z2/CD/TSTE_000.01.Jogo Teste.iso'))), 'data em UTC (Z) = mesma ISO');
  /* a data gravada no PVD é a pedida, em UTC (fuso 0), qualquer que seja o fuso do computador */
  assert.strictEqual(zi.toString('latin1', 16 * 2048 + 813, 16 * 2048 + 829), '2026120402300000');
  assert.strictEqual(zi[16 * 2048 + 829], 0);
  for (const d of ['2026-02-30T12:00:00Z', '2026-12-04']) {
    let saida = '';
    try { execFileSync('node', [path.join(__dirname, 'criar.js'), ...base, '--destino', path.join(TMP, 'z4'), '--data', d]); }
    catch (e) { saida = e.stdout.toString(); }
    assert.match(saida, /--data inválida/, d);
  }
  let ruim = '';
  try { execFileSync('node', [path.join(__dirname, 'criar.js'), ...base, '--destino', path.join(TMP, 'z3'), '--data', 'ontem']); }
  catch (e) { ruim = e.stdout.toString(); }
  assert.match(ruim, /CRIADOR: ERRO --data inválida/);
  console.log('criar.js: ok (pasta + ISO iguais com a mesma data; pacote sem o jogo)');

  /* 6. a página montada tem tudo trocado */
  execFileSync('python3', [path.join(__dirname, 'montar_criador.py'), '--config', path.join(dir, 'criador.json'),
    '--jogo-js', path.join(dir, 'jogo.js'), '--elf', path.join(dir, 'jogo.elf'), '--versao', 'V1',
    '--saida', path.join(TMP, 'Criar.html')]);
  const html = fs.readFileSync(path.join(TMP, 'Criar.html'), 'utf8');
  assert.ok(!html.includes('@@') && html.includes('const CriadorNucleo') && html.includes('JogoCriador'));
  console.log('montar_criador.py: ok');
  fs.rmSync(TMP, { recursive: true, force: true });
  console.log('criador: testes OK');
})().catch((e) => { console.error(e); process.exit(1); });
