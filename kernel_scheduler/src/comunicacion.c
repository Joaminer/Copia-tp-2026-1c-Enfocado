#include "../include/comunicacion.h"
#include "../include/memoria.h" 
#include "../include/limpieza.h" 
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../utils/src/utils/sockets.h"
#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/protocolo.h"
#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/estructuras.h"

/*
 * Actúa como un enrutador inicial para cada cliente que se conecta.
 */
void *router_de_clientes(void *arg) {
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket = args->socket_cliente;

    int codigo_operacion = recibir_operacion(socket);

    switch (codigo_operacion) {
        case HANDSHAKE_CPU_DISPATCH:
            manejar_cpu_dispatch(args); 
            break;
        case HANDSHAKE_CPU_INTERRUPT:     
            manejar_cpu_interrupt(args);
            break;
        case HANDSHAKE_IO_KERNEL:
            manejar_io(args); 
            break;
        default:
            log_error(args->logger, "Cliente desconocido intentó conectarse (Opcode: %d)", codigo_operacion);
            close(socket);
            free(args);
    }
    return NULL;
}


void manejar_cpu_dispatch(t_args_cliente* args) {
    int id_num;
    recv(args->socket_cliente, &id_num, sizeof(int), MSG_WAITALL);
    
    char buffer_id[20];
    sprintf(buffer_id, "CPU_%d", id_num);
    char* id_cpu = strdup(buffer_id);

    log_info(args->logger, "## %s Conectada al Dispatch", id_cpu);
    registrar_cpu_en_listado(id_cpu, args->socket_cliente, contexto_global);
    
    while(1) {
        int cod = recibir_operacion(args->socket_cliente);
        log_info(args->logger, "DEBUG: Recibí código de operación: %d", cod); 


        if (cod == -1) {
            log_warning(args->logger, "%s desconectada", id_cpu);
            break; 
        }
        switch(cod) {
          
            case INIT_PROC:
                atender_init_proc(args); //OK
                break;
            case EXIT:
                atender_exit(args);//OK
                break;

            // --- SINCRONIZACIÓN (MUTEX) ---
            case MUTEX_CREATE:
                atender_mutex_create(args);//OK
                break;
            case MUTEX_LOCK:
                atender_mutex_lock(args);//OK
                break;
            case MUTEX_UNLOCK:
                atender_mutex_unlock(args);//ok
                break;




            // --- MEMORIA ---
            case MEM_ALLOC:
                atender_mem_alloc(args);//ok
                break;
            case MEM_FREE:
                atender_mem_free(args);//ok
                break;

            // --- ENTRADA / SALIDA ---
            case IO_SYSCALL:   
                atender_io_syscall(args);
                break;

            // --- CONTROL DE PLANIFICACIÓN ---
            case PCB_DISPATCH: 
               logica_proceso_devuelto(args); 
               break;
            default:
                log_error(args->logger, "Código de operación desconocido desde CPU: %d", cod);
                break;
        }
    }
    
    eliminar_cpu_de_listado(id_cpu, contexto_global);
    free(id_cpu);
    close(args->socket_cliente);
    free(args);
}



//AHORA TENGO QUE REPENSAR LA FUNCION DE ABAJOOOOO
void manejar_cpu_interrupt(t_args_cliente* args) {
    int id_num;
    recv(args->socket_cliente, &id_num, sizeof(int), MSG_WAITALL);
    
    char buffer_id[20];
    sprintf(buffer_id, "CPU_%d", id_num);
    log_info(args->logger, "## %s Conectada al Interrupt", buffer_id);

    bool cpu_encontrada = false;
    for(int intentos = 0; intentos < 100; intentos++) {
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
            if(strcmp(cpu->identificador, buffer_id) == 0) {
                cpu->socket_interrupt = args->socket_cliente;
                cpu_encontrada = true;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));
        
        if (cpu_encontrada) break;
        usleep(10000); 
    }

    if (cpu_encontrada) {
        sem_post(&(contexto_global->sem_cpu_libre)); 
    } else {
        log_error(args->logger, "Llegó un Interrupt de %s pero nunca se conectó por Dispatch!", buffer_id);
    }
    
    free(args); 
}

