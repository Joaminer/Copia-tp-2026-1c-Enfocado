#!/bin/bash
# config_maquina.sh - Configura los .config del TP para correr DISTRIBUIDO.
#
# Agnostico a la topologia: cada modulo puede correr en CUALQUIER maquina (incluso
# uno por PC). El ayudante decide el reparto el dia de la entrega (Prueba Estabilidad
# General: "Iniciar los modulos indicados por el ayudante"). Solo hay 3 anclas de red:
#   - donde corre Kernel Memory   (KM)  -> IP_KERNEL_MEMORY, IP_MEMORIA
#   - donde corre Kernel Scheduler(KS)  -> IP_KERNEL_SCHEDULER, IP_KERNEL
#   - la IP de ESTA maquina             -> IP_ESCUCHA de los sticks que corran aca
# Los servidores (KM/KS/MS) bindean a wildcard (NULL): se los alcanza por la IP real
# de su maquina. Por eso alcanza con setear las IPs del lado CLIENTE.
#
# Se corre el MISMO comando en cada maquina (cambia --self-ip y solo quien corra
# sticks pasa --sticks). Setear todas las anclas en cada clon es inofensivo: cada
# modulo lee solo sus propias claves.
#
# Con --prueba=<NOMBRE> copia el set de configs de esa prueba (carpeta
# deploy/pruebas/<NOMBRE>/), que tiene los valores EXACTOS del documento de pruebas
# (algoritmo, quantum, colas, SEGMENT_MAX_SIZE, delays). Asi no hay que editar ningun
# .config a mano y los valores usados son los versionados (auditables contra el documento).
#
# Uso:
#   bash deploy/config_maquina.sh --km-ip=IP --ks-ip=IP --self-ip=IP [--prueba=BASE] [--sticks="16 32 64 128"]
#
# Pruebas: BASE | PCP | MEMORIA | MEMORIA_WORST | PMP | PHP
#   --prueba tambien fija los sticks de la prueba; --sticks (si se pasa) tiene prioridad.
#
# Ejemplos (topologia a eleccion del ayudante):
#   KM  en .10:  bash deploy/config_maquina.sh --km-ip=192.168.0.10 --ks-ip=192.168.0.11 --self-ip=192.168.0.10 --prueba=BASE
#   KS  en .11:  bash deploy/config_maquina.sh --km-ip=192.168.0.10 --ks-ip=192.168.0.11 --self-ip=192.168.0.11 --prueba=BASE
#   CPU en .12:  bash deploy/config_maquina.sh --km-ip=192.168.0.10 --ks-ip=192.168.0.11 --self-ip=192.168.0.12 --prueba=BASE
#   MS  en .13:  bash deploy/config_maquina.sh --km-ip=192.168.0.10 --ks-ip=192.168.0.11 --self-ip=192.168.0.13 --prueba=BASE
#   1 maquina :  bash deploy/config_maquina.sh --km-ip=127.0.0.1 --ks-ip=127.0.0.1 --self-ip=127.0.0.1 --prueba=BASE

set -euo pipefail

KM_IP=""
KS_IP=""
SELF_IP=""
STICKS=""
PRUEBA=""
for arg in "$@"; do
  case "$arg" in
    --km-ip=*)   KM_IP="${arg#*=}" ;;
    --ks-ip=*)   KS_IP="${arg#*=}" ;;
    --self-ip=*) SELF_IP="${arg#*=}" ;;
    --sticks=*)  STICKS="${arg#*=}" ;;
    --prueba=*)  PRUEBA="${arg#*=}" ;;
    *) echo "argumento desconocido: $arg" >&2; exit 1 ;;
  esac
done

if [ -z "$KM_IP" ] || [ -z "$KS_IP" ] || [ -z "$SELF_IP" ]; then
  echo "faltan anclas: se requieren --km-ip, --ks-ip y --self-ip" >&2
  echo "uso: bash deploy/config_maquina.sh --km-ip=IP --ks-ip=IP --self-ip=IP [--prueba=BASE] [--sticks=\"16 32 64 128\"]" >&2
  exit 1
fi

# Raiz del repo = carpeta padre de este script (deploy/..)
REPO="$(cd "$(dirname "$0")/.." && pwd)"

