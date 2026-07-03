#ifndef GLOBALES_MEMORIA_H
#define GLOBALES_MEMORIA_H

#include <stdint.h>
#include <commons/log.h>
#include <commons/config.h>
#include <commons/bitarray.h>
#include <commons/collections/list.h>
#include <commons/collections/dictionary.h>

#include "../../utils/src/utils/protocolo.h"

//Bloque de Memoria (Segmento ocupado)
typedef struct {
    uint32_t base;
    uint32_t tamanio;
    bool esta_libre;
    uint32_t pid;        // 0 si está libre
    int id_segmento;     // -1 si está libre
} t_bloque;

//RAM (Memory Stick)
typedef struct {
    int id;
    int socket;
    uint32_t tamanio;
    uint32_t base_fisica;
    uint32_t limite_fisico;
} t_memory_stick_info;

extern uint32_t segment_max_size;
extern t_dictionary* diccionario_contextos;
extern t_list* memory_sticks_conectados;
extern uint32_t memoria_total_disponible;
extern int contador_ms;
extern t_dictionary* diccionario_rutas;
extern char* basepath_scripts;
extern t_list* mapa_memoria;             //Lista de t_bloque
extern char* algoritmo_asignacion;       //"BEST" o "WORST" fit
extern t_bitarray* bitmap_swap;
extern int tam_bloque_swap;
extern int socket_swap;

#endif