#ifndef GLOBALES_CPU_H
#define GLOBALES_CPU_H

#include <commons/log.h>
#include <commons/config.h>
#include <commons/collections/list.h>
#include <stdint.h>
#include <stdbool.h>
extern t_log* logger;
extern t_config* config;
extern uint32_t variable_global_tam_max_segmento; 

typedef struct {
    int id;
    int socket;
    uint32_t base_fisica;
    uint32_t limite_fisico;
} t_conexion_stick;

extern t_list* lista_sticks; 
extern int socket_km_operaciones;
extern bool memory_stick_caido;   
#endif