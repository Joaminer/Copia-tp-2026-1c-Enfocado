#include "../include/globales_memoria.h"
#include "../include/comunicacion_memoria.h"
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include "../../utils/src/utils/sockets.h"
#include "../include/globales_memoria.h"

t_bitarray* bitmap_swap = NULL;
int tam_bloque_swap = 0;
// Instanciación de variables globales
uint32_t segment_max_size = 0;
t_dictionary* diccionario_contextos = NULL;
t_list* memory_sticks_conectados = NULL;
uint32_t memoria_total_disponible = 0;
int contador_ms = 0;
t_dictionary* diccionario_rutas = NULL;
char* basepath_scripts = NULL;

// Variables globales TUYAS (Equipo 1)
t_list* mapa_memoria = NULL;
char* algoritmo_asignacion = NULL;
int socket_swap = -1;
int socket_ks_alertas = -1; // Socket del canal de alertas hacia el Kernel Scheduler
bool memoria_corrupta_notificada = false; // Para no emitir MEMORIA_CORRUPTA más de una vez
int instruction_delay = 0;
int compaction_delay = 0;
pthread_mutex_t m_memoria;
// Funcion temporal para testeo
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

/*
 * Punto de entrada principal para el módulo Kernel Memory.
 * Inicializa las estructuras globales y levanta el servidor de red.
 */
int main(int argc, char* argv[]) {
    // Ignoramos SIGPIPE para que un send() a un Memory Stick caído no mate a Kernel Memory
    signal(SIGPIPE, SIG_IGN);

    if (argc < 2) {
        printf("Uso: ./bin/kernel_memory [Archivo Config]\n");
        return EXIT_FAILURE;
    }

    t_log *logger = log_create("kernel_memory.log", "KERNEL_MEMORY", true, LOG_LEVEL_INFO);
    t_config *config = config_create(argv[1]);

    if (config == NULL) {
        log_error(logger, "No se encontro el archivo de configuracion");
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Configuración inicial leída del archivo .config
    segment_max_size = config_get_int_value(config, "SEGMENT_MAX_SIZE");
    log_info(logger, "Tamaño máximo de segmento configurado: %d", segment_max_size);
    
    basepath_scripts = config_get_string_value(config, "SCRIPTS_BASEPATH");
    char *puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");
    
    // TUYO (Equipo 1)
    algoritmo_asignacion = config_get_string_value(config, "ALLOCATION_STRATEGY"); 
    instruction_delay = config_get_int_value(config, "INSTRUCTION_DELAY");
    compaction_delay = config_get_int_value(config, "COMPACTION_DELAY");

    // Inicialización de las estructuras de administración dinámica
    diccionario_contextos = dictionary_create();
    memory_sticks_conectados = list_create();
    diccionario_rutas = dictionary_create();
    
    // TUYO (Equipo 1)
    mapa_memoria = list_create();
    pthread_mutex_init(&m_memoria, NULL);

    // Inicia el servidor de escucha para atender a CPU y Scheduler (Mejora del Equipo 2)
    int servidor = iniciar_servidor(NULL, puerto_escucha, logger);
    if (servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor (¿Puerto ocupado?). Cerrando módulo.");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Delega el flujo de ejecución al gestor de conexiones multihilo
    atender_clientes_multihilo(servidor, logger, NULL, manejar_cliente_memoria);
    
    // Limpieza al salir (Mejora del Equipo 2)
    config_destroy(config);
    log_destroy(logger);
    return 0;
}