#!/bin/bash
# Roda o SMW.ELF no PS2 da bancada pelo PS2LINK (host:), sem pendrive, e tira fotos da
# tela pela placa de captura. Modelo: testes/rodar_port_ps2.sh do port do Rock n' Roll
# Racing. Aberto por host:, o jogo nao reinicia o IOP (Fonte/ps2/main.c, start_drivers)
# e o PS2LINK continua servindo a ROM, o SMW.OPT e o SMW_LOG.TXT.
# A ROM vai numa copia temporaria (pasta em /tmp, apagada no fim; nunca no git).
# Um SMW.OPT de teste (tela=4:3, video=480p) vai junto: a captura da bancada nao mostra
# o 240p. Se o Memory Card do PS2 da bancada ja tiver save do port, o jogo le primeiro o
# SMW.OPT de la (o lugar do save vem antes); o roteiro le a linha "SMW.OPT" do log e
# cobre os dois casos (modo ja confirmado entra direto; modo novo pede a confirmacao).
#
# Uso: bash testes/rodar_port_ps2.sh [segundos de jogo=60] [rotulo=port] ["botoes"]
#   botoes: sequencia do "ps2ctl seq" feita depois da tela de abertura
#           (ex. "START WAIT:3000 CROSS").
#   ELF=...  padrao APPS/SMW/SMW.ELF (o das versoes publicadas sai do ps2dev v2.0.0)
#   ROM=...  padrao ../ROM/Super Mario World (USA).zip
#   ESPERA=s quanto esperar a bancada ficar livre (padrao 1800)
#   KIT_SEM_FOTO=1  sem fotos (240p: a captura UGREEN nao sincroniza; vale so o log; kit 0.17.0)
#   VINHETA=1       a abertura inteira (sem o START que pula a vinheta), com uma foto da logo 3D
#   STICK=1         depois dos botoes, o stick esquerdo para a direita por 2 s (ps2ctl analog) e
#                   "ps2ctl status" no log (modo analogico do controle 1)
#   SOM=s           grava s segundos do som da placa (ALSA da UGREEN, $PS2_AUDIO) a partir do "Jogo
#                   comecou": som.wav e som.txt (nivel, pico e trechos mudos, testes/som_bancada.py)
#   ELF de teste nos modos de video padrao: testes/bancada_video.sh (kit/teste_video.h)
# Saida: "../ELF OU ISO TESTE/resultados_video/port_<data>_<rotulo>/": t*.jpg (fotos),
#   log.txt (saida do ps2client, com as linhas "SMW:" do jogo) e SMW_LOG.TXT.
# Um teste por vez: pega a trava /tmp/ps2_bancada.lock e espera o ps2client ou outro
# script de bancada (de qualquer port) terminar. Desliga o PS2 no fim (regra da bancada; pelo
# desligar_ps2.sh do kit; se ele nao conseguir, avisa e sai com erro).
set -euo pipefail
AQUI="$(cd "$(dirname "$0")/.." && pwd)"
export PATH="$HOME/PROJETOS/_BACKUPS/AUTOMACAO_PS2/pc:$PATH"
# v0.18 (04/12/2026): as ferramentas comuns da bancada do ps2-port-kit (kit/ferramentas/bancada): o
# abrir_ps2link_mc0.sh le a posicao do PS2LINK no mc0:/ e o IP do ~/.config/retrogames/bancada.conf (a copia
# antiga daqui ia na 4a pasta; desde 02/12 o PS2LINK e a 5a) e o desligar_ps2.sh so manda o off com prova de
# que o PS2 esta ligado (um "ps2ctl off" com ele desligado o LIGA). O mesmo IP para o ps2run (le PS2HOSTNAME).
# (o bancada.conf lido como o kit le: pelo shell, numa subshell; o PS2_IP do ambiente vence o do arquivo)
BANCADA_CONF="${RG_BANCADA_CONF:-$HOME/.config/retrogames/bancada.conf}"
if [ -z "${PS2HOSTNAME:-}" ]; then
  _ip="${PS2_IP-}"
  [ -n "$_ip" ] || _ip="$( [ -f "$BANCADA_CONF" ] && . "$BANCADA_CONF" >/dev/null 2>&1; echo "${PS2_IP-}")"
  export PS2HOSTNAME="${_ip:-192.168.18.250}"
