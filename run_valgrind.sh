#!/bin/bash
set -e

BASEDIR="/mnt/c/Users/Usuario/Desktop/tp_SO/tp-2026-1c-Enfocado"
LOGDIR="$BASEDIR/logs_valgrind"

mkdir -p "$LOGDIR"
rm -f "$LOGDIR"/*

cp "$BASEDIR/pruebas_config/BASE/kernel_scheduler.config" "$BASEDIR/kernel_scheduler/config/"
cp "$BASEDIR/pruebas_config/BASE/kernel_memory.config" "$BASEDIR/kernel_memory/config/"
cp "$BASEDIR/pruebas_config/BASE/memory_stick.config" "$BASEDIR/memory_stick/config/"

pkill -f "bin/kernel_memory" 2>/dev/null || true
pkill -f "bin/kernel_scheduler" 2>/dev/null || true
pkill -f "bin/memory_stick" 2>/dev/null || true
pkill -f "bin/swap" 2>/dev/null || true
pkill -f "bin/cpu" 2>/dev/null || true
pkill -f "bin/io" 2>/dev/null || true
sleep 1

cd "$BASEDIR/kernel_memory"
./bin/kernel_memory config/kernel_memory.config > /dev/null 2>&1 &
PID_KM=$!
sleep 1

cd "$BASEDIR/kernel_scheduler"
echo "RUNNING HELGRIND ON KERNEL_SCHEDULER..."
valgrind --tool=helgrind --log-file="$LOGDIR/helgrind_ks.txt" ./bin/kernel_scheduler config/kernel_scheduler.config PLANI_PRE_0.prc > /dev/null 2>&1 &
PID_KS=$!
sleep 1

cd "$BASEDIR/memory_stick"
./bin/memory_stick config/memory_stick.config 256 > /dev/null 2>&1 &
PID_MS=$!
sleep 1

cd "$BASEDIR/swap"
./bin/swap config/swap.config > /dev/null 2>&1 &
PID_SWAP=$!
sleep 1

cd "$BASEDIR/io"
./bin/io config/io.config SLEEP > /dev/null 2>&1 &
PID_IO_SLEEP=$!
./bin/io config/io.config STDIN > /dev/null 2>&1 &
PID_IO_STDIN=$!
./bin/io config/io.config STDOUT > /dev/null 2>&1 &
PID_IO_STDOUT=$!
sleep 1

cd "$BASEDIR/cpu"
./bin/cpu config/cpu.config 1 > /dev/null 2>&1 &
PID_CPU=$!

echo "Esperando que kernel_scheduler termine..."
while kill -0 $PID_KS 2>/dev/null; do
    sleep 2
done

echo "Matando otros procesos..."
kill $PID_CPU 2>/dev/null || true
kill $PID_IO_SLEEP $PID_IO_STDIN $PID_IO_STDOUT 2>/dev/null || true
kill $PID_SWAP 2>/dev/null || true
kill $PID_MS 2>/dev/null || true
kill $PID_KM 2>/dev/null || true
sleep 1

echo "Valgrind memcheck finalizado. Resultados:"
grep "definitely lost:" "$LOGDIR/memcheck_ks.txt" || true
grep "indirectly lost:" "$LOGDIR/memcheck_ks.txt" || true
grep "ERROR SUMMARY:" "$LOGDIR/memcheck_ks.txt" || true

