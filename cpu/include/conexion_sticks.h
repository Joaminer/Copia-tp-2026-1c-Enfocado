#ifndef CONEXION_STICKS_H
#define CONEXION_STICKS_H

#include <stdbool.h>
#include <stdint.h>


void actualizar_conexiones_sticks(int conexion_memoria, int id_cpu);


bool leer_desde_sticks(uint32_t dir_fisica, uint32_t tamanio, void* buffer_destino);
bool escribir_en_sticks(uint32_t dir_fisica, uint32_t tamanio, void* buffer_origen);

#endif
