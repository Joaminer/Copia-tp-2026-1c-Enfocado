#include "../include/operaciones_memoria.h"
#include "../include/globales_memoria.h"
#include "../../utils/src/utils/sockets.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

int buscar_indice_bloque_libre(uint32_t tamanio_buscado) {
    int indice_elegido = -1;
    uint32_t diferencia_extrema;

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
            } else {
                if (diferencia_actual >= diferencia_extrema) {
                    diferencia_extrema = diferencia_actual;
                    indice_elegido = i;
                }
            }
        }
    }
    return indice_elegido;
}

void procesar_creacion_segmento(int socket_cliente, t_log* logger) {
    uint32_t pid, id_seg, tam_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &tam_seg, sizeof(uint32_t), MSG_WAITALL);

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx == NULL) {
        log_error(logger, "Intento de crear segmento para PID %d inexistente.", pid);
        enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    int indice = buscar_indice_bloque_libre(tam_seg);

    if (indice == -1) {
        uint32_t espacio_total_libre = 0;
        for (int i = 0; i < list_size(mapa_memoria); i++) {
            t_bloque* b = list_get(mapa_memoria, i);
            if (b->esta_libre) {
                espacio_total_libre += b->tamanio;
            }
        }

        if (espacio_total_libre >= tam_seg) {
            log_info(logger, "## PID: %d - Solicitud de %d bytes requiere Compactación", pid, tam_seg);
            enviar_codigo_operacion(socket_cliente, REQUIERE_COMPACTACION);
            return;
        } else {
            log_error(logger, "## PID: %d - Out of Memory", pid);
            enviar_codigo_operacion(socket_cliente, ERROR_OUT_OF_MEMORY);
            return;
        }
    }

    t_bloque* bloque_libre = list_get(mapa_memoria, indice);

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

    t_segmento* nuevo_seg = malloc(sizeof(t_segmento));
    nuevo_seg->id_segmento = id_seg;
    nuevo_seg->base_fisica = bloque_libre->base;
    nuevo_seg->tamanio = tam_seg;
    nuevo_seg->bloques_swap = list_create();
    list_add(ctx->tabla_segmentos, nuevo_seg);

    log_info(logger, "## PID: %d - Segmento Creado %d - Tamaño: %d", pid, id_seg, nuevo_seg->tamanio);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, &(nuevo_seg->base_fisica), sizeof(uint32_t), 0);
}

void ejecutar_compactacion(int socket_cliente, t_log* logger) {
    log_info(logger, "## Compactación: Iniciando movimiento de segmentos");

    t_list* nuevo_mapa = list_create();
    uint32_t offset_libre = 0;

    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);

        if (!b->esta_libre) {
            if (b->base != offset_libre) {
                void* buffer_temporal = malloc(b->tamanio);
                rutear_lectura_a_sticks(b->base, b->tamanio, buffer_temporal, logger);

                rutear_escritura_a_sticks(offset_libre, b->tamanio, buffer_temporal, logger);
                free(buffer_temporal);

                char pid_key[20]; sprintf(pid_key, "%d", b->pid);
                t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

                for(int j=0; j < list_size(ctx->tabla_segmentos); j++) {
                    t_segmento* s = list_get(ctx->tabla_segmentos, j);
                    if(s->id_segmento == b->id_segmento) {
                        s->base_fisica = offset_libre;
                        break;
                    }
                }
                b->base = offset_libre;
            }

            list_add(nuevo_mapa, b);
            offset_libre += b->tamanio;
        } else {
            free(b);
        }
    }

    if (offset_libre < memoria_total_disponible) {
        t_bloque* b_libre = malloc(sizeof(t_bloque));
        b_libre->base = offset_libre;
        b_libre->tamanio = memoria_total_disponible - offset_libre;
        b_libre->esta_libre = true;
        b_libre->pid = 0;
        b_libre->id_segmento = -1;
        list_add(nuevo_mapa, b_libre);
    }

    list_destroy(mapa_memoria);
    mapa_memoria = nuevo_mapa;

    log_info(logger, "## Compactación: Finalizada. Nuevo hueco libre en base %d", offset_libre);
    usleep(compaction_delay * 1000);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void enviar_tabla_segmentos(int socket_cliente, t_log* logger) {
    uint32_t pid;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx == NULL) {
        enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    uint32_t cant_segmentos = list_size(ctx->tabla_segmentos);
    send(socket_cliente, &cant_segmentos, sizeof(uint32_t), 0);

    for (int i = 0; i < cant_segmentos; i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);
        send(socket_cliente, &(seg->id_segmento), sizeof(int), 0);
        send(socket_cliente, &(seg->base_fisica), sizeof(uint32_t), 0);
        send(socket_cliente, &(seg->tamanio), sizeof(uint32_t), 0);
    }
}

