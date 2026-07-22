#!/bin/bash
# ips.sh - Setea las IPs de red en los .config de este repo. Se corre UNA vez por maquina.
# Las IPs quedan puestas y no se vuelven a tocar: al cambiar de prueba, correr.sh solo pisa
# los parametros (no las IPs).
#
# El dia de la entrega podes usar so-deploy en lugar de esto (hace lo mismo con las IPs);
# despues igual usas correr.sh para los parametros de cada prueba.
#
# Solo hay 3 anclas de red (no importa cuantas maquinas haya):
#   --km = donde corre Kernel Memory
#   --ks = donde corre Kernel Scheduler
#   --yo = la IP de ESTA maquina (para los Memory Sticks que corran aca)
#
# Uso:
#   bash deploy/ips.sh --km=192.168.56.101 --ks=192.168.56.101 --yo=192.168.56.101
#   bash deploy/ips.sh --local          (todo en una PC: usa 127.0.0.1)

set -euo pipefail

KM=""; KS=""; YO=""
for arg in "$@"; do
  case "$arg" in
    --local) KM=127.0.0.1; KS=127.0.0.1; YO=127.0.0.1 ;;
    --km=*) KM="${arg#*=}" ;;
    --ks=*) KS="${arg#*=}" ;;
    --yo=*) YO="${arg#*=}" ;;
    *) echo "argumento desconocido: $arg" >&2; exit 1 ;;
  esac
done

if [ -z "$KM" ] || [ -z "$KS" ] || [ -z "$YO" ]; then
  echo "uso: bash deploy/ips.sh --km=IP --ks=IP --yo=IP   (o --local)" >&2
  exit 1
fi

REPO="$(cd "$(dirname "$0")/.." && pwd)"

set_cfg() {
  local f="$1" k="$2" v="$3"
  [ -f "$f" ] || return 0
  grep -qE "^\s*$k\s*=" "$f" && sed -i "s|^\(\s*$k\s*=\).*|\1$v|" "$f"
}

# Clientes de Kernel Memory:
set_cfg "$REPO/kernel_scheduler/config/kernel_scheduler.config" IP_KERNEL_MEMORY "$KM"
set_cfg "$REPO/cpu/config/cpu.config"                           IP_KERNEL_MEMORY "$KM"
set_cfg "$REPO/swap/config/swap.config"                         IP_MEMORIA       "$KM"
# Clientes de Kernel Scheduler:
set_cfg "$REPO/cpu/config/cpu.config"                           IP_KERNEL_SCHEDULER "$KS"
set_cfg "$REPO/io/config/io.config"                             IP_KERNEL           "$KS"
# Memory Sticks de ESTA maquina (su IP de escucha + a que KM se conectan):
set_cfg "$REPO/memory_stick/config/memory_stick.config"         IP_ESCUCHA       "$YO"
set_cfg "$REPO/memory_stick/config/memory_stick.config"         IP_KERNEL_MEMORY "$KM"

echo "IPs seteadas:  KM=$KM  |  KS=$KS  |  esta maquina=$YO"
echo "Ahora corre la prueba:  bash deploy/correr.sh <PRUEBA> <lo-que-corre-esta-PC>"
