#!/bin/bash
# preparar.sh <engine/src do port do Mario>: monta a pasta de trabalho dos testes de SNES ($SNES_TESTES, padrão
# ~/PROJETOS/_TESTES/snes-testroms) — nada é gravado no port nem no kit.
#   - fonte/   cópia do engine/src com os ganchos de teste (prepara_fonte.py; o port não muda)
#   - ref/     referências baixadas uma vez: ROMs de teste (undisbeliever, gilyon), SPC_DSP e Snes_Spc do blargg
#              (yupferris/snes_spc e libgme, LGPL: só para medir, nunca entram em port)
#   - bin/     os programas de teste compilados
# Precisa: gcc/g++, git, curl, unzip, python3 (numpy, PIL), xvfb-run e o Mesen 2 para o vídeo.
set -euo pipefail
FONTE=${1:?uso: preparar.sh <Codigo/Fonte/engine/src do Mario>}
K=$(cd "$(dirname "$0")" && pwd)
T=$(realpath -m "${SNES_TESTES:-$HOME/PROJETOS/_TESTES/snes-testroms}")
mkdir -p "$T"/{bin,ref,gerado,roms}
rsync -a --delete "$FONTE/" "$T/fonte/"
python3 "$K/prepara_fonte.py" "$T/fonte" "$T/gerado/ipl.h"

R=$T/ref
[ -d "$R/snes_spc" ] || git clone -q --depth 1 https://github.com/yupferris/snes_spc "$R/snes_spc"
[ -d "$R/gme" ] || git clone -q --depth 1 https://github.com/libgme/game-music-emu "$R/gme"
[ -d "$R/undis" ] || git clone -q --recursive https://github.com/undisbeliever/snes-test-roms "$R/undis"
if ! ls "$R/undis/bin" 2>/dev/null | grep -q .; then   # bass antes (corrida no -j); algumas ROMs podem não compilar
  ( cd "$R/undis" && make bass > /dev/null && make -j8 -k > /dev/null 2>&1 ) || true
  ls "$R/undis/bin" 2>/dev/null | grep -q . || echo "AVISO: as ROMs do undisbeliever não compilaram (veja $R/undis)"
fi
if [ ! -d "$R/gilyon" ]; then
  Z=$(mktemp -d)
  if curl -fsSL -o "$Z/snes-tests.zip" https://github.com/gilyon/snes-tests/releases/download/v1.4/snes-tests.zip \
     && unzip -q "$Z/snes-tests.zip" -d "$Z/g"; then mv "$Z/g" "$R/gilyon"
  else echo "AVISO: baixe o snes-tests v1.4 (github.com/gilyon/snes-tests, Releases) e descompacte em $R/gilyon"; fi
  rm -rf "$Z"
fi

F=$T/fonte; D=$R/snes_spc/demo/snes_spc; G=$R/gme/gme
cd "$F"
gcc -std=gnu11 -O2 -w -DTESTE_ROMS -I. -Isnes "$K/video/roda_rom.c" snes/*.c -o "$T/bin/roda_rom"
gcc -std=gnu11 -O2 -w -DTESTE_ROMS -DTESTE_SOM -I. -Isnes -I"$K/video" "$K/som/roda_som.c" snes/*.c -o "$T/bin/roda_som"
for kon in "" _kon; do
  X=""; [ -n "$kon" ] && X=-DCORRIGE_KON
  gcc -std=gnu11 -O2 -w -DTESTE_SOM -DTESTE_SOM_DSP $X -I. -Isnes "$K/som/toca_smw.c" smw_spc_player.c snes/dsp.c -o "$T/bin/toca_smw$kon"
  gcc -std=gnu11 -O2 -w -DTESTE_SOM -DTESTE_SOM_DSP $X -I. -Isnes "$K/som/dsp_sintetico.c" snes/dsp.c -o "$T/bin/dsp_sintetico$kon"
done
g++ -O2 -w -I"$D" "$K/som/replay_blargg.cpp" "$D/SPC_DSP.cpp" -o "$T/bin/replay_blargg"
g++ -O2 -w -I"$G" -I"$T/gerado" -DBLARGG_LITTLE_ENDIAN=1 "$K/som/ref_driver.cpp" "$G/Snes_Spc.cpp" "$G/Spc_Cpu.cpp" "$G/Spc_Dsp.cpp" -o "$T/bin/ref_driver"
echo "pronto: $T (programas em $T/bin)"
