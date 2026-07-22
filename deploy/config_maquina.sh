#!/bin/bash
# config_maquina.sh - Aplica los PARAMETROS de una prueba a los .config de este repo.
#
# NO toca las IPs: esas las setea ips.sh (o so-deploy) UNA vez, y quedan. Este script solo
# pisa los parametros de la prueba (algoritmo, quantum, memoria, delays) y arma los Memory
# Sticks de esa prueba. Los valores salen de deploy/pruebas/<PRUEBA>/ (identico al documento).
#
# Uso:
#   bash deploy/config_maquina.sh --prueba=BASE
#
# Normalmente no se llama a mano: lo usa correr.sh. Pruebas: BASE|PCP|MEMORIA|MEMORIA_WORST|PMP|PHP

set -euo pipefail

PRUEBA=""
for arg in "$@"; do
  case "$arg" in
    --prueba=*) PRUEBA="${arg#*=}" ;;
    *) echo "argumento desconocido: $arg" >&2; exit 1 ;;
  esac
done
[ -n "$PRUEBA" ] || { echo "uso: bash deploy/config_maquina.sh --prueba=<BASE|PCP|MEMORIA|MEMORIA_WORST|PMP|PHP>" >&2; exit 1; }

REPO="$(cd "$(dirname "$0")/.." && pwd)"
PDIR="$REPO/deploy/pruebas/$PRUEBA"
[ -d "$PDIR" ] || { echo "prueba desconocida: $PRUEBA" >&2; exit 1; }

KS_CFG="$REPO/kernel_scheduler/config/kernel_scheduler.config"
KM_CFG="$REPO/kernel_memory/config/kernel_memory.config"
MS_CFG="$REPO/memory_stick/config/memory_stick.config"

# set_cfg <archivo> <clave> <valor>  (solo pisa esa clave si existe; no toca otras lineas)
set_cfg() {
  local f="$1" k="$2" v="$3"
  [ -f "$f" ] || return 0
  grep -qE "^\s*$k\s*=" "$f" && sed -i "s|^\(\s*$k\s*=\).*|\1$v|" "$f"
}
# copiar_param <live> <ref> <clave>  (toma el valor de la prueba y lo pone en el config vivo)
copiar_param() {
  local live="$1" ref="$2" k="$3" v
  v="$(sed -n "s/^$k=//p" "$ref" | head -1 | tr -d '\r')"
  [ -n "$v" ] && set_cfg "$live" "$k" "$v"
}

echo "== Aplicando parametros de la prueba: $PRUEBA (sin tocar IPs) =="

# Kernel Scheduler
for k in PLANIFICATION_ALGORITHM RR_QUANTUM SUSPENSION_TIMEOUT QUEUE_PREEMPTION QUEUES_ALGORITHMS; do
  copiar_param "$KS_CFG" "$PDIR/kernel_scheduler.config" "$k"
done
# Kernel Memory
for k in SEGMENT_MAX_SIZE ALLOCATION_STRATEGY INSTRUCTION_DELAY COMPACTION_DELAY; do
  copiar_param "$KM_CFG" "$PDIR/kernel_memory.config" "$k"
done
# Ruta de los scripts .prc (KM los lee de aca)
set_cfg "$KM_CFG" SCRIPTS_BASEPATH "$REPO/scripts"

# STICKS y MEMORY_DELAY de la prueba (parseo robusto: aguanta CRLF)
STICKS=""; MEMORY_DELAY=""
eval "$(sed 's/\r$//' "$PDIR/prueba.env" | grep -E '^(STICKS|MEMORY_DELAY)=')"
[ -n "${MEMORY_DELAY:-}" ] && set_cfg "$MS_CFG" MEMORY_DELAY "$MEMORY_DELAY"

# Memory Sticks de la prueba. Heredan IP_ESCUCHA / IP_KERNEL_MEMORY del memory_stick.config
# (que ya dejo ips.sh o so-deploy); aca solo cambia el puerto. El tamano va en el nombre.
if [ -n "${STICKS:-}" ]; then
  rm -f "$REPO"/memory_stick/config/ms_*.config
  port=8001
  echo "  -- sticks de la prueba (puerto : tamano) --"
  for size in $STICKS; do
    out="$REPO/memory_stick/config/ms_${port}_${size}.config"
    cp "$MS_CFG" "$out"
    set_cfg "$out" PUERTO_ESCUCHA "$port"
    echo "     stick $port ($size) -> config/ms_${port}_${size}.config"
    port=$((port+1))
  done
fi

echo "== Parametros de $PRUEBA aplicados. Las IPs quedaron como estaban. =="
