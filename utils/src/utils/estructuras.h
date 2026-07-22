#ifndef ESTRUCTURAS_H_
#define ESTRUCTURAS_H_

#include <stdint.h> // Para usar uint32_t y tamaños exactos
#include <commons/collections/list.h>
typedef enum
{
    MENSAJE,
    //HANDSHAKE_KERNEL_MEMORIA,
    HANDSHAKE_CPU_MEMORIA,
    HANDSHAKE_IO_KERNEL,
    HANDSHAKE_MS_MEMORIA,
    HANDSHAKE_SWAP_MEMORIA,
    HANDSHAKE_KM_OPERACIONES, //para pedir memoria 
    HANDSHAKE_KM_ALERTAS, //para la notificaciones de km en caso de error extremo
    //Dsp hay que agregarle mas para el resto de checkpoints

     //Operaciones de Kernel Memory y CPU
    PEDIDO_INSTRUCCION,   
    CREAR_PROCESO,        
    PEDIDO_ESPACIO_LIBRE, 
    LECTURA_MEMORIA,    //CPU - MOV_OUT
    ESCRITURA_MEMORIA,  //CPU - MOV_IN
    LECTURA_IO,         //KS - STDOUT
    ESCRITURA_IO,       //KS - STDIN

    // -- Generales
    RESPUESTA_OK,
    RESPUESTA_ERROR,

    // HANDSHAKE_CPU_KERNEL por estos dos:
    HANDSHAKE_CPU_DISPATCH,
    HANDSHAKE_CPU_INTERRUPT,
    
    //código que le vamos a mandar a cpu cuando se le acabe el tiempo
    INTERRUPCION_QUANTUM,

    // --- NUEVAS OPERACIONES CP2 ---
    PCB_DISPATCH,  // Para mandar el PCB del Scheduler a la CPU
    PCB_INTERRUPT, // Para devolver el PCB por interrupción
    INSTRUCCION,    // Para pedir/recibir instrucciones de texto
    INIT_PROC,

    //IO
    IO_SYSCALL,
    IO_FIN_OK,

    // --- SINCRONIZACIÓN (MUTEX) ---
    MUTEX_CREATE, // ¡FALTABA!
    MUTEX_LOCK,
    MUTEX_UNLOCK, // ¡FALTABA!
    PEDIDO_TAM_PAGINA,
// --- NUEVAS SYSCALLS DE MEMORIA ---
    MEM_ALLOC, // ¡FALTABA!
    MEM_FREE,  // ¡FALTABA!
    
    PEDIDO_MARCO,    // El Scheduler le pide un marco a la memoria
    RESPUESTA_MARCO,    // La memoria le contesta al Scheduler  
DES_SUSPENDER_PROCESO,


    MEMORIA_CORRUPTA,


    CREACION_SEGMENTO,
    ELIMINACION_SEGMENTO,
    FINALIZAR_PROCESO,
    ERROR_OUT_OF_MEMORY,
    SUSPENDER_PROCESO,
PEDIDO_TABLA_SEGMENTOS,
    
    //COMPACTACION
    REQUIERE_COMPACTACION,
    INTERRUPCION_COMPACTACION,
    EJECUTAR_COMPACTACION,
    RESERVAR_ESPACIO_SWAP, // KM te pide reservar X bloques para un proceso nuevo
    ESCRIBIR_BLOQUE_SWAP,  // KM te manda la info de la RAM para guardarla en tu archivo .bin
    LEER_BLOQUE_SWAP,      // KM te pide recuperar info de tu .bin para volver a meterla en la RAM
    LIBERAR_ESPACIO_SWAP, // KM te avisa que un proceso murió y podés limpiar tu Bitmap
    PEDIDO_LISTA_STICKS,  // La CPU le pide a KM la lista de Memory Sticks (ip/puerto/base/límite)
    HANDSHAKE_CPU_MEMORY_STICK, // La CPU se presenta ante un Memory Stick al conectarse directo
    NOTIFICAR_MEMORIA_DISPONIBLE, // KM le avisa al KS que se sumó memoria (stick nuevo) para reevaluar suspendidos
    MEMORY_STICK_DESCONECTADO // La CPU le avisa a KM que se le cayó un Memory Stick en un acceso directo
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


typedef enum {
    MOTIVO_SUCCESS,
    MOTIVO_SEG_FAULT,
    MOTIVO_OUT_OF_MEMORY,
    MOTIVO_BSOD
} t_motivo_exit;
// 3.bloque de control (PCB)
typedef struct {
    uint32_t pid;
    uint32_t program_counter;
    t_estado estado_actual;
    t_registros registros_cpu;

    t_list* tabla_segmentos; // MMU
    
    // --- AGREGADOS PARA EL SCHEDULER ---
    uint32_t prioridad; 
    uint32_t quantum;
    char* path_script;         // (No se manda a la CPU, solo se usa local)
    t_list* recursos_asignados;// (No se manda a la CPU, solo se usa local)
    int socket_cpu;            // (No se manda a la CPU, solo se usa local)

    //Herencia
    uint32_t prioridad_original;
    t_motivo_exit motivo_exit;
} t_pcb;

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

typedef struct {
    uint32_t direccion_fisica;
    uint32_t tamanio;
} t_acceso_memoria;

// Representa una fila en la Tabla de Segmentos de un proceso
typedef struct {
    int id_segmento;
    uint32_t base_fisica;
    uint32_t tamanio;
    t_list* bloques_swap; // ¡NUEVO! Lista de enteros con los IDs de los bloques en el archivo .bin
} t_segmento;

// Representa todo lo que la Memoria sabe de un proceso
typedef struct {
    uint32_t pid;
    t_registros registros_cpu; // Para guardar AX,BX,etc
    t_list* tabla_segmentos;   // Su propia tabla de segmentos
} t_contexto_ejecucion;

void* hilo_escucha_alertas_memoria(void* arg);//OJOOOOOO
#endif