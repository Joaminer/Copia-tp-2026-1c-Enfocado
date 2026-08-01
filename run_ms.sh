#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el tamaño en bytes"; exit 1; fi
# Limpiar y compilar
make -C memory_stick clean
make -C memory_stick
# Ejecutar
./memory_stick/bin/memory_stick ./memory_stick/config/memory_stick.config $1
