#!/bin/bash

echo "========================================"
echo "🔨 COMPILANDO MÓDULOS (LOCAL)..."
echo "========================================"

for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    echo "--> Limpiando y compilando $modulo..."
    make -C $modulo clean > /dev/null
    make -C $modulo > /dev/null
done

echo "✅ ¡Todo compilado con éxito!"
echo "========================================"
echo "🚀 LEVANTANDO EL SISTEMA..."
echo "========================================"

gnome-terminal --title="Kernel Memory" -- bash -c "cd kernel_memory && ./bin/kernel_memory config/kernel_memory.config 2>&1 | tee /media/sf_Logs/kernel_memory.txt; exec bash"
gnome-terminal --title="Kernel Scheduler" -- bash -c "cd kernel_scheduler && ./bin/kernel_scheduler config/kernel_scheduler.config ../scripts/proceso_1.txt 2>&1 | tee /media/sf_Logs/kernel_scheduler.txt; exec bash"

echo "⏳ Esperando 2 segundos para que los Kernels escuchen..."
sleep 2

gnome-terminal --title="Memory Stick" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick.config 1024 2>&1 | tee /media/sf_Logs/memory_stick.txt; exec bash"
gnome-terminal --title="Swap" -- bash -c "cd swap && ./bin/swap config/swap.config 2>&1 | tee /media/sf_Logs/swap.txt; exec bash"

echo "⏳ Esperando 2 segundos para que la Memoria atienda..."
sleep 2

# LEVANTAMOS LAS IO PRIMERO
echo "⏳ Levantando módulos de I/O..."
gnome-terminal --title="IO - STDIN" -- bash -c "cd io && ./bin/io config/io.config STDIN 2>&1 | tee /media/sf_Logs/io_stdin.txt; exec bash"
gnome-terminal --title="IO - STDOUT" -- bash -c "cd io && ./bin/io config/io.config STDOUT 2>&1 | tee /media/sf_Logs/io_stdout.txt; exec bash"
gnome-terminal --title="IO - SLEEP" -- bash -c "cd io && ./bin/io config/io.config SLEEP 2>&1 | tee /media/sf_Logs/io_sleep.txt; exec bash"

echo "⏳ Esperando 2 segundos para que las IO se conecten al Scheduler..."
sleep 2

# LEVANTAMOS LA CPU AL FINAL
echo "🚀 Levantando la CPU..."
gnome-terminal --title="CPU" -- bash -c "cd cpu && ./bin/cpu config/cpu.config 1 2>&1 | tee /media/sf_Logs/cpu.txt; exec bash"

echo "🎉 ¡Sistema completo levantado y guardando logs en tu máquina Host!"