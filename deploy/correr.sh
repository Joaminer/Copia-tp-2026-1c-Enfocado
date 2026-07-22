#!/bin/bash
# aplica los parametros de una prueba y arranca lo que corre esta pc. no toca las ip (eso lo hizo ips.sh).
# uso: correr.sh <PRUEBA> <rol> [args]
#   rol: todo [N] | kernels | cpu-mem [N] | km | ks | swap | io | sticks | cpu <id>
#   agregar 'manual' al final (todo/kernels/io) = IO sin STDIN automatico, se tipea con stdin.sh
# ej: correr.sh BASE todo   /   correr.sh PMP kernels manual   /   correr.sh BASE cpu 1
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
DEPLOY="$REPO/deploy"

if [ $# -lt 2 ]; then
  echo "uso: correr.sh <PRUEBA> <rol> [args]" >&2
  exit 1
fi
PRUEBA="$1"; shift
ROL="$1"; shift

MANUAL=0
if [ $# -gt 0 ] && [ "${@: -1}" = "manual" ]; then
  MANUAL=1
  set -- "${@:1:$#-1}"
fi

PDIR="$DEPLOY/pruebas/$PRUEBA"
[ -d "$PDIR" ] || { echo "no existe la prueba $PRUEBA" >&2; exit 1; }

bash "$DEPLOY/config_maquina.sh" --prueba="$PRUEBA"

# script de la prueba (por si el rol lo necesita y no lo pasaron)
PRC=""
eval "$(sed 's/\r$//' "$PDIR/prueba.env" | grep -E '^PRC=')"
DEFSCRIPT="${PRC%% *}"

case "$ROL" in
  todo)
    NCPUS="${1:-1}"
    if [ "$MANUAL" = 1 ]; then set -- "$NCPUS" "$DEFSCRIPT" "SLEEP STDOUT"
    else                       set -- "$NCPUS" "$DEFSCRIPT"; fi
    ;;
  kernels)
    [ $# -gt 0 ] || set -- "$DEFSCRIPT"
    [ "$MANUAL" = 1 ] && set -- "${1:-$DEFSCRIPT}" "SLEEP STDOUT"
    ;;
  ks)
    [ $# -gt 0 ] || set -- "$DEFSCRIPT"
    [ "$MANUAL" = 1 ] && { echo "manual es para roles con io (todo/kernels/io)" >&2; exit 1; }
    ;;
  io)
    [ "$MANUAL" = 1 ] && set -- "SLEEP STDOUT"
    ;;
  *)
    [ "$MANUAL" = 1 ] && { echo "manual es para roles con io (todo/kernels/io)" >&2; exit 1; }
    ;;
esac

bash "$DEPLOY/arrancar.sh" "$ROL" "$@"
[ "$MANUAL" = 1 ] && echo "stdin manual: en otra terminal -> bash deploy/stdin.sh"
exit 0
