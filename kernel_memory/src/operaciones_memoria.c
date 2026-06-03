#include "../include/operaciones_memoria.h"
#include "../include/globales_memoria.h"
#include "../../utils/src/utils/sockets.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// =====================================================================
//                 LÓGICA DE ALGORITMOS (BEST / WORST FIT)
// =====================================================================

/*
 * Busca un bloque libre en el mapa de memoria según el algoritmo 
 * configurado (BEST o WORST). Retorna el índice en la lista.
 */
static int buscar_indice_bloque_libre(uint32_t tamanio_buscado) {
    int indice_elegido = -1;
    uint32_t diferencia_extrema; 
    
    // algoritmo_asignacion es un string global ("BEST" o "WORST")
    bool es_best_fit = (strcmp(algoritmo_asignacion, "BEST") == 0);
    diferencia_extrema = es_best_fit ? UINT32_MAX : 0;

    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);
        
        if (b->esta_libre && b->tamanio >= tamanio_buscado) {
            uint32_t diferencia_actual = b->tamanio - tamanio_buscado;
            
            if (es_best_fit) {
                if (diferencia_actual < diferencia_extrema) {
                    diferencia_extrema = diferencia_actual;
                    indice_elegido = i;
                }
            } else { // WORST FIT
                if (diferencia_actual >= diferencia_extrema) {
                    diferencia_extrema = diferencia_actual;
                    indice_elegido = i;
                }
            }
        }
    }
    return indice_elegido;
}

// =====================================================================
//                 GESTIÓN DE SEGMENTOS (MEM_ALLOC / MEM_FREE)
// =====================================================================

void procesar_creacion_segmento(int socket_cliente, t_log* logger) {
    uint32_t pid, id_seg, tam_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &tam_seg, sizeof(uint32_t), MSG_WAITALL);

    int indice = buscar_indice_bloque_libre(tam_seg);

    if (indice == -1) {
        log_error(logger, "## PID: %d - Out of Memory al intentar crear Segmento %d", pid, id_seg);
        enviar_codigo_operacion(socket_cliente, ERROR_OUT_OF_MEMORY);
        return;
    }

    t_bloque* bloque_libre = list_get(mapa_memoria, indice);

    // SPLIT: Si sobra espacio, creamos un hueco nuevo
    if (bloque_libre->tamanio > tam_seg) {
        t_bloque* nuevo_hueco = malloc(sizeof(t_bloque));
        nuevo_hueco->base = bloque_libre->base + tam_seg;
        nuevo_hueco->tamanio = bloque_libre->tamanio - tam_seg;
        nuevo_hueco->esta_libre = true;
        nuevo_hueco->pid = 0;
        nuevo_hueco->id_segmento = -1;
        list_add_in_index(mapa_memoria, indice + 1, nuevo_hueco);
    }

    bloque_libre->tamanio = tam_seg;
    bloque_libre->esta_libre = false;
    bloque_libre->pid = pid;
    bloque_libre->id_segmento = id_seg;

    // Actualizamos la tabla de segmentos del proceso (PCB en KM)
    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);
    
    t_segmento* nuevo_seg = malloc(sizeof(t_segmento));
    nuevo_seg->id_segmento = id_seg;
    nuevo_seg->base_fisica = bloque_libre->base;
    nuevo_seg->tamanio = tam_seg;
    list_add(ctx->tabla_segmentos, nuevo_seg);

    log_info(logger, "## PID: %d - Segmento %d Creado en Base: %d - Tamaño: %d", pid, id_seg, nuevo_seg->base_fisica, tam_seg);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void procesar_eliminacion_segmento(int socket_cliente, t_log* logger) {
    uint32_t pid;
    int id_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(int), MSG_WAITALL);

    // 1. Eliminar de la tabla de segmentos del PCB
    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);
    
    for(int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* s = list_get(ctx->tabla_segmentos, i);
        if(s->id_segmento == id_seg) {
            free(list_remove(ctx->tabla_segmentos, i));
            break;
        }
    }

    // 2. Liberar en el mapa global y hacer MERGE (Coalescencia)
    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);
        if (!b->esta_libre && b->pid == pid && b->id_segmento == id_seg) {
            b->esta_libre = true;
            b->pid = 0; b->id_segmento = -1;

            // Unir con el siguiente si está libre
            if (i + 1 < list_size(mapa_memoria)) {
                t_bloque* sig = list_get(mapa_memoria, i + 1);
                if (sig->esta_libre) {
                    b->tamanio += sig->tamanio;
                    free(list_remove(mapa_memoria, i + 1));
                }
            }
            // Unir con el anterior si está libre
            if (i - 1 >= 0) {
                t_bloque* ant = list_get(mapa_memoria, i - 1);
                if (ant->esta_libre) {
                    ant->tamanio += b->tamanio;
                    free(list_remove(mapa_memoria, i));
                }
            }
            break;
        }
    }
    log_info(logger, "## PID: %d - Segmento %d Eliminado", pid, id_seg);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

