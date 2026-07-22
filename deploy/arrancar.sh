#!/bin/bash
# arrancar.sh - Levanta los modulos del TP para el rol de ESTA maquina, en orden,
# en segundo plano y con logs. Pensado para el deploy distribuido (A8).
#
# Requiere haber corrido antes:  bash deploy/config_maquina.sh --km-ip=.. --ks-ip=.. --self-ip=.. [--sticks=".."]
# (setea IPs, SCRIPTS_BASEPATH y genera los ms_<puerto>_<tam>.config).
#
# Uso:
#   bash deploy/arrancar.sh kernels [SCRIPT.prc] ["IO1 IO2 ..."]
#   bash deploy/arrancar.sh cpu-mem [ID_CPU]
#
# Ejemplos:
#   VM kernels:  bash deploy/arrancar.sh kernels PLANI_PRE_0.prc "SLEEP STDOUT STDIN"
#   VM cpu-mem:  bash deploy/arrancar.sh cpu-mem 1
#
# Orden entre maquinas: arrancar PRIMERO la de kernels (KM/KS), y CUANDO levanto, la de cpu-mem.

set -u
ROL="${1:-}"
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

case "$ROL" in
  kernels)
    SCRIPT="${2:-PLANI_PRE_0.prc}"
    IOS="${3:-SLEEP STDOUT STDIN}"
    echo "== kernels: KM -> KS($SCRIPT) -> SWAP -> IO[$IOS] =="
    lanzar kernel_memory "$REPO/kernel_memory" ./bin/kernel_memory config/kernel_memory.config
    sleep 2
    lanzar kernel_scheduler "$REPO/kernel_scheduler" ./bin/kernel_scheduler config/kernel_scheduler.config "$SCRIPT"
    sleep 1
    mkdir -p "$REPO/swap/tmp"     # swap hace fopen del swapfile y NO crea el dir -> si falta, segfault
    lanzar swap "$REPO/swap" ./bin/swap config/swap.config
    sleep 1
    for tipo in $IOS; do
      if [ "$tipo" = "STDIN" ]; then
        # STDIN con entrada precargada para que no bloquee esperando el teclado
        ( cd "$REPO/io" && yes "TEXTOPRUEBA12345678" | ./bin/io config/io.config STDIN ) > "$LOGDIR/io_stdin.log" 2>&1 &
        echo "  [io_stdin] PID $! -> deploy/logs/io_stdin.log"
      else
        lanzar "io_$(echo "$tipo" | tr 'A-Z' 'a-z')" "$REPO/io" ./bin/io config/io.config "$tipo"
      fi
    done
    ;;

  cpu-mem)
    N_CPUS="${2:-1}"                          # cantidad de CPUs a levantar (ids 1..N)
    echo "== cpu-mem: Memory Sticks -> $N_CPUS CPU(s) =="
    shopt -s nullglob
    encontrados=0
    for cfg in "$REPO"/memory_stick/config/ms_*_*.config; do
      base=$(basename "$cfg" .config)         # ms_<puerto>_<tam>
      port=$(echo "$base" | cut -d_ -f2)
      size=$(echo "$base" | cut -d_ -f3)
      lanzar "ms_${port}" "$REPO/memory_stick" ./bin/memory_stick "config/$(basename "$cfg")" "$size"
      encontrados=1
    done
    if [ "$encontrados" = 0 ]; then
      echo "  ERROR: no hay ms_*_*.config. Corriste config_maquina.sh con --sticks?" >&2
      exit 1
    fi
    sleep 1
    for id in $(seq 1 "$N_CPUS"); do
      lanzar "cpu_${id}" "$REPO/cpu" ./bin/cpu config/cpu.config "$id"
    done
    ;;

  *)
    echo "uso: bash deploy/arrancar.sh <kernels|cpu-mem> [args]" >&2
    exit 1
    ;;
esac

echo "== Listo. Ver logs en vivo: tail -f deploy/logs/*.log   |   Parar todo: bash deploy/matar.sh =="