fi
KIT_BANCADA="$AQUI/kit/ferramentas/bancada"
SEG="${1:-60}"; ROT="${2:-port}"; BOT="${3:-}"
ELF="${ELF:-$AQUI/APPS/SMW/SMW.ELF}"
ROM="${ROM:-$AQUI/../ROM/Super Mario World (USA).zip}"
ESPERA="${ESPERA:-1800}"
[[ "$SEG" =~ ^[0-9]+$ ]] || { echo "segundos invalidos: $SEG"; exit 2; }
[[ "$ESPERA" =~ ^[0-9]+$ ]] || { echo "ESPERA invalida: $ESPERA"; exit 2; }
[[ "$ROT" =~ ^[A-Za-z0-9_.-]+$ ]] || { echo "rotulo invalido (so letras, numeros, _ . -): $ROT"; exit 2; }
[ -s "$ELF" ] || { echo "ELF nao encontrado: $ELF"; exit 1; }
[ -s "$ROM" ] || { echo "ROM nao encontrada: $ROM"; exit 1; }
case "${ROM,,}" in   # um dos nomes que o jogo procura (Fonte/ps2/files.c, smw_find_rom)
  *.zip) NOME_ROM=SMW.ZIP ;;
  *.sfc) NOME_ROM=SMW.SFC ;;
  *.smc) NOME_ROM=SMW.SMC ;;
  *) echo "a ROM tem que ser .zip, .sfc ou .smc: $ROM"; exit 2 ;;
esac
for prog in ps2ctl ps2run ps2tela ffmpeg flock pgrep stdbuf readlink ping bc paste; do
  command -v "$prog" >/dev/null || { echo "falta o programa $prog"; exit 1; }
done

# --- Bancada livre? ---------------------------------------------------------------
# A trava e a dos testes que a pegam (este e, desde 01/12/2026, o rodar_port_ps2.sh e o
# medir_ps2.sh do Rock n' Roll Racing); o ps2client e os ajudantes avulsos, que nao pegam
# a trava, se conferem pelo processo.
exec 9>/tmp/ps2_bancada.lock
flock -w "$ESPERA" 9 || { echo "bancada ocupada (trava /tmp/ps2_bancada.lock) por mais de ${ESPERA} s"; exit 1; }
# Este script e quem o chamou (sh -c, timeout...) ficam fora da conta.
NOSSOS=" "
p=$$
while [ "$p" -gt 1 ] 2>/dev/null; do
  NOSSOS+="$p "
  p="$(awk '/^PPid:/ { print $2 }' "/proc/$p/status" 2>/dev/null || echo 0)"
done
LISTA="$(mktemp /tmp/smw_bancada_ps.XXXXXX)"
trap 'rm -f "$LISTA"' EXIT
# So conta o script rodando (bash/sh com ele no lugar do programa), nao quem so cita o
# nome (um editor, um sha256sum, o "sh -c" de quem chamou). Os scripts que pegam a trava
# ficam de fora (esperam nela): este, o rodar_port_ps2.sh e o medir_ps2.sh do RnRR (desde o
# 6739ec2). Contar com eles travava as duas rodadas, uma esperando a outra (revisoes de
# 12/2026). Os ajudantes avulsos (abrir_ps2link_mc0.sh, volta_ps2link.sh) contam.
ocupada() {
  # Sem $(...) aqui: um subshell teria a mesma linha de comando deste script.
  pgrep -x ps2client > "$LISTA" && return 0
  pgrep -f 'abrir_ps2link[_]mc0|volta_ps2link' > "$LISTA" || return 1
  local outro args
  while read -r outro; do
    [[ "$NOSSOS" == *" $outro "* ]] && continue
    mapfile -d '' -t args < "/proc/$outro/cmdline" 2>/dev/null || continue
    [ "${#args[@]}" -ge 2 ] || continue   # zumbi ou cmdline vazia
    [[ "${args[0]##*/}" == bash || "${args[0]##*/}" == sh ]] || continue
    [[ "${args[1]:-}" == *abrir_ps2link_mc0.sh || "${args[1]:-}" == *volta_ps2link.sh ]] || continue
    return 0
  done < "$LISTA"
  return 1
}
esperou=0
while ocupada; do
  if [ "$esperou" -ge "$ESPERA" ]; then
    rm -f "$LISTA"
    echo "bancada em uso por outro teste (ps2client ou script de bancada) por mais de ${ESPERA} s"
    exit 1
  fi
  if [ "$esperou" -eq 0 ]; then
    echo "bancada em uso por outro teste; esperando..."
    while read -r outro; do   # o que foi achado (sem este script e quem o chamou)
      [[ "$NOSSOS" == *" $outro "* ]] || ps -o pid=,args= -p "$outro" 2>/dev/null || true
    done < "$LISTA" | cut -c1-160
  fi
  sleep 20; esperou=$((esperou + 20))
