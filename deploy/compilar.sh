#!/bin/bash
# compila los 7 modulos de esta maquina. lo llama arrancar.sh antes de levantar nada.
# utils va primero: los demas linkean contra libutils.a
# uso: compilar.sh [--limpio]     (--limpio fuerza make clean antes de cada modulo)
set -u

REPO="$(cd "$(dirname "$0")/.." && pwd)"
LIMPIO=0
[ "${1:-}" = "--limpio" ] && LIMPIO=1

for m in utils kernel_scheduler kernel_memory cpu io swap memory_stick; do
  [ -d "$REPO/$m" ] || continue
  [ "$LIMPIO" = 1 ] && make -C "$REPO/$m" clean > /dev/null 2>&1
  if ! make -C "$REPO/$m" > /dev/null; then
    echo "" >&2
    echo "ERROR: fallo la compilacion de '$m'. No se levanta ningun modulo." >&2
    echo "       corre 'make -C $m' para ver el detalle." >&2
    exit 1
  fi
done

echo "compilacion ok (7 modulos)"
