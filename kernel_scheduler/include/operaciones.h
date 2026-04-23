#ifndef OPERACIONES_H
#define OPERACIONES_H




#include <utils/protocolo.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include "utils/sockets.h"

#include <commons/collections/queue.h>


typedef struct {
    t_log *logger;
    t_config *config;
    char *puerto_escucha;


    t_informacion_planificador *info_planificacion;  



} t_kernel_info_inicial;




typedef struct 
{
    int quantum;
    char *algoritmo;
    char *path_inicial;
    int socket_cliente_kernel_memory;
    //todos los recursos que usaran los planificadores
    t_queue ready;
}t_informacion_planificador;



//obviamenteeee hay que hacerlo mas particionado , pero funciona por ahora
void* manejar_cliente_scheduler(void* arg);
t_kernel_info_inicial *inicializar_kernel(int argc, char *argv[]);
void *iniciar_planificador(void *arg);



#endif