void registrar_cpu_en_listado(char* id, int socket, t_informacion_planificador* contexto_global) {
    t_cpu_informacion* nueva_cpu = malloc(sizeof(t_cpu_informacion));
    
    nueva_cpu->identificador = strdup(id);
    nueva_cpu->socket_dispatch = socket;
    nueva_cpu->socket_interrupt = -1; 
    nueva_cpu->esta_libre = true;
    nueva_cpu->pid_ejecutando = -1;

    pthread_mutex_lock(&(contexto_global->m_cpus));
    list_add(contexto_global->cpus_conectadas, nueva_cpu);
    pthread_mutex_unlock(&(contexto_global->m_cpus));
}

void eliminar_cpu_de_listado(char* id, t_informacion_planificador* contexto_global) {
    bool es_la_cpu_buscada(void* elemento) {
        t_cpu_informacion* cpu = (t_cpu_informacion*) elemento;
        return strcmp(cpu->identificador, id) == 0; 
     }

    pthread_mutex_lock(&(contexto_global->m_cpus));
    t_cpu_informacion* cpu_a_borrar = list_remove_by_condition(contexto_global->cpus_conectadas, es_la_cpu_buscada);
    pthread_mutex_unlock(&(contexto_global->m_cpus));

    if (cpu_a_borrar != NULL) {
        free(cpu_a_borrar->identificador);
        free(cpu_a_borrar);
    }
}

// --- FUNCIONES DE I/O CORREGIDAS (SIN DUPLICADOS) ---

void registrar_io_en_diccionario(char* nombre, char* tipo, int socket, t_informacion_planificador* contexto_global) {
    t_io_informacion* nueva_io = malloc(sizeof(t_io_informacion));
    nueva_io->nombre = strdup(nombre);
    nueva_io->tipo = strdup(tipo);
    nueva_io->socket = socket;
    nueva_io->cola_bloqueados = list_create(); 
    pthread_mutex_init(&(nueva_io->m_cola), NULL);
    // pthread_mutex_init(&(nueva_io->m_uso_interfaz), NULL); // Cerrojo de uso

    pthread_mutex_lock(&(contexto_global->m_diccionario_io)); 
    dictionary_put(contexto_global->diccionario_io, nombre, nueva_io);
    pthread_mutex_unlock(&(contexto_global->m_diccionario_io)); 

    log_info(logger_global, "## IO %s conectada - Tipo: %s", nombre, tipo);
}

void manejar_io(t_args_cliente* args) {
    // 1. Drenamos el OpCode 'MENSAJE'
    int op = recibir_operacion(args->socket_cliente);
    if (op != MENSAJE) return;

    // 2. Registramos la IO
    uint32_t size;
    recv(args->socket_cliente, &size, sizeof(uint32_t), MSG_WAITALL);
    char* nombre_io = malloc(size);
    recv(args->socket_cliente, nombre_io, size, MSG_WAITALL);
    char* tipo = strdup(nombre_io); 

    registrar_io_en_diccionario(nombre_io, tipo, args->socket_cliente, contexto_global);
    
    // El socket queda vivo y libre para que los hilos lo usen.
    free(nombre_io); free(tipo);
    free(args);
}

void* handle_io_sleep(void* args) {
    t_io_sleep_args* sleep_args = (t_io_sleep_args*)args;

    // pthread_mutex_lock(&(sleep_args->io->m_uso_interfaz));

    enviar_codigo_operacion(sleep_args->io->socket, IO_SYSCALL);
    send(sleep_args->io->socket, &(sleep_args->pcb->pid), sizeof(uint32_t), 0);
    send(sleep_args->io->socket, &(sleep_args->sleep_time_ms), sizeof(uint32_t), 0);

    if (recibir_operacion(sleep_args->io->socket) == IO_FIN_OK) {
        uint32_t pid_terminado;
        recv(sleep_args->io->socket, &pid_terminado, sizeof(uint32_t), MSG_WAITALL);

        log_info(logger_global, "## (%d) finalizó espera (SLEEP) y pasa a READY", sleep_args->pcb->pid);

        pthread_mutex_lock(&(contexto_global->m_cola_ready));
        sleep_args->pcb->estado_actual = READY;
        list_add(contexto_global->cola_ready, sleep_args->pcb);
        pthread_mutex_unlock(&(contexto_global->m_cola_ready));
        sem_post(&(contexto_global->sem_procesos_ready));
    }

    // pthread_mutex_unlock(&(sleep_args->io->m_uso_interfaz));
    free(sleep_args);
    return NULL;
}

