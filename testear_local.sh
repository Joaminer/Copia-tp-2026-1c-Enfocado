#!/bin/bash

# --- 0. VALIDACIÓN DEL SCRIPT A EJECUTAR ---
SCRIPT_A_EJECUTAR=$1

if [ -z "$SCRIPT_A_EJECUTAR" ]; then
    echo "❌ Error: Te olvidaste de indicar qué script probar."
    echo "💡 Uso correcto: ./testear_todo.sh PMP.prc"
    exit 1
fi

# 1. Aseguramos que la carpeta de logs exista para que 'tee' no falle
mkdir -p /media/sf_Logs/

echo "========================================"
echo "🔨 COMPILANDO MÓDULOS (LOCAL)..."
echo "========================================"

for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    echo "--> Limpiando y compilando $modulo..."
    make -C $modulo clean > /dev/null
    
    # 2. SEGURO DE COMPILACIÓN: Si el make falla, abortamos el script
    if ! make -C $modulo > /dev/null; then
        echo "❌ ERROR FATAL: Falló la compilación en el módulo '$modulo'."
        echo "Revisá el código, arreglá el error y volvé a correr el script."
        exit 1
    fi
done

echo "✅ ¡Todo compilado con éxito!"
echo "========================================"
echo "🚀 LEVANTANDO EL SISTEMA PARA EJECUTAR: $SCRIPT_A_EJECUTAR"
echo "========================================"

gnome-terminal --title="Kernel Memory" -- bash -c "cd kernel_memory && ./bin/kernel_memory config/kernel_memory.config 2>&1 | tee /media/sf_Logs/kernel_memory.txt; exec bash"

# --- CORRECCIÓN AQUÍ: Parámetro dinámico y comando tee agregados ---
gnome-terminal --title="Kernel Scheduler" -- bash -c "cd kernel_scheduler && ./bin/kernel_scheduler config/kernel_scheduler.config $SCRIPT_A_EJECUTAR 2>&1 | tee /media/sf_Logs/kernel_scheduler.txt; exec bash"

echo "⏳ Esperando 2 segundos para que los Kernels escuchen..."
sleep 2

# --- MODIFICACIÓN PARA PRUEBA MEDIANO PLAZO (4 MEMORY STICKS) ---
gnome-terminal --title="Memory Stick 1" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick.config 16 2>&1 | tee /media/sf_Logs/memory_stick_1.txt; exec bash"
gnome-terminal --title="Memory Stick 2" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick_8003.config 16 2>&1 | tee /media/sf_Logs/memory_stick_2.txt; exec bash"
# gnome-terminal --title="Memory Stick 3" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick_8004.config 32 2>&1 | tee /media/sf_Logs/memory_stick_3.txt; exec bash"
# gnome-terminal --title="Memory Stick 4" -- bash -c "cd memory_stick && ./bin/memory_stick config/memory_stick_8005.config 64 2>&1 | tee /media/sf_Logs/memory_stick_4.txt; exec bash"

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