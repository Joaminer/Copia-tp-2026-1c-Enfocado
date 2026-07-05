#!/bin/bash

# --- 0. VALIDACIÓN DEL SCRIPT ---
SCRIPT_A_EJECUTAR=$1

if [ -z "$SCRIPT_A_EJECUTAR" ]; then
    echo "❌ Error: Te olvidaste de indicar qué script probar."
    echo "💡 Uso correcto: ./testear_valgrind.sh PLANI_PRE_0.prc"
    exit 1
fi

# 1. Crear carpetas de logs separadas
mkdir -p /media/sf_Logs/ejecucion/
mkdir -p /media/sf_Logs/valgrind/

echo "========================================"
echo "🔨 COMPILANDO MÓDULOS (Modo Debug)..."
echo "========================================"

for modulo in utils kernel_memory kernel_scheduler memory_stick swap cpu io; do
    echo "--> Limpiando y compilando $modulo..."
    make -C $modulo clean > /dev/null
    
    # Seguro de compilación: aborta si hay errores de sintaxis
    if ! make -C $modulo > /dev/null; then
        echo "❌ ERROR FATAL: Falló la compilación en el módulo '$modulo'."
        exit 1
    fi
done

echo "✅ ¡Todo compilado con éxito!"
echo "========================================"
echo "🚀 LEVANTANDO SISTEMA CON VALGRIND..."
echo "========================================"

# Función optimizada: 
# Guarda el reporte de fugas en la carpeta 'valgrind/' 
# y la salida normal del log en la carpeta 'ejecucion/'
run_valgrind() {
    TITULO=$1
    CARPETA=$2
    COMANDO=$3
    ARCHIVO_LOG=$4
    
    gnome-terminal --title="$TITULO" -- bash -c "cd $CARPETA && valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --log-file=/media/sf_Logs/valgrind/valgrind_$ARCHIVO_LOG $COMANDO 2>&1 | tee /media/sf_Logs/ejecucion/$ARCHIVO_LOG; exec bash"
}

# --- 1. LEVANTAMOS LOS KERNELS ---
run_valgrind "Kernel Memory" "kernel_memory" "./bin/kernel_memory config/kernel_memory.config" "kernel_memory.txt"
run_valgrind "Kernel Scheduler" "kernel_scheduler" "./bin/kernel_scheduler config/kernel_scheduler.config $SCRIPT_A_EJECUTAR" "kernel_scheduler.txt"

echo "⏳ Esperando 2 segundos para que los Kernels escuchen..."
sleep 2

# --- 2. LEVANTAMOS ALMACENAMIENTO (Configuración de 2 MS para pruebas de compactación) ---
run_valgrind "Memory Stick 1" "memory_stick" "./bin/memory_stick config/memory_stick.config 128" "memory_stick.txt"
run_valgrind "Memory Stick 2" "memory_stick" "./bin/memory_stick config/memory_stick2.config 128" "memory_stick2.txt"
run_valgrind "Swap" "swap" "./bin/swap config/swap.config" "swap.txt"

echo "⏳ Esperando 2 segundos para que la Memoria atienda..."
sleep 2

# --- 3. LEVANTAMOS LAS IO ---
run_valgrind "IO STDIN" "io" "./bin/io config/io.config STDIN" "io_stdin.txt"
run_valgrind "IO STDOUT" "io" "./bin/io config/io.config STDOUT" "io_stdout.txt"
run_valgrind "IO SLEEP" "io" "./bin/io config/io.config SLEEP" "io_sleep.txt"

echo "⏳ Esperando 2 segundos para que las IO se conecten al Scheduler..."
sleep 2

# --- 4. LEVANTAMOS LA CPU AL FINAL ---
run_valgrind "CPU" "cpu" "./bin/cpu config/cpu.config 1" "cpu.txt"

echo "🎉 ¡Sistema levantado!"
echo "📂 Logs de ejecución en: /media/sf_Logs/ejecucion/"
echo "💀 Reportes de Memoria en: /media/sf_Logs/valgrind/"