void logica_io_syscall(t_args_cliente* args) {
    t_log* logger_global = args->logger;
    int socket_cpu = args->socket_cliente;
    t_informacion_planificador* ctx = contexto_global;

    char* interface_name = recv_string(socket_cpu);
    
    pthread_mutex_lock(&(ctx->m_diccionario_io));
    t_io_informacion* io = dictionary_get(ctx->diccionario_io, interface_name);
    pthread_mutex_unlock(&(ctx->m_diccionario_io));

    if (io == NULL) {
        log_error(logger_global, "Syscall fallida: Interfaz %s no conectada", interface_name);
        free(interface_name);
        return;
    }

    if (strcmp(interface_name, "SLEEP") == 0) {
        uint32_t time = recv_uint32(socket_cpu);
        
        recibir_operacion(socket_cpu); 
        t_pcb* pcb = recibir_pcb(socket_cpu);
        pcb->estado_actual = BLOCK;

        t_io_sleep_args* args_sleep = malloc(sizeof(t_io_sleep_args));
        args_sleep->pcb = pcb;
        args_sleep->sleep_time_ms = time;
        args_sleep->io = io; 

        pthread_t thread;
        pthread_create(&thread, NULL, handle_io_sleep, (void*)args_sleep);
        pthread_detach(thread);
    } 
    else if (strcmp(interface_name, "STDIN") == 0 || strcmp(interface_name, "STDOUT") == 0) {
        uint32_t addr = recv_uint32(socket_cpu);
        uint32_t size = recv_uint32(socket_cpu);

        recibir_operacion(socket_cpu); 
        t_pcb* pcb = recibir_pcb(socket_cpu);
        pcb->estado_actual = BLOCK;

        t_io_std_args* args_std = malloc(sizeof(t_io_std_args));
        args_std->pcb = pcb;
        args_std->size = size;
        args_std->memory_accesses = translate_logical_to_list(pcb, addr, size);
        args_std->io = io; 

        pthread_t thread;
        void* (*handler)(void*) = (strcmp(interface_name, "STDIN") == 0) ? handle_io_stdin : handle_io_stdout;
        pthread_create(&thread, NULL, handler, (void*)args_std);
        pthread_detach(thread);
    }

    free(interface_name);

    pthread_mutex_lock(&(ctx->m_cpus));
    for(int i = 0; i < list_size(ctx->cpus_conectadas); i++) {
        t_cpu_informacion* cpu = list_get(ctx->cpus_conectadas, i);
        if(cpu->socket_dispatch == socket_cpu) {
            cpu->esta_libre = true; 
            cpu->pid_ejecutando = -1;
            break;
        }
    }
    pthread_mutex_unlock(&(ctx->m_cpus));

    sem_post(&(ctx->sem_cpu_libre)); 
}

void liberar_mutexes_proceso(uint32_t pid) {
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    
    t_list* lista_mutexes = dictionary_elements(contexto_global->diccionario_mutexes);
    
    for(int i = 0; i < list_size(lista_mutexes); i++) {
        t_mutex_simulado* m = list_get(lista_mutexes, i);
        if(m->pid_duenio == pid) {
            // Liberamos el mutex (similar a la lógica de UNLOCK)
            if(!queue_is_empty(m->cola_bloqueados)) {
                t_pcb* pcb_despierto = queue_pop(m->cola_bloqueados);
                m->pid_duenio = pcb_despierto->pid;
                
                // Poner el despertado en READY
                pthread_mutex_lock(&(contexto_global->m_cola_ready));
                pcb_despierto->estado_actual = READY;
                list_add(contexto_global->cola_ready, pcb_despierto);
                pthread_mutex_unlock(&(contexto_global->m_cola_ready));
                sem_post(&(contexto_global->sem_procesos_ready));
            } else {
                m->valor = 1;
                m->pid_duenio = -1;
            }
        }
    }
    list_destroy(lista_mutexes);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));
}

