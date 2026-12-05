#!/usr/bin/env python3
"""Monta o Criar_<Jogo>_PS2.html de um port: um arquivo só, que abre em qualquer navegador, com o núcleo
comum (nucleo.js), o jogo.js do port, o ELF e o LEIA-ME embutidos. Não usa nada do jogo.
(ps2-port-kit 0.13.0; veio do tools/montar_criador.py do Tekken 3.)

Uso (de dentro do port, depois de gerar o ELF do pacote):
    python3 kit/ferramentas/criador/montar_criador.py --config ps2/criador/criador.json \\
        --jogo-js ps2/criador/jogo.js --elf build/pacote/APPS/TEKKEN3/tekken3.elf \\
        --leia-me pacote/LEIA-ME.txt --versao V62 --saida build/pacote/Criar_Tekken3_PS2.html

O criador.json tem: titulo, pasta, elf, iso_id, iso_nome (obrigatórios) e title_cfg, nome_arquivo,
iso_volume, iso_vmode, leia_me, site, issues, aviso_legal (opcionais). Ver README.md desta pasta.
"""
import argparse
import base64
import hashlib
import json
import re
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent


def js_seguro(nome, texto):
    if "</script" in texto.lower() or "@@" in texto:
        raise SystemExit(f"{nome} não pode ter </script nem @@")
    return texto


def json_no_script(valor):
    # JSON dentro de um <script>: sem "</" (fecharia o script) e sem "@" (as marcas)
    return json.dumps(valor, ensure_ascii=False).replace("</", "<\\/").replace("@", "\\u0040")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--config", required=True)
    ap.add_argument("--jogo-js", required=True)
    ap.add_argument("--elf", required=True)
    ap.add_argument("--leia-me", help="LEIA-ME.txt que vai na pasta APPS (opcional)")
    ap.add_argument("--versao", required=True, help="versão mostrada (ex.: V62)")
    ap.add_argument("--saida", required=True)
    a = ap.parse_args()

    cfg = json.loads(Path(a.config).read_text(encoding="utf-8"))
    for k in ("titulo", "pasta", "elf", "iso_id", "iso_nome"):
        if not cfg.get(k):
            raise SystemExit(f"{a.config}: falta '{k}'")
    if not re.fullmatch(r"[A-Z]{4}_[0-9]{3}\.[0-9]{2}", cfg["iso_id"]):
        raise SystemExit(f"{a.config}: iso_id no formato ABCD_000.01")
    if not re.fullmatch(r"[A-Z0-9_]{1,32}", cfg["pasta"]):
        raise SystemExit(f"{a.config}: pasta só com A-Z, 0-9 e _")
    if re.search(r'[\\/:*?"<>|\x00-\x1f]', cfg["iso_nome"]):
        raise SystemExit(f"{a.config}: iso_nome com letra que o FAT32 não aceita")
    for k in ("elf", "leia_me"):   # 0.13.3: a mesma regra do nomeSimples do nucleo.js
        n = cfg.get(k)
        if n is not None and (n in (".", "..") or len(n) > 120 or re.search(r'[\\/:*?"<>|\x00-\x1f]', n)
                              or n != n.strip() or n.endswith(".")):
            raise SystemExit(f"{a.config}: '{k}' não é um nome de arquivo simples")
    elf = Path(a.elf).read_bytes()
    if elf[:4] != b"\x7fELF":
        raise SystemExit(f"{a.elf} não é um ELF")
    sha = hashlib.sha256(elf).hexdigest()
    b64 = base64.b64encode(elf).decode()
    b64 = "\n".join(b64[i:i + 120] for i in range(0, len(b64), 120))
    leia = Path(a.leia_me).read_text(encoding="utf-8").replace("\r\n", "\n").replace("\n", "\r\n") if a.leia_me else ""
    jogo = js_seguro(a.jogo_js, Path(a.jogo_js).read_text(encoding="utf-8"))
    if "JogoCriador" not in jogo:
        raise SystemExit(f"{a.jogo_js} precisa definir JogoCriador")
    nucleo = js_seguro("nucleo.js", (AQUI / "nucleo.js").read_text(encoding="utf-8"))
    html = (AQUI / "modelo.html").read_text(encoding="utf-8")
    trocas = {
        "/*@@NUCLEO@@*/": nucleo,
        "/*@@JOGO@@*/": jogo,
        "@@CFG_JSON@@": json_no_script(cfg),
        "@@LEIAME_JSON@@": json_no_script(leia),
        "@@ELF_B64@@": b64,
        "@@ELF_SHA_CURTO@@": sha[:16],
        "@@VERSAO@@": a.versao.replace("&", "&amp;").replace("<", "&lt;"),
        "@@TITULO@@": cfg["titulo"].replace("&", "&amp;").replace("<", "&lt;"),
    }
    for marca, valor in trocas.items():
        if marca not in html:
            raise SystemExit(f"marca {marca} não encontrada no modelo")
        html = html.replace(marca, valor)
    if "@@" in html:
        raise SystemExit("sobrou marca sem trocar")
    saida = Path(a.saida)
    saida.parent.mkdir(parents=True, exist_ok=True)
    saida.write_text(html, encoding="utf-8", newline="\n")
    print(f"{saida} ({saida.stat().st_size // 1024} KB, port {a.versao}, ELF {sha[:16]})")


if __name__ == "__main__":
    sys.exit(main())
