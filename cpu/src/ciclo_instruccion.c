#include "../../utils/src/utils/sockets.h"
#include "../../utils/src/utils/protocolo.h"
#include "../../utils/src/utils/estructuras.h"
#include "../include/ciclo_instruccion.h"
#include "../include/globales_cpu.h"
#include "../include/registros.h"
#include "../include/mmu.h"
#include "../include/conexion_sticks.h"

#include <commons/string.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <string.h>
#include <commons/string.h>

/**
 * @brief Devuelve un puntero directo a la dirección de memoria del registro dentro del PCB.
 * Retorna NULL si el registro no existe.
 */
void* obtener_puntero_registro(t_pcb* pcb, char* nombre_reg) {
    // Registros de 8 bits (1 byte)
    if (string_equals_ignore_case(nombre_reg, "AX")) return &(pcb->registros_cpu.AX);
    if (string_equals_ignore_case(nombre_reg, "BX")) return &(pcb->registros_cpu.BX);
    if (string_equals_ignore_case(nombre_reg, "CX")) return &(pcb->registros_cpu.CX);
    if (string_equals_ignore_case(nombre_reg, "DX")) return &(pcb->registros_cpu.DX);
    
    // Registros de 32 bits (4 bytes)
    if (string_equals_ignore_case(nombre_reg, "EAX")) return &(pcb->registros_cpu.EAX);
    if (string_equals_ignore_case(nombre_reg, "EBX")) return &(pcb->registros_cpu.EBX);
    if (string_equals_ignore_case(nombre_reg, "ECX")) return &(pcb->registros_cpu.ECX);
    if (string_equals_ignore_case(nombre_reg, "EDX")) return &(pcb->registros_cpu.EDX);
    
    if (string_equals_ignore_case(nombre_reg, "SI")) return &(pcb->registros_cpu.SI);
    if (string_equals_ignore_case(nombre_reg, "DI")) return &(pcb->registros_cpu.DI);
    if (string_equals_ignore_case(nombre_reg, "PC")) return &(pcb->program_counter);
    return NULL;
}

/**
 * @brief Devuelve la cantidad de bytes que ocupa un registro específico.
 */
int obtener_tamanio_registro(char* registro) {
    if (strcmp(registro, "AX") == 0 || strcmp(registro, "BX") == 0 ||
        strcmp(registro, "CX") == 0 || strcmp(registro, "DX") == 0) {
        return 1; // 8 bits
    } 
    else if (strcmp(registro, "EAX") == 0 || strcmp(registro, "EBX") == 0 ||
             strcmp(registro, "ECX") == 0 || strcmp(registro, "EDX") == 0 ||
             strcmp(registro, "SI") == 0 || strcmp(registro, "DI") == 0 || // ¡ACÁ ESTÁ LA CLAVE!
             strcmp(registro, "PC") == 0) {
        return 4; // 32 bits
    }
    return 0;
}


/*
 * Ejecuta el ciclo de vida completo de un proceso asignado a la CPU.
 * Consta de las etapas de Fetch (búsqueda), Decode (decodificación), 
 * Execute (ejecución) y Check Interrupt (verificación de desalojo).
 */
