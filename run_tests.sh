#!/bin/bash
BASEDIR="/mnt/c/Users/Usuario/Desktop/tp_SO/tp-2026-1c-Enfocado"
cd $BASEDIR

# All tests
tests=("BASE" "PCP" "MEMORIA" "PMP" "PHP")
total_tests=${#tests[@]}
passed=0

echo "INICIANDO BATERIA DE PRUEBAS COMPLETAS ($total_tests pruebas)"
echo "--------------------------------------------------------"

for test in "${tests[@]}"; do
    echo ">> Ejecutando prueba: $test ..."
    bash testear_headless.sh $test > /dev/null 2>&1
    
    # Evaluar logs para determinar SUCCESS y CERO segfaults
    successes=$(grep -c "SUCCESS" $BASEDIR/logs_test/kernel_scheduler.txt || echo "0")
    errors=$(grep -ci "seg.fault\|error\|seg_fault" $BASEDIR/logs_test/kernel_scheduler.txt || echo "0")
    
    # CPU y Memoria crash check
    cpu_crash=$(grep -ci "seg.fault" $BASEDIR/logs_test/cpu.txt || echo "0")
    mem_crash=$(grep -ci "seg.fault" $BASEDIR/logs_test/kernel_memory.txt || echo "0")
    
    if [ $successes -gt 0 ] && [ $errors -eq 0 ] && [ $cpu_crash -eq 0 ] && [ $mem_crash -eq 0 ]; then
        echo "   [✓] $test PASSED (Successes: $successes)"
        passed=$((passed + 1))
    else
        echo "   [✗] $test FAILED (Successes: $successes, Errors: $errors, CPU: $cpu_crash, MEM: $mem_crash)"
    fi
done

echo "--------------------------------------------------------"
if [ $passed -eq $total_tests ]; then
    echo "RESULTADO FINAL: TODAS LAS PRUEBAS PASARON CORRECTAMENTE ($passed/$total_tests)."
else
    echo "RESULTADO FINAL: ALGUNAS PRUEBAS FALLARON ($passed/$total_tests)."
fi
