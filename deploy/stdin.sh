#!/bin/bash
# stdin.sh - Levanta el modulo IO de STDIN en PRIMER PLANO (interactivo), para tipear el
# texto a mano (util en PMP: "ante cada peticion de STDIN, ingresar un texto").
# Se corre en SU PROPIA terminal, en la maquina del IO, DESPUES de haber arrancado con
# 'manual' (correr.sh <PRUEBA> kernels manual  o  correr.sh <PRUEBA> io manual).
# Ctrl-C para cortar.
set -eu
REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO/io"
echo "== STDIN interactivo. Escribi el texto cuando lo pida. Ctrl-C para salir. =="
exec ./bin/io config/io.config STDIN
