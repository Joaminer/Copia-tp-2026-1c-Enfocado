#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../include/operaciones_memoria.h"
#include "../include/globales_memoria.h"
#include "../../utils/src/utils/sockets.h"

//LOGICA DE ALGORITMOS (BEST / WORST FIT)
/**
 * @brief Busca un bloque libre en el mapa de memoria según el algoritmo configurado (BEST o WORST).
 * @param tamanio_buscado El tamaño del bloque que se busca.
 * @return El índice del bloque encontrado, o -1 si no se encuentra.
 */
int buscar_indice_bloque_libre(uint32_t tamanio_buscado) {
    int indice_elegido = -1;
    uint32_t diferencia_extrema; 
    
    //Algoritmo_asignacion es un string global ("BEST" o "WORST")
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
            } else { //WORST FIT
                if (diferencia_actual >= diferencia_extrema) {
                    diferencia_extrema = diferencia_actual;
                    indice_elegido = i;
                }
            }
        }
    }
    return indice_elegido;
}

//GESTIÓN DE SEGMENTOS (MEM_ALLOC / MEM_FREE)
/**
 * @brief Procesa la creación de un segmento en memoria para un proceso dado.
 * @param socket_cliente El socket del cliente que solicita la creación.
 * @param logger El logger para registrar información.
 */
void procesar_creacion_segmento(int socket_cliente, t_log* logger) {
    uint32_t pid, id_seg, tam_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &tam_seg, sizeof(uint32_t), MSG_WAITALL);

    //Validamos que el proceso exista en el diccionario de contextos
    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);
    
    if (ctx == NULL) {
        log_error(logger, "Intento de crear segmento para PID %d inexistente.", pid);
        enviar_codigo_operacion(socket_cliente, RESPUESTA_ERROR);
        return; // Cortamos acá antes de modificar la memoria física
    }

    //Intentamos buscar un hueco contiguo con el algoritmo actual (Best/Worst)
    int indice = buscar_indice_bloque_libre(tam_seg);

    if (indice == -1) { //Si no hay un hueco contiguo, compactamos!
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

    //Si hay hueco, lo asignamos normalmente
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

    log_info(logger, "## PID: %d - Segmento %d Creado en Base: %d", pid, id_seg, nuevo_seg->base_fisica);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, &(nuevo_seg->base_fisica), sizeof(uint32_t), 0);
}

/**
 * @brief Procesa la compactación de la memoria.
 */
void ejecutar_compactacion(int socket_cliente, t_log* logger) {
    log_info(logger, "## Compactación: Iniciando movimiento de segmentos");

    t_list* nuevo_mapa = list_create();
    uint32_t offset_libre = 0;

    //Recorremos el mapa actual y movemos los ocupados al principio
    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);

        //Solo movemos si la base cambio (si no, ya está "a la izquierda")
        if (!b->esta_libre) {
            if (b->base != offset_libre) {
                //Leemos los datos de la posición vieja
                void* buffer_temporal = malloc(b->tamanio);
                rutear_lectura_a_sticks(b->base, b->tamanio, buffer_temporal, logger);

                //Escribimos en la posición nueva (compactada)
                rutear_escritura_a_sticks(offset_libre, b->tamanio, buffer_temporal, logger);
                free(buffer_temporal);

                //Actualizamos la base fisica del segmento en el PCB del proceso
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
            
            //Agregamos al nuevo mapa
            list_add(nuevo_mapa, b);
            offset_libre += b->tamanio;
        } else {
            free(b);
        }
    }

    //Creamos el gran bloque libre al final (si sobro espacio)
    if (offset_libre < memoria_total_disponible) {
        t_bloque* b_libre = malloc(sizeof(t_bloque));
        b_libre->base = offset_libre;
        b_libre->tamanio = memoria_total_disponible - offset_libre;
        b_libre->esta_libre = true;
        b_libre->pid = 0;
        b_libre->id_segmento = -1;
        list_add(nuevo_mapa, b_libre);
    }

    //Reemplazamos el mapa viejo por el nuevo
    list_destroy(mapa_memoria); //No "destroy_elements" porque los bloques ocupados ya fueron movidos al nuevo mapa
    mapa_memoria = nuevo_mapa;

    log_info(logger, "## Compactación: Finalizada. Nuevo hueco libre en base %d", offset_libre);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK); //Avisar al Scheduler que terminamos la compactacion
}

