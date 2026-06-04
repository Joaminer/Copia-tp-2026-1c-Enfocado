#include "../include/globales_memoria.h"
#include "../include/comunicacion_memoria.h"
#include <stdlib.h>
#include <stdio.h>
#include "../../utils/src/utils/sockets.h"

// Instanciación de variables globales
uint32_t segment_max_size = 0;
t_dictionary* diccionario_contextos = NULL;
t_list* memory_sticks_conectados = NULL;
uint32_t memoria_total_disponible = 0;
int contador_ms = 0;
t_dictionary* diccionario_rutas = NULL;
char* basepath_scripts = NULL;

t_list* mapa_memoria = NULL;
char* algoritmo_asignacion = NULL;

int buscar_indice_bloque_libre(uint32_t tamanio_buscado);

void imprimir_estado_memoria(t_list* lista_bloques, t_log* logger) {
    log_info(logger, "--- ESTADO ACTUAL DE LA MEMORIA ---");
    for(int i = 0; i < list_size(lista_bloques); i++) {
        t_bloque* b = list_get(lista_bloques, i);
        char* estado = b->esta_libre ? "LIBRE" : "OCUPADO";
        log_info(logger, "[Bloque %d] Base: %d | Tamaño: %d | Estado: %s", 
                 i, b->base, b->tamanio, estado);
    }
    log_info(logger, "-----------------------------------");
}


int main(int argc, char* argv[]) {
    if (argc < 2) {
        printf("Uso: ./bin/kernel_memory [Archivo Config]\n");
        return EXIT_FAILURE;
    }

    t_log *logger = log_create("kernel_memory.log", "KERNEL_MEMORY", true, LOG_LEVEL_INFO);
    t_config *config = config_create(argv[1]);

    if (config == NULL) {
        log_error(logger, "No se encontro el archivo de configuracion");
        return EXIT_FAILURE;
    }

    segment_max_size = config_get_int_value(config, "SEGMENT_MAX_SIZE");
    basepath_scripts = config_get_string_value(config, "SCRIPTS_BASEPATH");
    char *puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");
    algoritmo_asignacion = config_get_string_value(config, "ALLOCATION_STRATEGY");

    diccionario_contextos = dictionary_create();
    memory_sticks_conectados = list_create();
    diccionario_rutas = dictionary_create();
    mapa_memoria = list_create();


    int servidor = iniciar_servidor(NULL, puerto_escucha, logger);
    atender_clientes_multihilo(servidor, logger, NULL, manejar_cliente_memoria);
    
    return 0;
}