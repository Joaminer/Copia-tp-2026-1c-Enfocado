#include <utils/protocolo.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include "utils/sockets.h"
#include <operaciones_memoria.h>
int tamanio_pagina;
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
            case PEDIDO_TAM_PAGINA:{
                // Suponiendo que hay una variable global 'tamanio_pagina' cargada de tu config
                send(socket_cliente, &tamanio_pagina, sizeof(int), 0);
                break;
            }
            case LECTURA_MEMORIA: {
                uint32_t pid_leer, total_size;
                int cant_accesos;

                // 1. Recibimos la meta-data
                recv(socket_cliente, &pid_leer, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &cant_accesos, sizeof(int), MSG_WAITALL);

                // 2. Reconstruimos la lista de accesos
                t_list* accesos = list_create();
                for (int i = 0; i < cant_accesos; i++) {
                    t_acceso_memoria* acc = malloc(sizeof(t_acceso_memoria));
                    recv(socket_cliente, &(acc->direccion_fisica), sizeof(uint32_t), MSG_WAITALL);
                    recv(socket_cliente, &(acc->tamanio), sizeof(uint32_t), MSG_WAITALL);
                    list_add(accesos, acc);
                }

                log_info(logger, "Pedido de Lectura - PID: %d - Fragmentos: %d", pid_leer, cant_accesos);

                // 3. TODO: Leer de la memoria física real.
                // Por ahora, creamos un string falso para ver si el viaje de vuelta funciona
                char* buffer_datos = malloc(total_size);
                memset(buffer_datos, 'A', total_size); // Llenamos de letras 'A' para probar

                // 4. Se lo mandamos de vuelta al Scheduler
                enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
                send(socket_cliente, buffer_datos, total_size, 0);

                // 5. Limpiamos la casa
                list_destroy_and_destroy_elements(accesos, free);
                free(buffer_datos);
                break;
            }
            case ESCRITURA_MEMORIA: {
                uint32_t pid_escribir, total_size;
                int cant_accesos;

                recv(socket_cliente, &pid_escribir, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &cant_accesos, sizeof(int), MSG_WAITALL);

                // Reconstruimos la lista
                t_list* accesos = list_create();
                for (int i = 0; i < cant_accesos; i++) {
                    t_acceso_memoria* acc = malloc(sizeof(t_acceso_memoria));
                    recv(socket_cliente, &(acc->direccion_fisica), sizeof(uint32_t), MSG_WAITALL);
                    recv(socket_cliente, &(acc->tamanio), sizeof(uint32_t), MSG_WAITALL);
                    list_add(accesos, acc);
                }

                // Recibimos los datos
                void* buffer_datos = malloc(total_size);
                recv(socket_cliente, buffer_datos, total_size, MSG_WAITALL);

                log_info(logger, "Pedido de Escritura - PID: %d - Fragmentos: %d", pid_escribir, cant_accesos);

                // TODO: Acá iría la lógica real de escritura en el espacio de usuario físico de la RAM
                // (Haciendo memcpy usando las direcciones físicas de la lista)

                // Confirmamos al Scheduler que terminamos
                enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);

                list_destroy_and_destroy_elements(accesos, free);
                free(buffer_datos);
                break;
            }
            case PEDIDO_MARCO: {
                uint32_t pid_pedido;
                int pagina_pedida;
                
                recv(socket_cliente, &pid_pedido, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pagina_pedida, sizeof(int), MSG_WAITALL);

                log_info(logger, "Acceso a Tabla de Páginas: PID %d - Página: %d", pid_pedido, pagina_pedida);

                // TODO: En el Checkpoint 3 acá buscar en el diccionario de tablas de páginas.
                // Por ahora, simulamos que el Marco Físico es igual a la Página Lógica.
                int marco_simulado = pagina_pedida;

                enviar_codigo_operacion(socket_cliente, RESPUESTA_MARCO);
                send(socket_cliente, &marco_simulado, sizeof(int), 0);
                break;
            }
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
    tamanio_pagina = config_get_int_value(config, "TAM_PAGINA");
    log_info(logger, "Tamaño de página configurado: %d", tamanio_pagina);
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