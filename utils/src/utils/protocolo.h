#ifndef PROTOCOLO_H_
#define PROTOCOLO_H_

#include "sockets.h"
#include "estructuras.h"
#include <commons/collections/dictionary.h>

//  FUNCIONES BÁSICAS Y HANDSHAKES

void enviar_codigo_operacion(int socket_cliente, op_code codigo);
int recibir_operacion(int socket_cliente);
void enviar_mensaje(char* mensaje, int socket_cliente);
void enviar_handshake_memory_stick(int socket_cliente, int tamaño_memoria);


//  FUNCIONES DE ABSTRACCIÓN DE BUFFER

t_buffer* buffer_create(uint32_t size);
void buffer_destroy(t_buffer* buffer);

void buffer_add(t_buffer* buffer, void* data, uint32_t size);
void buffer_add_uint32(t_buffer* buffer, uint32_t data);

void buffer_read(t_buffer* buffer, void* data, uint32_t size);
uint32_t buffer_read_uint32(t_buffer* buffer);

void buffer_add_string(t_buffer* buffer, uint32_t length, char* string);
char* buffer_read_string(t_buffer* buffer, uint32_t* length);

//  SERIALIZACIÓN Y ENVÍO DE PCB

t_buffer* pcb_serializar(t_pcb* pcb);
t_pcb* pcb_deserializar(t_buffer* buffer);
void enviar_pcb(int socket, t_pcb* pcb, op_code codigo_operacion);
t_pcb* recibir_pcb(int socket);

void enviar_instruccion(int socket, char* instruccion);
char* recibir_instruccion(int socket);
void enviar_solicitud_creacion(int socket, uint32_t pid, char *path);
//  FUNCIONES IO 

//Funciones auxiliares: Red y Buffers
uint32_t recv_uint32(int socket_origin);
char* recv_string(int socket_origin);
void enviar_string(int socket_destino, char* string);

void buffer_add_access_list(t_buffer* buffer, t_list* access_list);
t_list* buffer_read_access_list(t_buffer* buffer);

//Peticiones de Memoria
void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size);
void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size);
void* recv_memory_buffer(int memory_socket, uint32_t size);
void send_message(int socket, char* mensaje);

// 
void enviar_pedido_lectura_io(int socket, uint32_t pid, uint32_t dir_logica, uint32_t size);
void enviar_pedido_escritura_io(int socket, uint32_t pid, uint32_t dir_logica, uint32_t size, void* data);

void destruir_pcb(void* elemento);
#endif /* PROTOCOLO_H_ */
