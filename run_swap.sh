#!/bin/bash
# Limpiar y compilar
make -C swap clean
make -C swap
# Ejecutar
./swap/bin/swap ./swap/config/swap.config
