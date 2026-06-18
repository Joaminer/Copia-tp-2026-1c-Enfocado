#!/bin/bash

# --- 0. VALIDACIÓN ---
SCRIPT_A_EJECUTAR=$1
if [ -z "$SCRIPT_A_EJECUTAR" ]; then
    echo "❌ Error: Debes indicar el script. Uso: ./testear_valgrind.sh padre.txt"
    exit 1
fi

# 1. Crear carpetas de logs
mkdir -p /media/sf_Logs/valgrind/

echo "🔨 COMPILANDO (Modo Debug)..."
# Asegurate de compilar con -g en tu Makefile para que Valgrind te diga la línea exacta
# make clean && make CFLAGS="-g" 
# (Asumo que tu makefile ya tiene flags de debug)

echo "🚀 LEVANTANDO SISTEMA CON VALGRIND..."

# Función para ejecutar con valgrind
# Uso: run_valgrind "Titulo" "directorio" "comando" "archivo_log"
run_valgrind() {
    gnome-terminal --title="$1" -- bash -c "cd $2 && valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --log-file=/media/sf_Logs/valgrind/$4 $3; exec bash"
}

# Lanzamos los módulos con extensión .txt
run_valgrind "Kernel Memory" "kernel_memory" "./bin/kernel_memory config/kernel_memory.config" "kernel_memory.txt"
run_valgrind "Kernel Scheduler" "kernel_scheduler" "./bin/kernel_scheduler config/kernel_scheduler.config $SCRIPT_A_EJECUTAR" "kernel_scheduler.txt"

sleep 2

run_valgrind "Memory Stick" "memory_stick" "./bin/memory_stick config/memory_stick.config 1024" "memory_stick.txt"
run_valgrind "Swap" "swap" "./bin/swap config/swap.config" "swap.txt"

sleep 2

run_valgrind "IO STDIN" "io" "./bin/io config/io.config STDIN" "io_stdin.txt"
run_valgrind "IO STDOUT" "io" "./bin/io config/io.config STDOUT" "io_stdout.txt"
run_valgrind "IO SLEEP" "io" "./bin/io config/io.config SLEEP" "io_sleep.txt"

sleep 2

run_valgrind "CPU" "cpu" "./bin/cpu config/cpu.config 1" "cpu.txt"

echo "🎉 ¡Sistema levantado! Revisa /media/sf_Logs/valgrind/ para ver los reportes."