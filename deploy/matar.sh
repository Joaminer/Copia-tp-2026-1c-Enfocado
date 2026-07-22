#!/bin/bash
# matar.sh - Frena todos los modulos del TP en ESTA maquina. Usa pkill -x (nombre exacto), nunca -f.
for b in cpu io swap memory_stick kernel_scheduler kernel_memory; do
  pkill -x "$b" 2>/dev/null
done
pkill -x kernel_schedule 2>/dev/null   # "kernel_scheduler" queda truncado a 15 chars en el comm
echo "modulos detenidos."
