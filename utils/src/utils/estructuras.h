#ifndef ESTRUCTURAS_H_
#define ESTRUCTURAS_H_

#include <stdint.h>     //Para poder usar "uint32_t" y tamaños exactos
#include <commons/collections/list.h>

typedef enum
{ 
    //UTILS(Conexiones y Estructuras base) - SWAP y MEMORY STICK - KERNEL MEMORY - CPU - IO - KERNEL SCHEDULER

    //HANDSHAKES entre modulos y Kernel Memory
    MENSAJE, 
    HANDSHAKE_CPU_MEMORIA,
    HANDSHAKE_CPU_DISPATCH,
    HANDSHAKE_CPU_INTERRUPT,
    HANDSHAKE_IO_KERNEL,
    HANDSHAKE_MS_MEMORIA,
    HANDSHAKE_SWAP_MEMORIA,
    HANDSHAKE_KM_OPERACIONES, //Solicitar memoria al Kernel Memory
    HANDSHAKE_KM_ALERTAS,     //Notificaciones de errores de memoria al Kernel Memory

    //MENSAJES entre modulos y Kernel Memory
    PCB_DISPATCH,  //Para mandar el PCB del Scheduler a la CPU
    PCB_INTERRUPT, //Para devolver el PCB por interrupción
    INSTRUCCION,   //Para pedir/recibir instrucciones de texto
    INIT_PROC,     //Para inicializar un proceso en memoria

    //RESPUESTAS de Kernel Memory
    RESPUESTA_OK,
    RESPUESTA_ERROR,

    //SINCRONIZACION
    MUTEX_CREATE,
    MUTEX_LOCK,
    MUTEX_UNLOCK,

    //SWAP
    RESERVAR_ESPACIO_SWAP, //Reservar "n" bloues para un proceso nuevo
    ESCRIBIR_BLOQUE_SWAP,  //El Kernel Memory manda la info de la RAM para guardarla en un archivo ".bin"
    LEER_BLOQUE_SWAP,      //Recuperar info del ".bin" para volver a meterla en la RAM
    LIBERAR_ESPACIO_SWAP,   //Aviso que un proceso murio y podemos limpiar el Bitmap

    //OpCodes para CPU
    PEDIDO_INSTRUCCION, 
    CREAR_PROCESO, 
    PEDIDO_ESPACIO_LIBRE, 
    INTERRUPCION_QUANTUM,
    LECTURA_MEMORIA,    //CPU - MOV_OUT
    ESCRITURA_MEMORIA,  //CPU - MOV_IN
    LECTURA_IO,         //KS - STDOUT
    ESCRITURA_IO,       //KS - STDIN

    //IO
    IO_SYSCALL,
    IO_FIN_OK,

    //MEMORY
    PEDIDO_TAM_PAGINA,
    MEM_ALLOC,
    MEM_FREE,
    PEDIDO_MARCO,           //El Scheduler le pide un marco a la memoria
    RESPUESTA_MARCO,        //La memoria le contesta al Scheduler  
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
    
    //COMPACTACION
    REQUIERE_COMPACTACION,
    INTERRUPCION_COMPACTACION,
    EJECUTAR_COMPACTACION,
} op_code;

//Estados del modelo "7 estados"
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

//Registros de la CPU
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

//Bloque de control (PCB)
typedef struct 
{
    uint32_t pid;
    uint32_t program_counter;
    t_estado estado_actual;
    t_registros registros_cpu;
    t_list* tabla_segmentos;    //MMU
    
    //SCHEDULER
    uint32_t prioridad; 
    uint32_t quantum;

    //Solo para uso LOCAL, no se manda a la CPU
    char* path_script;
    t_list* recursos_asignados;
    int socket_cpu;

    //Herencia
    uint32_t prioridad_original;
    t_motivo_exit motivo_exit;
} t_pcb;

//Estructuras para serializar y deserializar
typedef struct
{
    uint32_t size;   //Tamaño de la payload
    uint32_t offset; //Desplazamiento dentro de la payload
    void *stream;    //La payload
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

//Fila en la Tabla de Segmentos de un proceso
typedef struct {
    int id_segmento;
    uint32_t base_fisica;
    uint32_t tamanio;
    t_list* bloques_swap; //Lista de enteros con los IDs de los bloques en el archivo .bin
} t_segmento;

//Contexto de un Proceso(Para poder suspenderlo y reanudarlo)
typedef struct {
    uint32_t pid;
    t_registros registros_cpu; //Registros de la CPU(AX, BX, etc)
    t_list* tabla_segmentos;   //Su tabla de segmentos
} t_contexto_ejecucion;

void* hilo_escucha_alertas_memoria(void* arg); //???
#endif