#ifndef ESTRUCTURAS_H_
#define ESTRUCTURAS_H_

#include <stdint.h>
#include <commons/collections/list.h>

typedef enum
{

    MENSAJE,
    HANDSHAKE_CPU_MEMORIA,
    HANDSHAKE_CPU_DISPATCH,
    HANDSHAKE_CPU_INTERRUPT,
    HANDSHAKE_IO_KERNEL,
    HANDSHAKE_MS_MEMORIA,
    HANDSHAKE_SWAP_MEMORIA,
    HANDSHAKE_KM_OPERACIONES,
    HANDSHAKE_KM_ALERTAS,

    PCB_DISPATCH,
    PCB_INTERRUPT,
    INSTRUCCION,
    INIT_PROC,

    RESPUESTA_OK,
    RESPUESTA_ERROR,

    MUTEX_CREATE,
    MUTEX_LOCK,
    MUTEX_UNLOCK,

    RESERVAR_ESPACIO_SWAP,
    ESCRIBIR_BLOQUE_SWAP,
    LEER_BLOQUE_SWAP,
    LIBERAR_ESPACIO_SWAP,

    PEDIDO_INSTRUCCION,
    CREAR_PROCESO,
    PEDIDO_ESPACIO_LIBRE,
    INTERRUPCION_QUANTUM,
    LECTURA_MEMORIA,
    ESCRITURA_MEMORIA,
    LECTURA_IO,
    ESCRITURA_IO,

    IO_SYSCALL,
    IO_FIN_OK,

    PEDIDO_TAM_PAGINA,
    MEM_ALLOC,
    MEM_FREE,
    PEDIDO_MARCO,
    RESPUESTA_MARCO,
    DES_SUSPENDER_PROCESO,
    MEMORIA_CORRUPTA,
    CREACION_SEGMENTO,
    ELIMINACION_SEGMENTO,
    FINALIZAR_PROCESO,
    ERROR_OUT_OF_MEMORY,
    SUSPENDER_PROCESO,
    PEDIDO_TABLA_SEGMENTOS,
    PEDIDO_LISTA_STICKS,
    HANDSHAKE_CPU_MEMORY_STICK,
    NOTIFICAR_MEMORIA_DISPONIBLE,
    MEMORY_STICK_DESCONECTADO,

    REQUIERE_COMPACTACION,
    INTERRUPCION_COMPACTACION,
    EJECUTAR_COMPACTACION,
} op_code;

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

typedef struct
{
    uint8_t AX;
    uint8_t BX;
    uint8_t CX;
    uint8_t DX;
    uint32_t EAX;
    uint32_t EBX;
    uint32_t ECX;
    uint32_t EDX;
    uint32_t SI;
    uint32_t DI;
} t_registros;

typedef enum
{
    MOTIVO_SUCCESS,
    MOTIVO_SEG_FAULT,
    MOTIVO_OUT_OF_MEMORY,
    MOTIVO_BSOD
} t_motivo_exit;

typedef struct
{
    uint32_t pid;
    uint32_t program_counter;
    t_estado estado_actual;
    t_registros registros_cpu;
    t_list* tabla_segmentos;

    uint32_t prioridad;
    uint32_t quantum;

    char* path_script;
    t_list* recursos_asignados;
    int socket_cpu;

    uint32_t prioridad_original;
    t_motivo_exit motivo_exit;
} t_pcb;

typedef struct
{
    uint32_t size;
    uint32_t offset;
    void *stream;
} t_buffer;

typedef struct
{
    op_code codigo_operacion;
    t_buffer *buffer;
} t_paquete;

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
} t_acceso_memoria;

typedef struct {
    int id_segmento;
    uint32_t base_fisica;
    uint32_t tamanio;
    t_list* bloques_swap;
} t_segmento;

typedef struct {
    uint32_t pid;
    t_registros registros_cpu;
    t_list* tabla_segmentos;
} t_contexto_ejecucion;

void* hilo_escucha_alertas_memoria(void* arg);
#endif
