#include "../include/comunicacion_memoria.h"
#include "../include/globales_memoria.h"
#include "../include/operaciones_memoria.h"
#include "../../utils/src/utils/sockets.h"
#include <stdlib.h>
#include <string.h>

void* manejar_cliente_memoria(void* arg) {
    t_args_cliente* args = (t_args_cliente*)arg;
    int socket_cliente = args->socket_cliente;
    t_log* logger = args->logger;
    free(args); 

    while (1) { 
        int codigo_operacion = recibir_operacion(socket_cliente);

        if (codigo_operacion == -1) break; 

        switch (codigo_operacion) {
            case RESPUESTA_OK:
                // El hilo principal ataja la confirmación del SWAP y la descarta silenciosamente
                break;
            case HANDSHAKE_CPU_MEMORIA:
                log_info(logger, "¡Se conectó una CPU al Kernel Memory!");
                // Le mandamos el tamaño máximo de segmento para la MMU de la CPU
                send(socket_cliente, &segment_max_size, sizeof(int), 0);
                send(socket_cliente, &segment_max_size, sizeof(uint32_t), 0);
                break;
                
            case HANDSHAKE_MS_MEMORIA: 
                registrar_memory_stick(socket_cliente, logger);
                return NULL;
                break;

            // --- ESTO ARREGLA LOS WARNINGS 5 Y 6 ---
            case HANDSHAKE_KM_OPERACIONES:
                log_info(logger, "¡Scheduler conectado (Puerto Operaciones)!");
                break;
            case HANDSHAKE_KM_ALERTAS:
                log_info(logger, "¡Scheduler conectado (Puerto Alertas)!");
                break;
            // ---------------------------------------

            case HANDSHAKE_SWAP_MEMORIA:
                log_info(logger, "¡Se conectó el módulo SWAP!");
                
                
                socket_swap = socket_cliente; 

                // 1. Recibir de tu SWAP el tamaño de bloque y tamaño total
                recv(socket_cliente, &tam_bloque_swap, sizeof(int), MSG_WAITALL);
                int tam_total_swap;
                recv(socket_cliente, &tam_total_swap, sizeof(int), MSG_WAITALL);
            
                int cant_bloques = tam_total_swap / tam_bloque_swap;
                size_t bytes = cant_bloques / 8;
                if (cant_bloques % 8 != 0) bytes++;
                
                void* puntero = malloc(bytes);
                memset(puntero, 0, bytes);
                bitmap_swap = bitarray_create_with_mode(puntero, bytes, LSB_FIRST);
                return NULL;
                break;
                
            case PEDIDO_INSTRUCCION: {
                uint32_t pid, pc;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pc, sizeof(uint32_t), MSG_WAITALL); 
                
                char pid_str[15]; sprintf(pid_str, "%d", pid);
                char* path_archivo = dictionary_get(diccionario_rutas, pid_str);
                // ...
                if (path_archivo == NULL) break;
                char ruta_completa[512];
                sprintf(ruta_completa, "%s/%s", basepath_scripts, path_archivo);
                obtener_y_enviar_instruccion(socket_cliente, pid, ruta_completa, pc, logger);
                break;
            }

            
            case CREAR_PROCESO: {
                // ---> AGREGAR ESTA LÍNEA PARA DECLARAR LAS VARIABLES <---
                uint32_t tam_buffer, pid, tam_path; 
                
                recv(socket_cliente, &tam_buffer, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &tam_path, sizeof(uint32_t), MSG_WAITALL);
                
                char* path_script = malloc(tam_path + 1);
                recv(socket_cliente, path_script, tam_path, MSG_WAITALL);
                path_script[tam_path] = '\0'; 
                
                char pid_str[15]; 
                sprintf(pid_str, "%d", pid);
                dictionary_put(diccionario_rutas, pid_str, strdup(path_script));
                
                crear_proceso_en_memoria(socket_cliente, pid, logger);
                
                free(path_script);
                break;
            }
            
            case PEDIDO_TAM_PAGINA:
                send(socket_cliente, &segment_max_size, sizeof(uint32_t), 0);
                break;

            case CREACION_SEGMENTO:
                procesar_creacion_segmento(socket_cliente, logger);
                break;

            case ELIMINACION_SEGMENTO:
                procesar_eliminacion_segmento(socket_cliente, logger);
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
            case EJECUTAR_COMPACTACION:
                ejecutar_compactacion(socket_cliente, logger);
                break;
            case PEDIDO_TABLA_SEGMENTOS: 
                enviar_tabla_segmentos(socket_cliente, logger);
                break;
            case DES_SUSPENDER_PROCESO:
                procesar_des_suspension(socket_cliente, logger);
                break;
            
            case FINALIZAR_PROCESO: {
                uint32_t pid_a_finalizar;
                recv(socket_cliente, &pid_a_finalizar, sizeof(uint32_t), MSG_WAITALL);

                char pid_key[20];
                sprintf(pid_key, "%d", pid_a_finalizar);
                t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);
                
                // --- VALIDACIÓN CORREGIDA ---
                if (ctx == NULL) {
                    log_error(logger, "Intento de finalizar PID %d inexistente.", pid_a_finalizar);
                    enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
                    break; // Usamos break en lugar de return para no desconectar al Scheduler
                }
                // ----------------------------

                if (ctx != NULL) {
                    for(int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
                        t_segmento* s = list_get(ctx->tabla_segmentos, i);
                        
                        // 1. Limpieza de RAM (Usando la función unificada de Fase 1)
                        if (s->base_fisica != -1) {
                            liberar_espacio_fisico_memoria(pid_a_finalizar, s->id_segmento, logger);
                        }
                        
                        // 2. Limpieza de SWAP (Poner en 0 los bits del Bitmap administrativo)
                        if (s->bloques_swap != NULL) {
                            for(int j = 0; j < list_size(s->bloques_swap); j++) {
                                int num_bloque = (int)(intptr_t)list_get(s->bloques_swap, j);
                                bitarray_clean_bit(bitmap_swap, num_bloque);
                            }
                            list_destroy(s->bloques_swap);
                        }
                    }
                    list_destroy_and_destroy_elements(ctx->tabla_segmentos, free);
                    dictionary_remove(diccionario_contextos, pid_key);
                    free(ctx);
                }

                log_info(logger, "## PID: %d - Estructuras de memoria liberadas", pid_a_finalizar);
                enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
                break;
            }
            case SUSPENDER_PROCESO:
                procesar_suspension_proceso(socket_cliente, logger);
                break;

            default:
                log_warning(logger, "Operación desconocida: %d", codigo_operacion);
                break;
        }
    } 
    return NULL;
}