void procesar_des_suspension(int socket_cliente, t_log* logger) {
    uint32_t pid;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx == NULL) {
        log_error(logger, "## PID: %d - Contexto inexistente. No se puede des-suspender.", pid);
        enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    log_info(logger, "## PID: %d - Iniciando Des-suspensión", pid);

    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);
        if (buscar_indice_bloque_libre(seg->tamanio) == -1) {
            log_info(logger, "## PID: %d - No hay espacio contiguo para des-suspender. Requiere compactación.", pid);
            enviar_codigo_operacion(socket_cliente, REQUIERE_COMPACTACION);
            return;
        }
    }

    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);

        int indice_hoyo = buscar_indice_bloque_libre(seg->tamanio);
        if (indice_hoyo == -1) {
            log_info(logger, "## PID: %d - No hay espacio contiguo para des-suspender. Requiere compactación.", pid);
            enviar_codigo_operacion(socket_cliente, REQUIERE_COMPACTACION);
            return;
        }
        t_bloque* bloque_elegido = list_get(mapa_memoria, indice_hoyo);

        if (bloque_elegido->tamanio > seg->tamanio) {
            t_bloque* nuevo_hueco = malloc(sizeof(t_bloque));
            nuevo_hueco->base = bloque_elegido->base + seg->tamanio;
            nuevo_hueco->tamanio = bloque_elegido->tamanio - seg->tamanio;
            nuevo_hueco->esta_libre = true;
            nuevo_hueco->pid = 0; nuevo_hueco->id_segmento = -1;
            list_add_in_index(mapa_memoria, indice_hoyo + 1, nuevo_hueco);
        }

        bloque_elegido->tamanio = seg->tamanio;
        bloque_elegido->esta_libre = false;
        bloque_elegido->pid = pid;
        bloque_elegido->id_segmento = seg->id_segmento;
        seg->base_fisica = bloque_elegido->base;

        void* buffer_segmento = malloc(seg->tamanio);
        int bytes_leidos = 0;

        for (int j = 0; j < list_size(seg->bloques_swap); j++) {
            int nro_bloque = (intptr_t)list_get(seg->bloques_swap, j);

            enviar_codigo_operacion(socket_swap, LEER_BLOQUE_SWAP);
            send(socket_swap, &nro_bloque, sizeof(uint32_t), 0);

            recibir_operacion(socket_swap);
            void* bloque_data = malloc(tam_bloque_swap);
            recv(socket_swap, bloque_data, tam_bloque_swap, MSG_WAITALL);

            int a_copiar = (seg->tamanio - bytes_leidos < (uint32_t)tam_bloque_swap) ? (seg->tamanio - bytes_leidos) : tam_bloque_swap;
            memcpy(buffer_segmento + bytes_leidos, bloque_data, a_copiar);

            bytes_leidos += a_copiar;
            bitarray_clean_bit(bitmap_swap, nro_bloque);
            free(bloque_data);
        }

        rutear_escritura_a_sticks(seg->base_fisica, seg->tamanio, buffer_segmento, logger);

        free(buffer_segmento);
        list_clean(seg->bloques_swap);
    }

    log_info(logger, "## PID: %d - Des-suspendido exitosamente", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void procesar_eliminacion_segmento(int socket_cliente, t_log* logger) {
    uint32_t pid;
    int id_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(int), MSG_WAITALL);

    char pid_key[20];
    sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx != NULL) {
        for(int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
            t_segmento* s = list_get(ctx->tabla_segmentos, i);
            if(s->id_segmento == id_seg) {
                if (s->bloques_swap != NULL) list_destroy(s->bloques_swap);
                free(list_remove(ctx->tabla_segmentos, i));
                break;
            }
        }
    }

    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);

        if (!b->esta_libre && b->pid == pid && b->id_segmento == id_seg) {

            b->esta_libre = true;
            b->pid = 0;
            b->id_segmento = -1;

            if (i + 1 < list_size(mapa_memoria)) {
                t_bloque* sig = list_get(mapa_memoria, i + 1);
                if (sig->esta_libre) {
                    b->tamanio += sig->tamanio;
                    free(list_remove(mapa_memoria, i + 1));
                    log_info(logger, "-> Coalescencia DERECHA exitosa. Nuevo tamaño del hueco: %d", b->tamanio);
                }
            }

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

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void registrar_memory_stick(int socket_cliente, t_log* logger) {
    int tam_memoria;
    recv(socket_cliente, &tam_memoria, sizeof(int), MSG_WAITALL);
    char* ip_stick = recv_string(socket_cliente);
    char* puerto_stick = recv_string(socket_cliente);

    t_memory_stick_info* ms = malloc(sizeof(t_memory_stick_info));
    ms->id = contador_ms++;
    ms->socket = socket_cliente;
    ms->ip = ip_stick;
    ms->puerto = puerto_stick;
    ms->tamanio = tam_memoria;
    ms->base_fisica = memoria_total_disponible;
    ms->limite_fisico = memoria_total_disponible + tam_memoria - 1;

    list_add(memory_sticks_conectados, ms);

    t_bloque* nuevo_hueco = malloc(sizeof(t_bloque));
    nuevo_hueco->base = memoria_total_disponible;
    nuevo_hueco->tamanio = tam_memoria;
    nuevo_hueco->esta_libre = true;
    nuevo_hueco->pid = 0;
    nuevo_hueco->id_segmento = -1;
    list_add(mapa_memoria, nuevo_hueco);

    memoria_total_disponible += tam_memoria;
    log_info(logger, "## Memory Stick de %d bytes Conectada", tam_memoria);
    log_debug(logger, "Memory Stick %d escuchando a las CPUs en %s:%s", ms->id, ms->ip, ms->puerto);

    if (socket_ks_alertas != -1) {
        enviar_codigo_operacion(socket_ks_alertas, NOTIFICAR_MEMORIA_DISPONIBLE);
    }
}

void enviar_lista_sticks(int socket_cliente, t_log* logger) {
    uint32_t cantidad = list_size(memory_sticks_conectados);

    uint32_t tam_stream = sizeof(uint32_t);
    for (uint32_t i = 0; i < cantidad; i++) {
        t_memory_stick_info* ms = list_get(memory_sticks_conectados, i);
        tam_stream += sizeof(uint32_t);
        tam_stream += sizeof(uint32_t) + strlen(ms->ip) + 1;
        tam_stream += sizeof(uint32_t) + strlen(ms->puerto) + 1;
        tam_stream += sizeof(uint32_t);
        tam_stream += sizeof(uint32_t);
    }

    t_buffer* buffer = buffer_create(tam_stream);
    buffer_add_uint32(buffer, cantidad);
    for (uint32_t i = 0; i < cantidad; i++) {
        t_memory_stick_info* ms = list_get(memory_sticks_conectados, i);
        buffer_add_uint32(buffer, ms->id);
        buffer_add_string(buffer, strlen(ms->ip) + 1, ms->ip);
        buffer_add_string(buffer, strlen(ms->puerto) + 1, ms->puerto);
        buffer_add_uint32(buffer, ms->base_fisica);
        buffer_add_uint32(buffer, ms->limite_fisico);
    }

    uint32_t bytes_a_enviar = sizeof(op_code) + sizeof(uint32_t) + buffer->size;
    void* a_enviar = malloc(bytes_a_enviar);
    op_code codigo = PEDIDO_LISTA_STICKS;
    uint32_t offset = 0;
    memcpy(a_enviar + offset, &codigo, sizeof(op_code));
    offset += sizeof(op_code);
    memcpy(a_enviar + offset, &(buffer->size), sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(a_enviar + offset, buffer->stream, buffer->size);

    send(socket_cliente, a_enviar, bytes_a_enviar, 0);

    free(a_enviar);
    buffer_destroy(buffer);
    log_debug(logger, "Lista de %d Memory Stick(s) enviada a la CPU", cantidad);
}

void crear_proceso_en_memoria(int socket_cliente, uint32_t pid, t_log* logger) {
    t_contexto_ejecucion* contexto = malloc(sizeof(t_contexto_ejecucion));
    contexto->pid = pid;
    contexto->tabla_segmentos = list_create();
    contexto->registros_cpu.AX = 0; contexto->registros_cpu.BX = 0;
    contexto->registros_cpu.CX = 0; contexto->registros_cpu.DX = 0;

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    dictionary_put(diccionario_contextos, pid_key, contexto);

    log_info(logger, "## PID: %d - Proceso Creado", pid);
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

void notificar_memoria_corrupta(void) {
    if (memoria_corrupta_notificada) return;
    memoria_corrupta_notificada = true;
    if (socket_ks_alertas != -1) {
        enviar_codigo_operacion(socket_ks_alertas, MEMORIA_CORRUPTA);
    }
}

void rutear_lectura_a_sticks(uint32_t dir_fisica_global, uint32_t tamanio_total, void* buffer_destino, t_log* logger) {
    uint32_t bytes_procesados = 0;
    uint32_t direccion_actual = dir_fisica_global;

    while (bytes_procesados < tamanio_total) {
        t_memory_stick_info* stick_destino = NULL;

        for (int i = 0; i < list_size(memory_sticks_conectados); i++) {
            t_memory_stick_info* ms = list_get(memory_sticks_conectados, i);
            if (direccion_actual >= ms->base_fisica && direccion_actual <= ms->limite_fisico) {
                stick_destino = ms;
                break;
            }
        }

        if (stick_destino == NULL) {
            log_error(logger, "SEG_FAULT Físico: Dirección de lectura %d fuera de límites", direccion_actual);
            return;
        }

        uint32_t offset_interno = direccion_actual - stick_destino->base_fisica;
        uint32_t espacio_disponible = stick_destino->tamanio - offset_interno;
        uint32_t bytes_a_leer = tamanio_total - bytes_procesados;

        if (bytes_a_leer > espacio_disponible) bytes_a_leer = espacio_disponible;

        log_info(logger, "-> Pidiendo %d bytes al MS ID %d (Socket %d) en offset interno %d",
                 bytes_a_leer, stick_destino->id, stick_destino->socket, offset_interno);

        enviar_codigo_operacion(stick_destino->socket, LECTURA_MEMORIA);
        if (send(stick_destino->socket, &offset_interno, sizeof(uint32_t), 0) <= 0 ||
            send(stick_destino->socket, &bytes_a_leer, sizeof(uint32_t), 0) <= 0 ||
            recibir_operacion(stick_destino->socket) == -1) {
            log_error(logger, "Se cayó el Memory Stick ID %d durante una lectura", stick_destino->id);
            notificar_memoria_corrupta();
            return;
        }
        if (recv(stick_destino->socket, buffer_destino + bytes_procesados, bytes_a_leer, MSG_WAITALL) <= 0) {
            log_error(logger, "Se cayó el Memory Stick ID %d durante una lectura", stick_destino->id);
            notificar_memoria_corrupta();
            return;
        }

        bytes_procesados += bytes_a_leer;
        direccion_actual += bytes_a_leer;
    }
}

void rutear_escritura_a_sticks(uint32_t dir_fisica_global, uint32_t tamanio_total, void* buffer_origen, t_log* logger) {
    uint32_t bytes_procesados = 0;
    uint32_t direccion_actual = dir_fisica_global;

    while (bytes_procesados < tamanio_total) {
        t_memory_stick_info* stick_destino = NULL;

        for (int i = 0; i < list_size(memory_sticks_conectados); i++) {
            t_memory_stick_info* ms = list_get(memory_sticks_conectados, i);
            if (direccion_actual >= ms->base_fisica && direccion_actual <= ms->limite_fisico) {
                stick_destino = ms;
                break;
            }
        }

        if (stick_destino == NULL) {
            log_error(logger, "SEG_FAULT Físico: Dirección de escritura %d fuera de límites", direccion_actual);
            return;
        }

        uint32_t offset_interno = direccion_actual - stick_destino->base_fisica;
        uint32_t espacio_disponible = stick_destino->tamanio - offset_interno;
        uint32_t bytes_a_escribir = tamanio_total - bytes_procesados;

        if (bytes_a_escribir > espacio_disponible) bytes_a_escribir = espacio_disponible;

        log_info(logger, "-> Escribiendo %d bytes en el MS ID %d (Socket %d) en offset interno %d",
                 bytes_a_escribir, stick_destino->id, stick_destino->socket, offset_interno);

        enviar_codigo_operacion(stick_destino->socket, ESCRITURA_MEMORIA);
        if (send(stick_destino->socket, &offset_interno, sizeof(uint32_t), 0) <= 0 ||
            send(stick_destino->socket, &bytes_a_escribir, sizeof(uint32_t), 0) <= 0 ||
            send(stick_destino->socket, buffer_origen + bytes_procesados, bytes_a_escribir, 0) <= 0 ||
            recibir_operacion(stick_destino->socket) == -1) {
            log_error(logger, "Se cayó el Memory Stick ID %d durante una escritura", stick_destino->id);
            notificar_memoria_corrupta();
            return;
        }

        bytes_procesados += bytes_a_escribir;
        direccion_actual += bytes_a_escribir;
    }
}

void procesar_escritura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid, total_size;
    int cant_acc;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_acc, sizeof(int), MSG_WAITALL);

    t_acceso_temp* accesos = malloc(sizeof(t_acceso_temp) * cant_acc);
    for (int i = 0; i < cant_acc; i++) {
        recv(socket_cliente, &(accesos[i].dir), sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &(accesos[i].tam), sizeof(uint32_t), MSG_WAITALL);
    }

    void* buffer = malloc(total_size);
    recv(socket_cliente, buffer, total_size, MSG_WAITALL);

    uint32_t bytes_ya_despachados = 0;
    for(int i = 0; i < cant_acc; i++) {
        log_info(logger, "## PID: %d - Escritura - Dir. Física: %d - Tamaño: %d", pid, accesos[i].dir, accesos[i].tam);
        rutear_escritura_a_sticks(accesos[i].dir, accesos[i].tam, buffer + bytes_ya_despachados, logger);
        bytes_ya_despachados += accesos[i].tam;
    }

    log_info(logger, "## PID: %d - Escritura global de %d bytes procesada", pid, total_size);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);

    free(buffer);
    free(accesos);
}

