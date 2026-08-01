#ifndef SOCKETS_H_
#define SOCKETS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <commons/log.h>

typedef struct
{
    int socket_cliente;
    t_log* logger;
    void* ctx;
} t_args_cliente;

int iniciar_servidor(char* ip, char* puerto, t_log* logger);
int esperar_cliente(int socket_servidor, t_log* logger);

int crear_conexion(char* ip, char* puerto);
void liberar_conexion(int socket_cliente);
void atender_clientes_multihilo(int socket_servidor, t_log* logger, void* ctx, void* (*handler_cliente)(void*));

#endif
