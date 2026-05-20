#!/bin/bash

echo "========================================"
echo "🔨 COMPILANDO MÓDULOS..."
echo "========================================"

for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    echo "--> Limpiando y compilando $modulo..."
    make -C $modulo clean > /dev/null
    make -C $modulo > /dev/null
done

echo "✅ ¡Todo compilado con éxito!"
echo "========================================"
echo "🚀 LEVANTANDO EL SISTEMA (IO STDIN en Valgrind)..."
echo "========================================"

gnome-terminal --title="Kernel Memory" -- bash -c "cd kernel_memory && ./bin/kernel_memory config/kernel_memory.config; exec bash"
gnome-terminal --title="Kernel Scheduler" -- bash -c "cd kernel_scheduler && ./bin/kernel_scheduler config/kernel_scheduler.config; exec bash"

sleep 2

gnome-terminal --title="Memory Stick" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick.config 1024; exec bash"
gnome-terminal --title="Swap" -- bash -c "cd swap && ./bin/swap config/swap.config; exec bash"

sleep 2

gnome-terminal --title="CPU" -- bash -c "cd cpu && ./bin/cpu config/cpu.config 1; exec bash"

#Levantamos STDOUT y SLEEP normales
gnome-terminal --title="IO - STDOUT" -- bash -c "cd io && ./bin/io config/io.config STDOUT; exec bash"
gnome-terminal --title="IO - SLEEP" -- bash -c "cd io && ./bin/io config/io.config SLEEP; exec bash"

#Inyectamos Valgrind en el IO STDIN
gnome-terminal --title="IO - STDIN (VALGRIND)" -- bash -c "cd io && valgrind --leak-check=full --track-origins=yes --show-leak-kinds=all ./bin/io config/io.config STDIN; exec bash"

echo "🎉 ¡Sistema levantado! Supervisando STDIN por Memory Leaks..."