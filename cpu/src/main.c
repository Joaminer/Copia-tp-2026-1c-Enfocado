#include "../include/globales_cpu.h"
#include "../include/ciclo_instruccion.h"
#include "../include/conexion_sticks.h"
#include "../../utils/src/utils/sockets.h"
#include "../../utils/src/utils/protocolo.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>

t_log* logger = NULL;
t_config* config = NULL;
uint32_t variable_global_tam_max_segmento = 0;
t_list* lista_sticks = NULL;
int socket_km_operaciones = -1;
bool memory_stick_caido = false;

int main(int argc, char* argv[]) {
    // Ignoramos SIGPIPE para que un send() a un Memory Stick caído no mate la CPU
    signal(SIGPIPE, SIG_IGN);

    if (argc < 3) {
        printf("Uso:./bin/cpu [Archivo Config] [Identificador]\n");
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    int id_cpu = atoi(argv[2]); 

    char log_name[30];
    sprintf(log_name, "cpu_%d.log", id_cpu);
    logger = log_create(log_name, "CPU", 1, LOG_LEVEL_INFO);
    config = config_create(path_config);

    if (config == NULL) {
        log_error(logger, "No se pudo leer el archivo de configuración.");
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    lista_sticks = list_create();

    char* ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    char* puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");
    char* ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    char* puerto_kernel_memory = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");

    // --- CONEXIONES ---
    int conexion_dispatch = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    if (conexion_dispatch != -1) {
        log_info(logger, "Conectado al Scheduler (Puerto Dispatch)");
        enviar_codigo_operacion(conexion_dispatch, HANDSHAKE_CPU_DISPATCH);
        send(conexion_dispatch, &id_cpu, sizeof(int), 0);
    } else {
        log_error(logger, "Fallo al conectar Dispatch con Scheduler");
        return EXIT_FAILURE;
    }
    
    usleep(10000); // Pequeña pausa para asegurar sincronización en el Scheduler
    
    int conexion_interrupt = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    if (conexion_interrupt != -1) {
        log_info(logger, "Conectado al Scheduler (Puerto Interrupt)");
        enviar_codigo_operacion(conexion_interrupt, HANDSHAKE_CPU_INTERRUPT);
        send(conexion_interrupt, &id_cpu, sizeof(int), 0);
    } else {
        log_error(logger, "Fallo al conectar Interrupt con Scheduler");
        return EXIT_FAILURE;
    }
    
    int conexion_memoria = crear_conexion(ip_kernel_memory, puerto_kernel_memory);
    if (conexion_memoria != -1) {
        socket_km_operaciones = conexion_memoria;
        log_info(logger, "Conectado exitosamente al Kernel Memory");
        enviar_codigo_operacion(conexion_memoria, HANDSHAKE_CPU_MEMORIA);
        send(conexion_memoria, &id_cpu, sizeof(int), 0);

        // Esperamos que la memoria nos mande el tamaño maximo de segmento
        recv(conexion_memoria, &variable_global_tam_max_segmento, sizeof(uint32_t), MSG_WAITALL);
        log_info(logger, "Tamaño maximo de segmento recibido: %u", variable_global_tam_max_segmento);
        
    } else {
        log_error(logger, "Fallo al conectar con Kernel Memory...");
        return EXIT_FAILURE;
    }

    // --- BUCLE PRINCIPAL ---
    while (1) { 
        log_info(logger, "Esperando que el Scheduler me mande un PCB...");
        int operacion = recibir_operacion(conexion_dispatch);
        
        if (operacion == PCB_DISPATCH) {
            t_pcb* pcb_actual = recibir_pcb(conexion_dispatch);
            if(pcb_actual == NULL) break;

            // Al recibir un PID nos aseguramos de estar conectados a todos los Memory Sticks
            actualizar_conexiones_sticks(conexion_memoria, id_cpu);

            // Delegamos toda la lógica al nuevo módulo modularizado
            iniciar_ciclo_instruccion(pcb_actual, conexion_dispatch, conexion_memoria, conexion_interrupt);
            
        } else if (operacion == -1) {
            log_error(logger, "El Kernel Scheduler se desconectó.");
            break;
        }
    }

    // --- LIMPIEZA ---
    if(conexion_dispatch != -1) liberar_conexion(conexion_dispatch);
    if(conexion_interrupt != -1) liberar_conexion(conexion_interrupt);
    if(conexion_memoria != -1) liberar_conexion(conexion_memoria);
    for (int i = 0; i < list_size(lista_sticks); i++) {
        t_conexion_stick* conexion = list_get(lista_sticks, i);
        liberar_conexion(conexion->socket);
    }
    list_destroy_and_destroy_elements(lista_sticks, free);
    log_destroy(logger);
    config_destroy(config);

    return EXIT_SUCCESS;
}