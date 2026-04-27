#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include <commons/log.h>
#include <stdint.h>
#include "protocolo.h"

// --- Función definitiva ---
void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path_archivo, uint32_t program_counter, t_log* logger);

// --- Funciones Mock (Temporales para el Check 2) ---
void crear_proceso(int socket_cliente, uint32_t pid, t_log* logger);
void espacio_libre(int socket_cliente,   t_log* logger);
void leer_memoria(int socket_cliente, uint32_t pid, t_log* logger);
void escribir_memoria(int socket_cliente, uint32_t pid, t_log* logger);


#endif /* OPERACIONES_MEMORIA_H_ */