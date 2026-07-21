#ifndef CONEXION_STICKS_H
#define CONEXION_STICKS_H

#include <stdbool.h>
#include <stdint.h>

// Le pide a Kernel Memory la lista de Memory Sticks y se conecta a los que todavía no tenga.
// Se llama al recibir un PID (antes de arrancar el ciclo de instrucción).
void actualizar_conexiones_sticks(int conexion_memoria, int id_cpu);

// Lectura/escritura directa a los Memory Sticks. Traducen una dirección física global al stick
// correspondiente y, si el rango cruza el límite de un stick, parten el pedido y lo consolidan.
// Devuelven false si alguna dirección cae fuera de los sticks conocidos.
bool leer_desde_sticks(uint32_t dir_fisica, uint32_t tamanio, void* buffer_destino);
bool escribir_en_sticks(uint32_t dir_fisica, uint32_t tamanio, void* buffer_origen);

#endif
