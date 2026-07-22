#!/bin/bash
# arrancar.sh - Levanta modulos del TP en ESTA maquina, en segundo plano y con logs.
# Pensado para el deploy distribuido (A8). Soporta cualquier topologia: desde 2 maquinas
# (roles agrupados) hasta un modulo por PC (modos individuales).
#
# Requiere haber corrido antes:  bash deploy/config_maquina.sh --km-ip=.. --ks-ip=.. --self-ip=.. [--sticks=".."]
#
# Roles agrupados (para 2 maquinas):
#   bash deploy/arrancar.sh kernels [SCRIPT.prc] ["IO1 IO2 ..."]   -> KM + KS + SWAP + IO
#   bash deploy/arrancar.sh cpu-mem [N_CPUS]                        -> Memory Sticks + N CPUs
#
# Modos por modulo (para N maquinas / un modulo por PC):
#   bash deploy/arrancar.sh km
#   bash deploy/arrancar.sh ks [SCRIPT.prc]
#   bash deploy/arrancar.sh swap
#   bash deploy/arrancar.sh io ["IO1 IO2 ..."]
#   bash deploy/arrancar.sh sticks
#   bash deploy/arrancar.sh cpu [ID]     (una CPU con ese id; usar ids distintos por maquina)
#
# Orden entre maquinas: primero KM y KS; cuando levanten, el resto.

set -u
MODO="${1:-}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
LOGDIR="$REPO/deploy/logs"
mkdir -p "$LOGDIR"

# lanzar <nombre_log> <dir> <cmd...>
lanzar() {
  local nombre="$1"; shift
  local dir="$1"; shift
  ( cd "$dir" && "$@" ) > "$LOGDIR/$nombre.log" 2>&1 &
  echo "  [$nombre] PID $! -> deploy/logs/$nombre.log"
}

start_km()   { lanzar kernel_memory    "$REPO/kernel_memory"    ./bin/kernel_memory config/kernel_memory.config; }
start_ks()   { lanzar kernel_scheduler "$REPO/kernel_scheduler" ./bin/kernel_scheduler config/kernel_scheduler.config "${1:-PLANI_PRE_0.prc}"; }
start_swap() { mkdir -p "$REPO/swap/tmp"; lanzar swap "$REPO/swap" ./bin/swap config/swap.config; }  # swap/tmp o segfault

start_io() {                                     # $1 = "SLEEP STDOUT STDIN"
  local tipos="${1:-SLEEP STDOUT STDIN}" tipo
  for tipo in $tipos; do
    if [ "$tipo" = "STDIN" ]; then
      ( cd "$REPO/io" && yes "TEXTOPRUEBA12345678" | ./bin/io config/io.config STDIN ) > "$LOGDIR/io_stdin.log" 2>&1 &
      echo "  [io_stdin] PID $! -> deploy/logs/io_stdin.log"
    else
      lanzar "io_$(echo "$tipo" | tr 'A-Z' 'a-z')" "$REPO/io" ./bin/io config/io.config "$tipo"
    fi
  done
}

start_sticks() {                                 # levanta todos los ms_<puerto>_<tam>.config
  shopt -s nullglob
  local cfg base port size encontrados=0
  for cfg in "$REPO"/memory_stick/config/ms_*_*.config; do
    base=$(basename "$cfg" .config); port=$(echo "$base" | cut -d_ -f2); size=$(echo "$base" | cut -d_ -f3)
    lanzar "ms_${port}" "$REPO/memory_stick" ./bin/memory_stick "config/$(basename "$cfg")" "$size"
    encontrados=1
  done
  [ "$encontrados" = 1 ] || { echo "  ERROR: no hay ms_*_*.config. Corriste config_maquina.sh con --sticks?" >&2; exit 1; }
}

start_cpu() { lanzar "cpu_${1:-1}" "$REPO/cpu" ./bin/cpu config/cpu.config "${1:-1}"; }  # una CPU con ese id

case "$MODO" in
  kernels)
    echo "== kernels: KM -> KS(${2:-PLANI_PRE_0.prc}) -> SWAP -> IO[${3:-SLEEP STDOUT STDIN}] =="
    start_km;  sleep 2
    start_ks "${2:-}"; sleep 1
    start_swap; sleep 1
    start_io "${3:-}"
    ;;
  cpu-mem)
    echo "== cpu-mem: Memory Sticks -> ${2:-1} CPU(s) =="
    start_sticks; sleep 1
    for id in $(seq 1 "${2:-1}"); do start_cpu "$id"; done
    ;;
  todo)
    # Todo en una sola maquina.  args: $2=N_CPUS  $3=SCRIPT  $4=IO_TYPES
    echo "== todo (una PC): KM -> KS(${3:-PLANI_PRE_0.prc}) -> SWAP -> IO -> Sticks -> ${2:-1} CPU(s) =="
    start_km;  sleep 2
    start_ks "${3:-}"; sleep 1
    start_swap; sleep 1
    start_io "${4:-}"; sleep 1
    start_sticks; sleep 1
    for id in $(seq 1 "${2:-1}"); do start_cpu "$id"; done
    ;;
  km)     start_km ;;
  ks)     start_ks "${2:-}" ;;
  swap)   start_swap ;;
  io)     start_io "${2:-}" ;;
  sticks) start_sticks ;;
  cpu)    start_cpu "${2:-1}" ;;
  *)
    echo "uso: bash deploy/arrancar.sh <todo|kernels|cpu-mem|km|ks|swap|io|sticks|cpu> [args]" >&2
    exit 1 ;;
esac

echo "== Listo. Ver logs: tail -f deploy/logs/*.log  |  Parar todo: bash deploy/matar.sh =="
