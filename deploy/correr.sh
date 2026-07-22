#!/bin/bash
# correr.sh - Configura una prueba y arranca los modulos de ESTA maquina, en un solo paso.
# Requiere haber corrido antes (una vez):  bash deploy/ips.sh --km=.. --ks=.. --yo=..
#
# Uso:
#   bash deploy/correr.sh <PRUEBA> <rol> [args]
#
#   <PRUEBA>: BASE | PCP | MEMORIA | MEMORIA_WORST | PMP | PHP
#
#   <rol> = QUE corre ESTA PC (lo decide el ayudante). Puede ser un modulo suelto
#           (un modulo por PC) o un atajo para 2 PCs:
#     km | ks | swap | io | sticks | cpu <id>     -> un modulo (topologia libre)
#     kernels | cpu-mem [N_CPUS]                  -> atajos para 2 maquinas
#
#   Agregar 'manual' al final (solo roles con IO: kernels | io) levanta el IO SIN el
#   STDIN automatico, para tipear el texto a mano con stdin.sh (util en PMP):
#     bash deploy/correr.sh PMP kernels manual   -> KM+KS+SWAP+IO(sleep,stdout)
#     bash deploy/stdin.sh                        -> (en otra terminal) STDIN interactivo
#
# Regla de oro: arrancar KM y KS PRIMERO; cuando levanten, el resto de las PCs.
#
# Ejemplos (un modulo por PC):
#   bash deploy/correr.sh BASE km
#   bash deploy/correr.sh BASE ks
#   bash deploy/correr.sh BASE swap
#   bash deploy/correr.sh BASE io
#   bash deploy/correr.sh BASE sticks
#   bash deploy/correr.sh BASE cpu 1        (otra PC: cpu 2, cpu 3, ... con id distinto)
#
# Ejemplos (2 maquinas):
#   bash deploy/correr.sh BASE kernels      (KM + KS + SWAP + IO)
#   bash deploy/correr.sh BASE cpu-mem 1    (Memory Sticks + 1 CPU)
#
# Segunda corrida de BASE (mismo config, otro script):
#   bash deploy/correr.sh BASE kernels MEMORIA_PRE_0.prc

set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
DEPLOY="$REPO/deploy"

if [ $# -lt 2 ]; then
  echo "uso: bash deploy/correr.sh <PRUEBA> <rol> [args]" >&2
  echo "  <rol>: km | ks | swap | io | sticks | cpu <id> | kernels | cpu-mem [N]" >&2
  exit 1
fi
PRUEBA="$1"; shift
ROL="$1"; shift
# lo que quede en "$@" son args para arrancar.sh (script .prc, N de cpus, id de cpu)

# Modo STDIN manual: si el ultimo arg es 'manual', lo saco y prendo el IO sin STDIN auto.
MANUAL=0
if [ $# -gt 0 ] && [ "${@: -1}" = "manual" ]; then
  MANUAL=1
  set -- "${@:1:$#-1}"
fi

if [ ! -f "$DEPLOY/.estado" ]; then
  echo "faltan las IPs. Corre primero:  bash deploy/ips.sh --km=IP --ks=IP --yo=IP" >&2
  exit 1
fi
. "$DEPLOY/.estado"                       # -> KM KS YO

PDIR="$DEPLOY/pruebas/$PRUEBA"
if [ ! -d "$PDIR" ]; then
  echo "prueba desconocida: $PRUEBA  (BASE|PCP|MEMORIA|MEMORIA_WORST|PMP|PHP)" >&2
  exit 1
fi

# 1) Configurar la prueba en esta maquina (config de la prueba + IPs + sticks).
bash "$DEPLOY/config_maquina.sh" --km-ip="$KM" --ks-ip="$KS" --self-ip="$YO" --prueba="$PRUEBA"

# 2) Si el rol necesita un script (.prc) y no lo pasaron, usar el de la prueba.
PRC=""
. "$PDIR/prueba.env"                      # -> PRC (puede tener 1 o 2 scripts)
DEFSCRIPT="${PRC%% *}"                     # el primero
case "$ROL" in
  kernels|ks) [ $# -gt 0 ] || set -- "$DEFSCRIPT" ;;
esac

# Modo manual: IO sin STDIN (se tipea aparte con stdin.sh en otra terminal).
if [ "$MANUAL" = 1 ]; then
  case "$ROL" in
    kernels) set -- "${1:-$DEFSCRIPT}" "SLEEP STDOUT" ;;
    io)      set -- "SLEEP STDOUT" ;;
    *) echo "'manual' es solo para roles con IO (kernels o io)" >&2; exit 1 ;;
  esac
fi

# 3) Arrancar los modulos de esta PC.
echo "== Arrancando '$ROL' para la prueba $PRUEBA =="
bash "$DEPLOY/arrancar.sh" "$ROL" "$@"

if [ "$MANUAL" = 1 ]; then
  echo "== STDIN manual: en OTRA terminal de esta maquina corre:  bash deploy/stdin.sh =="
fi