KS_CFG="$REPO/kernel_scheduler/config/kernel_scheduler.config"
KM_CFG="$REPO/kernel_memory/config/kernel_memory.config"
MS_CFG="$REPO/memory_stick/config/memory_stick.config"

# set_cfg <archivo> <clave> <valor>  (mismo idioma de sed que so-deploy/configure.sh)
set_cfg() {
  local f="$1" k="$2" v="$3"
  [ -f "$f" ] || return 0
  if grep -qE "^\s*$k\s*=" "$f"; then
    sed -i "s|^\(\s*$k\s*=\).*|\1$v|" "$f"
    echo "  $f : $k=$v"
  fi
}

echo "== Configurando | KM=$KM_IP | KS=$KS_IP | self=$SELF_IP =="

# --- Set de configs de la prueba (si se pidio) ---
# Copia los .config versionados de deploy/pruebas/<PRUEBA>/ sobre los de cada modulo.
# Son identicos al documento de pruebas; despues solo se les superponen IPs/paths.
PRC=""
if [ -n "$PRUEBA" ]; then
  PDIR="$REPO/deploy/pruebas/$PRUEBA"
  [ -d "$PDIR" ] || { echo "no existe la prueba '$PRUEBA' en deploy/pruebas/" >&2; exit 1; }
  echo "== Aplicando set de configs de la prueba: $PRUEBA (deploy/pruebas/$PRUEBA) =="
  cp "$PDIR/kernel_scheduler.config" "$KS_CFG"
  cp "$PDIR/kernel_memory.config"    "$KM_CFG"
  sed -i 's/\r$//' "$KS_CFG" "$KM_CFG"          # por si se editaron en Windows (CRLF)
  # PRC / STICKS / MEMORY_DELAY de la prueba (--sticks del CLI tiene prioridad)
  CLI_STICKS="$STICKS"
  MEMORY_DELAY=""
  . "$PDIR/prueba.env"
  [ -n "$CLI_STICKS" ] && STICKS="$CLI_STICKS"
  [ -n "${MEMORY_DELAY:-}" ] && set_cfg "$MS_CFG" MEMORY_DELAY "$MEMORY_DELAY"
fi

# --- Kernel Memory: ruta de los scripts .prc (los lee de aca, en la maquina de KM) ---
set_cfg "$KM_CFG" SCRIPTS_BASEPATH "$REPO/scripts"

# --- Anclas de red (se setean en TODOS los configs que las contengan) ---
# Clientes de Kernel Memory:
set_cfg "$KS_CFG"                       IP_KERNEL_MEMORY "$KM_IP"
set_cfg "$REPO/cpu/config/cpu.config"   IP_KERNEL_MEMORY "$KM_IP"
set_cfg "$REPO/swap/config/swap.config" IP_MEMORIA       "$KM_IP"
# Clientes de Kernel Scheduler:
set_cfg "$REPO/cpu/config/cpu.config"   IP_KERNEL_SCHEDULER "$KS_IP"
set_cfg "$REPO/io/config/io.config"     IP_KERNEL           "$KS_IP"

# --- Memory sticks que corren en ESTA maquina (uno por puerto) ---
if [ -n "$STICKS" ]; then
  [ -f "$MS_CFG" ] || { echo "no existe $MS_CFG" >&2; exit 1; }
  rm -f "$REPO"/memory_stick/config/ms_*.config
  port=8001
  echo "  -- generando configs de sticks locales (puerto : tamano) --"
  for size in $STICKS; do
    out="$REPO/memory_stick/config/ms_${port}_${size}.config"   # el tamano va en el nombre: lo usa arrancar.sh
    cp "$MS_CFG" "$out"
    set_cfg "$out" PUERTO_ESCUCHA    "$port"
    set_cfg "$out" IP_ESCUCHA        "$SELF_IP"
    set_cfg "$out" IP_KERNEL_MEMORY  "$KM_IP"
    echo "     stick ${port} (${size}) -> config/ms_${port}_${size}.config"
    port=$((port+1))
  done
fi

echo "== Listo. Arrancar solo los modulos que corren en esta maquina. =="
if [ -n "$PRUEBA" ]; then
  echo "   Prueba $PRUEBA -> correr Kernel Scheduler con:  $PRC"
  for prc in $PRC; do
    echo "       bash deploy/arrancar.sh ks $prc      (o dentro de: arrancar.sh kernels $prc \"SLEEP STDOUT STDIN\")"
  done
fi