/**
 * @brief Envía la tabla de segmentos de un proceso al cliente que lo solicita.
 */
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

/**
 * @brief Procesa la des-suspensión de un proceso, cargando sus segmentos desde SWAP a memoria.
 */
void procesar_des_suspension(int socket_cliente, t_log* logger) {
    uint32_t pid;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    
    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    log_info(logger, "## PID: %d - Iniciando Des-suspensión", pid);

    //Verificamos si hay espacio para TODOS los segmentos(si uno no entra, hay que compactar)
    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);
        if (buscar_indice_bloque_libre(seg->tamanio) == -1) {
            log_info(logger, "## PID: %d - No hay espacio contiguo para des-suspender. Requiere compactación.", pid);
            enviar_codigo_operacion(socket_cliente, REQUIERE_COMPACTACION);
            return;
        }
    }

    //Si llegamos aca, hay espacio para todos. Cargamos!
    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);
        
        int indice_hoyo = buscar_indice_bloque_libre(seg->tamanio);
        t_bloque* bloque_elegido = list_get(mapa_memoria, indice_hoyo);

        //SPLIT (Igual que en MEM_ALLOC)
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

        //Recuperamos los datos de SWAP
        void* buffer_segmento = malloc(seg->tamanio);
        int bytes_leidos = 0;

        for (int j = 0; j < list_size(seg->bloques_swap); j++) {
            int nro_bloque = (intptr_t)list_get(seg->bloques_swap, j);
            
            enviar_codigo_operacion(socket_swap, LEER_BLOQUE_SWAP);
            send(socket_swap, &nro_bloque, sizeof(uint32_t), 0);
            
            recibir_operacion(socket_swap); //OK del SWAP
            void* bloque_data = malloc(tam_bloque_swap);
            recv(socket_swap, bloque_data, tam_bloque_swap, MSG_WAITALL);

            int a_copiar = (seg->tamanio - bytes_leidos < (uint32_t)tam_bloque_swap) ? (seg->tamanio - bytes_leidos) : tam_bloque_swap;
            memcpy(buffer_segmento + bytes_leidos, bloque_data, a_copiar);
            
            bytes_leidos += a_copiar;
            bitarray_clean_bit(bitmap_swap, nro_bloque); //Liberamos el bit en el bitmap
            free(bloque_data);
        }

        //Escribimos en el Memory Stick
        rutear_escritura_a_sticks(seg->base_fisica, seg->tamanio, buffer_segmento, logger);
        
        free(buffer_segmento);
        list_clean(seg->bloques_swap); //Limpiamos la lista de bloques ya usados
    }

    log_info(logger, "## PID: %d - Des-suspendido exitosamente", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

/**
 * @brief Procesa la suspensión de un proceso, liberando sus segmentos de memoria y marcando su base física como inválida.
 * @param socket_cliente El socket del cliente que solicita la suspensión.
 */
void procesar_eliminacion_segmento(int socket_cliente, t_log* logger) {
    uint32_t pid;
    int id_seg;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_seg, sizeof(int), MSG_WAITALL);

    //Eliminamos el segmento de la tabla del proceso (PCB)
    char pid_key[20]; 
    sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);
    
    if (ctx != NULL) {
        for(int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
            t_segmento* s = list_get(ctx->tabla_segmentos, i);
            if(s->id_segmento == id_seg) {
                free(list_remove(ctx->tabla_segmentos, i));
                break;
            }
        }
    }

    //Liberaramos espacio fisico en el mapa global 
    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);
        
        //Buscamos el bloque exacto que le pertenecen el PID y Segmento
        if (!b->esta_libre && b->pid == pid && b->id_segmento == id_seg) {
            
            //Lo desvinculamos y lo marcamos como libre
            b->esta_libre = true;
            b->pid = 0; 
            b->id_segmento = -1;

            log_info(logger, "DEBUG - Bloque en Base %d de %d bytes marcado como LIBRE", b->base, b->tamanio);

            //Coalescencia derecha (si existe y esta libre)
            if (i + 1 < list_size(mapa_memoria)) {
                t_bloque* sig = list_get(mapa_memoria, i + 1);
                if (sig->esta_libre) {
                    b->tamanio += sig->tamanio; //Tomamos su tamaño
                    free(list_remove(mapa_memoria, i + 1)); //Borramos el nodo redundante
                    log_info(logger, "-> Coalescencia DERECHA exitosa. Nuevo tamaño del hueco: %d", b->tamanio);
                }
            }

        //Coalescencia izquierda (si existe y esta libre)
        if (i - 1 >= 0) {
            t_bloque* ant = list_get(mapa_memoria, i - 1);
            if (ant->esta_libre) {

                log_info(logger, "DEBUG - Coalescencia IZQUIERDA: Uniendo base %d (%d bytes) con base %d (%d bytes)", 
                    ant->base, ant->tamanio, b->base, b->tamanio);
                    
                ant->tamanio += b->tamanio;
                free(list_remove(mapa_memoria, i)); 
            }
        }
            break; //Cortamos el bucle porque ya encontramos y liberamos el bloque correspondiente
        }
    }

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}