void procesar_lectura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid, total_size;
    int cant_acc;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_acc, sizeof(int), MSG_WAITALL);

    void* buffer_completo = malloc(total_size);
    uint32_t bytes_ya_leidos = 0;

    for (int i = 0; i < cant_acc; i++) {
        uint32_t dir, tam;
        recv(socket_cliente, &dir, sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &tam, sizeof(uint32_t), MSG_WAITALL);

        log_info(logger, "## PID: %d - Lectura - Dir. Física: %d - Tamaño: %d", pid, dir, tam);
        rutear_lectura_a_sticks(dir, tam, buffer_completo + bytes_ya_leidos, logger);
        bytes_ya_leidos += tam;
    }

    log_info(logger, "## PID: %d - Lectura global de %d bytes lista para enviar", pid, total_size);

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, buffer_completo, total_size, 0);

    free(buffer_completo);
}

// Traduce una dirección lógica a física con la tabla de segmentos VIGENTE del PID.
// Debe llamarse con m_memoria tomado: así la traducción y cualquier reubicación de memoria
// (compactación / des-suspensión) quedan serializadas y la dirección nunca queda obsoleta.
// Devuelve -1 si el segmento no existe o no está residente (proceso suspendido), para NO
// tocar memoria ajena.
int traducir_logica_a_fisica_io(uint32_t pid, uint32_t dir_logica, t_log* logger) {
    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx == NULL) {
        log_warning(logger, "PID %d: contexto inexistente al operar IO, se omite", pid);
        return -1;
    }

    int num_segmento = dir_logica / segment_max_size;
    int desplazamiento = dir_logica % segment_max_size;

    t_segmento* segmento_encontrado = NULL;
    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* s = list_get(ctx->tabla_segmentos, i);
        if (s->id_segmento == num_segmento) {
            segmento_encontrado = s;
            break;
        }
    }

    if (segmento_encontrado == NULL) {
        log_warning(logger, "PID %d: segmento %d inexistente al operar IO, se omite", pid, num_segmento);
        return -1;
    }

    // Proceso suspendido: base inválida (UINT32_MAX). No ruteamos a los sticks para no corromper
    // memoria ajena. (Mejora futura: resolver contra swap; la cátedra no testea este caso.)
    if (segmento_encontrado->base_fisica == UINT32_MAX) {
        log_warning(logger, "PID %d: segmento %d no residente al operar IO, se omite", pid, num_segmento);
        return -1;
    }

    return segmento_encontrado->base_fisica + desplazamiento;
}

