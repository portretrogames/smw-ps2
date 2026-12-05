#!/usr/bin/env python3
"""confere_irx.py IRX... — o FileSiz de cada LOAD tem de ser múltiplo de 4 (kit 0.3.1).

O IOP do console zera a .bss a partir do fim do conteúdo com escritas de 4 bytes e trava ao carregar um IRX
cujo FileSiz não é múltiplo de 4 (ex.: um u16 com valor inicial no fim da .data); o PCSX2 aceita.
Saída 0 = todos bons; 1 = algum reprovado (com o nome e os tamanhos). Usado pelo kit.mk e pelos scripts dos
ports que compilam IRX por conta própria (0.9.1; antes cada um tinha a sua cópia em uma linha).
"""
import struct, sys


def ruins(caminho):
    d = open(caminho, 'rb').read()
    if len(d) < 52 or d[:4] != b'\x7fELF' or d[4] != 1 or d[5] != 1:
        return ['não é ELF32 little-endian']
    po = struct.unpack_from('<I', d, 28)[0]
    es, n = struct.unpack_from('<HH', d, 42)
    if n == 0 or es < 32 or po + n * es > len(d):
        return ['tabela de programas inválida']
    ph = [struct.unpack_from('<8I', d, po + i * es) for i in range(n)]
    return [hex(p[4]) for p in ph if p[0] == 1 and p[4] % 4]


def main():
    if len(sys.argv) < 2:
        print(__doc__.strip()); return 2
    falhou = 0
    for c in sys.argv[1:]:
        b = ruins(c)
        if b:
            print('ERRO: %s reprovado (%s): IRX com FileSiz nao multiplo de 4 trava o IOP do console ao carregar'
                  % (c, ','.join(b)), file=sys.stderr)
            falhou = 1
    return falhou


if __name__ == '__main__':
    sys.exit(main())