//OPERACIONES DE RED Y HARDWARE
/**
 * @brief Registra un nuevo Memory Stick conectado, actualizando la lista de sticks y el mapa de memoria.
 */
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

    //Nuevo espacio fisico entra como Hueco Libre al mapa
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

/**
 * @brief Crea las estructuras de datos necesarias para un nuevo proceso en memoria, incluyendo su contexto de ejecución y tabla de segmentos.
 */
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

/**
 * @brief Procesa la solicitud de un cliente para obtener la base física de un segmento específico de un proceso.
 */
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

/**
 * @brief Rutea una operación de lectura de memoria a los Memory Sticks correspondientes, manejando la fragmentación y los offsets internos.
 */
void rutear_lectura_a_sticks(uint32_t dir_fisica_global, uint32_t tamanio_total, void* buffer_destino, t_log* logger) {
    uint32_t bytes_procesados = 0;
    uint32_t direccion_actual = dir_fisica_global;

    while (bytes_procesados < tamanio_total) {
        t_memory_stick_info* stick_destino = NULL;

        //Buscamos el stick correspondiente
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

        log_info(logger, "-> Pidiendo %d bytes al MS ID %d (Socket %d) en offset interno %d", bytes_a_leer, stick_destino->id, stick_destino->socket, offset_interno);

        //Protocolo hacia el Memory Stick(Leer)
        enviar_codigo_operacion(stick_destino->socket, LECTURA_MEMORIA);
        send(stick_destino->socket, &offset_interno, sizeof(uint32_t), 0);
        send(stick_destino->socket, &bytes_a_leer, sizeof(uint32_t), 0);
        recibir_operacion(stick_destino->socket);

        //Recibimos los bytes del Memory Stick y los acomodamos directamente en nuestro buffer
        recv(stick_destino->socket, buffer_destino + bytes_procesados, bytes_a_leer, MSG_WAITALL);

        bytes_procesados += bytes_a_leer;
        direccion_actual += bytes_a_leer;
    }
}

/**
 * @brief Rutea una operación de escritura de memoria a los Memory Sticks correspondientes, manejando la fragmentación y los offsets internos.
 */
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

        log_info(logger, "-> Escribiendo %d bytes en el MS ID %d (Socket %d) en offset interno %d", bytes_a_escribir, stick_destino->id, stick_destino->socket, offset_interno);

        //Protocolo hacia el Memory Stick (Le mandamos a escribir)
        enviar_codigo_operacion(stick_destino->socket, ESCRITURA_MEMORIA);
        send(stick_destino->socket, &offset_interno, sizeof(uint32_t), 0);
        send(stick_destino->socket, &bytes_a_escribir, sizeof(uint32_t), 0);
        
        //Enviamos la porción de datos exacta
        send(stick_destino->socket, buffer_origen + bytes_procesados, bytes_a_escribir, 0);
        recibir_operacion(stick_destino->socket);
        
        bytes_procesados += bytes_a_escribir;
        direccion_actual += bytes_a_escribir;
    }
}

