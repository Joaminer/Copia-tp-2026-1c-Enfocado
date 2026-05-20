#!/bin/bash

echo "========================================"
echo "🧹 COMPILANDO MÓDULOS PARA VALGRIND..."
echo "========================================"

for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    make -C $modulo clean > /dev/null
    make -C $modulo > /dev/null
done

echo "✅ Compilación exitosa."
echo "🚀 LEVANTANDO SISTEMA CON VALGRIND..."
echo "========================================"

mkdir -p logs_valgrind

VALGRIND_CMD="valgrind --leak-check=full --track-origins=yes --show-leak-kinds=all"

gnome-terminal --title="Kernel Memory (VALGRIND)" -- bash -c "cd kernel_memory && $VALGRIND_CMD ./bin/kernel_memory config/kernel_memory.config 2>&1 | tee ../logs_valgrind/kernel_memory.txt; exec bash"
sleep 3
gnome-terminal --title="Kernel Scheduler (VALGRIND)" -- bash -c "cd kernel_scheduler && $VALGRIND_CMD ./bin/kernel_scheduler config/kernel_scheduler.config $1 2>&1 | tee ../logs_valgrind/kernel_scheduler.txt; exec bash"
sleep 2

gnome-terminal --title="Memory Stick (VALGRIND)" -- bash -c "cd memory_stick && $VALGRIND_CMD ./bin/memory_stick config/memory_stick.config 1024 2>&1 | tee ../logs_valgrind/memory_stick.txt; exec bash"
gnome-terminal --title="Swap (VALGRIND)" -- bash -c "cd swap && $VALGRIND_CMD ./bin/swap config/swap.config 2>&1 | tee ../logs_valgrind/swap.txt; exec bash"

sleep 2

gnome-terminal --title="IO - STDIN (VALGRIND)" -- bash -c "cd io && $VALGRIND_CMD ./bin/io config/io.config STDIN 2>&1 | tee ../logs_valgrind/io_stdin.txt; exec bash"
gnome-terminal --title="IO - STDOUT (VALGRIND)" -- bash -c "cd io && $VALGRIND_CMD ./bin/io config/io.config STDOUT 2>&1 | tee ../logs_valgrind/io_stdout.txt; exec bash"
gnome-terminal --title="IO - SLEEP (VALGRIND)" -- bash -c "cd io && $VALGRIND_CMD ./bin/io config/io.config SLEEP 2>&1 | tee ../logs_valgrind/io_sleep.txt; exec bash"

sleep 2

gnome-terminal --title="CPU (VALGRIND)" -- bash -c "cd cpu && $VALGRIND_CMD ./bin/cpu config/cpu.config 1 2>&1 | tee ../logs_valgrind/cpu.txt; exec bash"

echo "🎉 Sistema levantado. Todo lo que pase por RAM quedará registrado en la carpeta logs_valgrind/."