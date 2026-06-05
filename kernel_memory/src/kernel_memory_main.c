// #include "../include/globales_memoria.h"
// #include "../include/comunicacion_memoria.h"
// #include <stdlib.h>
// #include <stdio.h>
// #include "../../utils/src/utils/sockets.h"

// // Instanciación real de las variables globales
// uint32_t segment_max_size = 0;
// t_dictionary* diccionario_contextos = NULL;
// t_list* memory_sticks_conectados = NULL;
// uint32_t memoria_total_disponible = 0;
// int contador_ms = 0;
// t_dictionary* diccionario_rutas = NULL;
// char* basepath_scripts = NULL;
// /*
//  * Punto de entrada principal para el módulo Kernel Memory.
//  * Inicializa las estructuras globales y levanta el servidor de red.
//  */
// int main(int argc, char* argv[]) {

//     if (argc < 2) {
//         printf("Uso: ./bin/kernel_memory [Archivo Config]\n");
//         return EXIT_FAILURE;
//     }

//     t_log *logger = log_create("kernel_memory.log", "KERNEL_MEMORY", true, LOG_LEVEL_INFO);
//     t_config *config = config_create(argv[1]);

//     if (config == NULL) {
//         log_error(logger, "No se encontro el archivo de configuracion");
//         log_destroy(logger);
//         return EXIT_FAILURE;
//     }

//     // Configuración inicial leída del archivo .config
//     segment_max_size = config_get_int_value(config, "SEGMENT_MAX_SIZE");
//     log_info(logger, "Tamaño máximo de segmento configurado: %d", segment_max_size);
    
//     basepath_scripts = config_get_string_value(config, "SCRIPTS_BASEPATH");
//     char *puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");

//     // Inicialización de las estructuras de administración dinámica
//     diccionario_contextos = dictionary_create();
//     memory_sticks_conectados = list_create();
//     diccionario_rutas = dictionary_create();
//     // Inicia el servidor de escucha para atender a CPU y Scheduler
//     int servidor = iniciar_servidor(NULL, puerto_escucha, logger);
//     if (servidor == -1) {
//         log_error(logger, "Fallo al iniciar el servidor (¿Puerto ocupado?). Cerrando módulo.");
//         config_destroy(config);
//         log_destroy(logger);
//         return EXIT_FAILURE;
//     }

//     // Delega el flujo de ejecución al gestor de conexiones multihilo
//     atender_clientes_multihilo(servidor, logger, NULL, manejar_cliente_memoria);
    
//     config_destroy(config);
//     return 0;
// }