#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el tamaño en bytes"; exit 1; fi
./memory_stick/bin/memory_stick ./memory_stick/config/memory_stick.config $1
