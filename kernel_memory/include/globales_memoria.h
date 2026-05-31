#ifndef GLOBALES_MEMORIA_H
#define GLOBALES_MEMORIA_H

#include <stdint.h>
#include <commons/log.h>
#include <commons/config.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>
#include "../../utils/src/utils/protocolo.h"

/*
 * Representa el bloque físico de hardware (Memory Stick) conectado.
 * Almacena sus límites para realizar el ruteo matemático de las direcciones.
 */
typedef struct {
    int id;
    int socket;
    uint32_t tamanio;
    uint32_t base_fisica;
    uint32_t limite_fisico;
} t_memory_stick_info;

extern uint32_t segment_max_size; //Antes era "extern int tamanio_pagina;" pero no estaba bien!
extern t_dictionary* diccionario_contextos;
extern t_list* memory_sticks_conectados;
extern uint32_t memoria_total_disponible;
extern int contador_ms;
extern t_dictionary* diccionario_rutas;
extern char* basepath_scripts;
#endif