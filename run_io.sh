#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el nombre (ej: SLEEP, STDIN)"; exit 1; fi
# Limpiar y compilar
make -C io clean
make -C io
# Ejecutar
./io/bin/io ./io/config/io.config $1
