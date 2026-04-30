#include "operaciones_memoria.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path_archivo, uint32_t program_counter, t_log* logger) {
 
    FILE* archivo = fopen(path_archivo, "r");
    
    if (archivo == NULL) {
        log_error(logger, "Error al intentar abrir el archivo de pseudocódigo: %s", path_archivo);
        return;
    }

    char linea[100]; // ¡CORREGIDO! 100 bytes para que entre cualquier instrucción entera
    uint32_t linea_actual = 0;
    bool instruccion_encontrada = false;

    // Leemos el archivo línea por línea
    while (fgets(linea, sizeof(linea), archivo) != NULL) {
        
        // Si la línea actual coincide con el Program Counter
        if (linea_actual == program_counter) {
            instruccion_encontrada = true;
            // Limpiamos el salto de línea
            linea[strcspn(linea, "\n")] = '\0';
            break;
        }
        linea_actual++;
    }

    fclose(archivo); 

    // Enviamos el resultado a la CPU
    if (instruccion_encontrada) {
        // ¡CORREGIDO! Log exacto que pide el TP con el PID incluido
        log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", pid, program_counter, linea);
        enviar_instruccion(socket_cliente, linea);
    } else {
        log_error(logger, "No se encontró la instrucción para el PC: %d del PID: %d", program_counter, pid);
    }
}

// Para las funciones Mock, te agregué el PID también para ir preparando el terreno
void crear_proceso(int socket_cliente, uint32_t pid, t_log* logger) {
    // Log obligatorio del TP
    log_info(logger, "## PID: %d - Proceso Creado", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void espacio_libre(int socket_cliente, t_log* logger) {
    log_info(logger, "Simulando petición de espacio libre...");
    int espacio_falso = 4096;
    send(socket_cliente, &espacio_falso, sizeof(int), 0);
}

void leer_memoria(int socket_cliente, uint32_t pid, t_log* logger) {
    log_info(logger, "Simulando operación de lectura para PID: %d...", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}

void escribir_memoria(int socket_cliente, uint32_t pid, t_log* logger) {
    log_info(logger, "Simulando operación de escritura para PID: %d...", pid);
    enviar_codigo_operacion(socket_cliente, RESPUESTA_OK);
}