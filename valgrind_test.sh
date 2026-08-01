#!/bin/bash
BASEDIR="/mnt/c/Users/Usuario/Desktop/tp_SO/tp-2026-1c-Enfocado"
cd $BASEDIR

echo "Preparando prueba BASE..."
cp "$BASEDIR/pruebas_config/BASE/kernel_scheduler.config" "$BASEDIR/kernel_scheduler/config/"
cp "$BASEDIR/pruebas_config/BASE/kernel_memory.config" "$BASEDIR/kernel_memory/config/"
cp "$BASEDIR/pruebas_config/BASE/memory_stick.config" "$BASEDIR/memory_stick/config/"

mkdir -p logs_valgrind
rm -f logs_valgrind/*

killall kernel_scheduler kernel_memory cpu swap io memory_stick valgrind memcheck-amd64- 2>/dev/null || true
sleep 1

echo "Levantando módulos..."
cd "$BASEDIR/kernel_memory"
./bin/kernel_memory config/kernel_memory.config > /dev/null 2>&1 &

cd "$BASEDIR/memory_stick"
./bin/memory_stick config/memory_stick.config 256 > /dev/null 2>&1 &

sleep 1

cd "$BASEDIR/kernel_scheduler"
echo "Corriendo Kernel Scheduler con Valgrind Memcheck..."
valgrind --leak-check=full --log-file="$BASEDIR/logs_valgrind/memcheck.txt" ./bin/kernel_scheduler config/kernel_scheduler.config PLANI_PRE_0.prc > /dev/null 2>&1 &
PID_KS=$!

sleep 2
cd "$BASEDIR"