// =====================================================================
//                 OPERACIONES DE RED Y HARDWARE
// =====================================================================

void registrar_memory_stick(int socket_cliente, t_log* logger) {
    int tam_memoria;
    recv(socket_cliente, &tam_memoria, sizeof(int), MSG_WAITALL);
    
    t_memory_stick_info* ms = malloc(sizeof(t_memory_stick_info));
    ms->id = contador_ms++;
    ms->socket = socket_cliente;
    ms->tamanio = tam_memoria;
    ms->base_fisica = memoria_total_disponible;
    ms->limite_fisico = memoria_total_disponible + tam_memoria - 1;
    
    list_add(memory_sticks_conectados, ms);

    // Nuevo espacio físico entra como Hueco Libre al mapa
    t_bloque* nuevo_hueco = malloc(sizeof(t_bloque));
    nuevo_hueco->base = memoria_total_disponible;
    nuevo_hueco->tamanio = tam_memoria;
    nuevo_hueco->esta_libre = true;
    nuevo_hueco->pid = 0;
    nuevo_hueco->id_segmento = -1;
    list_add(mapa_memoria, nuevo_hueco);

    memoria_total_disponible += tam_memoria;
    log_info(logger, "## Memory Stick Conectada. RAM Total: %d", memoria_total_disponible);
}

void crear_proceso_en_memoria(int socket_cliente, uint32_t pid, t_log* logger) {
    t_contexto_ejecucion* contexto = malloc(sizeof(t_contexto_ejecucion));
    contexto->pid = pid;
    contexto->tabla_segmentos = list_create();
    contexto->registros_cpu.AX = 0; contexto->registros_cpu.BX = 0;
    contexto->registros_cpu.CX = 0; contexto->registros_cpu.DX = 0;

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    dictionary_put(diccionario_contextos, pid_key, contexto);

    log_info(logger, "## PID: %d - Estructuras creadas", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void procesar_pedido_marco(int socket_cliente, t_log* logger) {
    uint32_t pid; int id_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(int), MSG_WAITALL);
    
    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    int base_fisica = -1;
    if (ctx != NULL) {
        for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
            t_segmento* seg = list_get(ctx->tabla_segmentos, i);
            if (seg->id_segmento == id_seg) {
                base_fisica = seg->base_fisica;
                break;
            }
        }
    }
    enviar_codigo_operacion(socket_cliente, RESPUESTA_MARCO);
    send(socket_cliente, &base_fisica, sizeof(int), 0);
}

void procesar_lectura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid, total_size; int cant_acc;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_acc, sizeof(int), MSG_WAITALL);

    // IMPORTANTE: Drenar los accesos del socket para no desincronizar
    for (int i = 0; i < cant_acc; i++) {
        uint32_t dir, tam;
        recv(socket_cliente, &dir, sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &tam, sizeof(uint32_t), MSG_WAITALL);
    }

    void* buffer = malloc(total_size);
    memset(buffer, 'A', total_size); // MOCK
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, buffer, total_size, 0);
    free(buffer);
}

void procesar_escritura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid, total_size; int cant_acc;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_acc, sizeof(int), MSG_WAITALL);

    for (int i = 0; i < cant_acc; i++) {
        uint32_t dir, tam;
        recv(socket_cliente, &dir, sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &tam, sizeof(uint32_t), MSG_WAITALL);
    }

    void* buffer = malloc(total_size);
    recv(socket_cliente, buffer, total_size, MSG_WAITALL); // Recibimos la data real
    
    log_info(logger, "## PID: %d - Escritura de %d bytes procesada", pid, total_size);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    free(buffer);
}

void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path, uint32_t pc, t_log* logger) {
    FILE* f = fopen(path, "r");
    if (f == NULL) return;
    char linea[128]; uint32_t actual = 0;
    while (fgets(linea, sizeof(linea), f) != NULL) {
        if (actual == pc) {
            linea[strcspn(linea, "\n")] = '\0';
            enviar_instruccion(socket_cliente, linea);
            break;
        }
        actual++;
    }
    fclose(f);
}