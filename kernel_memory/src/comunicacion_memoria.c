#include "../include/comunicacion_memoria.h"
#include "../include/globales_memoria.h"
#include "../include/operaciones_memoria.h"
#include "../../utils/src/utils/sockets.h"
#include <stdlib.h>
#include <string.h>

/*
 * Atiende y enruta cada petición de red que ingresa al Kernel Memory.
 * Actúa como un dispatcher centralizado evaluando el código de operación.
 */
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
                
            case HANDSHAKE_MS_MEMORIA: 
                registrar_memory_stick(socket_cliente, logger);
                break;

            case HANDSHAKE_SWAP_MEMORIA:
                log_info(logger, "¡Se conectó el módulo Swap al Kernel Memory!");
                break;
                
            case PEDIDO_INSTRUCCION: {
                uint32_t pid, pc;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pc, sizeof(uint32_t), MSG_WAITALL);

                char pid_str[15];
                sprintf(pid_str, "%d", pid);
                char* path_archivo = dictionary_get(diccionario_rutas, pid_str);

                if (path_archivo == NULL) {
                    log_error(logger, "No se encontro el script para el PID %d", pid);
                    break;
                }

                // 1. Extraemos SOLO el nombre del archivo (magia de punteros)
                // Si el string es "../scripts/proceso_1.txt", buscamos la última '/'
                char* solo_nombre = strrchr(path_archivo, '/');
                if (solo_nombre != NULL) {
                    solo_nombre++; // Avanzamos 1 posición para saltar la '/'
                } else {
                    solo_nombre = path_archivo; // Si era "hijo.txt", ya es solo el nombre
                }

                // 2. Armamos la ruta absoluta infalible
                char ruta_real[512];
                sprintf(ruta_real, "%s/%s", basepath_scripts, solo_nombre);

                // 3. Mandamos a leer el archivo con la ruta perfecta
                obtener_y_enviar_instruccion(socket_cliente, pid, ruta_real, pc, logger);
                break;
            }
            
            case CREAR_PROCESO: {
                log_info(logger, "Nuevo proceso Creado!");
                uint32_t tam_buffer, pid, tam_path;
                
                recv(socket_cliente, &tam_buffer, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &tam_path, sizeof(uint32_t), MSG_WAITALL);

                char* path_script = malloc(tam_path + 1);
                recv(socket_cliente, path_script, tam_path, MSG_WAITALL);
                path_script[tam_path] = '\0'; 

                // FIX: NUEVO DICCIONARIO para guardar la ruta
                char pid_str[15];
                sprintf(pid_str, "%d", pid);
                dictionary_put(diccionario_rutas, pid_str, strdup(path_script));

                crear_proceso_en_memoria(socket_cliente, pid, logger);
                free(path_script);
                break;
            }
            
            case PEDIDO_TAM_PAGINA:
                send(socket_cliente, &tamanio_pagina, sizeof(int), 0);
                break;
                
            case LECTURA_MEMORIA:
                procesar_lectura_memoria(socket_cliente, logger);
                break;
                
            case ESCRITURA_MEMORIA:
                procesar_escritura_memoria(socket_cliente, logger);
                break;
                
            case PEDIDO_MARCO: 
                procesar_pedido_marco(socket_cliente, logger);
                break;
        }
    } 
    return NULL;
}