done
rm -f "$LISTA"

# --- Teste ------------------------------------------------------------------------
SAI="$AQUI/../ELF OU ISO TESTE/resultados_video/port_$(date +%Y-%m-%d_%H%M%S)_$ROT"
TMP="$(mktemp -d /tmp/smw_port.XXXXXX)"
mkdir -p "$SAI"
echo "pasta da rodada: $SAI"   # (testes/bancada_video.sh le esta linha; o caminho tem espacos)
FALHAS=0                       # problemas que nao param o roteiro (ps2client saiu antes, som pedido e nao gravado)
LOG="$SAI/log.txt"
JOGOPID=""; BOTPID=""; SOMPID=""
fim() {
  local r=$?
  [ -n "$BOTPID" ] && { kill "$BOTPID" 2>/dev/null; wait "$BOTPID" 2>/dev/null; } || true
  [ -n "$SOMPID" ] && { kill "$SOMPID" 2>/dev/null; wait "$SOMPID" 2>/dev/null; } || true
  [ -f "$TMP/SMW_LOG.TXT" ] && cp "$TMP/SMW_LOG.TXT" "$SAI/" || true
  # So o ps2client desta rodada (o ps2run faz exec nele: o PID e o mesmo)
  [ -n "$JOGOPID" ] && { kill "$JOGOPID" 2>/dev/null; wait "$JOGOPID" 2>/dev/null; } || true
  rm -rf "$TMP" "$LISTA"                    # a copia da ROM sai daqui
  ps2tela --parar >/dev/null 2>&1 || true   # a captura de fundo do ps2tela (P38)
  # o do kit: off so com prova de ligado (controles lidos ou ping), conferido depois; 3 = continua ligado
  if ! bash "$KIT_BANCADA/desligar_ps2.sh" 9>&-; then
    echo "ERRO: o PS2 da bancada pode ter ficado ligado (desligar_ps2.sh); confira"
    [ "$r" -eq 0 ] && r=1
  fi
  exit "$r"
}
trap fim EXIT
trap 'exit 130' INT TERM
# Foto direta da placa (como no Rock n' Roll Racing: a captura de fundo do ps2tela
# ficava presa num quadro velho depois das trocas de modo de video); pula ~1 s de quadros.
# O "ps2tela --brilho" do comeco deixa a captura de fundo do ps2tela aberta, e o
# "--parar" so manda o sinal: a primeira foto achava a placa ocupada ("Device or
# resource busy"; a da tela AJUSTES faltou nas rodadas de 12/2026). Com a placa
# ocupada, tenta de novo (ate 5 vezes, 1 s entre elas); sem foto, o motivo do ffmpeg
# fica em ffmpeg_erros.txt.
foto() {
  local rc=0 vez
  [ "${KIT_SEM_FOTO:-0}" = 1 ] && return 0   # 240p: a captura nao sincroniza (so o log vale)
  ps2tela --parar >/dev/null 2>&1 || true
  for vez in 1 2 3 4 5; do
    rc=0
    LC_ALL=C timeout 25 ffmpeg -loglevel error -y -f v4l2 -input_format mjpeg -video_size 1280x720 -i "${PS2_VIDEO:-/dev/video0}" \
      -vf "select=gte(n\\,30)" -frames:v 1 "$1" >/dev/null 2>"$TMP/ffmpeg.txt" || rc=$?
    [ -s "$1" ] && break
    grep -q "busy" "$TMP/ffmpeg.txt" 2>/dev/null || break
    sleep 1
  done
  if [ ! -s "$1" ]; then
    { echo "== $(basename "$1") ($(date +%H:%M:%S)): saida $rc (124 = 25 s sem quadro)"; cat "$TMP/ffmpeg.txt"; } >> "$SAI/ffmpeg_erros.txt" 2>/dev/null || true
  fi
}
# espera_log TEXTO SEGUNDOS: 0 quando a linha aparece na saida do ps2client
espera_log() {
  local ate=$((SECONDS + $2))
  while [ "$SECONDS" -lt "$ate" ]; do
    grep -qF -- "$1" "$LOG" 2>/dev/null && return 0
    kill -0 "$JOGOPID" 2>/dev/null || return 1   # o ps2client saiu
    sleep 1
  done
  return 1
}
aperta() { ps2ctl press "$1" "${2:-100}" >/dev/null; sleep "${3:-1}"; }
resumo() {
  grep -aE 'SMW: |Exception|EPC|parou' "$LOG" | tail -"${1:-40}" || true
}

