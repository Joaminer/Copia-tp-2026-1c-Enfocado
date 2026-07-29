#!/bin/bash
# setea las ip en los config. una vez por maquina.
# uso: ips.sh --km=IP --ks=IP --yo=IP   /   ips.sh --local
set -euo pipefail

KM=""; KS=""; YO=""
for arg in "$@"; do
  case "$arg" in
    --local) KM=127.0.0.1; KS=127.0.0.1; YO=127.0.0.1 ;;
    --km=*) KM="${arg#*=}" ;;
    --ks=*) KS="${arg#*=}" ;;
    --yo=*) YO="${arg#*=}" ;;
    *) echo "no entiendo el argumento: $arg" >&2; exit 1 ;;
  esac
done

if [ -z "$KM" ] || [ -z "$KS" ] || [ -z "$YO" ]; then
  echo "uso: ips.sh --km=IP --ks=IP --yo=IP  (o --local)" >&2
  exit 1
fi

REPO="$(cd "$(dirname "$0")/.." && pwd)"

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

set_cfg "$REPO/kernel_scheduler/config/kernel_scheduler.config" IP_KERNEL_MEMORY "$KM"
set_cfg "$REPO/cpu/config/cpu.config"                           IP_KERNEL_MEMORY "$KM"
set_cfg "$REPO/cpu/config/cpu.config"                           IP_KERNEL_SCHEDULER "$KS"
set_cfg "$REPO/swap/config/swap.config"                         IP_MEMORIA "$KM"
set_cfg "$REPO/io/config/io.config"                             IP_KERNEL "$KS"
set_cfg "$REPO/memory_stick/config/memory_stick.config"         IP_ESCUCHA "$YO"
set_cfg "$REPO/memory_stick/config/memory_stick.config"         IP_KERNEL_MEMORY "$KM"

echo "ips seteadas -> km=$KM ks=$KS yo=$YO"
