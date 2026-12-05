#!/usr/bin/env python3
"""som_bancada.py <som.wav> [segundos]: resumo do som gravado da placa de captura da bancada (testes/rodar_port_ps2.sh SOM=s).

Mostra o nível médio (dBFS), o pico, quantas janelas de 20 ms ficaram mudas (abaixo de -60 dBFS) e o maior trecho
mudo seguido. Serve para comparar duas rodadas na mesma cena (ELF antigo e novo): o som do jogo tem de existir e
não pode ter buracos que antes não tinha. Não julga timbre (para isso: kit/snes/testes/som). Só biblioteca padrão.
Com [segundos], sai com 1 se a gravação tiver menos de 90% disso (captura que parou antes)."""
import array
import math
import sys
import wave


def main():
    if len(sys.argv) not in (2, 3):
        print(__doc__)
        return 2
    try:
        pedido = float(sys.argv[2]) if len(sys.argv) == 3 else 0.0
    except ValueError:
        print(f"som: segundos inválidos: {sys.argv[2]!r}")
        return 2
    with wave.open(sys.argv[1], "rb") as w:
        canais, largura, taxa, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        if largura != 2:
            print(f"som: só PCM de 16 bits (este tem {largura * 8})")
            return 1
        dados = array.array("h", w.readframes(n))
    if sys.byteorder != "little":
        dados.byteswap()
    if not dados:
        print("som: arquivo vazio")
        return 1
    passo = max(1, taxa * 20 // 1000) * canais   # janela de 20 ms, todos os canais
    janelas, mudas, seguidas, maior = 0, 0, 0, 0
    soma_total, pico = 0.0, 0
    for i in range(0, len(dados) - passo + 1, passo):
        bloco = dados[i:i + passo]
        q = sum(v * v for v in bloco)
        soma_total += q
        pico = max(pico, max(bloco), -min(bloco))
        rms = math.sqrt(q / len(bloco)) / 32768.0
        janelas += 1
        if rms < 0.001:   # -60 dBFS
            mudas += 1
            seguidas += 1
            maior = max(maior, seguidas)
        else:
            seguidas = 0
    if not janelas:
        print("som: gravação curta demais")
        return 1
    rms_total = math.sqrt(soma_total / (janelas * passo)) / 32768.0
    db = 20 * math.log10(rms_total) if rms_total > 0 else -120.0
    segundos = len(dados) / canais / taxa
    print(f"som: {segundos:.1f} s, {taxa} Hz, {canais} canais; nível {db:.1f} dBFS, "
          f"pico {pico / 32768.0:.2f}; mudas {mudas} de {janelas} janelas de 20 ms "
          f"({100.0 * mudas / janelas:.1f}%), maior trecho mudo {maior * 20} ms")
    if pedido > 0 and segundos < 0.9 * pedido:
        print(f"som: ERRO: {segundos:.1f} s gravados de {pedido:.0f} pedidos")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