void logica_proceso_devuelto(t_args_cliente* args) {
    t_pcb *pcb_recibido = recibir_pcb(args->socket_cliente);
    if (pcb_recibido == NULL) return;

    switch(pcb_recibido->estado_actual) {
        case EXIT:
            log_info(args->logger, "Finaliza el proceso %d - Motivo: SUCCESS", pcb_recibido->pid);
            
            // --- NUEVO: Avisar a la Memoria para que limpie ---
            enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
            send(contexto_global->socket_km_operaciones, &(pcb_recibido->pid), sizeof(uint32_t), 0);
            recibir_operacion(contexto_global->socket_km_operaciones); // Esperamos confirmación
            
            // --- NUEVO: Liberar Mutexes (si el proceso tenía alguno tomado) ---
            // IMPORTANTE: Esto evita que otros procesos queden bloqueados forever.
            liberar_mutexes_proceso(pcb_recibido->pid); 

            // Mover el PCB a la cola de EXIT
            pthread_mutex_lock(&(contexto_global->m_cola_exit));
            queue_push(contexto_global->cola_exit, pcb_recibido);
            pthread_mutex_unlock(&(contexto_global->m_cola_exit));
            break;

        case READY: 
            log_info(args->logger, "PID: %d - Desalojado por Fin de Quantum", pcb_recibido->pid);
            pthread_mutex_lock(&(contexto_global->m_cola_ready));
            list_add(contexto_global->cola_ready, pcb_recibido);
            pthread_mutex_unlock(&(contexto_global->m_cola_ready));
            sem_post(&(contexto_global->sem_procesos_ready));
            break;
            
        default: 
            log_warning(args->logger, "Estado no manejado: %d. Destruyendo PCB para evitar fugas.", pcb_recibido->estado_actual);
            destruir_pcb(pcb_recibido); 
            break;
    }

    pthread_mutex_lock(&(contexto_global->m_cpus));
    for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
        t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
        if(cpu->socket_dispatch == args->socket_cliente) {
            cpu->esta_libre = true; 
            cpu->pid_ejecutando = -1;
            break;
        }
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));
    sem_post(&(contexto_global->sem_cpu_libre));
}

void logica_mutex_create(t_args_cliente* args) {
    uint32_t tamanio;
    recv(args->socket_cliente, &tamanio, sizeof(uint32_t), MSG_WAITALL);
    char* nombre_recurso = malloc(tamanio);
    recv(args->socket_cliente, nombre_recurso, tamanio, MSG_WAITALL);

    t_recurso* nuevo_recurso = malloc(sizeof(t_recurso));
    nuevo_recurso->nombre_recurso = strdup(nombre_recurso);
    nuevo_recurso->pid_duenio = -1; // -1 significa que arranca libre
    nuevo_recurso->cola_bloqueados = queue_create();

    
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    dictionary_put(contexto_global->diccionario_mutexes, nombre_recurso, nuevo_recurso);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    log_info(args->logger, "Se creó el Mutex: %s", nombre_recurso);

    // Devolvemos el PCB a la CPU para que siga ejecutando la siguiente instrucción
    t_pcb* pcb = recibir_pcb(args->socket_cliente);
    enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);

    free(nombre_recurso);
    free(pcb);
}

