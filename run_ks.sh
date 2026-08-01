#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el archivo .prc"; exit 1; fi
# Limpiar y compilar
make -C kernel_scheduler clean
make -C kernel_scheduler
# Ejecutar
./kernel_scheduler/bin/kernel_scheduler ./kernel_scheduler/config/kernel_scheduler.config $1
