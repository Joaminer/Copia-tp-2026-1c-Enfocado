#!/bin/bash
# aplica los parametros de una prueba a los config (no toca las ip, eso lo hace ips.sh).
# uso: config_maquina.sh --prueba=BASE
# lo usa correr.sh, no hace falta llamarlo a mano.
set -euo pipefail

PRUEBA=""
for arg in "$@"; do
  case "$arg" in
    --prueba=*) PRUEBA="${arg#*=}" ;;
    *) echo "no entiendo el argumento: $arg" >&2; exit 1 ;;
  esac
done
[ -n "$PRUEBA" ] || { echo "uso: config_maquina.sh --prueba=BASE|PCP|MEMORIA|MEMORIA_WORST|PMP|PHP" >&2; exit 1; }

REPO="$(cd "$(dirname "$0")/.." && pwd)"
PDIR="$REPO/deploy/pruebas/$PRUEBA"
[ -d "$PDIR" ] || { echo "no existe la prueba $PRUEBA" >&2; exit 1; }

KS_CFG="$REPO/kernel_scheduler/config/kernel_scheduler.config"
KM_CFG="$REPO/kernel_memory/config/kernel_memory.config"
MS_CFG="$REPO/memory_stick/config/memory_stick.config"

set_cfg() {
  local f="$1" k="$2" v="$3"
  [ -f "$f" ] || return 0
  if grep -qE "^\s*$k\s*=" "$f"; then
    sed -i "s|^\(\s*$k\s*=\).*|\1$v|" "$f"
  else
    # si la clave no esta, la agregamos: antes fallaba en silencio y el modulo
    # arrancaba con el valor en NULL (paso con IP_ESCUCHA del memory_stick).
    [ -n "$(tail -c 1 "$f")" ] && echo "" >> "$f"
    echo "$k=$v" >> "$f"
  fi
}
# toma el valor de la clave del config de la prueba y lo pone en el config vivo
copiar_param() {
  local live="$1" ref="$2" k="$3" v
  v="$(sed -n "s/^$k=//p" "$ref" | head -1 | tr -d '\r')"
  [ -n "$v" ] && set_cfg "$live" "$k" "$v"
}

for k in PLANIFICATION_ALGORITHM RR_QUANTUM SUSPENSION_TIMEOUT QUEUE_PREEMPTION QUEUES_ALGORITHMS; do
  copiar_param "$KS_CFG" "$PDIR/kernel_scheduler.config" "$k"
done
for k in SEGMENT_MAX_SIZE ALLOCATION_STRATEGY INSTRUCTION_DELAY COMPACTION_DELAY; do
  copiar_param "$KM_CFG" "$PDIR/kernel_memory.config" "$k"
done
set_cfg "$KM_CFG" SCRIPTS_BASEPATH "$REPO/scripts"

STICKS=""; MEMORY_DELAY=""
eval "$(sed 's/\r$//' "$PDIR/prueba.env" | grep -E '^(STICKS|MEMORY_DELAY)=')"
[ -n "${MEMORY_DELAY:-}" ] && set_cfg "$MS_CFG" MEMORY_DELAY "$MEMORY_DELAY"

# un config por stick de la prueba. hereda las ip del memory_stick.config, solo cambia el puerto.
if [ -n "${STICKS:-}" ]; then
  rm -f "$REPO"/memory_stick/config/ms_*.config
  port=8001
  for size in $STICKS; do
    out="$REPO/memory_stick/config/ms_${port}_${size}.config"
    cp "$MS_CFG" "$out"
    set_cfg "$out" PUERTO_ESCUCHA "$port"
    port=$((port+1))
  done
fi

echo "prueba $PRUEBA lista"