void logica_mutex_lock(t_args_cliente* args) {
    uint32_t tamanio;
    recv(args->socket_cliente, &tamanio, sizeof(uint32_t), MSG_WAITALL);
    char* nombre_recurso = malloc(tamanio);
    recv(args->socket_cliente, nombre_recurso, tamanio, MSG_WAITALL);

    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_recurso* recurso = dictionary_get(contexto_global->diccionario_mutexes, nombre_recurso);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    if (recurso == NULL) {
        log_error(args->logger, "El recurso %s no existe! Mandando proceso a EXIT.", nombre_recurso);
        pcb->estado_actual = EXIT;
        
        pthread_mutex_lock(&(contexto_global->m_cola_exit));
        queue_push(contexto_global->cola_exit, pcb);
        pthread_mutex_unlock(&(contexto_global->m_cola_exit));

        // Liberamos la CPU de tu array global
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
            if(cpu->socket_dispatch == args->socket_cliente) {
                cpu->esta_libre = true; 
                cpu->pid_ejecutando = -1;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));
        sem_post(&(contexto_global->sem_cpu_libre));

    } else {
        if (recurso->pid_duenio == -1) {
            // El recurso está libre, el proceso se lo apropia
            recurso->pid_duenio = pcb->pid;
            log_info(args->logger, "PID %d tomó el Mutex %s", pcb->pid, nombre_recurso);
            enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH); 
        } else {
            // El recurso está ocupado. El proceso queda bloqueado.
            log_info(args->logger, "PID %d bloqueado esperando Mutex %s (Dueño actual: %d)", pcb->pid, nombre_recurso, recurso->pid_duenio);
            pcb->estado_actual = BLOCK;
            queue_push(recurso->cola_bloqueados, pcb);
            
            // Liberamos la CPU para que trabaje con otro proceso 
            pthread_mutex_lock(&(contexto_global->m_cpus));
            for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
                t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
                if(cpu->socket_dispatch == args->socket_cliente) {
                    cpu->esta_libre = true; 
                    cpu->pid_ejecutando = -1;
                    break;
                }
            }
            pthread_mutex_unlock(&(contexto_global->m_cpus));
            sem_post(&(contexto_global->sem_cpu_libre));
        }
    }
    free(nombre_recurso);
}

void logica_mutex_unlock(t_args_cliente* args) {
    uint32_t tamanio;
    recv(args->socket_cliente, &tamanio, sizeof(uint32_t), MSG_WAITALL);
    char* nombre_recurso = malloc(tamanio);
    recv(args->socket_cliente, nombre_recurso, tamanio, MSG_WAITALL);

    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_recurso* recurso = dictionary_get(contexto_global->diccionario_mutexes, nombre_recurso);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    if (recurso != NULL && recurso->pid_duenio == pcb->pid) {
        log_info(args->logger, "PID %d liberó el Mutex %s", pcb->pid, nombre_recurso);
        recurso->pid_duenio = -1; // Lo soltamos
        
        // Si hay alguien bloqueado esperando este mutex, lo despertamos
        if (!queue_is_empty(recurso->cola_bloqueados)) {
            t_pcb* pcb_desbloqueado = queue_pop(recurso->cola_bloqueados);
            recurso->pid_duenio = pcb_desbloqueado->pid; 
            
            log_info(args->logger, "PID %d despertó y se apropió del Mutex %s", pcb_desbloqueado->pid, nombre_recurso);
            
            // Lo mandamos a READY
            pcb_desbloqueado->estado_actual = READY;
            pthread_mutex_lock(&(contexto_global->m_cola_ready));
            list_add(contexto_global->cola_ready, pcb_desbloqueado);
            pthread_mutex_unlock(&(contexto_global->m_cola_ready));
            sem_post(&(contexto_global->sem_procesos_ready));
        }
    } else if (recurso != NULL && recurso->pid_duenio != pcb->pid) {
        log_warning(args->logger, "PID %d intentó liberar Mutex %s pero no es el dueño!", pcb->pid, nombre_recurso);
    }

    // El proceso que hizo UNLOCK sigue su ejecución
    enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
    free(nombre_recurso);
}

