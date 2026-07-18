#!/bin/bash

echo "========================================"
echo " PREPARANDO ENTORNO PARA CORTO PLAZO (PCP)"
echo "========================================"

# 1. Copiamos las configuraciones exactas de la prueba
cp pruebas_config/PCP/kernel_scheduler.config kernel_scheduler/config/
cp pruebas_config/PCP/kernel_memory.config kernel_memory/config/
cp pruebas_config/PCP/memory_stick.config memory_stick/config/

# 2. Compilamos todo rápido
for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    make -C $modulo > /dev/null
done

echo "✅ Módulos compilados y configurados."

# 3. Levantamos el sistema en el orden correcto
gnome-terminal --title="Kernel Memory" -- bash -c "cd kernel_memory && ./bin/kernel_memory config/kernel_memory.config; exec bash"
sleep 2

gnome-terminal --title="Kernel Scheduler" -- bash -c "cd kernel_scheduler && ./bin/kernel_scheduler config/kernel_scheduler.config PCP.prc; exec bash"
sleep 2

# SOLO LEVANTAMOS 1 MEMORY STICK PASÁNDOLE 256 DE TAMAÑO
gnome-terminal --title="Memory Stick 1" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick.config 256; exec bash"

gnome-terminal --title="Swap" -- bash -c "cd swap && ./bin/swap config/swap.config; exec bash"
sleep 2

gnome-terminal --title="IO - STDIN" -- bash -c "cd io && ./bin/io config/io.config STDIN; exec bash"
gnome-terminal --title="IO - STDOUT" -- bash -c "cd io && ./bin/io config/io.config STDOUT; exec bash"
gnome-terminal --title="IO - SLEEP" -- bash -c "cd io && ./bin/io config/io.config SLEEP; exec bash"
sleep 2

gnome-terminal --title="CPU" -- bash -c "cd cpu && ./bin/cpu config/cpu.config 1; exec bash"