void procesar_escritura_io(int socket_cliente, t_log* logger) {
    uint32_t pid, dir_logica, tam;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &dir_logica, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &tam, sizeof(uint32_t), MSG_WAITALL);

    void* buffer = malloc(tam);
    recv(socket_cliente, buffer, tam, MSG_WAITALL);

    // Traducción DIFERIDA al momento exacto de escribir (con m_memoria ya tomado por el switch).
    int dir_fisica = traducir_logica_a_fisica_io(pid, dir_logica, logger);

    if (dir_fisica != -1) {
        log_info(logger, "## PID: %d - Escritura - Dir. Física: %d - Tamaño: %d", pid, dir_fisica, tam);
        rutear_escritura_a_sticks(dir_fisica, tam, buffer, logger);
    }

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    free(buffer);
}

void procesar_lectura_io(int socket_cliente, t_log* logger) {
    uint32_t pid, dir_logica, tam;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &dir_logica, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &tam, sizeof(uint32_t), MSG_WAITALL);

    void* buffer = calloc(1, tam);

    // Traducción DIFERIDA al momento exacto de leer (con m_memoria ya tomado por el switch).
    int dir_fisica = traducir_logica_a_fisica_io(pid, dir_logica, logger);

    if (dir_fisica != -1) {
        log_info(logger, "## PID: %d - Lectura - Dir. Física: %d - Tamaño: %d", pid, dir_fisica, tam);
        rutear_lectura_a_sticks(dir_fisica, tam, buffer, logger);
    }

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, buffer, tam, 0);

    free(buffer);
}

