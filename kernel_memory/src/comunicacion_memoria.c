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
            case HANDSHAKE_CPU_MEMORIA:
                send(socket_cliente, &segment_max_size, sizeof(uint32_t), 0);
                break;
            case HANDSHAKE_MS_MEMORIA: 
                registrar_memory_stick(socket_cliente, logger);
                break;
            case PEDIDO_INSTRUCCION: {
                uint32_t pid, pc;
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pc, sizeof(uint32_t), MSG_WAITALL);
                char pid_str[15]; sprintf(pid_str, "%d", pid);
                char* path = dictionary_get(diccionario_rutas, pid_str);
                char ruta_completa[512];
                sprintf(ruta_completa, "%s/%s", basepath_scripts, path);
                obtener_y_enviar_instruccion(socket_cliente, pid, ruta_completa, pc, logger);
                break;
            }
            case CREAR_PROCESO: {
                uint32_t tam_buf, pid, tam_path;
                recv(socket_cliente, &tam_buf, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &tam_path, sizeof(uint32_t), MSG_WAITALL);
                char* path = malloc(tam_path + 1);
                recv(socket_cliente, path, tam_path, MSG_WAITALL);
                path[tam_path] = '\0';
                char pid_str[15]; sprintf(pid_str, "%d", pid);
                dictionary_put(diccionario_rutas, pid_str, strdup(path));
                crear_proceso_en_memoria(socket_cliente, pid, logger);
                free(path);
                break;
            }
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
        }
    } 
    return NULL;
}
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
                // Le mandamos el tamaño máximo de segmento para la MMU de la CPU
                send(socket_cliente, &segment_max_size, sizeof(uint32_t), 0);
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
                    log_error(logger, "No se encontró el script para el PID %d", pid);
                    break;
                }

                // Armamos la ruta completa usando el basepath del config
                char ruta_completa[512];
                if (basepath_scripts[strlen(basepath_scripts)-1] == '/') {
                     sprintf(ruta_completa, "%s%s", basepath_scripts, path_archivo);
                } else {
                     sprintf(ruta_completa, "%s/%s", basepath_scripts, path_archivo);
                }
                
                obtener_y_enviar_instruccion(socket_cliente, pid, ruta_completa, pc, logger);
                break;
            }
            
            case CREAR_PROCESO: {
                uint32_t tam_buffer, pid, tam_path;
                
                recv(socket_cliente, &tam_buffer, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
                recv(socket_cliente, &tam_path, sizeof(uint32_t), MSG_WAITALL);

                char* path_script = malloc(tam_path + 1);
                recv(socket_cliente, path_script, tam_path, MSG_WAITALL);
                path_script[tam_path] = '\0'; 

                // Guardamos la ruta del script para este PID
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

            // --- ESTOS SON LOS CASOS QUE FALTABAN PARA SEGMENTACIÓN ---
            case CREACION_SEGMENTO:
                procesar_creacion_segmento(socket_cliente, logger);
                break;

            case ELIMINACION_SEGMENTO:
                procesar_eliminacion_segmento(socket_cliente, logger);
                break;
            // ---------------------------------------------------------
                
            case LECTURA_MEMORIA:
                procesar_lectura_memoria(socket_cliente, logger);
                break;
                
            case ESCRITURA_MEMORIA:
                procesar_escritura_memoria(socket_cliente, logger);
                break;
                
            case PEDIDO_MARCO: 
                procesar_pedido_marco(socket_cliente, logger);
                break;

            default:
                log_warning(logger, "Operación desconocida: %d", codigo_operacion);
                break;
        }
    } 
    return NULL;
}