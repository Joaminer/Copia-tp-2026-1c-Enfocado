#!/bin/bash

echo "========================================"
echo "🧹 COMPILANDO MÓDULOS PARA HELGRIND..."
echo "========================================"

for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    make -C $modulo clean > /dev/null
    make -C $modulo > /dev/null
done

echo "✅ Compilación exitosa."
echo "🚀 LEVANTANDO SISTEMA CON HELGRIND..."
echo "========================================"

mkdir -p logs_helgrind


HELGRIND_CMD="valgrind --tool=helgrind"

gnome-terminal --title="Kernel Memory (HELGRIND)" -- bash -c "cd kernel_memory && $HELGRIND_CMD ./bin/kernel_memory config/kernel_memory.config 2>&1 | tee ../logs_helgrind/kernel_memory.txt; exec bash"
gnome-terminal --title="Kernel Scheduler (HELGRIND)" -- bash -c "cd kernel_scheduler && $HELGRIND_CMD ./bin/kernel_scheduler config/kernel_scheduler.config ../scripts/proceso_1.txt 2>&1 | tee ../logs_helgrind/kernel_scheduler.txt; exec bash"

sleep 2

gnome-terminal --title="Memory Stick (HELGRIND)" -- bash -c "cd memory_stick && $HELGRIND_CMD ./bin/memory_stick config/memory_stick.config 1024 2>&1 | tee ../logs_helgrind/memory_stick.txt; exec bash"
gnome-terminal --title="Swap (HELGRIND)" -- bash -c "cd swap && $HELGRIND_CMD ./bin/swap config/swap.config 2>&1 | tee ../logs_helgrind/swap.txt; exec bash"

sleep 2

gnome-terminal --title="IO - STDIN (HELGRIND)" -- bash -c "cd io && $HELGRIND_CMD ./bin/io config/io.config STDIN 2>&1 | tee ../logs_helgrind/io_stdin.txt; exec bash"
gnome-terminal --title="IO - STDOUT (HELGRIND)" -- bash -c "cd io && $HELGRIND_CMD ./bin/io config/io.config STDOUT 2>&1 | tee ../logs_helgrind/io_stdout.txt; exec bash"
gnome-terminal --title="IO - SLEEP (HELGRIND)" -- bash -c "cd io && $HELGRIND_CMD ./bin/io config/io.config SLEEP 2>&1 | tee ../logs_helgrind/io_sleep.txt; exec bash"

sleep 2

gnome-terminal --title="CPU (HELGRIND)" -- bash -c "cd cpu && $HELGRIND_CMD ./bin/cpu config/cpu.config 1 2>&1 | tee ../logs_helgrind/cpu.txt; exec bash"

echo "🎉 Sistema levantado. Los problemas de sincronización de hilos quedarán en la carpeta logs_helgrind/."