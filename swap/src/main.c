#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include "../../utils/src/utils/sockets.h"
#include "../../utils/src/utils/protocolo.h"

int main(int argc, char* argv[]) {
    t_log* logger_swap = log_create("swap.log", "SWAP", true, LOG_LEVEL_INFO);
    if (argc < 2) return EXIT_FAILURE;

    t_config* config_swap = config_create(argv[1]);
    if (config_swap == NULL) return EXIT_FAILURE;

    char* path_swap = config_get_string_value(config_swap, "SWAP_FILE_PATH");
    int tam_total_swap = config_get_int_value(config_swap, "SWAP_FILE_SIZE");
    int tam_bloque = config_get_int_value(config_swap, "BLOCK_SIZE");
    
    // Necesitás saber dónde está Eliseo para conectarte
    char* ip_km = config_get_string_value(config_swap, "IP_MEMORIA");
    char* puerto_km = config_get_string_value(config_swap, "PUERTO_MEMORIA");

    // 1. Crear el Archivo (.bin)
    FILE* archivo_swap = fopen(path_swap, "wb+");
    void* bloque_vacio = calloc(1, tam_total_swap);
    fwrite(bloque_vacio, 1, tam_total_swap, archivo_swap);
    free(bloque_vacio);
    fflush(archivo_swap); 

    // 2. Conectarse a Kernel Memory (Eliseo)
    int conexion_km = crear_conexion(ip_km, puerto_km);
    if (conexion_km == -1) {
        log_error(logger_swap, "No se pudo conectar a Kernel Memory");
        return EXIT_FAILURE;
    }

    // 3. Handshake inicial (Le pasamos los datos que pide la consigna)
    enviar_codigo_operacion(conexion_km, HANDSHAKE_SWAP_MEMORIA);
    send(conexion_km, &tam_bloque, sizeof(int), 0);
    send(conexion_km, &tam_total_swap, sizeof(int), 0);
    log_info(logger_swap, "## Conectado a Kernel Memory");

    // 4. Bucle infinito esperando órdenes de lectura/escritura
    int seguir = 1;
    while(seguir) {
        int cod_op = recibir_operacion(conexion_km);
        uint32_t nro_bloque;
        
        switch(cod_op) {
            case ESCRIBIR_BLOQUE_SWAP:
                recv(conexion_km, &nro_bloque, sizeof(uint32_t), MSG_WAITALL);
                void* datos_a_escribir = malloc(tam_bloque);
                recv(conexion_km, datos_a_escribir, tam_bloque, MSG_WAITALL);
                
                fseek(archivo_swap, nro_bloque * tam_bloque, SEEK_SET);
                fwrite(datos_a_escribir, 1, tam_bloque, archivo_swap);
                fflush(archivo_swap);
                
                log_info(logger_swap, "## Escritura del bloque: %d", nro_bloque);
                enviar_codigo_operacion(conexion_km, RESPUESTA_OK);
                free(datos_a_escribir);
                break;
                
            case LEER_BLOQUE_SWAP:
                recv(conexion_km, &nro_bloque, sizeof(uint32_t), MSG_WAITALL);
                
                void* buffer_lectura = malloc(tam_bloque);
                fseek(archivo_swap, nro_bloque * tam_bloque, SEEK_SET);
                fread(buffer_lectura, 1, tam_bloque, archivo_swap);
                
                log_info(logger_swap, "## Lectura del bloque: %d", nro_bloque);
                enviar_codigo_operacion(conexion_km, RESPUESTA_OK);
                send(conexion_km, buffer_lectura, tam_bloque, 0);
                free(buffer_lectura);
                break;

            case -1:
                log_error(logger_swap, "Desconexión del Kernel Memory.");
                seguir = 0;
                break;
        }
    }

    fclose(archivo_swap);
    log_destroy(logger_swap);
    config_destroy(config_swap);
    liberar_conexion(conexion_km);
    return EXIT_SUCCESS;
}