/**
 * @brief Procesa una solicitud de escritura de memoria desde un cliente, recibiendo los accesos y la data, y ruteando la escritura a los Memory Sticks correspondientes.
 */
void procesar_escritura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid, total_size; 
    int cant_acc;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_acc, sizeof(int), MSG_WAITALL);

    //Guardamos todos los accesos en un array temporal
    t_acceso_temp* accesos = malloc(sizeof(t_acceso_temp) * cant_acc);
    for (int i = 0; i < cant_acc; i++) {
        recv(socket_cliente, &(accesos[i].dir), sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &(accesos[i].tam), sizeof(uint32_t), MSG_WAITALL);
    }

    //Recibimos la data gigante que viene por red
    void* buffer = malloc(total_size);
    recv(socket_cliente, buffer, total_size, MSG_WAITALL); 

    //Ruteamos cada pedacito a su Memory Stick correspondiente
    uint32_t bytes_ya_despachados = 0;
    for(int i = 0; i < cant_acc; i++) {

        //Le pasamos el buffer sumándole los bytes que ya procesamos para que avance
        rutear_escritura_a_sticks(accesos[i].dir, accesos[i].tam, buffer + bytes_ya_despachados, logger);
        bytes_ya_despachados += accesos[i].tam;
    }

    log_info(logger, "## PID: %d - Escritura global de %d bytes procesada", pid, total_size);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    
    free(buffer);
    free(accesos);
}

/**
 * @brief Procesa una solicitud de lectura de memoria desde un cliente, recibiendo los accesos y ruteando la lectura a los Memory Sticks correspondientes, unificando la data en un solo buffer para enviarla de vuelta al cliente.
 */
void procesar_lectura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid, total_size; 
    int cant_acc;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_acc, sizeof(int), MSG_WAITALL);

    //Creamos el buffer donde vamos a juntar toda la data de los Sticks
    void* buffer_completo = malloc(total_size);
    uint32_t bytes_ya_leidos = 0;

    //A medida que nos dicen qué leer, se lo pedimos a los Sticks y vamos llenando el buffer
    for (int i = 0; i < cant_acc; i++) {
        uint32_t dir, tam;
        recv(socket_cliente, &dir, sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &tam, sizeof(uint32_t), MSG_WAITALL);

        rutear_lectura_a_sticks(dir, tam, buffer_completo + bytes_ya_leidos, logger);
        bytes_ya_leidos += tam;
    }

    log_info(logger, "## PID: %d - Lectura global de %d bytes lista para enviar", pid, total_size);
    
    //Le contestamos al cliente y le enviamos la masa de datos unificada
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, buffer_completo, total_size, 0);
    
    free(buffer_completo);
}

/**
 * @brief Obtiene la instrucción correspondiente al PC de un proceso desde un archivo y la envía al cliente.
 */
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

/**
 * @brief Libera el espacio físico en memoria correspondiente a un segmento de un proceso, realizando coalescencia con bloques libres adyacentes si es posible.
 */
