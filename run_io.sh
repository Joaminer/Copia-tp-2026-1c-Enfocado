#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el nombre (ej: SLEEP, STDIN)"; exit 1; fi
./io/bin/io ./io/config/io.config $1
