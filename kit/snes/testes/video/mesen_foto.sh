#!/bin/bash
# mesen_foto.sh <rom> <quadros> <saida.png>: roda a ROM no Mesen 2 sem janela (xvfb) e grava a tela do quadro pedido.
# Usa uma pasta de configuração SÓ DE TESTE ($SNES_TESTES/mesen_home), com a E/S do Lua liberada nela; a configuração
# do Mesen do usuário (~/.config/MesenCE) só é lida uma vez, nunca alterada. 0,7 s por ROM.
set -euo pipefail
case "$2" in (*[!0-9]*|"") echo "quadros: número"; exit 2;; esac
case "$3" in (*"]==]"*) echo "caminho inválido"; exit 2;; esac
T=${SNES_TESTES:-$HOME/PROJETOS/_TESTES/snes-testroms}
MESEN=${MESEN:-$HOME/.local/bin/mesen}
H=$T/mesen_home
if [ ! -f "$H/.config/MesenCE/settings.json" ]; then
  mkdir -p "$H/.config/MesenCE"
  cp ~/.config/MesenCE/settings.json "$H/.config/MesenCE/"
  sed -i 's/"AllowIoOsAccess": false/"AllowIoOsAccess": true/; s/"ScriptTimeout": 1,/"ScriptTimeout": 30,/' "$H/.config/MesenCE/settings.json"
fi
L=$(mktemp --suffix=.lua); LOG=$(mktemp)
cat > "$L" <<EOF
local n = 0
emu.addEventCallback(function()
  n = n + 1
  if n == $2 then
    local f = io.open([==[$3]==], "wb"); f:write(emu.takeScreenshot()); f:close()
    emu.stop(0)
  end
end, emu.eventType.endFrame)
EOF
rm -f "$3"   # não aceitar foto de uma rodada anterior
HOME="$H" timeout 120 xvfb-run -a "$MESEN" --testrunner "$1" "$L" > "$LOG" 2>&1 || true
rm -f "$L"
if [ -s "$3" ]; then echo "ok $3"; rm -f "$LOG"; else echo "falhou"; grep -v Uninitialized "$LOG" | tail -5; rm -f "$LOG"; exit 1; fi
