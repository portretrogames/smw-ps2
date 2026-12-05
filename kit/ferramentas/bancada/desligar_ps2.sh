#!/bin/bash
# desligar_ps2.sh — desliga o PS2 da bancada e confere (kit 0.9.1 ... 0.9.5).
# O "off" da ps2bot só segura o botão: com o PS2 JÁ desligado isso o LIGA. Então só manda off com PROVA de que
# está ligado, e cada off a mais também precisa de prova nova.
# Provas de "ligado" (0.9.5, achado do agente do RnRR):
#   1) os controles: o PS2 ligado lê os controles (OSD, uLaunchELF, jogos) e o contador p1/p2_leituras do
#      "ps2ctl status" sobe; desligado, fica parado. Não depende de vídeo nem de rede. (O PS2LINK parado pode não
#      ler os controles.)
#   2) o ping: a rede do PS2LINK (testes por host:) responde; some quando desliga.
# A captura (ps2tela --sinal) NÃO decide mais: hoje ela disse "No Signal" com o PS2 ligado (RnRR em 240p) e
# "imagem" com ele desligado (quadro velho/preto). Só entra no log.
# Sem nenhuma prova: espera um pouco (o console pode estar ligando) e olha de novo; continuando sem prova, considera
# desligado e NÃO manda off. Saída: 0 desligado; 3 continua ligado depois de 3 offs (confira à mão).
# Use com a trava da bancada já pega por quem chamou.
set -uo pipefail
CONF="${RG_BANCADA_CONF:-$HOME/.config/retrogames/bancada.conf}"
_amb_ip="${PS2_IP-}"; [ -f "$CONF" ] && . "$CONF"; [ -n "$_amb_ip" ] && PS2_IP="$_amb_ip"
IP="${PS2HOSTNAME:-${PS2_IP:-192.168.18.250}}"
responde() { ping -c1 -W1 "$IP" >/dev/null 2>&1; }
leituras() { ps2ctl status 2>/dev/null | tr ' ' '\n' | sed -n 's/^p[12]_leituras=\([0-9]*\)$/\1/p' | paste -sd+ | bc 2>/dev/null; }
lendo() {   # 0 = o contador de leituras dos controles subiu em ~2 s
  local a b; a="$(leituras)"; sleep 2; b="$(leituras)"
  [ -n "$a" ] && [ -n "$b" ] && [ "$b" -gt "$a" ]
}
ligado() { lendo && return 0; responde; }

if ! ligado; then
  sleep 6                                              # pode estar ligando: olha de novo antes de concluir
  ligado || exit 0                                     # sem prova: desligado, e não mexe
fi
for tentativa in 1 2 3; do
  ps2ctl clear >/dev/null 2>&1
  ps2ctl off >/dev/null 2>&1 || echo "desligar_ps2: ps2ctl off falhou (placa?)" >&2
  sleep 8
  ligado || { sleep 4; ligado || exit 0; }             # sem prova duas vezes seguidas: desligou
  echo "desligar_ps2: ainda ligado depois do off $tentativa (controles lidos ou ping)" >&2
done
echo "desligar_ps2: o PS2 continua ligado depois de 3 offs — desligue à mão" >&2
exit 3
