#include <string.h>
#include <stdlib.h>
#include "../include/registros.h"

//Funcion para OBTENER el valor de un registro específico del PCB
uint32_t get_valor_registro(t_pcb* pcb, char* registro) {
    //Registros de 1 byte (los retornamos casteados a 32 bits para operar)
    if(strcmp(registro, "AX") == 0) return (uint32_t)pcb->registros_cpu.AX;
    if(strcmp(registro, "BX") == 0) return (uint32_t)pcb->registros_cpu.BX;
    if(strcmp(registro, "CX") == 0) return (uint32_t)pcb->registros_cpu.CX;
    if(strcmp(registro, "DX") == 0) return (uint32_t)pcb->registros_cpu.DX;
    
    //Registros de 4 bytes
    if(strcmp(registro, "EAX") == 0) return pcb->registros_cpu.EAX;
    if(strcmp(registro, "EBX") == 0) return pcb->registros_cpu.EBX;
    if(strcmp(registro, "ECX") == 0) return pcb->registros_cpu.ECX;
    if(strcmp(registro, "EDX") == 0) return pcb->registros_cpu.EDX;
    if(strcmp(registro, "SI") == 0) return pcb->registros_cpu.SI;
    if(strcmp(registro, "DI") == 0) return pcb->registros_cpu.DI;

    //Si no es un registro, asumimos que es un valor numérico directo
    return (uint32_t)atoi(registro); 
}

//Funcion para ESTABLECER el valor de un registro específico en el PCB
void set_valor_registro(t_pcb* pcb, char* registro, uint32_t valor) {
    //Registros de 1 byte (casteamos el valor a 8 bits, ya que los registros de 1 byte solo pueden almacenar valores de 0 a 255)
    if(strcmp(registro, "AX") == 0) pcb->registros_cpu.AX = (uint8_t)valor;
    else if(strcmp(registro, "BX") == 0) pcb->registros_cpu.BX = (uint8_t)valor;
    else if(strcmp(registro, "CX") == 0) pcb->registros_cpu.CX = (uint8_t)valor;
    else if(strcmp(registro, "DX") == 0) pcb->registros_cpu.DX = (uint8_t)valor;
    
    //Registros de 4 bytes
    else if(strcmp(registro, "EAX") == 0) pcb->registros_cpu.EAX = valor;
    else if(strcmp(registro, "EBX") == 0) pcb->registros_cpu.EBX = valor;
    else if(strcmp(registro, "ECX") == 0) pcb->registros_cpu.ECX = valor;
    else if(strcmp(registro, "EDX") == 0) pcb->registros_cpu.EDX = valor;
    else if(strcmp(registro, "SI") == 0) pcb->registros_cpu.SI = valor;
    else if(strcmp(registro, "DI") == 0) pcb->registros_cpu.DI = valor;
}