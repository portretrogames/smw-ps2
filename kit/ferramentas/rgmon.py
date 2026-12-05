#!/usr/bin/env python3
"""rgmon.py - painel do monitor da Retrogames no PC (kit/include/kit/monitor.h).

  python3 rgmon.py                        # painel ao vivo (porta 7700)
  python3 rgmon.py --csv quadros.csv      # painel + grava todos os quadros em CSV
  python3 rgmon.py --sem-painel --por 20  # só texto, uma linha por segundo, por 20 s (bom para agentes)
  python3 rgmon.py ler 0x00100000 256     # lê memória do EE (pelo IOP; o jogo continua)
  python3 rgmon.py ler-iop 0x1000 64      # lê memória do IOP
  python3 rgmon.py dump 0x00100000 0x10000 saida.bin   # lê um trecho grande em pedaços de 1 KB
O PS2 só responde leituras vindas do ip_pc configurado no jogo (padrão 192.168.18.114).

Ciclos do EE: 294.912.000 por segundo. Um quadro a 60 Hz tem 4.915.200 ciclos (16,67 ms).
Os contadores PCR0/PCR1 contam o evento escolhido no jogo (padrão 6 = falhas de cache; qual dos
dois é instrução e qual é dado está anotado no ESTUDO do kit depois do teste no PS2 real).
O PCSX2 não conta falhas de cache: no emulador esses campos ficam em 0.
"""
import argparse, csv, os, socket, struct, sys, time

EE_HZ = 294_912_000
CAB = struct.Struct('<4sBBHIII')          # 20 bytes
REG = struct.Struct('<5I8I3i')            # 64 bytes
MAGICO = 0x314E4F4D                       # "MON1" (KIT_MON_MAGICO)
CAB_ANEL = 128                            # offsetof(kit_mon_anel_t, r)


def confere_formato():
    """0.9.0 (desembaraçar F): o formato vem do kit/include/kit/monitor.h; se ele estiver ao lado
    (kit/ferramentas -> kit/include), confere que os números daqui batem. Só avisa."""
    h = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'include', 'kit', 'monitor.h')
    try:
        txt = open(h, encoding='utf-8').read()
    except OSError:
        return
    import re
    m = re.search(r'#define\s+KIT_MON_MAGICO\s+0x([0-9A-Fa-f]+)', txt)
    sec = re.search(r'#define\s+KIT_MON_SECOES\s+(\d+)', txt)
    val = re.search(r'#define\s+KIT_MON_VALORES\s+(\d+)', txt)
    erros = []
    if not m or int(m.group(1), 16) != MAGICO:
        erros.append('KIT_MON_MAGICO')
    if not sec or not val or int(sec.group(1)) != 8 or int(val.group(1)) != 3:   # REG: 5I 8I 3i
        erros.append('registro (KIT_MON_SECOES 8 / KIT_MON_VALORES 3)')
    if erros:
        print('AVISO: rgmon.py não bate com o monitor.h: ' + ', '.join(erros), file=sys.stderr)


NOMES_EVENTO = {1: 'ciclos', 2: 'instr.', 3: 'desvios', 4: 'BTAC/TLB', 5: 'TLB', 6: 'falhas cache',
                12: 'instr. completas', 15: 'load/store'}


def ms(ciclos):
    return ciclos * 1000.0 / EE_HZ


def kb(b):
    return b / 1024.0


class Estado:
    def __init__(self):
        self.nomes = ['resto'] + [''] * 7
        self.eventos = (6, 6)
        self.heap_total = 0
        self.iop_livre = self.iop_maior = 0
        self.quadros = []          # últimos ~2 s
        self.total = 0
        self.perdidos = 0
        self.ultimo_seq = None
        self.pior_ms = 0.0
        self.visto = 0.0
        self.ola = False


def trata(est, dados, gravador):
    if len(dados) < CAB.size or dados[:4] != b'RGM1':
        return
    _, tipo, n, tam, livre, maior, extra = CAB.unpack_from(dados)
    if tam < CAB.size or tam > len(dados):          # pacote truncado ou malformado: ignora
        return
    if tipo == 1 and tam - CAB.size < n * REG.size:
        return
    est.iop_livre, est.iop_maior, est.visto = livre, maior, time.time()
    corpo = dados[CAB.size:tam]
    if tipo == 4:
        est.ola = True
    elif tipo == 2 and len(corpo) >= CAB_ANEL:
        eventos, heap_total = struct.unpack_from('<II', corpo, 16)
        est.eventos = (eventos & 0xFF, (eventos >> 8) & 0xFF)
        est.heap_total = heap_total
        for i in range(8):
            nm = corpo[32 + i * 12:32 + i * 12 + 12].split(b'\0')[0].decode('utf-8', 'replace')
            if nm:
                est.nomes[i] = nm
    elif tipo == 1:
        for k in range(n):
            v = REG.unpack_from(corpo, k * 64)
            seq, ciclos, e0, e1, heap = v[:5]
            secao, valor = v[5:13], v[13:16]
            if est.ultimo_seq is not None:
                dif = (seq - est.ultimo_seq) & 0xFFFFFFFF
                if dif == 0 or dif > 0x80000000:     # repetido ou atrasado: já contado
                    continue
                est.perdidos += dif - 1
            est.ultimo_seq = seq
            est.total += 1
            q = dict(seq=seq, ms=ms(ciclos), e0=e0, e1=e1, heap=heap, secao=[ms(c) for c in secao], valor=valor)
            est.quadros.append(q)
            est.pior_ms = max(est.pior_ms, q['ms'])
            if gravador:
                gravador.writerow([seq, '%.3f' % q['ms'], e0, e1, heap] + ['%.3f' % s for s in q['secao']] + list(valor))
        est.quadros = est.quadros[-120:]


