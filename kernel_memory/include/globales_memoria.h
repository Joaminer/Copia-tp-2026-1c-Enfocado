#ifndef GLOBALES_MEMORIA_H
#define GLOBALES_MEMORIA_H

#include <stdint.h>
#include <commons/log.h>
#include <commons/config.h>
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>
#include "../../utils/src/utils/protocolo.h"
#include <commons/bitarray.h>
// Representa un bloque de memoria (Hoyo o Segmento ocupado)
typedef struct {
    uint32_t base;
    uint32_t tamanio;
    bool esta_libre;
    uint32_t pid;        // 0 si está libre
    int id_segmento;     // -1 si está libre
} t_bloque;

// Representa el hardware físico (Memory Stick)
typedef struct {
    int id;
    int socket;
    uint32_t tamanio;
    uint32_t base_fisica;
    uint32_t limite_fisico;
} t_memory_stick_info;

<<<<<<< HEAD
extern uint32_t segment_max_size; //Antes era "extern int tamanio_pagina;" pero no estaba bien!
=======
extern uint32_t segment_max_size;
>>>>>>> feature/fase2-swap
extern t_dictionary* diccionario_contextos;
extern t_list* memory_sticks_conectados;
extern uint32_t memoria_total_disponible;
extern int contador_ms;
extern t_dictionary* diccionario_rutas;
extern char* basepath_scripts;
<<<<<<< HEAD
=======

// --- ADMINISTRACIÓN DINÁMICA ---
extern t_list* mapa_memoria;       // La lista de t_bloque
extern char* algoritmo_asignacion; // "BEST" o "WORST"

extern t_bitarray* bitmap_swap;
extern int tam_bloque_swap;

extern int socket_swap;
>>>>>>> feature/fase2-swap
#endif