#!/bin/bash
# matriz_video.sh — roda o teste de um port na bancada nos modos de vídeo padrão (kit 0.17.0, 04/12/2026).
#
#   kit/ferramentas/bancada/matriz_video.sh [-m "480p43 480p169 240p43 480i43"] -- <comando de teste do port...>
#
# Decisão do Guilherme: teste em 480p 4:3, 480p 16:9 e 240p 4:3 (240p só pelo log: a captura UGREEN não
# sincroniza 240p) + 480i 4:3 só para fotografar o que o 240p desenha. Ver include/kit/teste_video.h.
#
# Para cada modo, o comando do port roda uma vez (um depois do outro; a trava da bancada é do script do port)
# com estas variáveis no ambiente:
#   KIT_TESTE_VIDEO       número do modo (0 480p43, 1 480p169, 2 240p43, 3 480i43): o port compila o ELF de
#                         teste com -DKIT_TESTE_VIDEO=$KIT_TESTE_VIDEO
#   KIT_TESTE_VIDEO_NOME  o nome curto (para o rótulo da pasta de resultados)
#   KIT_SEM_FOTO          1 no 240p (o port não tira foto: sairia "No Signal"; confere só pelo log), 0 nos outros
# No fim, uma tabela com a saída de cada modo; sai com 1 se algum modo falhou.
set -uo pipefail
MODOS="480p43 480p169 240p43 480i43"
while [ $# -gt 0 ]; do
  case "$1" in
    -m) [ $# -ge 2 ] || { echo "-m precisa da lista de modos"; exit 2; }; MODOS="$2"; shift 2 ;;
    --) shift; break ;;
    *) break ;;
  esac
done
[ $# -gt 0 ] || { sed -n 2,15p "$0"; exit 2; }
read -ra LISTA <<< "$MODOS"
[ ${#LISTA[@]} -gt 0 ] || { echo "nenhum modo pedido"; exit 2; }
declare -A NUM=([480p43]=0 [480p169]=1 [240p43]=2 [480i43]=3)
RES=(); FALHOU=0
for m in "${LISTA[@]}"; do
  [ -n "${NUM[$m]:-}" ] || { echo "modo desconhecido: $m (use: ${!NUM[*]})"; exit 2; }
done
for m in "${LISTA[@]}"; do
  echo "=== modo $m (KIT_TESTE_VIDEO=${NUM[$m]}) $(date +%T)"
  SEM=0; [ "$m" = 240p43 ] && SEM=1
  KIT_TESTE_VIDEO=${NUM[$m]} KIT_TESTE_VIDEO_NOME=$m KIT_SEM_FOTO=$SEM "$@"
  s=$?
  RES+=("$m $s"); [ "$s" = 0 ] || FALHOU=1
done
echo "=== resumo"
printf '%s\n' "${RES[@]}" | while read -r m s; do
  printf '  %-8s %s\n' "$m" "$([ "$s" = 0 ] && echo ok || echo "FALHOU (saída $s)")"
done
exit $FALHOU