def resumo(est):
    q = est.quadros
    if not q:
        return None
    n = len(q)
    med = sum(x['ms'] for x in q) / n
    pior = max(x['ms'] for x in q)
    acima = sum(1 for x in q if x['ms'] > 17.5)
    sec = [sum(x['secao'][i] for x in q) / n for i in range(8)]
    e0 = sum(x['e0'] for x in q) / n
    e1 = sum(x['e1'] for x in q) / n
    return dict(n=n, med=med, pior=pior, fps=1000.0 / med if med else 0, acima=acima, sec=sec, e0=e0, e1=e1,
                heap=q[-1]['heap'], valor=q[-1]['valor'])


def barra(v, total, larg=30):
    k = int(round(larg * min(v / total, 1.0))) if total else 0
    return '█' * k + '·' * (larg - k)


def painel(est, args):
    r = resumo(est)
    linhas = ['\x1b[H\x1b[2J', 'rgmon — Retrogames   porta %d   %s' % (
        args.porta, time.strftime('%H:%M:%S'))]
    if not r:
        linhas.append('esperando dados do PS2... (o jogo chamou kit_monitor_iniciar? o IP do PC está certo?)')
        print('\n'.join(linhas), flush=True)
        return
    atraso = time.time() - est.visto
    linhas.append('quadro: média %.2f ms (%.1f qps)  pior %.2f ms  acima de 17,5 ms: %d de %d   pior desde o início %.2f ms'
                  % (r['med'], r['fps'], r['pior'], r['acima'], r['n'], est.pior_ms))
    linhas.append('quadros recebidos %d  perdidos no caminho %d  último pacote há %.1f s' % (est.total, est.perdidos, atraso))
    linhas.append('')
    linhas.append('seções (média por quadro):')
    for i, nm in enumerate(est.nomes):
        if r['sec'][i] > 0.0005 or (nm and i):
            linhas.append('  %-11s %6.2f ms  %s' % (nm or '#%d' % i, r['sec'][i], barra(r['sec'][i], 16.67)))
    ev0 = NOMES_EVENTO.get(est.eventos[0], 'ev%d' % est.eventos[0])
    ev1 = NOMES_EVENTO.get(est.eventos[1], 'ev%d' % est.eventos[1])
    linhas.append('')
    linhas.append('EE: PCR0 %s %.0f/quadro   PCR1 %s %.0f/quadro' % (ev0, r['e0'], ev1, r['e1']))
    linhas.append('heap: %.0f KB em uso de %.0f KB (arena)' % (kb(r['heap']), kb(est.heap_total)))
    linhas.append('IOP: %.0f KB livres (maior bloco %.0f KB) de 2048 KB' % (kb(est.iop_livre), kb(est.iop_maior)))
    if any(r['valor']):
        linhas.append('valores do jogo: %s' % '  '.join(str(v) for v in r['valor']))
    alertas = []
    if r['acima']:
        alertas.append('%d quadros passaram de 17,5 ms' % r['acima'])
    if est.iop_livre and est.iop_livre < 64 * 1024:
        alertas.append('IOP com menos de 64 KB livres')
    if atraso > 2:
        alertas.append('sem pacotes há %.0f s (jogo travou?)' % atraso)
    if alertas:
        linhas.append('')
        linhas.append('\x1b[31mATENÇÃO: ' + '; '.join(alertas) + '\x1b[0m')
    print('\n'.join(linhas), flush=True)


def linha_texto(est):
    r = resumo(est)
    if not r:
        return 'sem dados ainda'
    sec = ' '.join('%s=%.2f' % (est.nomes[i] or '#%d' % i, r['sec'][i]) for i in range(8) if r['sec'][i] > 0.0005)
    return ('quadro_ms=%.2f pior=%.2f qps=%.1f acima17=%d pcr0=%.0f pcr1=%.0f heap_kb=%.0f iop_livre_kb=%.0f perdidos=%d %s'
            % (r['med'], r['pior'], r['fps'], r['acima'], r['e0'], r['e1'], kb(r['heap']), kb(est.iop_livre), est.perdidos, sec))


