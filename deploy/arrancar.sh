#!/bin/bash
# levanta los modulos en segundo plano con log en deploy/logs/. lo llama correr.sh.
# rol: todo|kernels|cpu-mem|km|ks|swap|io|sticks|cpu
set -u
MODO="${1:-}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
LOGDIR="$REPO/deploy/logs"
mkdir -p "$LOGDIR"

# compilar SIEMPRE antes de levantar: si no, se corren los binarios de la vez pasada
# y las pruebas no prueban el codigo actual. SKIP_BUILD=1 para saltearlo.
if [ "${SKIP_BUILD:-0}" != "1" ]; then
  bash "$REPO/deploy/compilar.sh" || exit 1
fi

lanzar() {
  local nombre="$1"; shift
  local dir="$1"; shift
  ( cd "$dir" && "$@" ) > "$LOGDIR/$nombre.log" 2>&1 &
  echo "  [$nombre] pid $! -> deploy/logs/$nombre.log"
}

start_km()   { lanzar kernel_memory    "$REPO/kernel_memory"    ./bin/kernel_memory config/kernel_memory.config; }
start_ks()   { lanzar kernel_scheduler "$REPO/kernel_scheduler" ./bin/kernel_scheduler config/kernel_scheduler.config "${1:-PLANI_PRE_0.prc}"; }
start_swap() { mkdir -p "$REPO/swap/tmp"; lanzar swap "$REPO/swap" ./bin/swap config/swap.config; }

start_io() {
  local tipos="${1:-SLEEP STDOUT STDIN}" tipo
  for tipo in $tipos; do
    if [ "$tipo" = "STDIN" ]; then
      ( cd "$REPO/io" && yes "TEXTOPRUEBA12345678" | ./bin/io config/io.config STDIN ) > "$LOGDIR/io_stdin.log" 2>&1 &
      echo "  [io_stdin] pid $! -> deploy/logs/io_stdin.log"
    else
      lanzar "io_$(echo "$tipo" | tr 'A-Z' 'a-z')" "$REPO/io" ./bin/io config/io.config "$tipo"
    fi
  done
}

start_sticks() {
  shopt -s nullglob
  local cfg base port size hay=0
  for cfg in "$REPO"/memory_stick/config/ms_*_*.config; do
    base=$(basename "$cfg" .config); port=$(echo "$base" | cut -d_ -f2); size=$(echo "$base" | cut -d_ -f3)
    lanzar "ms_${port}" "$REPO/memory_stick" ./bin/memory_stick "config/$(basename "$cfg")" "$size"
    hay=1
  done
  [ "$hay" = 1 ] || { echo "  no hay ms_*.config, corriste config_maquina/correr?" >&2; exit 1; }
}

start_cpu() { lanzar "cpu_${1:-1}" "$REPO/cpu" ./bin/cpu config/cpu.config "${1:-1}"; }

case "$MODO" in
  kernels)
    start_km;  sleep 2
    start_ks "${2:-}"; sleep 1
    start_swap; sleep 1
    start_io "${3:-}"
    ;;
  cpu-mem)
    start_sticks; sleep 1
    for id in $(seq 1 "${2:-1}"); do start_cpu "$id"; done
    ;;
  todo)
    # $2=n_cpus $3=script $4=io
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
    echo "uso: arrancar.sh <todo|kernels|cpu-mem|km|ks|swap|io|sticks|cpu> [args]" >&2
    exit 1 ;;
esac

echo "listo. logs: tail -f deploy/logs/*.log  |  parar: bash deploy/matar.sh"