void* handle_io_stdin(void* args) {
    t_io_std_args* std_args = (t_io_std_args*)args;

    log_info(logger_global, "[DEBUG-STDIN] Hilo iniciado para PID %d. Pidiendo Mutex...", std_args->pcb->pid);
    // pthread_mutex_lock(&(std_args->io->m_uso_interfaz));
    log_info(logger_global, "[DEBUG-STDIN] Mutex adquirido. Enviando orden a IO...");

    enviar_codigo_operacion(std_args->io->socket, MENSAJE);
    send(std_args->io->socket, &(std_args->pcb->pid), sizeof(uint32_t), 0);
    send(std_args->io->socket, &(std_args->size), sizeof(uint32_t), 0);

    log_info(logger_global, "[DEBUG-STDIN] Orden enviada. Esperando RESPUESTA (OpCode) del usuario...");
    int respuesta_io = recibir_operacion(std_args->io->socket);
    log_info(logger_global, "[DEBUG-STDIN] OpCode recibido desde STDIN: %d", respuesta_io);

    // Ampliamos la tolerancia por si el IO devuelve otro OpCode
    if(respuesta_io == RESPUESTA_OK || respuesta_io == MENSAJE || respuesta_io == IO_FIN_OK) {
        log_info(logger_global, "[DEBUG-STDIN] OpCode válido. Ejecutando recv_string() para leer el texto...");
        
      
        char* input_usuario = recv_string(std_args->io->socket);
        
        log_info(logger_global, "[DEBUG-STDIN] ¡Texto recibido!: '%s'. Enviando a Kernel Memory...", input_usuario);
        
        send_memory_write_request(contexto_global->socket_km_operaciones, std_args->pcb->pid, std_args->memory_accesses, input_usuario, std_args->size);
        
        log_info(logger_global, "[DEBUG-STDIN] Enviado a Memoria. Esperando confirmación de Memoria...");
        int r_mem = recibir_operacion(contexto_global->socket_km_operaciones);
        
        if (r_mem == RESPUESTA_OK) {
            log_info(logger_global, "## (%d) finalizó IO (STDIN) y pasa a READY", std_args->pcb->pid);
            pthread_mutex_lock(&(contexto_global->m_cola_ready));
            std_args->pcb->estado_actual = READY;
            list_add(contexto_global->cola_ready, std_args->pcb);
            pthread_mutex_unlock(&(contexto_global->m_cola_ready));
            sem_post(&(contexto_global->sem_procesos_ready));
        }
        free(input_usuario);
    } else {
        log_error(logger_global, "[DEBUG-STDIN] ERROR: Llegó OpCode %d, se esperaba OK/MENSAJE", respuesta_io);
    }
    
    list_destroy_and_destroy_elements(std_args->memory_accesses, free);
    // pthread_mutex_unlock(&(std_args->io->m_uso_interfaz));
    log_info(logger_global, "[DEBUG-STDIN] Mutex liberado y memoria limpiada.");
    free(std_args);
    return NULL;
}
void* handle_io_stdout(void* args) {
    t_io_std_args* std_args = (t_io_std_args*)args;

    // 1. Bloquea la interfaz para uso exclusivo.
    // pthread_mutex_lock(&(std_args->io->m_uso_interfaz));

    send_memory_read_request(contexto_global->socket_km_operaciones, std_args->pcb->pid, std_args->memory_accesses, std_args->size);
    
    if (recibir_operacion(contexto_global->socket_km_operaciones) == RESPUESTA_OK) {
        char* data_from_memory = (char*)recv_memory_buffer(contexto_global->socket_km_operaciones, std_args->size);
        
        char* safe_string = calloc(1, std_args->size + 1);
        memcpy(safe_string, data_from_memory, std_args->size);
        
        enviar_codigo_operacion(std_args->io->socket, MENSAJE);
        send(std_args->io->socket, &(std_args->pcb->pid), sizeof(uint32_t), 0);
        send_message(std_args->io->socket, safe_string);
        
        int respuesta_io = recibir_operacion(std_args->io->socket);
        
        if(respuesta_io == RESPUESTA_OK || respuesta_io == MENSAJE || respuesta_io == IO_FIN_OK) {
            log_info(logger_global, "## (%d) finalizó IO (STDOUT) y pasa a READY", std_args->pcb->pid);
            
            pthread_mutex_lock(&(contexto_global->m_cola_ready));
            std_args->pcb->estado_actual = READY;
            list_add(contexto_global->cola_ready, std_args->pcb);
            pthread_mutex_unlock(&(contexto_global->m_cola_ready));
            sem_post(&(contexto_global->sem_procesos_ready));
        } else {
            
            log_error(logger_global, "FATAL STDOUT: Se esperaba OK/MENSAJE pero llegó el OpCode %d", respuesta_io);
        }
        free(data_from_memory);
        free(safe_string);
    } else {
        log_error(logger_global, "La Memoria rechazó la lectura (No devolvió RESPUESTA_OK)");
    }

    list_destroy_and_destroy_elements(std_args->memory_accesses, free);
    // pthread_mutex_unlock(&(std_args->io->m_uso_interfaz));
    free(std_args);
    return NULL;
}