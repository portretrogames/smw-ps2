#!/bin/bash
# Ferramenta comum da bancada (ps2-port-kit/ferramentas/bancada). Veio do port do Rock n' Roll Racing
# (Codigo/testes/abrir_ps2link_mc0.sh), onde o rgforge ia buscar — ferramenta comum presa a um port.
# Reseta o PS2 da bancada e abre mc0:/PS2LINK/BOOT.ELF pelo uLaunchELF.
# (27/11/2026: o pendrive nao estava no PS2 da bancada, entao o mass:/APPS/PS2LINK
#  do volta_ps2link.sh nao abre; o PS2LINK do Memory Card serve.)
# A navegacao e por posicao: ordem no uLaunchELF mc0, mc1, hdd0, cdfs, mass, host, MISC;
# no mc0:/ o PS2LINK e a 5a pasta (02/12/2026: BOOT, DIGIMONWSC, OPL, POPSTARTER, PS2LINK...). Se alguem criar
# outra pasta antes dela no cartao, ajuste o numero de DOWN abaixo (confira com ps2tela).
set -euo pipefail
# Configuração da bancada num lugar só (kit 0.7.1): ~/.config/retrogames/bancada.conf
CONF="${RG_BANCADA_CONF:-$HOME/.config/retrogames/bancada.conf}"
# O ambiente vence o arquivo (0.9.1, revisão do RnRR): PS2LINK_POS=6 bash abrir_ps2link_mc0.sh usa 6.
_amb_pos="${PS2LINK_POS-}"; _amb_ip="${PS2_IP-}"
[ -f "$CONF" ] && . "$CONF"
[ -n "$_amb_pos" ] && PS2LINK_POS="$_amb_pos"
[ -n "$_amb_ip" ] && PS2_IP="$_amb_ip"
IP="${PS2HOSTNAME:-${PS2_IP:-192.168.18.250}}"
[[ "${PS2LINK_POS:-5}" =~ ^[1-9][0-9]?$ ]] || { echo "PS2LINK_POS deve ser a posicao da pasta (1-99)"; exit 1; }
pkill -x ps2client 2>/dev/null || true   # -x: so o processo ps2client (um -f casaria com o shell que chamou)
ps2ctl reset >/dev/null || { echo "ps2ctl reset falhou"; exit 1; }
sleep 32
t() { ps2ctl press "$1" "${2:-40}" >/dev/null || { echo "ps2ctl press $1 falhou"; exit 1; }; sleep "${3:-0.5}"; }
t CIRCLE 60 2                       # FileBrowser (cursor no mc0:/)
t CIRCLE 60 2                       # mc0:/
for ((i = 0; i < ${PS2LINK_POS:-5}; i++)); do t DOWN 30 0.4; done   # PS2LINK_POS: posicao da pasta
t CIRCLE 60 2                       # PS2LINK/
t DOWN 30 0.4; t CIRCLE 60 1        # BOOT.ELF
sleep 12
# Atencao: o uLaunchELF tambem responde ao ping e ate aceita a conexao do ps2client
# ("accepted the connection but does not answer", catalogo B1). O ping so diz que o
# console esta na rede; se o ps2run der esse erro, olhe a tela com ps2tela.
if ping -c1 -W2 "$IP" >/dev/null; then
  echo "PS2 responde em $IP (deve estar no PS2LINK; confira com ps2tela se o ps2run falhar)"
else
  echo "PS2 nao responde em $IP (veja a tela com ps2tela)"; exit 1
fi
