#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include <commons/log.h>
#include <stdint.h>

void registrar_memory_stick(int socket_cliente, t_log* logger);
void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path_archivo, uint32_t program_counter, t_log* logger);
void crear_proceso_en_memoria(int socket_cliente, uint32_t pid, t_log* logger);
void procesar_creacion_segmento(int socket_cliente, t_log* logger);
void procesar_eliminacion_segmento(int socket_cliente, t_log* logger);
void procesar_pedido_marco(int socket_cliente, t_log* logger);
void procesar_lectura_memoria(int socket_cliente, t_log* logger);
void procesar_escritura_memoria(int socket_cliente, t_log* logger);

#endif