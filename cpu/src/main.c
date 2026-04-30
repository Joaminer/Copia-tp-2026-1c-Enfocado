#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>
#include <sys/socket.h> // Necesario para MSG_DONTWAIT
#include <commons/string.h>
// Incluimos biblioteca compartida
#include "utils/sockets.h"
#include "utils/protocolo.h"
#include "utils/estructuras.h"

uint32_t get_valor_registro(t_pcb* pcb, char* registro) {
    if(strcmp(registro, "AX") == 0) return pcb->registros_cpu.AX;
    if(strcmp(registro, "BX") == 0) return pcb->registros_cpu.BX;
    if(strcmp(registro, "CX") == 0) return pcb->registros_cpu.CX;
    if(strcmp(registro, "DX") == 0) return pcb->registros_cpu.DX;
    return atoi(registro); // Por si en vez de un registro nos mandan un número directo
}
void set_valor_registro(t_pcb* pcb, char* registro, uint32_t valor) {
    if(strcmp(registro, "AX") == 0) pcb->registros_cpu.AX = valor;
    else if(strcmp(registro, "BX") == 0) pcb->registros_cpu.BX = valor;
    else if(strcmp(registro, "CX") == 0) pcb->registros_cpu.CX = valor;
    else if(strcmp(registro, "DX") == 0) pcb->registros_cpu.DX = valor;
}
int main(int argc, char* argv[]) {
    if (argc < 3) {
        printf("Uso: ./bin/cpu [Archivo Config] [Identificador]\n");
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    int id_cpu = atoi(argv[2]); 

    char log_name[30];
    sprintf(log_name, "cpu_%d.log", id_cpu);
    t_log* logger = log_create(log_name, "CPU", 1, LOG_LEVEL_INFO);
    t_config* config = config_create(path_config);

    if (config == NULL) {
        log_error(logger, "No se pudo leer el archivo de configuración.");
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    char* ip_kernel_scheduler = config_get_string_value(config, "IP_KERNEL_SCHEDULER");
    char* puerto_kernel_scheduler = config_get_string_value(config, "PUERTO_KERNEL_SCHEDULER");
    char* ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    char* puerto_kernel_memory = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");


    // --- 1. CONEXIÓN AL KERNEL SCHEDULER (DISPATCH) ---
    int conexion_dispatch = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    if (conexion_dispatch != -1) {
        log_info(logger, "Conectado al Scheduler (Puerto Dispatch)");
        enviar_codigo_operacion(conexion_dispatch, HANDSHAKE_CPU_DISPATCH);
        send(conexion_dispatch, &id_cpu, sizeof(int), 0);
    } else {
        log_error(logger, "Fallo al conectar Dispatch con Scheduler");
        return EXIT_FAILURE;
    }

    // --- 2. CONEXIÓN AL KERNEL SCHEDULER (INTERRUPT) ---
    int conexion_interrupt = crear_conexion(ip_kernel_scheduler, puerto_kernel_scheduler);
    if (conexion_interrupt != -1) {
        log_info(logger, "Conectado al Scheduler (Puerto Interrupt)");
        enviar_codigo_operacion(conexion_interrupt, HANDSHAKE_CPU_INTERRUPT);
        send(conexion_interrupt, &id_cpu, sizeof(int), 0);
    } else {
        log_error(logger, "Fallo al conectar Interrupt con Scheduler");
        return EXIT_FAILURE;
    }

    // --- 3. CONEXIÓN AL KERNEL MEMORY ---
    int conexion_memoria = crear_conexion(ip_kernel_memory, puerto_kernel_memory);
    if (conexion_memoria != -1) {
        log_info(logger, "Conectado exitosamente al Kernel Memory");
        enviar_codigo_operacion(conexion_memoria, HANDSHAKE_CPU_MEMORIA);
    } else {
        log_error(logger, "Fallo al conectar con Kernel Memory...");
        return EXIT_FAILURE;
    }

    // ===============================================================
    //            EL MOTOR DE LA CPU (CICLO DE EJECUCIÓN)
    // ===============================================================

    while (1) { 
        log_info(logger, "Esperando que el Scheduler me mande un PCB...");
        int operacion = recibir_operacion(conexion_dispatch);
        
        if (operacion == PCB_DISPATCH) {
            t_pcb* pcb_actual = recibir_pcb(conexion_dispatch);
            if(pcb_actual == NULL) break; // Si se desconecta el scheduler, salimos

            log_info(logger, "¡Llegó el PID %d! Iniciando ejecución...", pcb_actual->pid);

            int seguir_ejecutando = 1;

            while (seguir_ejecutando) { 
                
                // --- FETCH ---
                enviar_codigo_operacion(conexion_memoria, PEDIDO_INSTRUCCION); 
                send(conexion_memoria, &(pcb_actual->pid), sizeof(uint32_t), 0);
                send(conexion_memoria, &(pcb_actual->program_counter), sizeof(uint32_t), 0);
                
                recibir_operacion(conexion_memoria);
                
                char* instruccion_completa = recibir_instruccion(conexion_memoria);
                
                // --- DECODE ---
                char** tokens = string_split(instruccion_completa, " ");
                char* opcode = tokens[0];

                // --- EXECUTE ---
                if (strcmp(opcode, "SET") == 0) {
                    //ACA FALTA LA LOGICA PARA LOS REGISTRY!!!
                    pcb_actual->program_counter++;
                } 
                else if (strcmp(opcode, "SLEEP") == 0) {
                    uint32_t tiempo = atoi(tokens[1]);
                    log_info(logger, "## PID: %u - Ejecutando: SLEEP - %u", pcb_actual->pid, tiempo);
                    
                    pcb_actual->estado_actual = BLOCK;
                    seguir_ejecutando = 0;
                    
                    enviar_codigo_operacion(conexion_dispatch, IO_SYSCALL);
                    uint32_t len_sleep = strlen("SLEEP") + 1;
                    send(conexion_dispatch, &len_sleep, sizeof(uint32_t), 0);
                    send(conexion_dispatch, "SLEEP", len_sleep, 0);

                    send(conexion_dispatch, &tiempo, sizeof(uint32_t), 0);
                    pcb_actual->program_counter++;
                }
                else if (strcmp(opcode, "STDIN") == 0 || strcmp(opcode, "STDOUT") == 0) {
                    uint32_t dir_logica = get_valor_registro(pcb_actual, tokens[1]);
                    uint32_t tamanio = get_valor_registro(pcb_actual, tokens[2]);
                    
                    log_info(logger, "## PID: %u - Ejecutando: %s - %u %u", pcb_actual->pid, opcode, dir_logica, tamanio);
                    
                    pcb_actual->estado_actual = BLOCK;
                    seguir_ejecutando = 0;

                    enviar_codigo_operacion(conexion_dispatch, IO_SYSCALL);
                    uint32_t len_opcode = strlen(opcode) + 1;
                    send(conexion_dispatch, &len_opcode, sizeof(uint32_t), 0);
                    send(conexion_dispatch, opcode, len_opcode, 0);

                    send(conexion_dispatch, &dir_logica, sizeof(uint32_t), 0);
                    send(conexion_dispatch, &tamanio, sizeof(uint32_t), 0);
                    pcb_actual->program_counter++;
                }
                else if (strcmp(opcode, "EXIT") == 0) {
                    log_info(logger, "## PID: %u - Ejecutando: EXIT", pcb_actual->pid);
                    pcb_actual->estado_actual = EXIT;
                    seguir_ejecutando = 0;
                } else if (strcmp(opcode, "SET") == 0) {
                    uint32_t valor = atoi(tokens[2]);
                    set_valor_registro(pcb_actual, tokens[1], valor);
                    pcb_actual->program_counter++;
                }
                else if (strcmp(opcode, "SUM") == 0) {
                    uint32_t dest = get_valor_registro(pcb_actual, tokens[1]);
                    uint32_t orig = get_valor_registro(pcb_actual, tokens[2]);
                    set_valor_registro(pcb_actual, tokens[1], dest + orig);
                    pcb_actual->program_counter++;
                }
                else if (strcmp(opcode, "SUB") == 0) {
                    uint32_t dest = get_valor_registro(pcb_actual, tokens[1]);
                    uint32_t orig = get_valor_registro(pcb_actual, tokens[2]);
                    set_valor_registro(pcb_actual, tokens[1], dest - orig);
                    pcb_actual->program_counter++;
                }
                else if (strcmp(opcode, "JNZ") == 0) {
                    uint32_t valor = get_valor_registro(pcb_actual, tokens[1]);
                    if (valor != 0) {
                        pcb_actual->program_counter = atoi(tokens[2]); // Se produce el salto
                    } else {
                        pcb_actual->program_counter++; // No salta, continúa a la siguiente
                    }
                }

                // --- CHECK INTERRUPT ---
                if (seguir_ejecutando) {
                    op_code codigo_interrupcion;
                    if (recv(conexion_interrupt, &codigo_interrupcion, sizeof(op_code), MSG_DONTWAIT) > 0) {
                        if (codigo_interrupcion == INTERRUPCION_QUANTUM) {
                            log_warning(logger, "¡Fin de Quantum! Desalojando PID %d...", pcb_actual->pid);
                            pcb_actual->estado_actual = READY; 
                            seguir_ejecutando = 0; 
                        }
                    }
                }
                
                string_array_destroy(tokens);
                free(instruccion_completa);
            }
            //  DEVOLVER EL PCB AL SCHEDULER 
            log_info(logger, "Devolviendo el PCB %d al Scheduler...", pcb_actual->pid);
            enviar_pcb(conexion_dispatch, pcb_actual, PCB_DISPATCH); 
            
            free(pcb_actual); 
        } else if (operacion == -1) {
            log_error(logger, "El Kernel Scheduler se desconectó.");
            break;
        }
    }

    //  LIMPIEZA 
    if(conexion_dispatch != -1) liberar_conexion(conexion_dispatch);
    if(conexion_interrupt != -1) liberar_conexion(conexion_interrupt);
    if(conexion_memoria != -1) liberar_conexion(conexion_memoria);
    log_destroy(logger);
    config_destroy(config);

    return EXIT_SUCCESS;
}