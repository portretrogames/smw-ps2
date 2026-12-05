#!/bin/bash
# roda_teste_som.sh <rom do Super Mario World (USA)>: teste de som completo (rodar preparar.sh antes). Cerca de 1 min.
#  1. caminho do port (player C + dsp.c), como está e com -DCORRIGE_KON, contra o driver ORIGINAL da ROM no
#     Snes_Spc do blargg: energia por banda e "SNR de espectro", música a música (1 a 6 do banco de fase, 8 s cada);
#  2. cenários sintéticos (ADSR, GAIN, tons, vozes, ruído, PMON, eco/FIR) no dsp.c contra o SPC_DSP do blargg.
# Leitura: banda dentro de ±1 dB = timbre igual; cenário com 45+ dB = praticamente bit a bit.
set -euo pipefail
ROM=${1:?uso: roda_teste_som.sh <rom.sfc>}
K=$(cd "$(dirname "$0")" && pwd)
T=${SNES_TESTES:-$HOME/PROJETOS/_TESTES/snes-testroms}
B=$T/bin; S=$T/som
mkdir -p "$S"/{smw,smw_kon,sint,sint_kon}
"$B/toca_smw" "$ROM" "$S/smw" nivel 8 1 2 3 4 5 6 2>/dev/null
"$B/toca_smw_kon" "$ROM" "$S/smw_kon" nivel 8 1 2 3 4 5 6 2>/dev/null
"$B/ref_driver" "$S/smw/aram.bin" "$S/smw/driver.raw" 8 1 2 3 4 5 6
cp "$S/smw/driver.raw" "$S/smw_kon/driver.raw"
for d in smw smw_kon; do echo "== $d x driver original"; python3 "$K/compara_bandas.py" "$S/$d/mario.raw" "$S/$d/driver.raw"; done
"$B/dsp_sintetico" "$S/smw/aram.bin" "$S/sint" > /dev/null; "$B/replay_blargg" "$S/sint" 2>/dev/null
"$B/dsp_sintetico_kon" "$S/smw/aram.bin" "$S/sint_kon" > /dev/null; "$B/replay_blargg" "$S/sint_kon" 2>/dev/null
echo "== dsp.c x SPC_DSP (cenários, como está)"; python3 "$K/compara_cenarios.py" "$S/sint"
echo "== dsp.c com CORRIGE_KON x SPC_DSP (atraso fixo -6)"; python3 "$K/compara_cenarios.py" "$S/sint_kon" -6
echo "WAVs para ouvir: python3 $K/compara_som.py $S/smw driver   (grava mario.wav e driver.wav)"
