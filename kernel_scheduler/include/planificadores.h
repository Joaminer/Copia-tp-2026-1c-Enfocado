#ifndef PLANIFICADORES_H
#define PLANIFICADORES_H

#include "globales.h"
typedef enum {
    FIFO,
    RR,
    CMN,
    DESCONOCIDO
} t_algoritmo_tipo;

// Argumento del hilo contador de quantum: pid a desalojar y la generación de la
// ráfaga en que se lanzó (para no desalojar una ráfaga que ya terminó).
typedef struct {
    uint32_t pid;
    uint32_t generacion;
} t_quantum_arg;


void* planificador_corto_plazo(void* arg);
void* hilo_contador_quantum(void* arg);
void lanzar_quantum_si_corresponde(int socket_dispatch, t_pcb* pcb);
t_pcb* seleccionar_proximo_proceso(t_informacion_planificador* ctx);
t_algoritmo_tipo obtener_tipo_algoritmo(char* algoritmo);
void chequear_desalojo_por_prioridad(t_pcb* pcb_recien_llegado);

void* planificador_largo_plazo(void *arg);
void* planificador_mediano_plazo(void* arg);
void barrer_suspendidos(void);

t_pcb* crear_pcb(uint32_t pid, uint32_t prioridad, char *path);
t_cpu_informacion* obtener_y_ocupar_cpu_libre(t_informacion_planificador* ctx, uint32_t pid);

int agregar_proceso_a_ready(t_informacion_planificador* ctx, t_pcb* pcb);
t_pcb* extraer_proximo_de_ready(t_informacion_planificador* ctx);

//COMPACTACION
int agregar_proceso_a_ready_al_frente(t_informacion_planificador *ctx, t_pcb *pcb);

// --- HERENCIA DE PRIORIDADES (MUTEX) ---
// PRECONDICION de las 3: el llamador YA sostiene m_mutexes y estas funciones NUNCA
// lo re-adquieren (m_mutexes no es recursivo -> self-deadlock).

// Recalcula la prioridad heredada del dueño de un mutex: arranca en prioridad_original
// y se queda con la MAXIMA (numero minimo) de entre todos los procesos bloqueados a lo
// ancho de TODOS los mutex que ese proceso tiene tomados. No toma locks.
uint32_t recalcular_prioridad_heredada(uint32_t pid_duenio, uint32_t prioridad_original);

// Mueve el PCB (por puntero) de colas_ready[vieja] a colas_ready[nueva]. Solo en CMN.
void reubicar_en_cola_ready(t_pcb* pcb, uint32_t prioridad_vieja, uint32_t prioridad_nueva);

// Propaga el cambio de prioridad segun el estado del PCB (EXEC: CPU; READY: reubica y
// chequea desalojo; resto: nada).
void aplicar_efecto_por_estado(t_pcb* pcb, uint32_t prioridad_vieja, uint32_t prioridad_nueva);

#endif