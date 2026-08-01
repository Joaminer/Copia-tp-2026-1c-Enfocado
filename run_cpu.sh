#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el ID de CPU"; exit 1; fi
# Limpiar y compilar
make -C cpu clean
make -C cpu
# Ejecutar
./cpu/bin/cpu ./cpu/config/cpu.config $1
