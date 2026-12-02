"""Roda o testes/gs_modelo.c (modelo no PC do desenho pelo GS) nas salas do
testes/salas.json e soma: linhas que foram pelo GS e as que saíram diferentes do
desenhador de software. Termina com 1 se alguma linha saiu diferente.

    python3 testes/gs_modelo.py "../ROM/Super Mario World (USA).zip"
    python3 testes/gs_modelo.py JOGO --quadros 300 --so 0x105,0x106 --sanitizar

A cópia do jogo vai para uma pasta temporária a cada rodada (apagada no fim)."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
from tempfile import TemporaryDirectory


def compilar(pasta, testes, cc, sanitizar):
    fonte = testes.parent / "Fonte"
    unidades = sorted((fonte / "engine" / "src").rglob("*.c"))
    unidades += [fonte / "ps2" / "files.c", fonte / "ps2" / "game.c", fonte / "ps2" / "registro.c",
                 testes / "gs_modelo.c"]
    cflags = ["-O1" if sanitizar else "-O2", "-g", "-std=gnu11", "-fno-strict-aliasing", "-fwrapv",
              "-ffunction-sections", "-fdata-sections"]
    if sanitizar:
        cflags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    pkg = ["pkg-config", "minizip", "zlib"]
    inc = shlex.split(subprocess.check_output([*pkg, "--cflags"], text=True))
    libs = shlex.split(subprocess.check_output([*pkg, "--libs"], text=True))
    binario = pasta / "gs_modelo"
    subprocess.run([cc, *cflags, *inc, "-I", fonte / "engine", "-I", fonte / "ps2",
                    *unidades, "-Wl,--gc-sections", *libs, "-lm", "-o", binario], check=True)
    return binario


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("jogo", type=Path, help="Cópia americana em ZIP, SFC ou SMC")
    p.add_argument("--quadros", type=int, default=600)
    p.add_argument("--lote", type=int, default=24)
    p.add_argument("--processos", type=int, default=os.cpu_count() or 2)
    p.add_argument("--so", help="Lista de salas (ex.: 0x105,0x106)")
    p.add_argument("--sanitizar", action="store_true", help="Com ASan/UBSan")
    p.add_argument("--motivos", type=int, default=0, metavar="N",
                   help="Mostra os N estados da PPU com mais linhas no software (só mede)")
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
            p.error("Nenhuma das salas do --so está no testes/salas.json.")
    env = os.environ.copy()
    if a.motivos:
        env["SMW_GS_MOTIVOS"] = "1"
    if a.sanitizar:
        env["ASAN_OPTIONS"] = "detect_leaks=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1:halt_on_error=1"

    with TemporaryDirectory(prefix="smw-gs-modelo-") as temp:
        pasta = Path(temp)
        binario = compilar(pasta, testes, os.environ.get("CC", "cc"), a.sanitizar)

        def rodar(grupo):
            with TemporaryDirectory(dir=pasta) as rodada:
                shutil.copyfile(a.jogo, Path(rodada) / nome)
                r = subprocess.run([binario, rodada, str(a.quadros), *[str(s["id"]) for s in grupo]],
                                   env=env, capture_output=True, text=True, errors="replace", timeout=3600)
            return r

        grupos = [salas[i:i + a.lote] for i in range(0, len(salas), a.lote)]
        with ThreadPoolExecutor(max_workers=a.processos) as pool:
            saidas = list(pool.map(rodar, grupos))

    # Cada lote: código 0 (sem diferença) ou 3 (com diferença), uma linha INICIO e uma SALA
    # por sala pedida; o resto conta como rodada que parou (1 = não rodou: ROM, roteiro).
    inicio = None
    inicio_dif = 0
    total = {"linhas_gs": 0, "linhas_dif": 0, "pontos_dif": 0, "faixas": 0, "tiles": 0, "quadros": 0}
    salas_dif, falhas = [], []
    motivos = {}
    for grupo, r in zip(grupos, saidas):
        vistas, tem_inicio = set(), False
        for linha in r.stdout.splitlines():
            campos = dict(re.findall(r"(\w+)=(\d+)", linha))
            if linha.startswith("INICIO "):
                tem_inicio = True
                inicio_dif += int(campos.get("linhas_dif", 0))
                if inicio is None:
                    inicio = campos
            elif linha.startswith("SALA "):
                # só conta a sala que chegou à fase (chegou=1); a que não chegou comparou só
                # a passagem (revisão 2)
                if campos.get("chegou") == "1":
                    vistas.add(int(linha.split()[1], 16))
                for k in total:
                    total[k] += int(campos.get(k, 0))
                if int(campos.get("linhas_dif", 0)):
                    salas_dif.append(linha.split()[1])
        faltam = [f"{s['id']:03X}" for s in grupo if s["id"] not in vistas]  # sem SALA ou chegou=0
        if r.returncode not in (0, 3) or not tem_inicio or faltam:
            motivo = f"código {r.returncode}" + ("" if tem_inicio else ", sem INICIO") + \
                     (f", não chegaram à fase ou faltam: {', '.join(faltam)}" if faltam else "")
            falhas.append(f"[{motivo}] " + r.stderr[-1500:])
        for linha in r.stderr.splitlines():
            if linha.startswith("DIF ") or linha.startswith("     modo"):
                print(linha)
            elif linha.startswith("MOTIVO "):
                _, n, resto = linha.split(" ", 2)
                motivos[resto] = motivos.get(resto, 0) + int(n)
    if inicio:
        print(f"INICIO: {inicio.get('linhas_gs')} linhas pelo GS, {inicio_dif} diferentes (somando os lotes)")
    print(f"SALAS ({len(salas)}): {total['quadros']} quadros, {total['linhas_gs']} linhas pelo GS em "
          f"{total['faixas']} faixas ({total['tiles']} tiles); {total['linhas_dif']} linhas diferentes "
          f"({total['pontos_dif']} pontos)")
    if salas_dif:
        print("Salas com diferença: " + ", ".join(salas_dif))
    if falhas:
        print(f"{len(falhas)} rodada(s) pararam:")
        for f in falhas:
            print(f)
    if a.motivos:
        for parte in ("INICIO", "SALAS"):
            lista = sorted(((n, k) for k, n in motivos.items() if k.startswith(parte + " ")), reverse=True)
            soma = sum(n for n, _ in lista)
            print(f"Linhas no software, {parte} ({soma}; o INICIO conta uma vez por lote):")
            for n, k in lista[:a.motivos]:
                print(f"  {n:9d} {100.0 * n / max(soma, 1):5.1f}%  {k[len(parte) + 1:]}")
    ruim = falhas or salas_dif or inicio_dif
    raise SystemExit(1 if ruim else 0)


if __name__ == "__main__":
    main()
