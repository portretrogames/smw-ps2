#!/usr/bin/env bash
# Verificação rápida do port do Super Mario World (rodar dentro de Codigo/):
#   ./check.sh          compila o SMW.ELF, mede o tamanho e confere o git
#   ./check.sh --testes também roda testes/rodar_todos.py --rapido (precisa da ROM em ../ROM)
# Modelo: check.sh do port do SOTN. Este port não tem variáveis de diagnóstico no build
# (o Makefile não lê nenhuma); mesmo assim, limpamos as variáveis do ambiente que mexem
# no make, para um resto de terminal não virar o build daqui.
# Limite: o PCSX2 perdoa o que o console não perdoa; vídeo, ritmo, save e Memory Card
# se confirmam no console (OPL).
set -euo pipefail

TESTES=0
case "${1:-}" in
    "") ;;
    --testes) TESTES=1 ;;
    *) echo "uso: $0 [--testes]"; exit 1 ;;
esac

[ -f Fonte/Makefile ] && [ -f CLAUDE.md ] || { echo "ERRO: rode dentro de Codigo/"; exit 1; }

# Toolchain: o mesmo ambiente do CLAUDE.md. Para o ELF reprodutível das versões
# publicadas use PS2DEV=/opt/ps2dev (regra 14); aqui vale o que já estiver no ambiente.
export PS2DEV="${PS2DEV:-$HOME/ps2dev/ps2dev}"
export PS2SDK="${PS2SDK:-$PS2DEV/ps2sdk}"
export GSKIT="${GSKIT:-$PS2DEV/gsKit}"
export PATH="$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2SDK/bin:$PATH"
[ -d "$PS2SDK" ] || { echo "ERRO: PS2SDK não existe: $PS2SDK"; exit 1; }

LOG_BUILD=$(mktemp /tmp/smw_check_build.XXXXXX)

echo "=== 1. Build (make -C Fonte) ==="
# env -u: tira variáveis que o make/gcc herdariam do terminal
# (KIT_TESTE_VIDEO: o ELF de teste da bancada, kit 0.17.0, sai em outra pasta; aqui é sempre o normal)
if ! env -u CFLAGS -u CPPFLAGS -u LDFLAGS -u MAKEFLAGS -u KIT_TESTE_VIDEO make -C Fonte -j4 > "$LOG_BUILD" 2>&1; then
    awk '/ error|Error |FAILED|undefined reference/ { print; if (++n == 20) exit }' "$LOG_BUILD"
    tail -20 "$LOG_BUILD"
    echo "❌ build falhou (log completo em $LOG_BUILD)"
    exit 1
fi
ELF="APPS/SMW/SMW.ELF"
[ -s "$ELF" ] || { echo "❌ $ELF não foi gerado"; exit 1; }
# awk em vez de grep | head: com pipefail, o head fechando o pipe derrubaria o script
AVISOS=$(awk '/warning:/ { n++ } END { print n + 0 }' "$LOG_BUILD")
echo "✅ build ok: $ELF ($(wc -c < "$ELF") bytes), avisos do gcc nesta rodada: $AVISOS"
echo "   (só mostra avisos dos arquivos recompilados; use 'make -C Fonte clean' para ver todos)"
if [ "$AVISOS" -gt 0 ]; then
    awk '/warning:/ { print; if (++n == 15) exit }' "$LOG_BUILD"
fi
# Tamanho do ELF com bss (o ELF final é "strip"; o Fonte/build/game.elf também serve)
if command -v mips64r5900el-ps2-elf-size > /dev/null 2>&1; then
    echo "--- mips64r5900el-ps2-elf-size ---"
    mips64r5900el-ps2-elf-size Fonte/build/game.elf || true
fi
rm -f "$LOG_BUILD"

echo "=== 2. Git ==="
# -uall: arquivo dentro de pasta nova aparece com o caminho; cut tira o prefixo de
# status; quotepath=false: acentos sem aspas
STATUS=$(git -c core.quotepath=false status --porcelain -uall) ||
    { echo "❌ git status falhou"; exit 1; }
# Proibidos (CLAUDE.md, regra 2): ROM, ISO, save, .elf fora de APPS/, build, logs, ROM/
PROIBIDOS=$(printf '%s\n' "$STATUS" | cut -c4- |
    grep -Ei '\.(sfc|smc|zip|iso|srm|bak|log)$|(^|/)(ROM|build)/|(^|/)SMW_LOG\.TXT$' || true)
ELFS=$(printf '%s\n' "$STATUS" | cut -c4- | grep -Ei '\.elf$' | grep -v '^APPS/' || true)
if [ -n "$PROIBIDOS$ELFS" ]; then
    echo "🚨 arquivo do jogo ou binário no git status:"
    printf '%s\n%s\n' "$PROIBIDOS" "$ELFS" | awk 'NF'
    exit 1
fi
echo "✅ nada do jogo no git status"

echo "=== 2a. VRAM do GS (kit/ferramentas/vram_orcamento.py) ==="
# cada modo de vídeo cabe nos 4 MB do GS e o medido na bancada bate com o modelo (testes/vram_declaracao.py)
python3 kit/ferramentas/vram_orcamento.py testes/vram_declaracao.py || { echo "❌ VRAM: algum modo não cabe ou o medido mudou"; exit 1; }

echo "=== 2b. Kit (cópia do ps2-port-kit, sem ps1/) ==="
# kit/ é cópia da base PORT RETROGAMES/PS2/ps2-port-kit (kit/ORIGEM.txt), desde 04/12/2026. O Mario
# continua com a camada própria (Fonte/ps2; decisão de 02/12/2026) e usa só partes do kit (logo 3D,
# stick, modos de vídeo do teste). Corrige-se na base e sincroniza-se com --sem-ps1, nunca aqui.
# Sem a base (clone do GitHub), só mostra a origem.
BASE_KIT="../../../ps2-port-kit"
if [ -x "$BASE_KIT/ferramentas/sincronizar.sh" ]; then
    "$BASE_KIT/ferramentas/sincronizar.sh" --conferir --sem-ps1 kit || { echo "❌ kit/ diferente da base"; exit 1; }
else
    echo "ℹ️  base ps2-port-kit não encontrada; kit/: $(head -1 kit/ORIGEM.txt 2>/dev/null)"
fi

if [ "$TESTES" -eq 1 ]; then
    echo "=== 3. Testes (rodar_todos.py --rapido) ==="
    ROM="../ROM/Super Mario World (USA).zip"
    [ -f "$ROM" ] || { echo "❌ ROM não encontrada: $ROM"; exit 1; }
    python3 testes/rodar_todos.py "$ROM" --rapido
    echo "✅ testes rápidos ok"
fi
