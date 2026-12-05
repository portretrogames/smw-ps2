#!/bin/bash
# Teste do Mario na bancada num modo de vídeo padrão do kit 0.17.0 (kit/teste_video.h; decisão do
# Guilherme para todos os ports, 04/12/2026): 480p 4:3 e 480p 16:9 com fotos, 240p 4:3 só pelo log (a
# captura UGREEN não sincroniza 240p) e 480i 4:3 só para fotografar o que o 240p desenha.
#
#   kit/ferramentas/bancada/matriz_video.sh -- bash testes/bancada_video.sh       os quatro, com a tabela
#   KIT_TESTE_VIDEO=1 bash testes/bancada_video.sh                                um modo só
#
# Compila o ELF de teste do modo (KIT_TESTE_VIDEO=<n> make -C Fonte: Fonte/build/teste_video_<n>/SMW.ELF,
# com o ps2dev do ambiente; o APPS/SMW/SMW.ELF não muda) — ou, com ELFS=<pasta>, usa o
# <pasta>/teste_video_<n>/SMW.ELF já compilado (ex.: os do ps2dev v2.0.0 das versões) —, roda pelo testes/rodar_port_ps2.sh (trava da
# bancada, fotos, ps2ctl off no fim) com a abertura inteira (VINHETA=1) e o roteiro até a Casa do Yoshi e o
# mapa, e confere pelo log (log.txt da rodada, saída do ps2client): o modo certo ("Teste de video: <nome>"),
# "AJUSTES: pulado", "Video em uso", "Jogo comecou.", o medidor com TELA 29 ou mais nos últimos segundos e
# nenhuma exceção. Sai 0 (passou), 1 (falhou) ou 2 (não compilou ou não rodou).
# Atenção (relato do SOTN, 04/12/2026): depois de um 240p a captura UGREEN pode ficar preta até tirar e pôr
# a placa; para ter as fotos, rode o 240p por último: matriz_video.sh -m "480p43 480p169 480i43 240p43" -- ...
set -uo pipefail
AQUI="$(cd "$(dirname "$0")/.." && pwd)"
: "${KIT_TESTE_VIDEO:?use KIT_TESTE_VIDEO=0..3 (ou rode pelo kit/ferramentas/bancada/matriz_video.sh)}"
NOMES=(480p43 480p169 240p43 480i43)
[[ "$KIT_TESTE_VIDEO" =~ ^[0-3]$ ]] || { echo "KIT_TESTE_VIDEO=$KIT_TESTE_VIDEO: use 0..3"; exit 2; }
MODO="${NOMES[$KIT_TESTE_VIDEO]}"
NOME="${KIT_TESTE_VIDEO_NOME:-$MODO}"
[[ "$NOME" =~ ^[A-Za-z0-9_.-]+$ ]] || { echo "nome de modo inválido: $NOME"; exit 2; }
[ "$KIT_TESTE_VIDEO" = 2 ] && export KIT_SEM_FOTO=1   # 240p: só o log, mesmo rodando fora do matriz

export PS2DEV="${PS2DEV:-$HOME/ps2dev/ps2dev}"
export PS2SDK="${PS2SDK:-$PS2DEV/ps2sdk}"
export GSKIT="${GSKIT:-$PS2DEV/gsKit}"
export PATH="$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2SDK/bin:$PATH"
COMP="$(mktemp /tmp/smw_video_comp.XXXXXX)"
trap 'rm -f "$COMP"' EXIT
if [ -n "${ELFS:-}" ]; then
    ELF_TESTE="$ELFS/teste_video_$KIT_TESTE_VIDEO/SMW.ELF"
else
    if ! env -u CFLAGS -u CPPFLAGS -u LDFLAGS -u MAKEFLAGS KIT_TESTE_VIDEO="$KIT_TESTE_VIDEO" \
            make -C "$AQUI/Fonte" -j4 > "$COMP" 2>&1; then
        tail -15 "$COMP"
        echo "$NOME: ERRO na compilação"
        exit 2
    fi
    ELF_TESTE="$AQUI/Fonte/build/teste_video_$KIT_TESTE_VIDEO/SMW.ELF"
fi
[ -s "$ELF_TESTE" ] || { echo "$NOME: o ELF de teste não saiu ($ELF_TESTE)"; exit 2; }

