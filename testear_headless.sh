#!/bin/bash
# Script headless para correr Pruebas Automáticas en WSL

set -e

BASEDIR="/mnt/c/Users/Usuario/Desktop/tp_SO/tp-2026-1c-Enfocado"
LOGDIR="$BASEDIR/logs_test"
PRUEBA=$1

if [ -z "$PRUEBA" ]; then
    echo "Uso: ./testear_headless.sh <BASE|PCP|MEMORIA|PMP|PHP>"
    exit 1
fi

if [ ! -d "$BASEDIR/pruebas_config/$PRUEBA" ]; then
    echo "Error: No existe configuración para la prueba $PRUEBA"
    exit 1
fi

echo "========================================"
echo "  PREPARANDO PRUEBA: $PRUEBA"
echo "========================================"

# Copiar configuraciones
cp "$BASEDIR/pruebas_config/$PRUEBA/kernel_scheduler.config" "$BASEDIR/kernel_scheduler/config/"
cp "$BASEDIR/pruebas_config/$PRUEBA/kernel_memory.config" "$BASEDIR/kernel_memory/config/"
cp "$BASEDIR/pruebas_config/$PRUEBA/memory_stick.config" "$BASEDIR/memory_stick/config/"

# Limpiar logs
mkdir -p "$LOGDIR"
rm -f "$LOGDIR"/*.log "$LOGDIR"/*.txt

# Matar procesos previos
pkill -f "bin/kernel_memory" 2>/dev/null || true
pkill -f "bin/kernel_scheduler" 2>/dev/null || true
pkill -f "bin/memory_stick" 2>/dev/null || true
pkill -f "bin/swap" 2>/dev/null || true
pkill -f "bin/cpu" 2>/dev/null || true
pkill -f "bin/io" 2>/dev/null || true
sleep 1

echo "[1] Levantando Kernel Memory..."
cd "$BASEDIR/kernel_memory"
./bin/kernel_memory config/kernel_memory.config > "$LOGDIR/kernel_memory.txt" 2>&1 &
PID_KM=$!
sleep 2

# Determinar script lanzador y tamaños de memoria
case "$PRUEBA" in
    "BASE")
        SCRIPT_PRUEBA="PLANI_PRE_0.prc"
        MS_SIZES=(256)
        ;;
    "PCP")
        SCRIPT_PRUEBA="PCP.prc"
        MS_SIZES=(256)
        ;;
    "MEMORIA")
        SCRIPT_PRUEBA="PLANI_MEM.prc"
        MS_SIZES=(16 32 64 128)
        ;;
    "PMP")
        SCRIPT_PRUEBA="PMP.prc"
        MS_SIZES=(16 16 32 64)
        ;;
    "PHP")
        SCRIPT_PRUEBA="PHP.prc"
        MS_SIZES=(16 16)
        ;;
esac

echo "[2] Levantando Kernel Scheduler con script: $SCRIPT_PRUEBA ..."
cd "$BASEDIR/kernel_scheduler"
./bin/kernel_scheduler config/kernel_scheduler.config "$SCRIPT_PRUEBA" > "$LOGDIR/kernel_scheduler.txt" 2>&1 &
PID_KS=$!
sleep 2

echo "[3] Levantando Memory Sticks..."
cd "$BASEDIR/memory_stick"
PIDS_MS=""
BASE_PORT=8001
PORT_INC=0
for size in "${MS_SIZES[@]}"; do
    PORT=$((BASE_PORT + PORT_INC))
    if [ $PORT_INC -eq 0 ]; then
        CONF="config/memory_stick.config"
    else
        CONF="config/memory_stick_${PORT}.config"
        cp "config/memory_stick.config" "$CONF"
        sed -i "s/PUERTO_ESCUCHA=8001/PUERTO_ESCUCHA=${PORT}/" "$CONF"
    fi
    ./bin/memory_stick "$CONF" "$size" > "$LOGDIR/memory_stick_${PORT}.txt" 2>&1 &
    PIDS_MS="$PIDS_MS $!"
    PORT_INC=$((PORT_INC + 1))
    if [ $PORT -eq 8001 ]; then
        PORT_INC=2 # Si el siguiente es 8003
    fi
done
sleep 1

echo "[4] Levantando SWAP..."
cd "$BASEDIR/swap"
./bin/swap config/swap.config > "$LOGDIR/swap.txt" 2>&1 &
PID_SWAP=$!
sleep 1

echo "[5] Levantando IO (SLEEP, STDIN, STDOUT)..."
cd "$BASEDIR/io"
./bin/io config/io.config SLEEP > "$LOGDIR/io_sleep.txt" 2>&1 &
PID_IO_SLEEP=$!
if [ "$PRUEBA" == "PMP" ]; then
    echo "  [!] PMP requiere STDIN interactivo. No lo lanzamos en background."
else
    ./bin/io config/io.config STDIN > "$LOGDIR/io_stdin.txt" 2>&1 &
    PID_IO_STDIN=$!
fi
./bin/io config/io.config STDOUT > "$LOGDIR/io_stdout.txt" 2>&1 &
PID_IO_STDOUT=$!
sleep 2

echo "[6] Levantando CPU (ID: 1)..."
cd "$BASEDIR/cpu"
./bin/cpu config/cpu.config 1 > "$LOGDIR/cpu.txt" 2>&1 &
PID_CPU=$!

echo "========================================"
if [ "$PRUEBA" == "PMP" ]; then
    echo "  [!] MODO INTERACTIVO PMP"
    echo "  Lanzando IO STDIN en background y enviando inputs..."
    cd "$BASEDIR/io"
    echo -e "1111111111111111\n2222222222222222\n3333333333333333\n4444444444444444\n5555555555555555\n6666666666666666\n7777777777777777\n8888888888888888\n" | ./bin/io config/io.config STDIN > "$LOGDIR/io_stdin.txt" 2>&1 &
    PID_IO_STDIN=$!
fi

echo "  Esperando finalizacion..."
echo "========================================"

    case "$PRUEBA" in
        "BASE") TIMEOUT=20 ;;
        "PCP") TIMEOUT=30 ;;
        "MEMORIA") TIMEOUT=45 ;;
        "PMP") TIMEOUT=30 ;;
        "PHP") TIMEOUT=60 ;;
        *) TIMEOUT=120 ;;
    esac
    ELAPSED=0
while kill -0 $PID_KS 2>/dev/null; do
    sleep 5
    ELAPSED=$((ELAPSED + 5))
    echo "  ... $ELAPSED segundos transcurridos"
    if [ $ELAPSED -ge $TIMEOUT ]; then
        echo "  TIMEOUT alcanzado ($TIMEOUT seg)"
        break
    fi
done

echo "========================================"
echo "  Deteniendo modulos..."
echo "========================================"
kill $PID_CPU 2>/dev/null || true
kill $PID_IO_SLEEP $PID_IO_STDIN $PID_IO_STDOUT 2>/dev/null || true
kill $PID_SWAP 2>/dev/null || true
for p in $PIDS_MS; do kill $p 2>/dev/null || true; done
kill $PID_KS 2>/dev/null || true
kill $PID_KM 2>/dev/null || true
sleep 1

echo "  RESULTADOS en: $LOGDIR"
echo -n "  Procesos con SUCCESS en scheduler: "
grep -c "SUCCESS" "$LOGDIR/kernel_scheduler.txt" 2>/dev/null || echo "0"
echo -n "  Errores/SEG_FAULT: "
grep -ci "seg.fault\|error\|seg_fault" "$LOGDIR/kernel_scheduler.txt" 2>/dev/null || echo "0"
