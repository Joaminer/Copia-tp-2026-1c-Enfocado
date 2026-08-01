#!/bin/bash
if [ -z "$1" ]; then echo "Error: Falta el ID de CPU"; exit 1; fi
./cpu/bin/cpu ./cpu/config/cpu.config $1
