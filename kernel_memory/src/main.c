#include <utils/protocolo.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include "utils/sockets.h"
#include <operaciones_memoria.h>

void* manejar_cliente_memoria(void* arg) {
    t_args_cliente* args = (t_args_cliente*)arg;
    int socket_cliente = args->socket_cliente;
    t_log* logger = args->logger;
    free(args); 

    // AGREGAMOS EL BUCLE INFINITO
    while (1) { 
        int codigo_operacion = recibir_operacion(socket_cliente);

        // Si recibir_operacion devuelve -1, el cliente se desconectó
        if (codigo_operacion == -1) {
            log_warning(logger, "Un cliente se desconectó del Kernel Memory.");
            break; // Rompemos el while para terminar el hilo
        }

        switch (codigo_operacion) {
            case HANDSHAKE_CPU_MEMORIA:
                log_info(logger, "¡Se conectó una CPU al Kernel Memory!");
                
                //  TEST DE INSTRUCCIÓN 
                log_info(logger, "Enviando ráfaga de instrucciones...");
                enviar_instruccion(socket_cliente, "SET AX 10");
                enviar_instruccion(socket_cliente, "SUM AX BX");
                enviar_instruccion(socket_cliente, "EXIT");
                break;
            case HANDSHAKE_MS_MEMORIA:
                log_info(logger, "¡Se conectó un Memory Stick!");
                int tam_memoria;
                recv(socket_cliente, &tam_memoria, sizeof(int), MSG_WAITALL);
                log_info(logger, "El Memory Stick tiene un tamaño de: %d bytes", tam_memoria);
                break;
            case HANDSHAKE_SWAP_MEMORIA:
                log_info(logger, "¡Se conectó el módulo Swap al Kernel Memory!");
                break;
           case PEDIDO_INSTRUCCION:
                // CPU -> Para el fetch
                log_info(logger, "¡Nuevo Pedido de Instruccion");
                
                
                uint32_t pc;
                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pc, sizeof(uint32_t), MSG_WAITALL);
                // 2. Construimos la ruta dinámica del archivo (Ej: "scripts/proceso_1.txt")
                // (Nota: "scripts/" debería venir de tu config_get_string_value(config, "SCRIPTS_BASEPATH"))
                char path_archivo[1];
                sprintf(path_archivo, "scripts/proceso_%d.txt", pid);
                obtener_y_enviar_instruccion(socket_cliente, pid, path_archivo, pc, logger);

                break;
           case CREAR_PROCESO:
                // Planificador avisa que se creo un PID
                log_info(logger, "¡Nuevo proceso Creado!");

                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                crear_proceso(socket_cliente, pid, logger);

                break;
           case PEDIDO_ESPACIO_LIBRE:
                // Planificador pregunta cuanta memoria hay libre
                // para esta entrega es un int grande random
                log_info(logger, "¡Consulta de espacio libre!");
                
                espacio_libre(socket_cliente, logger);
                break;
           case LECTURA_MEMORIA:
                // Peticion lectura de datos
                // En esta entrega no se hace nada y se devuelve OK.

                log_info(logger, "¡Consulta de lectura de memoria");
                
                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                leer_memoria(socket_cliente, pid, logger);
                break;
           case ESCRITURA_MEMORIA:
                // Peticion de escritura de datos
                // En esta entrega no se hace nada y se devuelve OK.
                log_info(logger, "¡Consulta de escritura de memoria!");

                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                escribir_memoria(socket_cliente, pid, logger);
                break;
            default:
                log_warning(logger, "Operación desconocida en Kernel Memory. Código: %d", codigo_operacion);
                break;
        }
    }
    return NULL;
}




int main(int argc, char* argv[]) {
    // 1. Validamos que nos pasen el archivo por parámetro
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

    // 2. Leemos el puerto desde el archivo
    char *puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");

    // 3. Levantamos el server pasándole NULL a la IP para que escuche en todas las interfaces locales
    int servidor = iniciar_servidor(NULL, puerto_escucha, logger);
    if (servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor (¿Puerto ocupado?). Cerrando módulo.");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    // 4. Usamos el nuevo cerebro de memoria
    atender_clientes_multihilo(servidor, logger, manejar_cliente_memoria);

    config_destroy(config);
    return 0;
}