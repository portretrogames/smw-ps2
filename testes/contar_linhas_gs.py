"""Conta as linhas que um desenho pelo GS (como o do port do Rock n' Roll Racing) teria de
deixar para o desenhador de software, nas salas do testes/salas.json.

So mede (testes/contar_linhas_gs.c explica as regras). Cada sala e carregada pelo
motor e jogada com as entradas fixas do salas.c; o titulo, o arquivo 1 e a primeira
fase (o roteiro inicial) aparecem a parte, como INICIO.

    python3 testes/contar_linhas_gs.py "../ROM/Super Mario World (USA).zip"
    python3 testes/contar_linhas_gs.py JOGO --quadros 600 --relatorio contagem.json

A copia do jogo vai para uma pasta temporaria a cada rodada (apagada no fim)."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
from tempfile import TemporaryDirectory

MOTIVOS = ["modo7", "modo_outro", "tiles16", "mosaico", "janela", "recorte", "mistura",
           "mistura_fundo_bg3", "mistura_fundo", "mistura_fixa", "cor_direta", "hires"]


def compilar(pasta, testes, cc):
    fonte = testes.parent / "Fonte"
    unidades = sorted((fonte / "engine" / "src").rglob("*.c"))
    unidades += [fonte / "ps2" / "files.c", fonte / "ps2" / "game.c", fonte / "ps2" / "registro.c",
                 testes / "contar_linhas_gs.c"]
    cflags = ["-O2", "-std=gnu11", "-fno-strict-aliasing", "-fwrapv",
              "-ffunction-sections", "-fdata-sections"]
    pkg = ["pkg-config", "minizip", "zlib"]
    inc = shlex.split(subprocess.check_output([*pkg, "--cflags"], text=True))
    libs = shlex.split(subprocess.check_output([*pkg, "--libs"], text=True))
    binario = pasta / "contar_linhas_gs"
    subprocess.run([cc, *cflags, *inc, "-I", fonte / "engine", "-I", fonte / "ps2",
                    *unidades, "-Wl,--gc-sections", "-Wl,--wrap=ppu_runLine", *libs, "-lm",
                    "-o", binario], check=True)
    return binario


def ler_linha(texto):
    """'X linhas=1 gs=1 ... modo7=0/0 ...' -> dicionario (motivos: [primeiro, qualquer])."""
    d = {}
    for campo in texto.split():
        if "=" not in campo:
            continue
        k, v = campo.split("=", 1)
        if "/" in v:
            a, b = v.split("/")
            d[k] = [int(a), int(b)]
        elif v.isdigit():
            d[k] = int(v)
    return d


def somar(itens):
    total = {"linhas": 0, "gs": 0, "gs_clut": 0, "apagadas": 0, "soft": 0, "quadros": 0,
             "quadros_so_gs": 0, "quadros_so_gs_clut": 0}
    total.update({m: [0, 0] for m in MOTIVOS})
    for d in itens:
        for k in total:
            if isinstance(total[k], list):
                total[k] = [total[k][0] + d[k][0], total[k][1] + d[k][1]]
            else:
                total[k] += d[k]
    return total


def pct(a, b):
    return f"{100.0 * a / b:5.1f}%" if b else "  -  "


def mostrar(nome, t):
    print(f"{nome}: {t['linhas']} linhas desenhadas em {t['quadros']} quadros")
    print(f"  GS: {t['gs']} ({pct(t['gs'], t['linhas'])}), das quais apagadas (preto): {t['apagadas']}")
    print(f"  software: {t['soft']} ({pct(t['soft'], t['linhas'])})")
    print(f"  quadros todos pelo GS: {t['quadros_so_gs']} ({pct(t['quadros_so_gs'], t['quadros'])})")
    print(f"  com CLUT pre-misturada (mistura_fundo e mistura_fixa tambem no GS): linhas {t['gs_clut']}"
          f" ({pct(t['gs_clut'], t['linhas'])}), quadros todos pelo GS {t['quadros_so_gs_clut']}"
          f" ({pct(t['quadros_so_gs_clut'], t['quadros'])})")
    print("  motivo         decide   (das linhas)   aparece   (das linhas)")
    for m in MOTIVOS:
        a, b = t[m]
        if a or b:
            print(f"  {m:<12} {a:9} {pct(a, t['linhas'])} {b:12} {pct(b, t['linhas'])}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("jogo", type=Path, help="Copia americana em ZIP, SFC ou SMC")
    p.add_argument("--quadros", type=int, default=600, help="Quadros por sala (padrao 600)")
    p.add_argument("--lote", type=int, default=24)
    p.add_argument("--processos", type=int, default=os.cpu_count() or 2)
    p.add_argument("--largo", action="store_true", help="Tela larga 16:9")
    p.add_argument("--so", help="Lista de salas (ex.: 0x105,0x106)")
    p.add_argument("--relatorio", type=Path, help="Grava a contagem de cada sala em JSON")
    p.add_argument("--piores", type=int, default=20, help="Quantas salas listar (mais software)")
    a = p.parse_args()
    if a.lote < 1 or a.processos < 1 or a.quadros < 1:
        p.error("--lote, --processos e --quadros precisam ser 1 ou mais.")
    nomes = {".zip": "SMW.ZIP", ".sfc": "SMW.SFC", ".smc": "SMW.SMC"}
    nome = nomes.get(a.jogo.suffix.lower())
    if nome is None or not a.jogo.is_file():
        p.error("Informe um arquivo .zip, .sfc ou .smc existente.")
    testes = Path(__file__).resolve().parent
    salas = json.loads((testes / "salas.json").read_text())["salas"]
    if a.so:
        pedidas = {int(x, 0) for x in a.so.split(",")}
        salas = [s for s in salas if s["id"] in pedidas]
        if not salas:
            p.error("Nenhuma das salas do --so esta no testes/salas.json.")
    rotulos = {s["id"]: s["label"] for s in salas}
    env = os.environ.copy()
    if a.largo:
        env["SMW_LARGO"] = "1"

    with TemporaryDirectory(prefix="smw-linhas-gs-") as temp:
        pasta = Path(temp)
        binario = compilar(pasta, testes, os.environ.get("CC", "cc"))

        def rodar(grupo):
            # Pasta nova a cada execucao: o jogo grava o progresso ao lado da copia.
            with TemporaryDirectory(dir=pasta) as rodada:
                shutil.copyfile(a.jogo, Path(rodada) / nome)
                r = subprocess.run([binario, rodada, str(a.quadros), *[str(s["id"]) for s in grupo]],
                                   env=env, capture_output=True, text=True, errors="replace",
                                   timeout=1800)
            if r.returncode != 0:
                raise SystemExit(f"falhou (codigo {r.returncode}): {r.stderr[-800:]}")
            inicio, res = None, []
            for linha in r.stdout.splitlines():
                if linha.startswith("INICIO "):
                    inicio = ler_linha(linha)
                elif linha.startswith("SALA "):
                    partes = linha.split()
                    d = ler_linha(linha)
                    d["sala"] = int(partes[1], 16)
                    res.append(d)
            if len(res) != len(grupo):
                raise SystemExit(f"faltaram salas na saida ({len(res)} de {len(grupo)})")
            return inicio, res

        grupos = [salas[i:i + a.lote] for i in range(0, len(salas), a.lote)]
        inicio, resultados = None, []
        with ThreadPoolExecutor(max_workers=a.processos) as pool:
            for ini, parte in pool.map(rodar, grupos):
                inicio = inicio or ini
                resultados += parte

    print(f"Desenho pelo GS como o do port do Rock n' Roll Racing (regras no contar_linhas_gs.c);"
          f" {a.quadros} quadros por sala"
          + (", tela 16:9" if a.largo else ""))
    mostrar("INICIO (titulo, arquivo 1, primeira fase)", inicio)
    print()
    # Sala que o roteiro nao chegou a jogar (chegou=0) fica fora das contas: as linhas
    # dela sao da transicao, nao da sala.
    fora = [d for d in resultados if not d.get("chegou")]
    resultados = [d for d in resultados if d.get("chegou")]
    if fora:
        print(f"Fora da conta (o roteiro nao chegou a jogar): "
              + ", ".join(f"{d['sala']:03X}" for d in fora))
    if not resultados:
        raise SystemExit("Nenhuma sala chegou a ser jogada.")
    mostrar(f"SALAS ({len(resultados)})", somar(resultados))
    sem_soft = sum(1 for d in resultados if d["soft"] == 0)
    print(f"  salas sem nenhuma linha de software: {sem_soft} de {len(resultados)}")
    print()
    # Ordem: o que nem o GS com a CLUT pre-misturada faria (o resto e caminho de software).
    def resto(d):
        return (d["linhas"] - d["gs_clut"]) / d["linhas"] if d["linhas"] else 0
    piores = sorted(resultados, key=resto, reverse=True)
    print(f"As {min(a.piores, len(piores))} salas com mais linhas de software mesmo com a CLUT pre-misturada:")
    for d in piores[:a.piores]:
        motivos = ", ".join(f"{m} {pct(d[m][1], d['linhas']).strip()}" for m in MOTIVOS if d[m][1])
        print(f"  {d['sala']:03X} {rotulos.get(d['sala'], ''):<28} {100 * resto(d):5.1f}%  ({motivos})")
    if a.relatorio:
        a.relatorio.write_text(json.dumps({"quadros": a.quadros, "largo": a.largo, "inicio": inicio,
                                           "salas": resultados, "fora": fora}, indent=1),
                               encoding="utf-8")
        print(f"\nrelatorio: {a.relatorio}")


if __name__ == "__main__":
    main()
