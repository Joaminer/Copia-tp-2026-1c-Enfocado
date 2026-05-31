#ifndef GLOBALES_H
#define GLOBALES_H

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>
#include <commons/config.h>
#include <pthread.h>
#include <semaphore.h>
#include <commons/collections/list.h>
#include <commons/collections/queue.h>
#include <commons/collections/dictionary.h>

// Las estructuras compartidas con otros módulos (PCB, op_codes, etc)
#include "../../utils/src/utils/estructuras.h" 
#include "../../utils/src/utils/protocolo.h"

// ============================================================
// 1. ESTRUCTURAS PROPIAS DEL SCHEDULER
// ============================================================
typedef struct {
    int quantum;
    char *algoritmo;              
    char *path_inicial;           
    int suspension_timeout;       
    int socket_km_operaciones; 


    t_queue* cola_pedidos_creacion; 
    pthread_mutex_t m_cola_pedidos; //NUEVO

    t_list* cpus_conectadas; 
    pthread_mutex_t m_cpus;

    t_dictionary* diccionario_io; 
    pthread_mutex_t m_diccionario_io;

    t_dictionary* diccionario_mutexes; 
    pthread_mutex_t m_mutexes;

    t_queue* cola_new;
    t_list* cola_ready;          
    t_queue* cola_exit;
    t_list* lista_susp_ready;    

    pthread_mutex_t m_cola_new;
    pthread_mutex_t m_cola_ready;
    pthread_mutex_t m_cola_exit;

    t_queue* buzon_procesos_finalizados_espera;       
    pthread_mutex_t m_buzon_eventos;

    sem_t sem_procesos_new;       
    sem_t sem_procesos_ready;     
    sem_t sem_cpu_libre;          
    
    sem_t sem_evento_en_buzon;    
    sem_t sem_memoria_disponible; 

    int socket_km_alertas;     // Solo para BSOD

    int tam_pagina;
} t_informacion_planificador;

typedef struct {
    char* identificador;   
    int socket_dispatch;   
    int socket_interrupt;  
    bool esta_libre;       
    uint32_t pid_ejecutando; 
} t_cpu_informacion;

typedef struct {
    char* nombre;
    int socket;
    char* tipo;
    t_list* cola_bloqueados;  
    pthread_mutex_t m_cola;   
    pthread_mutex_t m_uso_interfaz; // <--- NUEVO: Cerrojo para hacer fila
} t_io_informacion;

typedef struct {
    t_log *logger;
    t_config *config;
    char *puerto_escucha;
    int servidor;
    t_informacion_planificador *info_planificacion;  
} t_kernel_info_inicial;

typedef struct { 
    t_pcb* pcb;
    uint32_t sleep_time_ms;
    t_io_informacion* io;           // <--- NUEVO
} t_io_sleep_args;

typedef struct {
    t_pcb* pcb;
    uint32_t size;
    t_list* memory_accesses;
    int socket_io;
    t_io_informacion* io;
} t_io_std_args;

typedef struct {
    char* nombre_recurso;
    int pid_duenio; // PID del proceso que lo tiene. Si es -1, está libre.
    t_queue* cola_bloqueados; // Cola de PCBs esperando por esta llave
} t_recurso;
struct{
    char* path;
    uint32_t prioridad;
} t_pedido;                   // NUEVO


typedef struct {
    char* nombre;
    int valor;           // 1: Libre, 0: Ocupado
    uint32_t pid_duenio; // PID del proceso que lo tiene
    t_queue* cola_bloqueados; // Procesos esperando este mutex
} t_mutex_simulado;
// ============================================================
// 2. VARIABLES GLOBALES
// ============================================================
extern t_informacion_planificador* contexto_global;
extern t_log* logger_global;
extern t_config* config_global;
extern uint32_t pid_en_ejecucion;

#endif