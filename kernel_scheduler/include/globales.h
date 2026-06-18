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
typedef struct
{
    int quantum;
    char *algoritmo;              
    char *path_inicial;           
    int suspension_timeout;       // <--- SE QUEDA (estaba duplicado abajo)
    int socket_km_operaciones; 

    t_queue* cola_pedidos; 
    pthread_mutex_t m_pedidos;

    t_queue *cola_pedidos;
    pthread_mutex_t m_pedidos;

    t_list *cpus_conectadas;
    pthread_mutex_t m_cpus;

    t_dictionary *diccionario_io;
    pthread_mutex_t m_diccionario_io;

    t_dictionary *diccionario_mutexes;
    pthread_mutex_t m_mutexes;

    t_queue *cola_new;
    t_list *cola_ready;
    t_queue *cola_exit;
    t_list *lista_susp_ready; // <--- SE QUEDA (estaba duplicado abajo)

    pthread_mutex_t m_cola_new;
    pthread_mutex_t m_cola_ready;
    pthread_mutex_t m_cola_exit;

    t_queue *buzon_procesos_finalizados_espera;
    pthread_mutex_t m_buzon_eventos;

    sem_t sem_procesos_new;
    sem_t sem_procesos_ready;
    sem_t sem_cpu_libre;

    sem_t sem_evento_en_buzon;
    sem_t sem_memoria_disponible;

    int socket_km_alertas; // Solo para BSOD
    int tam_pagina;

    uint32_t proximo_pid;
    pthread_mutex_t m_pid;
    bool preemption_enabled;

<<<<<<< HEAD
    // --- LO QUE AGREGASTE PARA MEDIANO PLAZO (SIN DUPLICADOS) ---
    pthread_mutex_t m_susp_ready;   
    sem_t sem_recursos_liberados;  
} t_informacion_planificador;


typedef struct {
    char* identificador;
=======
    t_list **colas_ready;
    int cantidad_prioridades;
    char **algoritmos_por_cola;
    pthread_mutex_t *m_colas_ready;

    // --- LO QUE AGREGASTE PARA MEDIANO PLAZO (SIN DUPLICADOS) ---
    pthread_mutex_t m_susp_ready;
    sem_t sem_recursos_liberados;

    //HERENCIA
    t_dictionary* diccionario_pcbs;

    //COMPACTACION
    bool planificacion_pausada;
    pthread_mutex_t m_pausa_planificacion;
    sem_t sem_compactacion;
} t_informacion_planificador;

typedef struct
{
    char *identificador;
>>>>>>> feature/fase2-swap
    int socket_dispatch;
    int socket_interrupt;
    bool esta_libre;
    uint32_t pid_ejecutando;
<<<<<<< HEAD
    uint32_t prioridad_ejecutando; 
} t_cpu_informacion;


typedef struct {
    char* nombre;      // "SLEEP", "STDIN", "STDOUT"
    int socket;
    char* tipo;        // SLEEP, STDIN, STDOUT
    t_list* cola_bloqueados;    // Lista de PCBs esperando esta interfaz
    pthread_mutex_t m_cola;     // Mutex para proteger la lista
    uint32_t pid_usando;        // PID que tiene el recurso ahora (0 si está libre)
} t_io_informacion;


typedef struct {
    t_pcb* pcb;                 // El proceso que está esperando
    uint32_t p1;                // Parámetro 1: Puede ser Tiempo (ms) o Dirección Lógica
    uint32_t p2;                // Parámetro 2: Puede ser el Tamaño (bytes)
    t_list* direcciones_fisicas; // (Opcional) Lista de t_acceso_memoria ya traducidos
} t_io_generico_args;


typedef struct {
    t_io_informacion* io;       // Para saber con qué socket hablar
    t_io_generico_args* task;    // Los datos del proceso
} t_io_thread_args;
typedef struct {
=======
    uint32_t prioridad_ejecutando;
} t_cpu_informacion;

typedef struct
{
    char *nombre; // "SLEEP", "STDIN", "STDOUT"
    int socket;
    char *tipo;              // SLEEP, STDIN, STDOUT
    t_list *cola_bloqueados; // Lista de PCBs esperando esta interfaz
    pthread_mutex_t m_cola;  // Mutex para proteger la lista
    uint32_t pid_usando;     // PID que tiene el recurso ahora (0 si está libre)
} t_io_informacion;

typedef struct
{
    t_pcb *pcb;                  // El proceso que está esperando
    uint32_t p1;                 // Parámetro 1: Puede ser Tiempo (ms) o Dirección Lógica
    uint32_t p2;                 // Parámetro 2: Puede ser el Tamaño (bytes)
    t_list *direcciones_fisicas; // (Opcional) Lista de t_acceso_memoria ya traducidos
} t_io_generico_args;

typedef struct
{
    t_io_informacion *io;     // Para saber con qué socket hablar
    t_io_generico_args *task; // Los datos del proceso
} t_io_thread_args;
typedef struct
{
>>>>>>> feature/fase2-swap
    t_log *logger;
    t_config *config;
    char *puerto_escucha;
    int servidor;
    t_informacion_planificador *info_planificacion;
} t_kernel_info_inicial;

typedef struct
{
    t_pcb *pcb;
    uint32_t sleep_time_ms;
    t_io_informacion *io; // <--- NUEVO
} t_io_sleep_args;

typedef struct
{
    t_pcb *pcb;
    uint32_t size;
    t_list *memory_accesses;
    int socket_io;
    t_io_informacion *io;
} t_io_std_args;

<<<<<<< HEAD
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


=======
typedef struct
{
    char *path;
    uint32_t prioridad;
} t_pedido; // NUEVO

typedef struct
{
    char *nombre;
    int valor;                // 1: Libre, 0: Ocupado
    uint32_t pid_duenio;      // PID del proceso que lo tiene
    t_queue *cola_bloqueados; // Procesos esperando este mutex
} t_mutex_simulado;
>>>>>>> feature/fase2-swap

// ============================================================
// 2. VARIABLES GLOBALES
// ============================================================
extern t_informacion_planificador *contexto_global;
extern t_log *logger_global;
extern t_config *config_global;
extern uint32_t pid_en_ejecucion;

#endif