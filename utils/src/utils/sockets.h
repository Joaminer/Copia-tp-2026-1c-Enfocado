#ifndef SOCKETS_H_
#define SOCKETS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h> //Para el struct
#include <sys/socket.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <commons/log.h> //Logger del commons

 //Struct que le pasa datos al hilo



 typedef struct {
     int socket_cliente;
     t_log* logger;
     t_kernel_info_inicial* ctx;
 } t_args_cliente;




// typedef struct {
//     t_log *logger;
//     t_config *config;
//     char *puerto_escucha;


//     t_informacion_planificador *info_planificacion;  
// } t_kernel_info_inicial;




// typedef struct 
// {
//     int quantum;
//     char *algoritmo;
//     char *path_inicial;
//     int socket_cliente_kernel_memory;
//     //todos los recursos que usaran los planificadores
// }t_informacion_planificador;


// typedef struct {
//     t_log *logger;
//     t_config *config;
//     char *puerto_escucha;


//     t_informacion_planificador *info_planificacion;  
// } t_kernel_info_inicial;

// typedef struct 
// {   //todos los recursos que usaran los planificadores
//     int quantum;
//     char *algoritmo;
//     char *path_inicial;
//     int socket_cliente_kernel_memory;
//     //Sockets para el IO
//     int socket_io_stdin;
//     int socket_io_stdout;
//     int socket_io_sleep;
// }t_informacion_planificador;

//Funciones para el Server (Kernel Memory, Kernel Scheduler)
int iniciar_servidor(char* ip, char* puerto, t_log* logger);
int esperar_cliente(int socket_servidor, t_log* logger);

//Funciones para el Client (CPUs, IO, etc)
int crear_conexion(char* ip, char* puerto);
void liberar_conexion(int socket_cliente);
void atender_clientes_multihilo(int socket_servidor, t_log* logger, void* (*handler_cliente)(void*));

#endif /* SOCKETS_H_ */