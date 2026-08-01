#!/bin/bash
# Limpiar y compilar
make -C kernel_memory clean
make -C kernel_memory
# Ejecutar
./kernel_memory/bin/kernel_memory ./kernel_memory/config/kernel_memory.config