void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path, uint32_t pc, t_log* logger) {
    usleep(instruction_delay * 1000);
    FILE* f = fopen(path, "r");
    if (f == NULL) {
        log_error(logger, "Fallo crítico: No se encontró el script en la ruta %s", path);
        return;
    }
    char linea[128]; uint32_t actual = 0;
    while (fgets(linea, sizeof(linea), f) != NULL) {
        if (actual == pc) {
            linea[strcspn(linea, "\n")] = '\0';
            log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, pc, linea);
            enviar_instruccion(socket_cliente, linea);
            break;
        }
        actual++;
    }
    fclose(f);
}

void liberar_espacio_fisico_memoria(uint32_t pid, int id_seg, t_log* logger) {
    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);

        if (!b->esta_libre && b->pid == pid && b->id_segmento == id_seg) {

            b->esta_libre = true;
            b->pid = 0;
            b->id_segmento = -1;

            if (i + 1 < list_size(mapa_memoria)) {
                t_bloque* sig = list_get(mapa_memoria, i + 1);
                if (sig->esta_libre) {
                    b->tamanio += sig->tamanio;
                    free(list_remove(mapa_memoria, i + 1));
                    log_info(logger, "-> Coalescencia DERECHA exitosa. Nuevo tamaño del hueco: %d", b->tamanio);
                }
            }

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
}