# Título → arquivo → Casa do Yoshi (mensagem) → mapa; o medidor ligado desde o começo.
BOTOES="${BOTOES:-L2+R2+TRIANGLE:300 WAIT:1000 START WAIT:3000 CROSS WAIT:3000 CROSS WAIT:6000 CROSS WAIT:1500 RIGHT:3000 WAIT:8000 RIGHT:200 WAIT:4000 CROSS WAIT:3000 CROSS WAIT:8000}"
SAIDA="$(mktemp /tmp/smw_video_run.XXXXXX)"
trap 'rm -f "$COMP" "$SAIDA"' EXIT
ELF="$ELF_TESTE" VINHETA=1 STICK="${STICK:-1}" SOM="${SOM:-0}" bash "$AQUI/testes/rodar_port_ps2.sh" "${SEG:-60}" "video_$NOME" "$BOTOES" \
    > "$SAIDA" 2>&1
r=$?
tail -5 "$SAIDA"
# a linha que o rodar_port_ps2.sh escreve logo depois de criar a pasta (o caminho tem espaços)
PASTA="$(sed -n 's/^pasta da rodada: //p' "$SAIDA" | tail -1)"
LOG="$PASTA/log.txt"
if [ -z "$PASTA" ] || [ ! -s "$LOG" ]; then
    echo "$NOME: a rodada não deixou log (saída $r)"
    exit 2
fi
cp "$SAIDA" "$PASTA/rodada.txt" 2>/dev/null || true
falha=0
confere() {   # confere "descrição" "texto que tem de estar no log"
    if grep -aqF -- "$2" "$LOG"; then echo "  ok     $1"; else echo "  FALHOU $1 (sem \"$2\" no log)"; falha=1; fi
}
echo "$NOME ($PASTA):"
confere "modo do teste" "SMW: Teste de video: $MODO "
confere "sem a tela AJUSTES" "SMW: AJUSTES: pulado no teste de video"
# o modo e a proporção em uso de fato, depois de o jogo configurar o vídeo (revisão)
case "$MODO" in
    480p43) VIDEO="480p"; TELA="4:3" ;;
    480p169) VIDEO="480p"; TELA="16:9" ;;
    240p43) VIDEO="240p"; TELA="4:3" ;;
    480i43) VIDEO="480i (teste)"; TELA="4:3" ;;
esac
confere "vídeo em uso ($VIDEO)" "SMW: Video em uso: $VIDEO com "
confere "tela em uso ($TELA)" "SMW: Tela em uso: $TELA"
# a vinheta inteira (330 - 20 quadros, sem START antes da tela de apoio)
confere "abertura inteira (logo 3D)" "(310 quadros)"
confere "jogo começou" "SMW: Jogo comecou."
if grep -aqE 'Exception|EPC|TLB|Bus error' "$LOG"; then echo "  FALHOU exceção no log"; falha=1; fi
# os 5 últimos segundos do medidor: TELA 29 ou mais (30 imagens por segundo); menos de 5 linhas = a
# rodada não chegou ao fim do roteiro
ULT="$(grep -aoE 'SMW: Medidor: TELA [0-9]+' "$LOG" | tail -5 | grep -oE '[0-9]+$' | tr '\n' ' ')"
if [ "$(wc -w <<< "$ULT")" -lt 5 ]; then echo "  FALHOU medidor com menos de 5 linhas (TELA $ULT)"; falha=1
else
    baixo=0; for t in $ULT; do [ "$t" -ge 29 ] || baixo=1; done
    if [ "$baixo" = 0 ]; then echo "  ok     medidor (TELA $ULT)"; else echo "  FALHOU medidor (TELA $ULT)"; falha=1; fi
fi
# fotos: nos modos com captura (todos menos o 240p) a vinheta e pelo menos 3 do jogo, não vazias
if [ "${KIT_SEM_FOTO:-0}" != 1 ]; then
    n=0; for f in "$PASTA"/t0[1-9]0.jpg "$PASTA"/t[1-9][0-9]0.jpg; do [ -s "$f" ] && n=$((n + 1)); done
    if [ -s "$PASTA/t01_vinheta.jpg" ] && [ "$n" -ge 3 ]; then echo "  ok     fotos (vinheta e $n do jogo)"
    else echo "  FALHOU fotos (vinheta: $([ -s "$PASTA/t01_vinheta.jpg" ] && echo sim || echo não), $n do jogo)"; falha=1; fi
fi
grep -aF 'SMW: Abertura: ' "$LOG" | tail -1 | sed 's/^/  /'
grep -aF 'SMW: Controle: porta 1: modo analogico' "$LOG" | tail -1 | sed 's/^/  /'
[ "$r" -eq 0 ] || { echo "  FALHOU a rodada saiu com $r"; falha=1; }
exit "$falha"
