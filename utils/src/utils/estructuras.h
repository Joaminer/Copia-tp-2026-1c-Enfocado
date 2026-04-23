#ifndef ESTRUCTURAS_H_
#define ESTRUCTURAS_H_

#include <stdint.h> // Para usar uint32_t y tamaños exactos

typedef enum
{
    MENSAJE,
    HANDSHAKE_KERNEL_MEMORIA,
    HANDSHAKE_CPU_MEMORIA,
    HANDSHAKE_CPU_KERNEL,
    HANDSHAKE_IO_KERNEL,
    HANDSHAKE_MS_MEMORIA,
    HANDSHAKE_SWAP_MEMORIA,
    LECTURA_MEMORIA,
    ESCRITURA_MEMORIA,
    RESPUESTA_OK,
    RESPUESTA_ERROR,
    // --- NUEVAS OPERACIONES CP2 ---
    PCB_DISPATCH,  // Para mandar el PCB del Scheduler a la CPU
    PCB_INTERRUPT, // Para devolver el PCB por interrupción
    INSTRUCCION,    // Para pedir/recibir instrucciones de texto
    INIT_PROC
} op_code;

// 1. Definimos los estados del modelo de 7 estados
typedef enum
{
    NEW,
    READY,
    EXEC,
    BLOCK,
    SUSP_BLOCK,
    SUSP_READY,
    EXIT
} t_estado;

// 2. Definimos los registros de la CPU
typedef struct
{
    uint32_t AX;
    uint32_t BX;
    uint32_t CX;
    uint32_t DX;

    //tabla segmentos
    //pc
} t_registros;

// 3.bloque de control (PCB)
typedef struct
{
    uint32_t pid;
    uint32_t program_counter;
    t_estado estado_actual;
    t_registros registros_cpu;
} t_pcb;
typedef struct
{
    uint32_t pid;
    uint32_t prioridad; // Lo necesito para el multicolas
    t_estado estado_actual;
    char *path_script; // creo que es necesario, para mandarlo al kernel_memory y pueda saber de donde conseguir la informacion
                       // tiene sentido, la labor del kernel_memory es de gestionar digamos la informacion
                       // si la abro en el planificador, viola su rol

    uint32_t quantum;
    t_registros registros_cpu;
    t_list *recursos_asignados;
    int socket_cpu; // de esta forma sabre donde esta ejecutando dicho proceso , en que cpu esta.
} t_pcb_v2;

typedef struct
{
    uint32_t size;   // Tamaño del payload
    uint32_t offset; // Desplazamiento dentro del payload
    void *stream;    // Payload
} t_buffer;

typedef struct
{
    op_code codigo_operacion;
    t_buffer *buffer;
} t_paquete;

#endif