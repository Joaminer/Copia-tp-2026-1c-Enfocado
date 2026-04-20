#ifndef PROTOCOLO_H_
#define PROTOCOLO_H_

#include "sockets.h"
#include "estructuras.h"


//  FUNCIONES BÁSICAS Y HANDSHAKES

void enviar_codigo_operacion(int socket_cliente, op_code codigo);
int recibir_operacion(int socket_cliente);
void enviar_mensaje(char* mensaje, int socket_cliente);
void enviar_handshake_memory_stick(int socket_cliente, int tamaño_memoria);

lhj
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
#endif /* PROTOCOLO_H_ */