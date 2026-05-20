#include "../include/registros.h"
#include <string.h>
#include <stdlib.h>

/*
 * Extrae el valor numérico almacenado en un registro específico del contexto de ejecución.
 * Si el parámetro no es un registro válido, asume que es un valor numérico directo.
 */
uint32_t get_valor_registro(t_pcb* pcb, char* registro) {
    if(strcmp(registro, "AX") == 0) return pcb->registros_cpu.AX;
    if(strcmp(registro, "BX") == 0) return pcb->registros_cpu.BX;
    if(strcmp(registro, "CX") == 0) return pcb->registros_cpu.CX;
    if(strcmp(registro, "DX") == 0) return pcb->registros_cpu.DX;
    return atoi(registro); 
}

/*
 * Sobrescribe el valor de un registro específico dentro del contexto de ejecución actual.
 */
void set_valor_registro(t_pcb* pcb, char* registro, uint32_t valor) {
    if(strcmp(registro, "AX") == 0) pcb->registros_cpu.AX = valor;
    else if(strcmp(registro, "BX") == 0) pcb->registros_cpu.BX = valor;
    else if(strcmp(registro, "CX") == 0) pcb->registros_cpu.CX = valor;
    else if(strcmp(registro, "DX") == 0) pcb->registros_cpu.DX = valor;
}