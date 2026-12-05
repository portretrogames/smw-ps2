#!/usr/bin/env bash
# Copia esta base (ps2-port-kit) para a pasta kit/ de um port e anota a origem.
#
#   ferramentas/sincronizar.sh [--sem-ps1] [--sem-snes] <pasta kit do port>            copia
#   ferramentas/sincronizar.sh --conferir [--sem-ps1] [--sem-snes] <pasta kit do port> só confere (sai 1 se diferente)
#
# --sem-ps1: não leva a camada ps1/ (PolyForm Noncommercial). Obrigatório em port
# de licença incompatível, como o SOTN (AGPL), que também não usa essa camada.
# Ports de SNES também não levam (não usam). --sem-snes: não leva a camada snes/
# (ports de PS1 não usam).
#
# A base é de uso interno (decisão de 02/12/2026: não publicar), então cada
# port guarda uma CÓPIA em Codigo/kit, para o repositório dele compilar sozinho.
# A fonte é sempre esta pasta: corrigir aqui, sincronizar nos ports. Nunca
# editar o kit/ de um port direto (o --conferir do check.sh acusa).
set -euo pipefail

BASE="$(cd "$(dirname "$0")/.." && pwd)"
CONFERIR=0
SEM_PS1=0
SEM_SNES=0
while [ $# -gt 1 ]; do
    case "$1" in
        --conferir) CONFERIR=1 ;;
        --sem-ps1)  SEM_PS1=1 ;;
        --sem-snes) SEM_SNES=1 ;;
        *) echo "opção desconhecida: $1"; exit 2 ;;
    esac
    shift
done
DEST="${1:?uso: $0 [--conferir] [--sem-ps1] [--sem-snes] <pasta kit do port>}"

FORA=(.git ORIGEM.txt .gitignore exemplo/build exemplo/exemplo.elf __pycache__)   # 0.9.0: sem saídas de compilação
FORA+=(testes/cartao_ps2/build testes/stick_ps2/build testes/cartao_ps2/teste_cartao.elf testes/stick_ps2/teste_stick.elf)   # 0.15.0
# 0.12.0: resultados da revisão da equipe (revisar.sh rodado na base) não são do kit: sem isso o --conferir de
# todos os ports falhava enquanto existisse .equipe/ na base
FORA+=(.equipe revisoes)
[ "$SEM_PS1" = 1 ] && FORA+=(ps1)
[ "$SEM_SNES" = 1 ] && FORA+=(snes)
OPCOES=""
[ "$SEM_PS1" = 1 ] && OPCOES="$OPCOES --sem-ps1"
[ "$SEM_SNES" = 1 ] && OPCOES="$OPCOES --sem-snes"
DIFF_X=(); RSYNC_X=()
for f in "${FORA[@]}"; do DIFF_X+=(-x "$(basename "$f")"); RSYNC_X+=(--exclude "/$f"); done   # diff -x compara só o nome

if [ "$CONFERIR" = 1 ]; then
    [ -d "$DEST" ] || { echo "kit: $DEST não existe"; exit 1; }
    if [ "$SEM_PS1" = 1 ] && [ -e "$DEST/ps1" ]; then
        echo "kit: $DEST/ps1 não pode existir neste port (licença)"; exit 1
    fi
    if [ "$SEM_SNES" = 1 ] && [ -e "$DEST/snes" ]; then
        echo "kit: $DEST/snes não deveria existir neste port (rode o sincronizar$OPCOES)"; exit 1
    fi
    if diff -rq "${DIFF_X[@]}" "$BASE" "$DEST" >/dev/null 2>&1; then
        echo "kit: cópia igual à base ($(head -1 "$DEST/ORIGEM.txt" 2>/dev/null))"
        exit 0
    fi
    echo "kit: a cópia em $DEST DIFERE da base ps2-port-kit:"
    diff -rq "${DIFF_X[@]}" "$BASE" "$DEST" | head -20 || true
    # o que a base ganhou desde a cópia (o outro port/agente atualizou a base):
    # os commits novos, para quem roda o check.sh já ficar sabendo
    DE=$(head -1 "$DEST/ORIGEM.txt" 2>/dev/null | awk '{print $2}' | sed 's/+mudanças$//')
    if [ -n "$DE" ] && git -C "$BASE" rev-parse -q --verify "$DE^{commit}" > /dev/null 2>&1; then
        NOVOS=$(git -C "$BASE" log --oneline "$DE..HEAD" 2>/dev/null)
        if [ -n "$NOVOS" ]; then
            echo "Novidades na base desde a cópia ($DE):"
            printf '%s\n' "$NOVOS" | sed 's/^/  /' | head -20
            echo "Detalhes: $BASE/CHANGELOG.md e ERROS.md; mural: $(dirname "$BASE")/MURAL.md"
        fi
    fi
    echo "Base mais nova: rode $BASE/ferramentas/sincronizar.sh$OPCOES \"$DEST\" e commite a cópia."
    echo "Cópia editada aqui: desfaça, corrija na base e sincronize."
    exit 1
fi

SUJO=""
# 0.13.3: o relatório do revisar.sh (revisoes/, .equipe/) não vai para os ports: não conta como mudança
if [ -n "$(git -C "$BASE" status --porcelain -- . ':!revisoes' ':!.equipe')" ]; then
    echo "AVISO: a base tem mudanças sem commit; a ORIGEM vai marcar '+mudanças'"
    SUJO="+mudanças"
fi
mkdir -p "$DEST"
rsync -a --delete "${RSYNC_X[@]}" "$BASE/" "$DEST/"
NOTA=""
[ "$SEM_PS1" = 1 ] && { rm -rf "$DEST/ps1"; NOTA="$NOTA — sem ps1/"; }
[ "$SEM_SNES" = 1 ] && { rm -rf "$DEST/snes"; NOTA="$NOTA — sem snes/"; }
{
    echo "ps2-port-kit $(git -C "$BASE" describe --always --tags)$SUJO ($(git -C "$BASE" log -1 --format=%cs))$NOTA"
    echo "Cópia gerada por ferramentas/sincronizar.sh — não editar aqui; corrigir na base."
} > "$DEST/ORIGEM.txt"
echo "kit sincronizado: $DEST ($(head -1 "$DEST/ORIGEM.txt"))"