void iniciar_ciclo_instruccion(t_pcb* pcb_actual, int conexion_dispatch, int conexion_memoria, int conexion_interrupt) {
    log_info(logger, "¡Llegó el PID %d! Iniciando ejecución...", pcb_actual->pid);
    int seguir_ejecutando = 1;

    while (seguir_ejecutando) { 
        log_info(logger, "## PID: %d - FETCH - Program Counter: %d", pcb_actual->pid, pcb_actual->program_counter);
        // --- 1. FETCH ---
        enviar_codigo_operacion(conexion_memoria, PEDIDO_INSTRUCCION);
        send(conexion_memoria, &(pcb_actual->pid), sizeof(uint32_t), 0);
        send(conexion_memoria, &(pcb_actual->program_counter), sizeof(uint32_t), 0);
        
        recibir_operacion(conexion_memoria); // Drena el OK
        char* instruccion_completa = recibir_instruccion(conexion_memoria);
        string_trim(&instruccion_completa);
        // --- 2. DECODE ---
        char** tokens = string_split(instruccion_completa, " ");
        char* opcode = tokens[0];
        int cant_tokens = string_array_size(tokens);
        // --- 3. EXECUTE ---
       // Usamos tu variable 'opcode' en lugar de 'comando'
        if (strcmp(opcode, "SET") == 0) {
            char* registro = tokens[1];
            uint32_t valor_a_guardar = atoi(tokens[2]);

            void* puntero_destino = obtener_puntero_registro(pcb_actual, registro);
            int tamanio = obtener_tamanio_registro(registro);

            if (puntero_destino != NULL) {
                if (tamanio == 1) {
                    uint8_t valor_8bits = (uint8_t) valor_a_guardar;
                    memcpy(puntero_destino, &valor_8bits, tamanio);
                } else if (tamanio == 4) {
                    memcpy(puntero_destino, &valor_a_guardar, tamanio);
                }
                
                log_info(logger, "## PID: %d - Ejecutando: SET - Reg: %s - Valor: %d", pcb_actual->pid, registro, valor_a_guardar);
                
                if (strcmp(registro, "PC") != 0) {
                    pcb_actual->program_counter++; 
                }
            } else {
                log_error(logger, "Error: Se intentó hacer SET en un registro inexistente (%s)", registro);
            }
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
            void* ptr_dir = obtener_puntero_registro(pcb_actual, tokens[1]);
            void* ptr_tam = obtener_puntero_registro(pcb_actual, tokens[2]);
            int tam_reg_dir = obtener_tamanio_registro(tokens[1]);
            int tam_reg_tam = obtener_tamanio_registro(tokens[2]);

            // Extraemos los valores correctos de los registros
            uint32_t dir_logica = (tam_reg_dir == 1) ? *(uint8_t*)ptr_dir : *(uint32_t*)ptr_dir;
            uint32_t tamanio = (tam_reg_tam == 1) ? *(uint8_t*)ptr_tam : *(uint32_t*)ptr_tam;
            
            log_info(logger, "## PID: %u - Ejecutando: %s - Logica: %u Tam: %u", pcb_actual->pid, opcode, dir_logica, tamanio);
            
            // --- 1. PASAMOS POR LA MMU OBLIGATORIAMENTE ---
            int dir_fisica = mmu_traducir(pcb_actual, dir_logica, tamanio, variable_global_tam_max_segmento);
            
            if (dir_fisica == -1) {
                log_error(logger, "Segmentation Fault en %s para PID %d", opcode, pcb_actual->pid);
                pcb_actual->estado_actual = EXIT;
                pcb_actual->motivo_exit = MOTIVO_SEG_FAULT;
                seguir_ejecutando = 0;
            } else {
                pcb_actual->estado_actual = BLOCK;
                seguir_ejecutando = 0;
                enviar_codigo_operacion(conexion_dispatch, IO_SYSCALL);
                
                uint32_t len_opcode = strlen(opcode) + 1;
                send(conexion_dispatch, &len_opcode, sizeof(uint32_t), 0);
                send(conexion_dispatch, opcode, len_opcode, 0);

                // Mandamos la FÍSICA al Kernel Scheduler
                send(conexion_dispatch, &dir_fisica, sizeof(uint32_t), 0);
                send(conexion_dispatch, &tamanio, sizeof(uint32_t), 0);
                pcb_actual->program_counter++;
            }
        }
        else if (strcmp(opcode, "EXIT") == 0) {
            log_info(logger, "## PID: %u - Ejecutando: EXIT", pcb_actual->pid);
            pcb_actual->estado_actual = EXIT;
            pcb_actual->motivo_exit = MOTIVO_SUCCESS;
            seguir_ejecutando = 0;
        }
        else if (strcmp(opcode, "SUM") == 0) {
    char* reg_destino = tokens[1];
    char* reg_origen = tokens[2];

    void* ptr_destino = obtener_puntero_registro(pcb_actual, reg_destino);
    void* ptr_origen = obtener_puntero_registro(pcb_actual, reg_origen);
    int tam_destino = obtener_tamanio_registro(reg_destino);
    int tam_origen = obtener_tamanio_registro(reg_origen);

    if (ptr_destino != NULL && ptr_origen != NULL) {
        // Extraemos los valores como uint32_t sin importar su tamaño original
        uint32_t val_destino = (tam_destino == 1) ? *(uint8_t*)ptr_destino : *(uint32_t*)ptr_destino;
        uint32_t val_origen = (tam_origen == 1) ? *(uint8_t*)ptr_origen : *(uint32_t*)ptr_origen;
        
        // Sumamos
        uint32_t suma = val_destino + val_origen;

        // Guardamos el resultado de vuelta en el registro destino
        if (tam_destino == 1) {
            uint8_t suma_8 = (uint8_t) suma;
            memcpy(ptr_destino, &suma_8, tam_destino);
        } else {
            memcpy(ptr_destino, &suma, tam_destino);
        }

        log_info(logger, "## PID: %d - Ejecutando: SUM - Destino: %s - Origen: %s", pcb_actual->pid, reg_destino, reg_origen);
        pcb_actual->program_counter++;
    }
}
        else if (strcmp(opcode, "SUB") == 0) {
            uint32_t dest = get_valor_registro(pcb_actual, tokens[1]);
            uint32_t orig = get_valor_registro(pcb_actual, tokens[2]);
            set_valor_registro(pcb_actual, tokens[1], dest - orig);
            log_info(logger, "## PID: %d - Ejecutando: SUB - Destino: %s - Origen: %s", pcb_actual->pid, tokens[1], tokens[2]);
            pcb_actual->program_counter++;
        }
        else if (strcmp(opcode, "JNZ") == 0) {
            uint32_t valor = get_valor_registro(pcb_actual, tokens[1]);
            log_info(logger, "## PID: %d - Ejecutando: JNZ - Reg: %s - Destino: %s", pcb_actual->pid, tokens[1], tokens[2]);
            if (valor != 0) {
                pcb_actual->program_counter = atoi(tokens[2]); // Modifica el PC dinámicamente
            } else {
                pcb_actual->program_counter++; // Continúa el flujo normal
            }
        }else if (strcmp(opcode, "MEM_FREE") == 0) {
            uint32_t id_segmento = (uint32_t)atoi(tokens[1]);
            log_info(logger, "## PID: %u - Ejecutando: MEM_FREE - ID: %u", pcb_actual->pid, id_segmento);
            
            // --- ENVÍO DE LA SYSCALL ---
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
            
            enviar_codigo_operacion(conexion_dispatch, INIT_PROC);
            
            uint32_t len_path = strlen(path) + 1;
            send(conexion_dispatch, &len_path, sizeof(uint32_t), 0);
            send(conexion_dispatch, path, len_path, 0);
            send(conexion_dispatch, &prioridad, sizeof(uint32_t), 0);
            
            pcb_actual->program_counter++;
            seguir_ejecutando = 0; // Desalojamos la CPU
        }
        else if (strcmp(opcode, "MOV_OUT") == 0) {


        if (cant_tokens < 2) {
            log_error(logger, "Error de sintaxis en el script: faltan parámetros en MOV_OUT");
            pcb_actual->estado_actual = EXIT;
            seguir_ejecutando = 0;
        } else {
        // MOV_OUT <Registro Datos>: la dirección lógica destino está en el registro DI (enunciado)
            char* reg_datos = tokens[1];

            void* ptr_datos = obtener_puntero_registro(pcb_actual, reg_datos);
            int tam_datos = obtener_tamanio_registro(reg_datos);

            if (ptr_datos != NULL) {
                // 1. La dirección lógica de destino la toma del registro DI
                uint32_t dir_logica = get_valor_registro(pcb_actual, "DI");

                // 2. Extraemos el valor a escribir (Depende de si el registro de datos es de 1 o 4 bytes)
                uint32_t valor_a_escribir = (tam_datos == 1) ? *(uint8_t*)ptr_datos : *(uint32_t*)ptr_datos;

                log_info(logger, "## PID: %d - Ejecutando: MOV_OUT - Reg_Datos: %s", pcb_actual->pid, reg_datos);

                int dir_fisica = mmu_traducir(pcb_actual, dir_logica, tam_datos, variable_global_tam_max_segmento);
                
                if (dir_fisica == -1) {
                    log_error(logger, "Segmentation Fault en MOV_OUT para PID %d", pcb_actual->pid);
                    pcb_actual->estado_actual = EXIT;
                    pcb_actual->motivo_exit = MOTIVO_SEG_FAULT;
                    seguir_ejecutando = 0;
                } else {
                    log_info(logger, "PID: %d - Acción: ESCRIBIR - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica, valor_a_escribir);

                    escribir_en_sticks(dir_fisica, tam_datos, &valor_a_escribir);
                    pcb_actual->program_counter++;
                }
            } else {
                log_error(logger, "Error en MOV_OUT: Registros no válidos.");
                pcb_actual->estado_actual = EXIT; 
                seguir_ejecutando = 0;            
            }
            }
            

        }else if (strcmp(opcode, "MOV_IN") == 0) {
            // MOV_IN <Registro Datos>: la dirección lógica origen está en el registro SI (enunciado)
            char* reg_datos = tokens[1];

            void* ptr_datos = obtener_puntero_registro(pcb_actual, reg_datos);
            int tamanio_a_leer = obtener_tamanio_registro(reg_datos);

            if (ptr_datos != NULL) {
                // La dirección lógica de origen la toma del registro SI
                uint32_t dir_logica = get_valor_registro(pcb_actual, "SI");

                log_info(logger, "## PID: %d - Ejecutando: MOV_IN - Reg_Datos: %s", pcb_actual->pid, reg_datos);

                int dir_fisica = mmu_traducir(pcb_actual, dir_logica, tamanio_a_leer, variable_global_tam_max_segmento);
                
                if (dir_fisica == -1) {
                    log_error(logger, "Segmentation Fault en MOV_IN para PID %d", pcb_actual->pid);
                    pcb_actual->estado_actual = EXIT; 
                    pcb_actual->motivo_exit = MOTIVO_SEG_FAULT;
                    seguir_ejecutando = 0;
                } else {
                    // Log unificado movido adentro tras recibir el valor
                    
                    void* buffer_leido = malloc(tamanio_a_leer);

                    if (leer_desde_sticks(dir_fisica, tamanio_a_leer, buffer_leido)) {
                        // Guardamos el valor dependiendo del tamaño
                        if (tamanio_a_leer == 1) {
                            uint8_t valor_final_8bits = 0;
                            memcpy(&valor_final_8bits, buffer_leido, 1);
                            memcpy(ptr_datos, &valor_final_8bits, 1);
                            log_info(logger, "PID: %d - Acción: LEER - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica, valor_final_8bits);
                        } else {
                            uint32_t valor_final_32bits = 0;
                            memcpy(&valor_final_32bits, buffer_leido, 4);
                            memcpy(ptr_datos, &valor_final_32bits, 4);
                            log_info(logger, "PID: %d - Acción: LEER - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica, valor_final_32bits);
                        }
                    } else {
                        log_error(logger, "No se pudo leer de los Memory Sticks.");
                    }

                    free(buffer_leido);
                    pcb_actual->program_counter++;
                }
            }
        }else if (strcmp(opcode, "MOV_IN") == 0) {
            if (cant_tokens < 2) {
                log_error(logger, "Error de sintaxis en el script: faltan parámetros en MOV_IN");
                pcb_actual->estado_actual = EXIT;
                seguir_ejecutando = 0; 
            } else {
                // Enunciado: MOV_IN RegistroDatos (Dirección lógica implícita en SI)
                char* reg_datos = tokens[1];
                char* reg_direccion = "SI"; 
                
                void* ptr_datos = obtener_puntero_registro(pcb_actual, reg_datos);
                void* ptr_direccion = obtener_puntero_registro(pcb_actual, reg_direccion);
                int tamanio_a_leer = obtener_tamanio_registro(reg_datos);
                
                if (ptr_datos != NULL && ptr_direccion != NULL) {
                    // Extraemos la dirección lógica a consultar
                    uint32_t dir_logica = *(uint32_t*)ptr_direccion;
                    
                    log_info(logger, "## PID: %d - Ejecutando: MOV_IN - Reg_Datos: %s - Reg_Dir (Implícito): %s", pcb_actual->pid, reg_datos, reg_direccion);
                    
                    int dir_fisica = mmu_traducir(pcb_actual, dir_logica, tamanio_a_leer, variable_global_tam_max_segmento);
                    
                    if (dir_fisica == -1) {
                        log_error(logger, "Segmentation Fault en MOV_IN para PID %d", pcb_actual->pid);
                        pcb_actual->estado_actual = EXIT; 
                        pcb_actual->motivo_exit = MOTIVO_SEG_FAULT;
                        seguir_ejecutando = 0;
                    } else {
                        t_list* accesos = list_create();
                        t_acceso_memoria* acceso = malloc(sizeof(t_acceso_memoria));
                        acceso->direccion_fisica = dir_fisica;
                        acceso->tamanio = tamanio_a_leer;
                        list_add(accesos, acceso);
                        send_memory_read_request(conexion_memoria, pcb_actual->pid, accesos, tamanio_a_leer);
                        
                        if(recibir_operacion(conexion_memoria) == RESPUESTA_OK) {
                            void* buffer_leido = recv_memory_buffer(conexion_memoria, tamanio_a_leer);
                            
                            // Guardamos el valor dependiendo del tamaño
                            if (tamanio_a_leer == 1) {
                                uint8_t valor_final_8bits = 0;
                                memcpy(&valor_final_8bits, buffer_leido, 1);
                                memcpy(ptr_datos, &valor_final_8bits, 1);
                                log_info(logger, "PID: %d - Acción: LEER - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica, valor_final_8bits);
                            } else {
                                uint32_t valor_final_32bits = 0;
                                memcpy(&valor_final_32bits, buffer_leido, 4);
                                memcpy(ptr_datos, &valor_final_32bits, 4);
                                log_info(logger, "PID: %d - Acción: LEER - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica, valor_final_32bits);
                            }
                            
                            free(buffer_leido);
                        } else {
                            log_error(logger, "La Memoria rechazó la lectura.");
                        }
                        list_destroy_and_destroy_elements(accesos, free);
                        pcb_actual->program_counter++;
                    }
                } else {
                    log_error(logger, "Error en MOV_IN: Registros no válidos.");
                    pcb_actual->estado_actual = EXIT; 
                    seguir_ejecutando = 0;            
                }
            }
        }
        else if (strcmp(opcode, "COPY_MEM") == 0) {
            uint32_t tamanio_a_copiar = get_valor_registro(pcb_actual, tokens[1]);
            uint32_t dir_logica_origen = get_valor_registro(pcb_actual, "SI");
            uint32_t dir_logica_destino = get_valor_registro(pcb_actual, "DI");
            
            log_info(logger, "## PID: %u - Ejecutando: COPY_MEM - Tamaño: %u", pcb_actual->pid, tamanio_a_copiar);
            
            int dir_fisica_origen = mmu_traducir(pcb_actual, dir_logica_origen, tamanio_a_copiar, variable_global_tam_max_segmento);
            int dir_fisica_destino = mmu_traducir(pcb_actual, dir_logica_destino, tamanio_a_copiar, variable_global_tam_max_segmento);
            
            if (dir_fisica_origen == -1 || dir_fisica_destino == -1) {
                log_error(logger, "Segmentation Fault en COPY_MEM para PID %d", pcb_actual->pid);
                pcb_actual->estado_actual = EXIT;
                seguir_ejecutando = 0;
            } else {
                // 1. Leer de origen
                void* buffer_leido = malloc(tamanio_a_copiar);

                if (leer_desde_sticks(dir_fisica_origen, tamanio_a_copiar, buffer_leido)) {
                    if (tamanio_a_copiar == 1) {
                        uint8_t valor_final_8bits = 0;
                        memcpy(&valor_final_8bits, buffer_leido, 1);
                        log_info(logger, "PID: %d - Acción: LEER - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica_origen, valor_final_8bits);
                        log_info(logger, "PID: %d - Acción: ESCRIBIR - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica_destino, valor_final_8bits);
                    } else {
                        uint32_t valor_final_32bits = 0;
                        memcpy(&valor_final_32bits, buffer_leido, tamanio_a_copiar < 4 ? tamanio_a_copiar : 4);
                        log_info(logger, "PID: %d - Acción: LEER - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica_origen, valor_final_32bits);
                        log_info(logger, "PID: %d - Acción: ESCRIBIR - Dirección Física: %d - Valor: %u", pcb_actual->pid, dir_fisica_destino, valor_final_32bits);
                    }

                    // 2. Escribir en destino
                    escribir_en_sticks(dir_fisica_destino, tamanio_a_copiar, buffer_leido);
                }

                free(buffer_leido);
                pcb_actual->program_counter++;
            }
        }else if (strcmp(opcode, "NOOP") == 0) {
            log_info(logger, "## PID: %d - Ejecutando: NOOP", pcb_actual->pid);
            // Simplemente no hace nada y avanza a la siguiente instrucción
            pcb_actual->program_counter++;
        } 
        else {
            // "Catch-all" para evitar loops infinitos si llega basura o typos
            log_error(logger, "Instrucción desconocida o mal formateada: %s", opcode);
            pcb_actual->estado_actual = EXIT;
            
            seguir_ejecutando = 0;
        }

        // Si se cayó un Memory Stick durante un acceso directo (MOV_IN/MOV_OUT/COPY_MEM),
        // cortamos el ciclo del proceso: ya avisamos a Kernel Memory y el BSOD está en camino.
        if (memory_stick_caido) {
            seguir_ejecutando = 0;
        }

        // --- 4. CHECK INTERRUPT ---
        if (seguir_ejecutando) {
            op_code codigo_interrupcion;
            // Se utiliza MSG_DONTWAIT para verificar el socket sin bloquear el ciclo de ejecución
            if (recv(conexion_interrupt, &codigo_interrupcion, sizeof(op_code), MSG_DONTWAIT) > 0) {
                log_info(logger, "## Interrupción recibida");
                if (codigo_interrupcion == INTERRUPCION_QUANTUM) {
                    log_warning(logger, "¡Fin de Quantum! Desalojando PID %d...", pcb_actual->pid);
                    pcb_actual->estado_actual = READY;
                    seguir_ejecutando = 0;
                } else if (codigo_interrupcion == INTERRUPCION_COMPACTACION) {
                    log_warning(logger, "Desalojando PID %d por compactación...", pcb_actual->pid);
                    pcb_actual->estado_actual = READY;
                    seguir_ejecutando = 0;
                }
            }
        }
        
        string_array_destroy(tokens);
        free(instruccion_completa);
    }
    
    // Si perdimos un Memory Stick, no devolvemos el PCB para que el Scheduler no re-planifique
    // un proceso muerto; el BSOD va a finalizar todo enseguida.
    if (memory_stick_caido) {
        destruir_pcb(pcb_actual);
        return;
    }

    // Retorna el contexto actualizado al Kernel Scheduler
    log_info(logger, "Devolviendo el PCB %d al Scheduler...", pcb_actual->pid);
    enviar_pcb(conexion_dispatch, pcb_actual, PCB_DISPATCH);
    destruir_pcb(pcb_actual);
}