# 9>&-: nada que fique rodando depois deste script segura a trava
# Ligado? As provas do desligar_ps2.sh do kit (0.9.5): o contador de leituras dos controles sobe (OSD,
# uLaunchELF, jogo) ou o PS2LINK responde ao ping. A captura nao decide (com a placa presa ela da preto
# com o PS2 ligado). Sem prova, liga.
leituras() { ps2ctl status 2>/dev/null | tr ' ' '\n' | sed -n 's/^p[12]_leituras=\([0-9]*\)$/\1/p' | paste -sd+ | bc 2>/dev/null; }
ps2_ligado() {
  local a b
  ping -c1 -W1 "$PS2HOSTNAME" >/dev/null 2>&1 && return 0
  a="$(leituras)"; sleep 2; b="$(leituras)"
  [ -n "$a" ] && [ -n "$b" ] && [ "$b" -gt "$a" ]
}
if ! ps2_ligado; then ps2ctl power >/dev/null; sleep 3; fi
bash "$KIT_BANCADA/abrir_ps2link_mc0.sh" 9>&-
cp "$ELF" "$TMP/SMW.ELF"
cp "$ROM" "$TMP/$NOME_ROM"
[ -f "$(dirname "$ELF")/TRAPACAS.TXT" ] && cp "$(dirname "$ELF")/TRAPACAS.TXT" "$TMP/" || true
printf 'tela=4:3\nvideo=480p\nidioma=pt\n' > "$TMP/SMW.OPT"
# stdbuf: a saida do ps2client vai para o arquivo linha a linha (o roteiro le o log)
( cd "$TMP" && exec stdbuf -oL ps2run SMW.ELF > "$LOG" 2>&1 9>&- ) &
JOGOPID=$!

if ! espera_log 'SMW: SMW.OPT (escolha no PS2)' 90; then
  foto "$SAI/t00_sem_ajustes.jpg"
  resumo 30
  echo "o jogo nao chegou na tela AJUSTES em 90 s (log e foto em: $SAI)"
  exit 1
fi
sleep 2
OPT="$(grep -aF -m1 'SMW: SMW.OPT (escolha no PS2)' "$LOG")"
if grep -qaF 'SMW: Teste de video: ' "$LOG"; then
  # ELF de teste dos modos de video (kit/teste_video.h): sem a tela AJUSTES e sem confirmar; nada a apertar
  echo "AJUSTES: pulado (ELF de teste: $(grep -aF -m1 'SMW: Teste de video: ' "$LOG" | sed 's/.*Teste de video: //; s/ .*//'))"
else
foto "$SAI/t00_ajustes.jpg"
# Modo ja confirmado: o jogo sai sozinho do AJUSTES em 5 s ("SMW: AJUSTES: ..." no log);
# se a foto demorou e ele ja saiu, o X nao e apertado (iria para a tela seguinte).
entra_direto() {
  if grep -qaF 'SMW: AJUSTES: ' "$LOG"; then echo "AJUSTES: o jogo ja saiu sozinho (5 s)"
  else aperta CROSS; fi
}
if [[ "$OPT" == *"video=480p"* && "$OPT" =~ tela=(4:3|16:9) ]]; then
  echo "AJUSTES: 480p ja confirmado (cursor em JOGAR): entra direto"
  entra_direto
elif [[ "$OPT" == *"video=240p"* && "$OPT" =~ tela=(4:3|16:9) ]]; then
  # Modo ja confirmado no Memory Card da bancada; o cursor comeca em JOGAR e o jogo
  # entra direto no 240p, que a captura nao mostra. O log continua valendo.
  echo "AVISO: o SMW.OPT do Memory Card da bancada pede 240p; as fotos vao sair pretas"
  entra_direto
else
  echo "AJUSTES: modo novo; 480p e a confirmacao"
  aperta RIGHT 80 1
  aperta CROSS
  if espera_log 'SMW: Video: tentando' 10; then
    sleep 2
    aperta CROSS
  fi
