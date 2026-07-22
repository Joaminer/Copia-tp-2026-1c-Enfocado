#!/bin/bash
# ips.sh - Guarda las IPs de red de ESTA maquina. Se corre UNA sola vez por maquina.
# Despues se cambia de prueba con correr.sh sin volver a tocar las IPs.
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
  echo "uso: bash deploy/ips.sh --km=IP --ks=IP --yo=IP" >&2
  exit 1
fi

REPO="$(cd "$(dirname "$0")/.." && pwd)"
cat > "$REPO/deploy/.estado" <<FIN
KM=$KM
KS=$KS
YO=$YO
FIN

echo "IPs guardadas:  KM=$KM  |  KS=$KS  |  esta maquina=$YO"
echo "Ahora corre la prueba:  bash deploy/correr.sh <PRUEBA> <lo-que-corre-esta-PC>"
