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
    // ============================================================
    // 1. CONFIGURACIÓN GLOBAL (Leída del .config)
    // ============================================================
    int quantum;
    char *algoritmo;              // "FIFO", "RR", "CMN"
    char *path_inicial;           // Path del script PID 0
    int suspension_timeout;       // Tiempo antes de pasar a SUSP_BLOCK
    
    // ============================================================
    // 2. CONEXIONES CON OTROS MÓDULOS
    // ============================================================
    int socket_kernel_memory;     // Conexión fija con la Memoria

    // ============================================================
    // 3. ADMINISTRACIÓN DINÁMICA DE HARDWARE (Listas y Diccionarios)
    // ============================================================
    // CPUs: Lista de t_cpu_nodo* (cada uno con su id, dispatch e interrupt)
    t_list* cpus_conectadas; 
    pthread_mutex_t m_cpus;

    // Interfaces I/O: Diccionario de t_interfaz_io* (Key: nombre)
    t_dictionary* diccionario_io; 
    pthread_mutex_t m_diccionario_io;

    // Recursos Mutex: Diccionario de t_mutex_simulado* (Key: nombre)
    t_dictionary* diccionario_mutexes; 
    pthread_mutex_t m_mutexes;

    // ============================================================
    // 4. COLAS DE ESTADOS DE PROCESOS (Simulación de SO)
    // ============================================================
    t_queue* cola_new;
    t_list*  cola_ready;          // t_list para poder ordenar por prioridad/aging
    t_queue* cola_exit;
    t_list*  lista_susp_ready;    // Procesos en SWAP listos para volver

    pthread_mutex_t m_cola_new;
    pthread_mutex_t m_cola_ready;
    pthread_mutex_t m_cola_exit;

    // ============================================================
    // 5. BUZÓN DE EVENTOS (Tu idea para el Mediano Plazo)
    // ============================================================
    // Donde las IO y Mutex dejan los procesos que terminaron de esperar
    t_queue* buzon_procesos_finalizados_espera;       
    pthread_mutex_t m_buzon_eventos;

    // ============================================================
    // 6. SEMÁFOROS DE CONTROL (Sincronización de hilos planificadores)
    // ============================================================
    sem_t sem_procesos_new;       // Despierta al Largo Plazo
    sem_t sem_procesos_ready;     // Despierta al Corto Plazo
    sem_t sem_cpu_libre;          // Contador de CPUs disponibles para ejecutar
    
    sem_t sem_evento_en_buzon;    // Despierta al Mediano Plazo (un PCB terminó su espera)
    sem_t sem_memoria_disponible; // Despierta al Mediano Plazo (se liberó RAM)

    int tam_pagina;
} t_informacion_planificador;






typedef struct {
    char* identificador;   // Nombre que trae la CPU en el Handshake (ej: "CPU_A")
    int socket_dispatch;   // Socket principal para mandarle el PCB a ejecutar
    int socket_interrupt;  // Socket para mandarle una interrupción (fin de quantum)
    bool esta_libre;       // Flag para saber si el planificador puede mandarle tarea
    uint32_t pid_ejecutando; // (Opcional) Para saber qué proceso tiene esa CPU ahora mismo
} t_cpu_informacion;



typedef struct {
    char* nombre;
    int socket;
    char* tipo;
    t_list* cola_bloqueados;  
    pthread_mutex_t m_cola;   // <--- AGREGAR ESTO para proteger la t_list
} t_io_informacion;

typedef struct {
    t_log *logger;
    t_config *config;
    char *puerto_escucha;
    int servidor;
    t_informacion_planificador *info_planificacion;  
} t_kernel_info_inicial;






//obviamenteeee hay que hacerlo mas particionado , pero funciona por ahora
t_kernel_info_inicial *cargar_info_inicial(char *argv[]);
t_informacion_planificador *cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[]);
void* manejar_cliente_scheduler(void* arg);
t_kernel_info_inicial *inicializar_kernel(int argc, char *argv[]);
void *iniciar_planificador(void *arg);
void *planificador_mediano_plazo(void *arg);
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
    int socket_io;
} t_io_std_args;

//Enviamos peticiones al IO
void* handle_io_sleep(void* args);
void* handle_io_stdin(void* args);
void* handle_io_stdout(void* args);
t_pcb *crear_pcb(uint32_t pid, uint32_t prioridad, char *path);

void *planificador_largo_plazo(void *arg);
void *planificador_corto_plazo(void *arg);


void *router_de_clientes(void *arg);

void manejar_cpu_dispatch(t_args_cliente* args);
void manejar_io(t_args_cliente* args);
void registrar_cpu_en_listado(char* id, int socket, t_informacion_planificador* contexto);
void eliminar_cpu_de_listado(char* id, t_informacion_planificador* contexto);
void registrar_io_en_diccionario(char* nombre, char* tipo, int socket, t_informacion_planificador* contexto);
void logica_mutex_lock(t_args_cliente* args);
void logica_io_syscall(t_args_cliente* args);
void logica_proceso_devuelto(t_args_cliente* args);
void manejar_cpu_interrupt(t_args_cliente* args);
void destruir_pcb(void* elemento);
#endif