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
                log_info(logger, "Nuevo Pedido de Instruccion");
                uint32_t pc, pid;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pc, sizeof(uint32_t), MSG_WAITALL);
                
                // FIXME Temporal: El path debería provenir del contexto del proceso, no hardcodeado.
                char path_archivo[128];
                sprintf(path_archivo, "../scripts/proceso_1.txt"); 
                
                obtener_y_enviar_instruccion(socket_cliente, pid, path_archivo, pc, logger);
                break;
            }
            
            case CREAR_PROCESO: {
                log_info(logger, "Nuevo proceso Creado!");
                uint32_t tam_buffer, pid, tam_path;
                
                recv(socket_cliente, &tam_buffer, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &tam_path, sizeof(uint32_t), MSG_WAITALL);

                char* path_script = malloc(tam_path);
                recv(socket_cliente, path_script, tam_path, MSG_WAITALL);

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