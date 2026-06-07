#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include <commons/bitarray.h>
#include "../../utils/src/utils/sockets.h"
#include "../../utils/src/utils/protocolo.h"
#include "../../utils/src/utils/estructuras.h"
// Variables Globales
t_log* logger_swap;
t_config* config_swap;
FILE* archivo_swap;
t_bitarray* bitmap_bloques;
void* puntero_bitmap;

int main(int argc, char* argv[]) {
    // 1. Inicialización
    logger_swap = log_create("swap.log", "SWAP", true, LOG_LEVEL_INFO);
    
    if (argc < 2) {
        log_error(logger_swap, "Falta el config. Uso: ./bin/swap config/swap.config");
        return EXIT_FAILURE;
    }

    config_swap = config_create(argv[1]);
    if (config_swap == NULL) {
        log_error(logger_swap, "No se pudo leer el config.");
        return EXIT_FAILURE;
    }

    // 2. Extracción de variables exactas
    char* path_swap = config_get_string_value(config_swap, "SWAP_FILE_PATH");
    int tam_total_swap = config_get_int_value(config_swap, "SWAP_FILE_SIZE");
    int tam_bloque = config_get_int_value(config_swap, "BLOCK_SIZE");
    
    // Calculamos la cantidad de bloques para el Bitmap
    int cant_bloques = tam_total_swap / tam_bloque;
    
 
    char* puerto = config_get_string_value(config_swap, "PUERTO");

    // --- 3. CREACIÓN DEL ARCHIVO FÍSICO (.bin) ---
    log_info(logger_swap, "Creando archivo SWAP de %d bytes en %s...", tam_total_swap, path_swap);
    
    // "wb+" abre para lectura/escritura binaria. Crea el archivo si no existe.
    archivo_swap = fopen(path_swap, "wb+");
    if (archivo_swap == NULL) {
        log_error(logger_swap, "Fallo al crear el archivo físico en %s", path_swap);
        return EXIT_FAILURE;
    }

    // Llenamos el archivo con ceros para reservar el espacio real en Linux
    void* bloque_vacio = calloc(1, tam_total_swap);
    fwrite(bloque_vacio, 1, tam_total_swap, archivo_swap);
    free(bloque_vacio);
    fflush(archivo_swap); 
    log_info(logger_swap, "Archivo físico inicializado con éxito.");

    // --- 4. CREACIÓN DEL BITMAP ---
    size_t bytes_bitmap = cant_bloques / 8;
    if (cant_bloques % 8 != 0) bytes_bitmap++; 
    
    puntero_bitmap = malloc(bytes_bitmap);
    memset(puntero_bitmap, 0, bytes_bitmap); // 0 = Bloque Libre
    
    bitmap_bloques = bitarray_create_with_mode(puntero_bitmap, bytes_bitmap, LSB_FIRST);
    log_info(logger_swap, "Bitmap listo: Administrando %d bloques libres.", cant_bloques);

    // --- 5. LEVANTAR EL SERVIDOR ---
    int server_fd = iniciar_servidor(NULL, puerto, logger_swap);
    if (server_fd == -1) {
        log_error(logger_swap, "Fallo al iniciar servidor en puerto %s", puerto);
        return EXIT_FAILURE;
    }
    log_info(logger_swap, "Servidor SWAP escuchando en puerto %s...", puerto);

    // --- 6. ATENCIÓN AL KERNEL MEMORY (Eliseo) ---
    int socket_km = esperar_cliente(server_fd, logger_swap);
    int operacion = recibir_operacion(socket_km);
    
   if (operacion == HANDSHAKE_SWAP_MEMORIA) { 
        log_info(logger_swap, "¡Kernel Memory conectado exitosamente al SWAP!");
        
        int seguir_escuchando = 1;
        while(seguir_escuchando) {
            int cod_op = recibir_operacion(socket_km);
            
            switch(cod_op) {
                case RESERVAR_ESPACIO_SWAP:
                    // 1. Recibir PID y cantidad de bloques
                    // 2. Buscar en tu Bitmap si tenés espacio continuo
                    // 3. Responderle OK o ERROR a Eliseo
                    break;
                    
                case ESCRIBIR_BLOQUE_SWAP:
                    // 1. Recibir qué bloque es y los datos (buffer)
                    // 2. Hacer fseek() en archivo_swap
                    // 3. Hacer fwrite() con los datos
                    // 4. Mandar RESPUESTA_OK
                    break;
                    
                case LEER_BLOQUE_SWAP:
                    // 1. Recibir qué bloque te piden
                    // 2. Hacer fseek()
                    // 3. Hacer fread()
                    // 4. Mandarle el buffer leído a Eliseo
                    break;
                    
                case LIBERAR_ESPACIO_SWAP:
                    // 1. Recibir el PID
                    // 2. Limpiar esos bloques en tu Bitmap (ponerlos en 0)
                    break;

                case -1:
                    log_error(logger_swap, "Kernel Memory se desconectó. Apagando SWAP.");
                    seguir_escuchando = 0;
                    break;
                    
                default:
                    log_warning(logger_swap, "Operación desconocida: %d", cod_op);
                    break;
            }
        }
    }

    // --- 7. APAGADO SEGURO ---
    fclose(archivo_swap);
    bitarray_destroy(bitmap_bloques);
    free(puntero_bitmap);
    log_destroy(logger_swap);
    config_destroy(config_swap);
    
    return EXIT_SUCCESS;
}