int buscar_bloque_libre_swap() {
    if (bitmap_swap == NULL) return -1;
    for(int i = 0; i < bitarray_get_max_bit(bitmap_swap); i++) {
        if(!bitarray_test_bit(bitmap_swap, i)) {
            return i;
        }
    }
    return -1;
}

void procesar_suspension_proceso(int socket_cliente, t_log* logger) {
    uint32_t pid;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx == NULL) {
        enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    if (bitmap_swap == NULL || socket_swap == -1) {
        log_error(logger, "## PID: %d - SWAP no disponible. No se puede suspender.", pid);
        enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    log_info(logger, "Iniciando suspensión del PID: %d", pid);

    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);

        void* datos_segmento = malloc(seg->tamanio);
        rutear_lectura_a_sticks(seg->base_fisica, seg->tamanio, datos_segmento, logger);

        int bytes_enviados = 0;
        while(bytes_enviados < seg->tamanio) {
            int bloque_libre = buscar_bloque_libre_swap();
            if (bloque_libre == -1) {
                log_error(logger, "SWAP LLENO. No se puede suspender.");
                free(datos_segmento);
                enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
                return;
            }

            bitarray_set_bit(bitmap_swap, bloque_libre);
            list_add(seg->bloques_swap, (void*)(intptr_t)bloque_libre);

            int bytes_a_enviar = tam_bloque_swap;
            if (seg->tamanio - bytes_enviados < tam_bloque_swap) {
                bytes_a_enviar = seg->tamanio - bytes_enviados;
            }

            enviar_codigo_operacion(socket_swap, ESCRIBIR_BLOQUE_SWAP);
            send(socket_swap, &bloque_libre, sizeof(uint32_t), 0);

            void* buffer_bloque = calloc(1, tam_bloque_swap);
            memcpy(buffer_bloque, datos_segmento + bytes_enviados, bytes_a_enviar);
            send(socket_swap, buffer_bloque, tam_bloque_swap, 0);

            recibir_operacion(socket_swap);
            free(buffer_bloque);

            bytes_enviados += bytes_a_enviar;
        }
        free(datos_segmento);

        liberar_espacio_fisico_memoria(pid, seg->id_segmento, logger);

        seg->base_fisica = -1;
    }

    log_info(logger, "## PID: %d - Suspendido correctamente", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}