def escutar(args):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('0.0.0.0', args.porta))
    s.settimeout(0.2)
    est = Estado()
    arq = open(args.csv, 'w', newline='') if args.csv else None
    grav = csv.writer(arq) if arq else None
    if grav:
        grav.writerow(['seq', 'quadro_ms', 'pcr0', 'pcr1', 'heap'] + ['secao%d_ms' % i for i in range(8)] + ['valor0', 'valor1', 'valor2'])
    fim = time.time() + args.por if args.por else None
    prox = 0
    try:
        while fim is None or time.time() < fim:
            try:
                dados, _ = s.recvfrom(4096)
                trata(est, dados, grav)
            except socket.timeout:
                pass
            if time.time() >= prox:
                prox = time.time() + (1.0 if args.sem_painel else 0.5)
                if args.sem_painel:
                    print(time.strftime('%H:%M:%S'), linha_texto(est), flush=True)
                else:
                    painel(est, args)
    except KeyboardInterrupt:
        pass
    finally:
        if arq:
            arq.close()
    return 0 if est.total else 1


def ler(sock, args, letra, endereco, tam):
    """Pede uma leitura e espera a resposta CERTA (mesmo comando e endereço, do PS2), até 2 s."""
    sock.sendto(struct.pack('<cII', letra, endereco, tam), (args.ps2, args.porta))
    prazo = time.time() + 2.0
    while True:
        sock.settimeout(max(0.05, prazo - time.time()))
        dados, de = sock.recvfrom(4096)
        if de[0] != args.ps2 or len(dados) < CAB.size or dados[:4] != b'RGM1':
            continue
        _, tipo, cmd, t, _, _, end = CAB.unpack_from(dados)
        if tipo != 3 or cmd != letra[0] or end != endereco or t < CAB.size or t > len(dados):
            continue                                  # resposta velha de outro pedido
        return dados[CAB.size:t]


def hexdump(base, d):
    for i in range(0, len(d), 16):
        b = d[i:i + 16]
        print('%08X  %-48s %s' % (base + i, ' '.join('%02X' % x for x in b),
                                  ''.join(chr(x) if 32 <= x < 127 else '.' for x in b)))


def bancada():
    """Padrões do ~/.config/retrogames/bancada.conf (um lugar só para a bancada, kit 0.7.1)."""
    conf = {}
    try:
        with open(os.environ.get('RG_BANCADA_CONF', os.path.expanduser('~/.config/retrogames/bancada.conf'))) as f:
            for linha in f:
                linha = linha.strip()
                if linha and not linha.startswith('#') and '=' in linha:
                    k, v = linha.split('=', 1)
                    conf[k.strip()] = v.strip()
    except OSError:
        pass
    return conf


def main():
    confere_formato()
    cb = bancada()
    ap = argparse.ArgumentParser(description='monitor da Retrogames (PC)')
    ap.add_argument('acao', nargs='?', default='painel', choices=['painel', 'ler', 'ler-iop', 'dump'])
    ap.add_argument('resto', nargs='*')
    ap.add_argument('--porta', type=int, default=int(cb.get('MONITOR_PORTA', 7700)))
    ap.add_argument('--ps2', default=cb.get('PS2_IP', '192.168.18.250'))
    ap.add_argument('--csv')
    ap.add_argument('--sem-painel', action='store_true')
    ap.add_argument('--por', type=float, default=0, help='segundos (0 = até Ctrl+C)')
    a = ap.parse_args()
    if a.acao == 'painel':
        return escutar(a)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)   # um só, também no dump
    try:
        if a.acao in ('ler', 'ler-iop'):
            end, tam = int(a.resto[0], 0), int(a.resto[1], 0) if len(a.resto) > 1 else 256
            d = ler(sock, a, b'L' if a.acao == 'ler' else b'I', end, min(tam, 1024))
            if not d:
                print('o PS2 recusou a leitura (endereço fora da memória?)')
                return 1
            hexdump(end, d)
        else:
            end, tam, saida = int(a.resto[0], 0), int(a.resto[1], 0), a.resto[2]
            with open(saida, 'wb') as f:
                feito = 0
                while feito < tam:
                    pedaço = min(1024, tam - feito)
                    d = ler(sock, a, b'L', end + feito, pedaço)
                    if not d:
                        print('parou em %08X' % (end + feito))
                        return 1
                    f.write(d)
                    feito += len(d)
            print('%d bytes gravados em %s' % (feito, saida))
    except socket.timeout:
        print('o PS2 não respondeu em %s:%d (o jogo está com o monitor ligado? este PC é o ip_pc dele?)' % (a.ps2, a.porta))
        return 2
    finally:
        sock.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())
