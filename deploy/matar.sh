#!/bin/bash
for b in cpu io swap memory_stick kernel_scheduler kernel_memory; do
  pkill -x "$b" 2>/dev/null
done
pkill -x kernel_schedule 2>/dev/null
echo "listo"
