#ifndef GLOBALES_CPU_H
#define GLOBALES_CPU_H

#include <commons/log.h>
#include <commons/config.h>
#include <commons/collections/list.h>
#include <stdint.h>
#include <stdbool.h>
extern t_log* logger;
extern t_config* config;
extern uint32_t variable_global_tam_max_segmento; //MMU

// Conexión directa de la CPU a un Memory Stick (para MOV_IN/MOV_OUT/COPY_MEM)
typedef struct {
    int id;
    int socket;
    uint32_t base_fisica;
    uint32_t limite_fisico;
} t_conexion_stick;

extern t_list* lista_sticks; // Memory Sticks a los que la CPU está conectada
extern int socket_km_operaciones; // Canal de operaciones de la CPU con Kernel Memory (para avisar caídas de sticks)
extern bool memory_stick_caido;   // Se prende cuando se detecta la caída de un Memory Stick para cortar el ciclo

#endif