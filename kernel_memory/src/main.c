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

    while (1) { 
        int codigo_operacion = recibir_operacion(socket_cliente);

        if (codigo_operacion == -1) {
            log_warning(logger, "Un cliente se desconectó del Kernel Memory.");
            break; 
        }

        switch (codigo_operacion) {
            case HANDSHAKE_CPU_MEMORIA:
                log_info(logger, "¡Se conectó una CPU al Kernel Memory!");
                break;
            case HANDSHAKE_MS_MEMORIA: {
                log_info(logger, "¡Se conectó un Memory Stick!");
                int tam_memoria;
                recv(socket_cliente, &tam_memoria, sizeof(int), MSG_WAITALL);
                log_info(logger, "El Memory Stick tiene un tamaño de: %d bytes", tam_memoria);
                break;
            }
            case HANDSHAKE_SWAP_MEMORIA:
                log_info(logger, "¡Se conectó el módulo Swap al Kernel Memory!");
                break;
            case PEDIDO_INSTRUCCION: {
                log_info(logger, " Nuevo Pedido de Instruccion");
                uint32_t pc;
                uint32_t pid;
                // IMPORTANTE: leer (drenar) el op_code que manda la CPU antes, si es que la CPU lo está mandando.
                //en el código actual la CPU solo manda pid y pc, así que esto está bien:
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pc, sizeof(uint32_t), MSG_WAITALL);
                
                char path_archivo[128];
                // FIX TEMPORAL: Apuntamos directamente al archivo real subiendo un nivel de directorio
                sprintf(path_archivo, "../scripts/proceso_1.txt"); 
                
                obtener_y_enviar_instruccion(socket_cliente, pid, path_archivo, pc, logger);
                break;
            }
            case CREAR_PROCESO: {
                log_info(logger, "Nuevo proceso Creado!");

                // 1. Drenamos el tamaño total del buffer que manda el protocolo
                uint32_t tam_buffer;
                recv(socket_cliente, &tam_buffer, sizeof(uint32_t), MSG_WAITALL);

                // 2. Leemos el PID
                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

                // 3. Leemos el tamaño del path
                uint32_t tam_path;
                recv(socket_cliente, &tam_path, sizeof(uint32_t), MSG_WAITALL);

                // 4. Leemos el string del path
                char* path_script = malloc(tam_path);
                recv(socket_cliente, path_script, tam_path, MSG_WAITALL);

                crear_proceso(socket_cliente, pid, logger);

                free(path_script);
                break;
            }
            case LECTURA_MEMORIA: {
                log_info(logger, "¡Consulta de lectura de memoria");
                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                leer_memoria(socket_cliente, pid, logger);
                break;
            }
            case ESCRITURA_MEMORIA: {
                log_info(logger, "¡Consulta de escritura de memoria!");
                uint32_t pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                escribir_memoria(socket_cliente, pid, logger);
                break;
            }
        }
    } // ESTA ES LA LLAVE DEL WHILE QUE FALTABA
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
    atender_clientes_multihilo(servidor, logger, NULL, manejar_cliente_memoria);
    config_destroy(config);
    return 0;
}