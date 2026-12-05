#!/usr/bin/env bash
# Instala o aviso do mural (ferramentas/aviso/post-commit) nos repositórios dos
# ports e na base. Sem argumentos: todos os repositórios git em
# PORT RETROGAMES/PS2/*/*/Codigo e a própria base. Não sobrescreve um
# post-commit diferente que já exista (avisa).
#   ferramentas/instalar_aviso.sh [repositório ...]
set -u
BASE="$(cd "$(dirname "$0")/.." && pwd)"
PS2="$(dirname "$BASE")"
ORIG="$BASE/ferramentas/aviso/post-commit"
if [ $# -eq 0 ]; then
    set -- "$BASE"
    for d in "$PS2"/*/*/Codigo; do [ -d "$d/.git" ] && set -- "$@" "$d"; done
fi
for r in "$@"; do
    h="$r/.git/hooks/post-commit"
    if [ -f "$h" ] && ! cmp -s "$h" "$ORIG"; then
        echo "PULADO (já tem outro post-commit): $r"; continue
    fi
    cp "$ORIG" "$h" && chmod +x "$h" && echo "ok: $r"
done
