#include "../include/ciclo_instruccion.h"
#include "../include/globales_cpu.h"
#include "../include/registros.h"
#include "../../utils/src/utils/sockets.h"
#include "../../utils/src/utils/protocolo.h"
#include <commons/string.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <string.h>
#include "../../utils/src/utils/estructuras.h"
/*
 * Ejecuta el ciclo de vida completo de un proceso asignado a la CPU.
 * Consta de las etapas de Fetch (búsqueda), Decode (decodificación), 
 * Execute (ejecución) y Check Interrupt (verificación de desalojo).
 */
void iniciar_ciclo_instruccion(t_pcb* pcb_actual, int conexion_dispatch, int conexion_memoria, int conexion_interrupt) {
    log_info(logger, "¡Llegó el PID %d! Iniciando ejecución...", pcb_actual->pid);
    int seguir_ejecutando = 1;

    while (seguir_ejecutando) { 
        log_info(logger, "DEBUG: FETCHING PC: %d", pcb_actual->program_counter);
        // --- 1. FETCH ---
        log_info(logger, "DEBUG CPU: Enviando OpCode %d", PEDIDO_INSTRUCCION);
        enviar_codigo_operacion(conexion_memoria, PEDIDO_INSTRUCCION); 
        send(conexion_memoria, &(pcb_actual->pid), sizeof(uint32_t), 0);
        send(conexion_memoria, &(pcb_actual->program_counter), sizeof(uint32_t), 0);
        
        recibir_operacion(conexion_memoria); // Drena el OK
        char* instruccion_completa = recibir_instruccion(conexion_memoria);
        
        // --- 2. DECODE ---
        char** tokens = string_split(instruccion_completa, " ");
        char* opcode = tokens[0];

        // --- 3. EXECUTE ---
        if (strcmp(opcode, "SET") == 0) {
            uint32_t valor = atoi(tokens[2]);
            set_valor_registro(pcb_actual, tokens[1], valor);
            pcb_actual->program_counter++;
        }
        else if (strcmp(opcode, "SLEEP") == 0) {
            uint32_t tiempo = atoi(tokens[1]);
            log_info(logger, "## PID: %u - Ejecutando: SLEEP - %u", pcb_actual->pid, tiempo);
            
            pcb_actual->estado_actual = BLOCK;
            seguir_ejecutando = 0;
            log_info(logger, "DEBUG CPU: Enviando OpCode %d", IO_SYSCALL);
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
            log_info(logger, "DEBUG CPU: Enviando OpCode %d", IO_SYSCALL);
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
                pcb_actual->program_counter = atoi(tokens[2]); // Modifica el PC dinámicamente
            } else {
                pcb_actual->program_counter++; // Continúa el flujo normal
            }
        }else if (strcmp(opcode, "MUTEX_CREATE") == 0 || 
                 strcmp(opcode, "MUTEX_LOCK") == 0 || 
                 strcmp(opcode, "MUTEX_UNLOCK") == 0) {
            
            char* recurso = tokens[1];
            log_info(logger, "## PID: %u - Ejecutando: %s - %s", pcb_actual->pid, opcode, recurso);
            
           
            pcb_actual->program_counter++; 
            
            // 2. Detenemos la ejecución porque las operaciones de Mutex son Syscalls
            // que debe resolver el Kernel Scheduler, no la CPU.
            seguir_ejecutando = 0;
            
            // 3. Le avisamos al Scheduler qué queremos hacer.
            
            int op_code_kernel;
            if (strcmp(opcode, "MUTEX_CREATE") == 0) op_code_kernel = MUTEX_CREATE;
            else if (strcmp(opcode, "MUTEX_LOCK") == 0) op_code_kernel = MUTEX_LOCK;
            else op_code_kernel = MUTEX_UNLOCK;
            
            // 4. Se lo mandamos al Dispatch
            enviar_codigo_operacion(conexion_dispatch, op_code_kernel);
            
            // Le mandamos la longitud del nombre del recurso y el nombre en sí
            uint32_t len_recurso = strlen(recurso) + 1;
            send(conexion_dispatch, &len_recurso, sizeof(uint32_t), 0);
            send(conexion_dispatch, recurso, len_recurso, 0);
        }else if (strcmp(opcode, "MEM_FREE") == 0) {
            uint32_t id_segmento = (uint32_t)atoi(tokens[1]);
            log_info(logger, "## PID: %u - Ejecutando: MEM_FREE - ID: %u", pcb_actual->pid, id_segmento);
            
            // --- ENVÍO DE LA SYSCALL ---
            log_info(logger, "DEBUG CPU: Enviando OpCode %d", MEM_FREE);
            enviar_codigo_operacion(conexion_dispatch, MEM_FREE); 
            send(conexion_dispatch, &id_segmento, sizeof(uint32_t), 0);
            
            // IMPORTANTE: No mandar el PCB acá, el Kernel Scheduler lo tiene en su buffer
            // solo estamos esperando que el Scheduler nos responda con el PCB actualizado.
            pcb_actual->program_counter++; 
            seguir_ejecutando = 0;
            
        }else if (strcmp(opcode, "MUTEX_CREATE") == 0 || strcmp(opcode, "MUTEX_LOCK") == 0 || strcmp(opcode, "MUTEX_UNLOCK") == 0) {
            char* recurso = tokens[1];
            log_info(logger, "## PID: %u - Ejecutando: %s - Recurso: %s", pcb_actual->pid, opcode, recurso);
            
            op_code codigo_syscall;
            if(strcmp(opcode, "MUTEX_CREATE") == 0) codigo_syscall = MUTEX_CREATE;
            else if(strcmp(opcode, "MUTEX_LOCK") == 0) codigo_syscall = MUTEX_LOCK;
            else codigo_syscall = MUTEX_UNLOCK;
            
            log_info(logger, "DEBUG CPU: Enviando Syscall Mutex OpCode %d", codigo_syscall);
            enviar_codigo_operacion(conexion_dispatch, codigo_syscall);
            
            uint32_t len_recurso = strlen(recurso) + 1;
            send(conexion_dispatch, &len_recurso, sizeof(uint32_t), 0);
            send(conexion_dispatch, recurso, len_recurso, 0);
            
            pcb_actual->program_counter++;
            seguir_ejecutando = 0; // Desalojamos la CPU
        }
        else if (strcmp(opcode, "MEM_ALLOC") == 0) {
            uint32_t id_segmento = (uint32_t)atoi(tokens[1]);
            uint32_t tamanio = (uint32_t)atoi(tokens[2]);
            log_info(logger, "## PID: %u - Ejecutando: MEM_ALLOC - ID: %u - Tamaño: %u", pcb_actual->pid, id_segmento, tamanio);
            
            log_info(logger, "DEBUG CPU: Enviando OpCode %d", MEM_ALLOC);
            enviar_codigo_operacion(conexion_dispatch, MEM_ALLOC);
            send(conexion_dispatch, &id_segmento, sizeof(uint32_t), 0);
            send(conexion_dispatch, &tamanio, sizeof(uint32_t), 0);
            
            pcb_actual->program_counter++;
            seguir_ejecutando = 0; // Desalojamos la CPU
        }
        else if (strcmp(opcode, "INIT_PROC") == 0) {
            char* path = tokens[1];
            uint32_t prioridad = (uint32_t)atoi(tokens[2]);
            log_info(logger, "## PID: %u - Ejecutando: INIT_PROC - Path: %s - Prioridad: %u", pcb_actual->pid, path, prioridad);
            
            log_info(logger, "DEBUG CPU: Enviando OpCode %d", INIT_PROC);
            enviar_codigo_operacion(conexion_dispatch, INIT_PROC);
            
            uint32_t len_path = strlen(path) + 1;
            send(conexion_dispatch, &len_path, sizeof(uint32_t), 0);
            send(conexion_dispatch, path, len_path, 0);
            send(conexion_dispatch, &prioridad, sizeof(uint32_t), 0);
            
            pcb_actual->program_counter++;
            seguir_ejecutando = 0; // Desalojamos la CPU
        }
    

        // --- 4. CHECK INTERRUPT ---
        if (seguir_ejecutando) {
            op_code codigo_interrupcion;
            // Se utiliza MSG_DONTWAIT para verificar el socket sin bloquear el ciclo de ejecución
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
    
    // Retorna el contexto actualizado al Kernel Scheduler
    log_info(logger, "Devolviendo el PCB %d al Scheduler...", pcb_actual->pid);
    enviar_pcb(conexion_dispatch, pcb_actual, PCB_DISPATCH); 
    free(pcb_actual); 
}