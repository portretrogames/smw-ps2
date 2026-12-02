#!/bin/bash
# Reseta o PS2 da bancada e abre mc0:/PS2LINK/BOOT.ELF pelo uLaunchELF.
# Copia do abrir_ps2link_mc0.sh do port do Rock n' Roll Racing (27/11/2026), usada pelo
# testes/rodar_port_ps2.sh. Sem pendrive no PS2 da bancada, o PS2LINK do Memory Card serve.
# A navegacao e por posicao: ordem no uLaunchELF mc0, mc1, hdd0, cdfs, mass, host, MISC;
# no mc0:/ o PS2LINK e a 4a pasta (BOOT, OPL, POPSTARTER, PS2LINK...). Se alguem criar
# outra pasta antes dela no cartao, ajuste o numero de DOWN abaixo (confira com ps2tela).
set -euo pipefail
IP="${PS2HOSTNAME:-192.168.18.250}"
# (O do RnRR faz "pkill -x ps2client" aqui; o rodar_port_ps2.sh deste port so chega
# aqui sem nenhum ps2client rodando, e nao mata o de outro teste.)
ps2ctl reset >/dev/null || { echo "ps2ctl reset falhou"; exit 1; }
sleep 32
t() { ps2ctl press "$1" "${2:-40}" >/dev/null || { echo "ps2ctl press $1 falhou"; exit 1; }; sleep "${3:-0.5}"; }
t CIRCLE 60 2                       # FileBrowser (cursor no mc0:/)
t CIRCLE 60 2                       # mc0:/
for i in 1 2 3 4; do t DOWN 30 0.4; done
t CIRCLE 60 2                       # PS2LINK/
t DOWN 30 0.4; t CIRCLE 60 1        # BOOT.ELF
sleep 12
# Atencao: o uLaunchELF tambem responde ao ping e ate aceita a conexao do ps2client
# ("accepted the connection but does not answer", catalogo B1 do port do Rock n' Roll
# Racing). O ping so diz que o console esta na rede; se o ps2run der esse erro, olhe a
# tela com ps2tela.
if ping -c1 -W2 "$IP" >/dev/null; then
  echo "PS2 responde em $IP (deve estar no PS2LINK; confira com ps2tela se o ps2run falhar)"
else
  echo "PS2 nao responde em $IP (veja a tela com ps2tela)"; exit 1
fi