fi
fi   # (o do ELF de teste)
# Abertura (Fonte/ps2/intro.c): START pula para a tela de apoio; la, X ou START so valem
# depois de 1 s (60 quadros). Os botoes pedidos so vao depois de o jogo comecar.
if espera_log 'SMW: Video em uso' 25; then
  if [ "${VINHETA:-0}" = 1 ]; then
    # A vinheta (330 quadros) e o titulo (150): a logo para de frente em ~2,5 s; a tela de apoio comeca
    # em 8 s e so aceita START depois de 1 s nela (Fonte/ps2/intro.c), quando o log diz "apoio pronto";
    # depois, START a cada 4 s ate o jogo comecar (no maximo 4; revisoes de 04/12/2026).
    sleep 4
    foto "$SAI/t01_vinheta.jpg"
    # a tela de apoio avisa no log quando aceita START (intro.c); sem o aviso em 30 s, segue assim mesmo
    espera_log 'SMW: Abertura: apoio pronto para START' 30 || echo "AVISO: sem o aviso da tela de apoio no log"
    foto "$SAI/t01_apoio.jpg"
    for vez in 1 2 3 4; do
      grep -qaF 'SMW: Jogo comecou.' "$LOG" && break
      aperta START 100 0
      espera_log 'SMW: Jogo comecou.' 4 && break
    done
  else
    sleep 2
    foto "$SAI/t01_abertura.jpg"
    aperta START 100 2     # pula para a tela de apoio
    aperta START 100 1     # e sai dela
  fi
  if ! espera_log 'SMW: Jogo comecou.' 30; then
    foto "$SAI/t02_sem_jogo.jpg"
    resumo 20
    echo "o jogo nao comecou em 30 s depois da abertura (log e fotos em: $SAI)"
    exit 1
  fi
else
  foto "$SAI/t01_sem_video.jpg"
  echo "AVISO: o log nao mostrou 'Video em uso' em 25 s"
fi
# Som da placa (a parte de audio da UGREEN e outro dispositivo: nao briga com as fotos)
[[ "${SOM:-0}" =~ ^[0-9]+$ ]] || { echo "SOM invalido: $SOM"; exit 2; }
if [ "${SOM:-0}" -gt 0 ] && kill -0 "$JOGOPID" 2>/dev/null; then
  LC_ALL=C timeout $((SOM + 15)) ffmpeg -loglevel error -y -f alsa -i "${PS2_AUDIO:-hw:CARD=U15390,DEV=0}" \
    -t "$SOM" -c:a pcm_s16le "$SAI/som.wav" > "$SAI/som_ffmpeg.txt" 2>&1 9>&- &
  SOMPID=$!
fi
# Sem subshell: o BOTPID e o proprio ps2ctl (o fim() o encerra antes de desligar o PS2)
if [ -n "$BOT" ]; then ps2ctl seq "$BOT" >/dev/null 9>&- & BOTPID=$!; fi
for ((s = 0; s < SEG; s += 10)); do
  sleep 10
  kill -0 "$JOGOPID" 2>/dev/null || { echo "ERRO: o ps2client saiu antes do fim"; FALHAS=1; break; }
  foto "$SAI/t$(printf %03d $((s + 10))).jpg"
done
[ -n "$BOTPID" ] && { wait "$BOTPID" 2>/dev/null || true; BOTPID=""; }
if [ -n "$SOMPID" ]; then
  wait "$SOMPID" 2>/dev/null || true; SOMPID=""
  if [ -s "$SAI/som.wav" ]; then
    # a analise falha (saida 1) se o WAV nao abre ou tem menos de 90% dos segundos pedidos
    python3 "$AQUI/testes/som_bancada.py" "$SAI/som.wav" "$SOM" > "$SAI/som.txt" 2>&1 || FALHAS=1
  else
    echo "som: nada gravado (ver som_ffmpeg.txt)" > "$SAI/som.txt"; FALHAS=1
  fi
  cat "$SAI/som.txt"
elif [ "${SOM:-0}" -gt 0 ]; then
  echo "som: pedido e nao gravado (o jogo ja tinha saido)"; FALHAS=1
fi
if [ "${STICK:-0}" = 1 ] && ! kill -0 "$JOGOPID" 2>/dev/null; then
  echo "ERRO: o ps2client saiu antes do teste do stick"; FALHAS=1
elif [ "${STICK:-0}" = 1 ]; then
  # um ps2ctl por vez (a porta serial): depois da sequencia de botoes
  { echo "== ps2ctl status antes do stick"; ps2ctl status 2>&1; } >> "$SAI/stick.txt" || true
  foto "$SAI/t_stick_antes.jpg"
  ps2ctl analog 255,128,128,128 >/dev/null || true
  sleep 2
  ps2ctl analog 128,128,128,128 >/dev/null || true
  sleep 1
  foto "$SAI/t_stick_depois.jpg"
  ps2ctl clear >/dev/null || true
fi
# o jogo tem de estar rodando ate aqui (antes de o fim() o encerrar de proposito)
kill -0 "$JOGOPID" 2>/dev/null || { echo "ERRO: o ps2client saiu antes do fim da rodada"; FALHAS=1; }
resumo 40
echo "fotos e log em: $SAI"
[ "$FALHAS" = 0 ] || exit 1
