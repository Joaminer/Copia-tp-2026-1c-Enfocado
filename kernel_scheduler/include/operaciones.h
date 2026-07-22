#ifndef OPERACIONES_H
#define OPERACIONES_H

#include <utils/protocolo.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include "utils/sockets.h"
#include <commons/collections/queue.h>
#include <semaphore.h>
#include <pthread.h>
#include "utils/estructuras.h"


typedef struct 
{
    int quantum;
    char *algoritmo;
    char *path_inicial;
    int socket_cliente_kernel_memory;

    int socket_io_sleep;
    int socket_io_stdin;
    int socket_io_stdout;
   
    int socket_cpu_dispatch;
    int socket_cpu_interrupt;     // <-- NUEVO: Para saber por dónde mandarle a la CPU
    sem_t sem_cpu_libre; // <-- NUEVO: Para saber si la CPU está trabajando 

    // --- COLAS ---
    t_queue* cola_new;
    t_queue* cola_ready;
    t_queue* cola_exit;
    
    // --- MUTEX (Uno por cola) ---
    pthread_mutex_t m_cola_new;
    pthread_mutex_t m_cola_ready;
    pthread_mutex_t m_cola_exit;
    
    // --- SEMÁFOROS ---
    sem_t sem_procesos_new;       // Avisa que hay procesos esperando en NEW
    sem_t sem_procesos_ready;     // Avisa al Corto Plazo que hay trabajo
    sem_t sem_multiprogramacion;  // Controla el grado de multiprogramación

    t_list* procesos_bloqueados;
    pthread_mutex_t m_procesos_bloqueados;

} t_informacion_planificador;

typedef struct {
    t_log *logger;
    t_config *config;
    char *puerto_escucha;
    t_informacion_planificador *info_planificacion;  
} t_kernel_info_inicial;
//obviamenteeee hay que hacerlo mas particionado , pero funciona por ahora
t_kernel_info_inicial *cargar_info_inicial(char *argv[]);
t_informacion_planificador *cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[]);
void* manejar_cliente_scheduler(void* arg);
t_kernel_info_inicial *inicializar_kernel(int argc, char *argv[]);
void *iniciar_planificador(void *arg);
t_list* translate_logical_to_list(t_pcb* pcb, uint32_t dir_logica, uint32_t tamanio);
//  IO (Asincronico)
typedef struct { //Pasamos datos a los hilos de IO
    t_pcb* pcb;
    uint32_t sleep_time_ms;
} t_io_sleep_args;

typedef struct {
    t_pcb* pcb;
    uint32_t size;
    t_list* memory_accesses;
} t_io_std_args;

//Enviamos peticiones al IO
void* handle_io_sleep(void* args);
void* handle_io_stdin(void* args);
void* handle_io_stdout(void* args);
t_pcb *crear_pcb(uint32_t pid, uint32_t prioridad, char *path);

void *planificador_largo_plazo(void *arg);
void *planificador_corto_plazo(void *arg);
#endif