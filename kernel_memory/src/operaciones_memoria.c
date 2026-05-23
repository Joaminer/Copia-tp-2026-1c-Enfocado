#include "../include/operaciones_memoria.h"
#include "../include/globales_memoria.h"
#include "../../utils/src/utils/sockets.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/*
 * Registra un nuevo módulo de hardware (Memory Stick) dentro de la arquitectura.
 * Le asigna dinámicamente un rango físico contiguo en base a la memoria total existente.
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
    memoria_total_disponible += tam_memoria;

    log_info(logger, "## Memory Stick de %d bytes Conectada", tam_memoria);
    log_info(logger, "--> Mapeado en rango físico: [%d al %d]. Memoria total: %d bytes", 
             ms->base_fisica, ms->limite_fisico, memoria_total_disponible);
}

/*
 * Parsea el archivo de pseudocódigo buscando la instrucción correspondiente 
 * al Program Counter del proceso, y la remite de vuelta a la CPU.
 */
void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path_archivo, uint32_t program_counter, t_log* logger) {
    FILE* archivo = fopen(path_archivo, "r");
    if (archivo == NULL) {
        log_error(logger, "Error al intentar abrir el archivo de pseudocódigo: %s", path_archivo);
        return;
    }

    char linea[100]; 
    uint32_t linea_actual = 0;
    bool instruccion_encontrada = false;

    while (fgets(linea, sizeof(linea), archivo) != NULL) {
        if (linea_actual == program_counter) {
            instruccion_encontrada = true;
            linea[strcspn(linea, "\n")] = '\0';
            break;
        }
        linea_actual++;
    }

    fclose(archivo); 

    if (instruccion_encontrada) {
        log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, program_counter, linea);
        enviar_instruccion(socket_cliente, linea);
    } else {
        log_error(logger, "No se encontró la instrucción para el PC: %d del PID: %d", program_counter, pid);
    }
}

/*
 * Instancia y registra las estructuras administrativas iniciales 
 * (contexto y tabla de segmentos) para un nuevo proceso admitido en el sistema.
 */
void crear_proceso_en_memoria(int socket_cliente, uint32_t pid, t_log* logger) {
    log_info(logger, "## PID: %d - Proceso Creado", pid);

    t_contexto_ejecucion* contexto = malloc(sizeof(t_contexto_ejecucion));
    contexto->pid = pid;
    contexto->tabla_segmentos = list_create();
    
    contexto->registros_cpu.AX = 0;
    contexto->registros_cpu.BX = 0;
    contexto->registros_cpu.CX = 0;
    contexto->registros_cpu.DX = 0;

    // TODO: Segmento ficticio utilizado para pruebas tempranas de la MMU.
    t_segmento* segmento_falso = malloc(sizeof(t_segmento));
    segmento_falso->id_segmento = 0;
    segmento_falso->base_fisica = 0; 
    segmento_falso->tamanio = 256;   
    list_add(contexto->tabla_segmentos, segmento_falso);

    char pid_key[20];
    sprintf(pid_key, "%d", pid);
    dictionary_put(diccionario_contextos, pid_key, contexto);

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

/*
 * Resuelve la petición de traducción de memoria consultando la tabla 
 * de segmentos del proceso para determinar su ubicación base en hardware.
 */
void procesar_pedido_marco(int socket_cliente, t_log* logger) {
    uint32_t pid_pedido;
    int id_segmento_pedido;
                     
    recv(socket_cliente, &pid_pedido, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &id_segmento_pedido, sizeof(int), MSG_WAITALL);
    
    log_info(logger, "Acceso a Tabla de Segmentos: PID %d - Segmento: %d", pid_pedido, id_segmento_pedido);

    char pid_key[20];
    sprintf(pid_key, "%d", pid_pedido);
    t_contexto_ejecucion* ctx = dictionary_get(diccionario_contextos, pid_key);

    int base_fisica = -1; // -1 indica fallo de segmentación (Segmentation Fault)

    if (ctx != NULL) {
        for (int i = 0; i < list_size(ctx->tabla_segmentos); i++) {
            t_segmento* seg = list_get(ctx->tabla_segmentos, i);
            if (seg->id_segmento == id_segmento_pedido) {
                base_fisica = seg->base_fisica;
                break;
            }
        }
    }

    enviar_codigo_operacion(socket_cliente, RESPUESTA_MARCO);
    send(socket_cliente, &base_fisica, sizeof(int), 0);
}

/*
 * Orquesta la extracción de datos solicitados por la CPU u otros periféricos,
 * fragmentados a través de múltiples accesos físicos en memoria.
 */
void procesar_lectura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid_leer, total_size;
    int cant_accesos;

    recv(socket_cliente, &pid_leer, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_accesos, sizeof(int), MSG_WAITALL);

    t_list* accesos = list_create();
    for (int i = 0; i < cant_accesos; i++) {
        t_acceso_memoria* acc = malloc(sizeof(t_acceso_memoria));
        recv(socket_cliente, &(acc->direccion_fisica), sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &(acc->tamanio), sizeof(uint32_t), MSG_WAITALL);
        list_add(accesos, acc);
    }

    log_info(logger, "Pedido de Lectura - PID: %d - Fragmentos: %d", pid_leer, cant_accesos);

    // TODO: Implementar el ruteo hacia la memoria física real (Memory Sticks)
    char* buffer_datos = malloc(total_size);
    memset(buffer_datos, 'A', total_size); 

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
    send(socket_cliente, buffer_datos, total_size, 0);

    list_destroy_and_destroy_elements(accesos, free);
    free(buffer_datos);
}

/*
 * Coordina la escritura en hardware de un flujo continuo de datos 
 * repartido sobre diferentes segmentos físicos fragmentados.
 */
void procesar_escritura_memoria(int socket_cliente, t_log* logger) {
    uint32_t pid_escribir, total_size;
    int cant_accesos;

    recv(socket_cliente, &pid_escribir, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &total_size, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cliente, &cant_accesos, sizeof(int), MSG_WAITALL);

    t_list* accesos = list_create();
    for (int i = 0; i < cant_accesos; i++) {
        t_acceso_memoria* acc = malloc(sizeof(t_acceso_memoria));
        recv(socket_cliente, &(acc->direccion_fisica), sizeof(uint32_t), MSG_WAITALL);
        recv(socket_cliente, &(acc->tamanio), sizeof(uint32_t), MSG_WAITALL);
        list_add(accesos, acc);
    }

    void* buffer_datos = malloc(total_size);
    recv(socket_cliente, buffer_datos, total_size, MSG_WAITALL);

    log_info(logger, "Pedido de Escritura - PID: %d - Fragmentos: %d", pid_escribir, cant_accesos);

    // TODO: Implementar el ruteo matemático hacia los Memory Sticks

    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);

    list_destroy_and_destroy_elements(accesos, free);
    free(buffer_datos);
}