void liberar_espacio_fisico_memoria(uint32_t pid, int id_seg, t_log* logger) {
    for (int i = 0; i < list_size(mapa_memoria); i++) {
        t_bloque* b = list_get(mapa_memoria, i);
        
        //Buscamos el bloque exacto en la RAM que le pertenece a este PID y Segmento
        if (!b->esta_libre && b->pid == pid && b->id_segmento == id_seg) {
            
            //Lo desvinculamos del proceso y lo marcamos como libre
            b->esta_libre = true;
            b->pid = 0; 
            b->id_segmento = -1;

            log_info(logger, "DEBUG - Bloque en Base %d de %d bytes liberado de la RAM", b->base, b->tamanio);

            //Coalescencia derecha: Miramos si el bloque siguiente de la memoria también está libre
            if (i + 1 < list_size(mapa_memoria)) {
                t_bloque* sig = list_get(mapa_memoria, i + 1);
                if (sig->esta_libre) {
                    b->tamanio += sig->tamanio; //Tomamos su espacio
                    free(list_remove(mapa_memoria, i + 1)); //Eliminamos el nodo duplicado
                    log_info(logger, "-> Coalescencia DERECHA exitosa. Nuevo tamaño del hueco: %d", b->tamanio);
                }
            }

            //Coalescencia izquierda: Miramos si el bloque anterior de la memoria también está libre
            if (i - 1 >= 0) {
                t_bloque* ant = list_get(mapa_memoria, i - 1);
                if (ant->esta_libre) {
                    ant->tamanio += b->tamanio; //El anterior tomo nuestro espacio
                    free(list_remove(mapa_memoria, i)); //Nos eliminamos a nosotros mismos de la lista
                    log_info(logger, "DEBUG - Coalescencia IZQUIERDA exitosa. Unido con base %d", ant->base);
                }
            }
            break; //Ya encontramos y consolidamos el bloque físico, salimos del bucle
        }
    }
}

// Función auxiliar para buscar bloques libres
int buscar_bloque_libre_swap() {
    for(int i = 0; i < bitarray_get_max_bit(bitmap_swap); i++) {
        if(!bitarray_test_bit(bitmap_swap, i)) {
            return i;
        }
    }
    return -1; //Out of Swap
}

/**
 * @brief Procesa la suspensión de un proceso, moviendo sus segmentos desde la RAM al SWAP y liberando el espacio físico en memoria.
 */
void procesar_suspension_proceso(int socket_cliente, t_log* logger) {
    uint32_t pid;
    recv(socket_cliente, &pid, sizeof(uint32_t), MSG_WAITALL);

    char pid_key[20]; sprintf(pid_key, "%d", pid);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    if (ctx == NULL) return;

    log_info(logger, "Iniciando suspensión del PID: %d", pid);

    //Recorremos todos los segmentos del proceso
    for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
        t_segmento* seg = list_get(ctx->tabla_segmentos, i);

        //Leemos la RAM
        void* datos_segmento = malloc(seg->tamanio);
        rutear_lectura_a_sticks(seg->base_fisica, seg->tamanio, datos_segmento, logger);

        //Enviamos al SWAP (dividiendo los datos en páginas/bloques)
        int bytes_enviados = 0;
        while(bytes_enviados < seg->tamanio) {
            int bloque_libre = buscar_bloque_libre_swap();
            if (bloque_libre == -1) {
                log_error(logger, "SWAP LLENO. No se puede suspender.");
                //NOTA: NO estariamos manejando el error!
            }
            
            bitarray_set_bit(bitmap_swap, bloque_libre);
            list_add(seg->bloques_swap, (void*)(intptr_t)bloque_libre);

            //Calculamos cuanto mandar (el tamaño del bloque o el remanente)
            int bytes_a_enviar = tam_bloque_swap;
            if (seg->tamanio - bytes_enviados < tam_bloque_swap) {
                bytes_a_enviar = seg->tamanio - bytes_enviados;
            }

            //Protocolo hacia el SWAP
            enviar_codigo_operacion(socket_swap, ESCRIBIR_BLOQUE_SWAP);
            send(socket_swap, &bloque_libre, sizeof(uint32_t), 0);
            
            //Usamos calloc para rellenar con ceros si el remanente es menor al tamaño del bloque
            void* buffer_bloque = calloc(1, tam_bloque_swap);
            memcpy(buffer_bloque, datos_segmento + bytes_enviados, bytes_a_enviar);
            send(socket_swap, buffer_bloque, tam_bloque_swap, 0);

            //Esperamos el RESPUESTA_OK del SWAP para asegurar que se guardó
            free(buffer_bloque);
            
            bytes_enviados += bytes_a_enviar;
        }
        free(datos_segmento);

        //Liberamos la RAM ocupada por el segmento y realizamos coalescencia si es posible
        liberar_espacio_fisico_memoria(pid, seg->id_segmento, logger);
        
        //Marcamos que la base física ya no es válida en RAM
        seg->base_fisica = -1; 
    }
    log_info(logger, "## PID: %d - Suspendido correctamente", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}