#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/protocolo.h"
#include <string.h>


#include "../include/limpieza.h"         
#include "../include/planificadores.h"  
#include "../include/memoria.h"        

void* hilo_io_sleep(void* args);
void* hilo_io_stdin(void* args);
void* hilo_io_stdout(void* args);

void marcar_cpu_libre(int socket_dispatch) {
    pthread_mutex_lock(&(contexto_global->m_cpus));
    for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
        t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
        if(cpu->socket_dispatch == socket_dispatch) {
            cpu->esta_libre = true; 
            cpu->pid_ejecutando = -1;
            break;
        }
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));

    // Le avisamos a la barrera de compactacion que una CPU se libero
    if (contexto_global->planificacion_pausada) {
        sem_post(&(contexto_global->sem_compactacion));
    }
}

void atender_init_proc(t_args_cliente* args) {
    // 1. Recibir los parámetros 
    char* path_nuevo = recv_string(args->socket_cliente);
    uint32_t prioridad_nueva = recv_uint32(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    // 2. Recibir el PCB del solicitante (Desalojo)
    t_pcb* pcb_solicitante = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Syscall: INIT_PROC - Creando: %s (Prio: %u)", 
             pcb_solicitante->pid, path_nuevo, prioridad_nueva);

    // 3. Crear el "Pedido" 
    t_pedido* pedido = malloc(sizeof(t_pedido));
    pedido->path = strdup(path_nuevo);
    pedido->prioridad = prioridad_nueva;

    // 4. Meter en cola y avisar al Largo Plazo (Igual)
    pthread_mutex_lock(&(contexto_global->m_pedidos));
    queue_push(contexto_global->cola_pedidos, pedido);
    pthread_mutex_unlock(&(contexto_global->m_pedidos));

    sem_post(&(contexto_global->sem_procesos_new));

    // 5. CORRECCIÓN: El proceso solicitante vuelve a READY
    // No se lo mandamos a la CPU nosotros, dejamos que el Corto Plazo lo haga.
    agregar_proceso_a_ready(contexto_global, pcb_solicitante);


    marcar_cpu_libre(args->socket_cliente);

    // 6. AVISAR A LOS PLANIFICADORES
    sem_post(&(contexto_global->sem_procesos_ready)); // Hay alguien listo (el padre)
    sem_post(&(contexto_global->sem_cpu_libre));      // La CPU quedó libre

    // Limpieza
    free(path_nuevo);
    // IMPORTANTE: NO llamar a destruir_pcb(pcb_solicitante) acá 
    // porque el proceso sigue vivo en la cola de READY.
}
//-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void atender_exit(t_args_cliente* args) {
    // 1. Recibimos el PCB que mandó la CPU 
    t_pcb* pcb = recibir_pcb(args->socket_cliente);
    if (pcb == NULL) return;

    // 2. Cambio de estado oficial
    pcb->estado_actual = EXIT;

    // 3. LOG OBLIGATORIO DINÁMICO
    char* str_motivo = "SUCCESS";
    if (pcb->motivo_exit == MOTIVO_SEG_FAULT) {
        str_motivo = "SEG_FAULT";
    } else if (pcb->motivo_exit == MOTIVO_OUT_OF_MEMORY) {
        str_motivo = "OUT_OF_MEMORY";
    }

    log_info(args->logger, "## (%d) finalizó su ejecución con motivo de %s", pcb->pid, str_motivo);

    // 4. Avisar a Kernel Memory que el proceso ya no existe
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    
    // Esperamos que la memoria nos confirme que ya limpió todo
    recibir_operacion(contexto_global->socket_km_operaciones); 

    // 5. Mover el PCB a la cola de EXIT global
    pthread_mutex_lock(&(contexto_global->m_cola_exit));
    queue_push(contexto_global->cola_exit, pcb);
    pthread_mutex_unlock(&(contexto_global->m_cola_exit));
    marcar_cpu_libre(args->socket_cliente);

    // 6. Herencia
    char pid_str[15];
    sprintf(pid_str, "%d", pcb->pid);
    dictionary_remove(contexto_global->diccionario_pcbs, pid_str);

    // 7. LIBERAR LA CPU
    sem_post(&(contexto_global->sem_cpu_libre));
}


// --- SINCRONIZACIÓN (MUTEX) ---

void atender_mutex_create(t_args_cliente* args) {
    // 1. Recibimos el nombre
    char* nombre_mutex = recv_string(args->socket_cliente);
    
    // 2. DRENAMOS EL OPCODE 'PCB_DISPATCH' QUE ENVÍA LA CPU AL SALIR DEL CICLO
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    
    // 3. Ahora sí, el socket está limpio para recibir el PCB
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    if (pcb == NULL) {
        log_error(args->logger, "Error al recibir PCB en MUTEX_CREATE");
        free(nombre_mutex);
        return;
    }

    log_info(args->logger, "## PID: %d - Solicitó crear Mutex: %s", pcb->pid, nombre_mutex);

    // 4. Gestión del Diccionario
    pthread_mutex_lock(&(contexto_global->m_mutexes));

    if (dictionary_has_key(contexto_global->diccionario_mutexes, nombre_mutex)) {
        log_warning(args->logger, "El mutex %s ya existía.", nombre_mutex);
    } else {
        t_mutex_simulado* nuevo_mutex = malloc(sizeof(t_mutex_simulado));
        nuevo_mutex->nombre = strdup(nombre_mutex);
        nuevo_mutex->valor = 1;
        nuevo_mutex->pid_duenio = -1;
        nuevo_mutex->cola_bloqueados = queue_create();
        dictionary_put(contexto_global->diccionario_mutexes, nombre_mutex, nuevo_mutex);
        
        log_info(args->logger, "Mutex %s registrado en el sistema.", nombre_mutex);
    }

    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // 5. Ponemos el proceso en READY
    agregar_proceso_a_ready(contexto_global, pcb);
    
    marcar_cpu_libre(args->socket_cliente);

    // 6. AVISAMOS A LOS PLANIFICADORES
    sem_post(&(contexto_global->sem_procesos_ready));
    sem_post(&(contexto_global->sem_cpu_libre)); // Liberamos la CPU

    free(nombre_mutex);
}
void atender_mutex_lock(t_args_cliente* args) {
    // 1. Recibimos datos (Igual)
    char* nombre_mutex = recv_string(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Solicitó MUTEX_LOCK: %s", pcb->pid, nombre_mutex);

    // 2. Buscamos el Mutex (Igual)
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_mutex_simulado* mutex = dictionary_get(contexto_global->diccionario_mutexes, nombre_mutex);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // Caso de error: Mutex no existe -> Lo mandamos a READY para que no se trabe (o EXIT si preferís)
    if (mutex == NULL) {
        log_error(args->logger, "Error: El mutex %s no existe.", nombre_mutex);
        
       agregar_proceso_a_ready(contexto_global, pcb);
        
        sem_post(&(contexto_global->sem_procesos_ready));
        sem_post(&(contexto_global->sem_cpu_libre));
        
        free(nombre_mutex);
        return; 
    }

    // 3. DECISIÓN DE ESTADO
    
    // CASO A: EL MUTEX ESTÁ LIBRE (Transición EXEC -> READY)
    if (mutex->valor == 1) {
        mutex->valor = 0;          
        mutex->pid_duenio = pcb->pid; 
        
        log_info(args->logger, "Mutex %s asignado al PID %d", nombre_mutex, pcb->pid);

        // CORRECCIÓN: No se lo mandamos a la CPU, lo mandamos a READY
        agregar_proceso_a_ready(contexto_global, pcb);

        // Avisamos que hay alguien nuevo en READY
        sem_post(&(contexto_global->sem_procesos_ready));
    } 
    
    // CASO B: EL MUTEX ESTÁ OCUPADO
    else {
        log_info(args->logger, "## (%d) - Bloqueado por: %s", pcb->pid, nombre_mutex);
        pcb->estado_actual = BLOCK;
        queue_push(mutex->cola_bloqueados, pcb);

        // HERENCIA DE PRIORIDADES
        char pid_duenio_str[15];
        sprintf(pid_duenio_str, "%d", mutex->pid_duenio);
        t_pcb* pcb_duenio = dictionary_get(contexto_global->diccionario_pcbs, pid_duenio_str);

        // Suponiendo que 0 es la prioridad mas alta
        if (pcb_duenio != NULL && pcb->prioridad < pcb_duenio->prioridad) {
            log_info(args->logger, "## Inversión de prioridad: PID %d hereda prioridad %d del PID %d", 
            pcb_duenio->pid, pcb->prioridad, pcb->pid);
            
            // Hereda la prioridad
            pcb_duenio->prioridad = pcb->prioridad;

            // Si el dueño está actualmente en la CPU, actualizamos su info para que no sea desalojado
            pthread_mutex_lock(&(contexto_global->m_cpus));
            for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
                t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
                if (!cpu->esta_libre && cpu->pid_ejecutando == pcb_duenio->pid) {
                    cpu->prioridad_ejecutando = pcb_duenio->prioridad;
                    break;
                }
            }
            pthread_mutex_unlock(&(contexto_global->m_cpus));
        }
    }

    marcar_cpu_libre(args->socket_cliente);
    // 4. FINALIZACIÓN UNIVERSAL DE SYSCALL
    // Siempre liberamos la CPU para que el Planificador de Corto Plazo trabaje
    sem_post(&(contexto_global->sem_cpu_libre));

    free(nombre_mutex);
    // IMPORTANTE: NO llamar a destruir_pcb porque el PCB vive o en la cola_ready o en la cola del mutex.
}


void atender_mutex_unlock(t_args_cliente* args) {
    // 1. Recibimos datos (Igual)
    char* nombre_mutex = recv_string(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    t_pcb* pcb_llamador = recibir_pcb(args->socket_cliente); // El dueño de la CPU sale (Desalojo)

    log_info(args->logger, "## PID: %d - Solicitó MUTEX_UNLOCK: %s", pcb_llamador->pid, nombre_mutex);

    // 2. Buscamos el Mutex (Igual)
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_mutex_simulado* mutex = dictionary_get(contexto_global->diccionario_mutexes, nombre_mutex);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // Seguridad: Si falla, el llamador vuelve a READY para no trabarse
    if (mutex == NULL || mutex->pid_duenio != pcb_llamador->pid) {
        log_error(args->logger, "Error: PID %d no es dueño de %s o no existe.", pcb_llamador->pid, nombre_mutex);
        
       agregar_proceso_a_ready(contexto_global, pcb_llamador);
        
        sem_post(&(contexto_global->sem_procesos_ready));
        sem_post(&(contexto_global->sem_cpu_libre));
        free(nombre_mutex);
        return;
    }

    // 3. LOG OBLIGATORIO
    log_info(args->logger, "## (%d) Libera el Mutex %s", pcb_llamador->pid, nombre_mutex);

    // 4. ¿HAY PROCESOS ESPERANDO?
    if (!queue_is_empty(mutex->cola_bloqueados)) {
        t_pcb* pcb_despierto = queue_pop(mutex->cola_bloqueados);
        mutex->pid_duenio = pcb_despierto->pid;
        
        log_info(args->logger, "Mutex %s asignado al PID %d (estaba bloqueado)", nombre_mutex, pcb_despierto->pid);

        // --- PROCESO DESPIERTO VA A READY ---
        agregar_proceso_a_ready(contexto_global, pcb_despierto);

        sem_post(&(contexto_global->sem_procesos_ready));
        
        // (Opcional) Si usás CMN, podés chequear si el que despertó desaloja al que va a entrar
        // chequear_desalojo_por_prioridad(pcb_despierto); 
    } 
    else {
        mutex->valor = 1;
        mutex->pid_duenio = -1;
        log_info(args->logger, "Mutex %s queda libre.", nombre_mutex);
    }

    // 5. EL LLAMADOR TAMBIÉN VUELVE A READY
    // RESTAURACION DE PRIORIDAD
    if (pcb_llamador->prioridad != pcb_llamador->prioridad_original) {
        log_info(args->logger, "## PID %d restaura su prioridad original a %d", 
                 pcb_llamador->pid, pcb_llamador->prioridad_original);
        pcb_llamador->prioridad = pcb_llamador->prioridad_original;
    }

    // El proceso que hizo el unlock ya terminó su tarea, vuelve a la cola de listos.
    agregar_proceso_a_ready(contexto_global, pcb_llamador);

    marcar_cpu_libre(args->socket_cliente);

    sem_post(&(contexto_global->sem_procesos_ready));

    // 6. LIBERACIÓN UNIVERSAL DE CPU
    // Avisamos que la CPU está vacía. El Planificador de Corto Plazo 
    // elegirá entre pcb_llamador, pcb_despierto o cualquier otro en READY.
    sem_post(&(contexto_global->sem_cpu_libre));

    free(nombre_mutex);
    // IMPORTANTE: No destruimos a pcb_llamador porque sigue vivo en READY.
}


//--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------


void atender_mem_alloc(t_args_cliente* args) {
    uint32_t id_segmento = recv_uint32(args->socket_cliente);
    uint32_t tamanio = recv_uint32(args->socket_cliente); 
    recibir_operacion(args->socket_cliente); 
    t_pcb* pcb_actual = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Solicitó MEM_ALLOC - ID: %d - Tamaño: %d", pcb_actual->pid, id_segmento, tamanio);

    enviar_codigo_operacion(contexto_global->socket_km_operaciones, CREACION_SEGMENTO);
    send(contexto_global->socket_km_operaciones, &(pcb_actual->pid), sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &tamanio, sizeof(uint32_t), 0);

    op_code respuesta = recibir_operacion(contexto_global->socket_km_operaciones);

    if (respuesta == REQUIERE_COMPACTACION) {
        log_info(logger_global, "## Inicio de compactación solicitado por Memoria");
        
        pthread_mutex_lock(&(contexto_global->m_pausa_planificacion));
        contexto_global->planificacion_pausada = true;

        pthread_mutex_lock(&(contexto_global->m_cpus));
        int cpus_a_esperar = 0;
        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
            
            
            if(!cpu->esta_libre && cpu->socket_dispatch != args->socket_cliente) {
                enviar_codigo_operacion(cpu->socket_interrupt, INTERRUPCION_COMPACTACION);
                cpus_a_esperar++;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));

        for (int i = 0; i < cpus_a_esperar; i++) sem_wait(&(contexto_global->sem_compactacion));

        enviar_codigo_operacion(contexto_global->socket_km_operaciones, EJECUTAR_COMPACTACION);
        recibir_operacion(contexto_global->socket_km_operaciones); 
        log_info(logger_global, "## Fin de compactación. Actualizando tablas de todos los procesos...");

        // --- SINCRONIZACIÓN POST-COMPACTACIÓN ---
        t_list* todos_los_pcbs = dictionary_elements(contexto_global->diccionario_pcbs);
        for (int i = 0; i < list_size(todos_los_pcbs); i++) {
            t_pcb* p = list_get(todos_los_pcbs, i);
            
            // Le pedimos a memoria la tabla nueva para cada proceso vivo
            enviar_codigo_operacion(contexto_global->socket_km_operaciones, PEDIDO_TABLA_SEGMENTOS);
            send(contexto_global->socket_km_operaciones, &(p->pid), sizeof(uint32_t), 0);
            
            if (recibir_operacion(contexto_global->socket_km_operaciones) == RESPUESTA_OK) {
                uint32_t cant;
                recv(contexto_global->socket_km_operaciones, &cant, sizeof(uint32_t), MSG_WAITALL);
                
                // Limpiamos la tabla vieja y cargamos la nueva
                list_clean_and_destroy_elements(p->tabla_segmentos, free);
                for (uint32_t j = 0; j < cant; j++) {
                    t_segmento* s = malloc(sizeof(t_segmento));
                    recv(contexto_global->socket_km_operaciones, &(s->id_segmento), sizeof(int), MSG_WAITALL);
                    recv(contexto_global->socket_km_operaciones, &(s->base_fisica), sizeof(uint32_t), MSG_WAITALL);
                    recv(contexto_global->socket_km_operaciones, &(s->tamanio), sizeof(uint32_t), MSG_WAITALL);
                    s->bloques_swap = list_create(); // Mantenemos la estructura
                    list_add(p->tabla_segmentos, s);
                }
            }
        }
        list_destroy(todos_los_pcbs);
        // ----------------------------------------

        // Reintento de la operación original
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, CREACION_SEGMENTO);
        send(contexto_global->socket_km_operaciones, &(pcb_actual->pid), sizeof(uint32_t), 0);
        send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(uint32_t), 0);
        send(contexto_global->socket_km_operaciones, &tamanio, sizeof(uint32_t), 0);
        respuesta = recibir_operacion(contexto_global->socket_km_operaciones);

        contexto_global->planificacion_pausada = false;
        pthread_mutex_unlock(&(contexto_global->m_pausa_planificacion));
    }

    if (respuesta == RESPUESTA_OK) {
        uint32_t base_fisica_recibida;
        recv(contexto_global->socket_km_operaciones, &base_fisica_recibida, sizeof(uint32_t), MSG_WAITALL);

        t_segmento* nuevo_segmento = malloc(sizeof(t_segmento));
        nuevo_segmento->id_segmento = id_segmento;
        nuevo_segmento->tamanio = tamanio;
        nuevo_segmento->base_fisica = base_fisica_recibida;
        nuevo_segmento->bloques_swap = list_create();
        
        list_add(pcb_actual->tabla_segmentos, nuevo_segmento);

        enviar_pcb(args->socket_cliente, pcb_actual, PCB_DISPATCH); 
    } 
    else {
        pcb_actual->estado_actual = EXIT;
        pthread_mutex_lock(&(contexto_global->m_cola_exit));
        queue_push(contexto_global->cola_exit, pcb_actual);
        pthread_mutex_unlock(&(contexto_global->m_cola_exit));
        marcar_cpu_libre(args->socket_cliente);
        sem_post(&(contexto_global->sem_cpu_libre));
    }
}

void atender_mem_free(t_args_cliente* args) {
    // 1. Recibimos el ID del segmento que la CPU mandó
    uint32_t id_segmento = recv_uint32(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    // 2. Recibimos el PCB del solicitante (Desalojo)
    // Esto vacía el socket de la CPU y nos da el contexto actual del proceso
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Syscall: MEM_FREE - ID Segmento: %d", pcb->pid, id_segmento);

    // 3. Trámite con Kernel Memory
    // Le pedimos a la memoria que elimine ese segmento para este PID
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, ELIMINACION_SEGMENTO);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(int), 0);

    // 4. ESPERAR RESPUESTA DE MEMORIA
    recibir_operacion(contexto_global->socket_km_operaciones); 

    log_info(args->logger, "Segmento %d liberado para PID %d", id_segmento, pcb->pid);


    enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
}

//------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void atender_io_syscall(t_args_cliente* args) {
    int socket_cpu = args->socket_cliente;

    char* nombre_interfaz = recv_string(socket_cpu);
    
    uint32_t param1 = 0, param2 = 0;
    if (strcmp(nombre_interfaz, "SLEEP") == 0) {
        param1 = recv_uint32(socket_cpu);
    } else {
        param1 = recv_uint32(socket_cpu);
        param2 = recv_uint32(socket_cpu);
    }
    int opcode_desalojo = recibir_operacion(socket_cpu);
    t_pcb* pcb = recibir_pcb(socket_cpu);
    log_info(logger_global, "## (%d) Pasa del estado EXEC al estado BLOCK", pcb->pid);
    pcb->estado_actual = BLOCK; // <--- USANDO TU NOMBRE: estado_actual

    pthread_mutex_lock(&(contexto_global->m_diccionario_io));
    t_io_informacion* io = dictionary_get(contexto_global->diccionario_io, nombre_interfaz);
    pthread_mutex_unlock(&(contexto_global->m_diccionario_io));

    if (io == NULL) {
        log_error(logger_global, "Interfaz %s no encontrada", nombre_interfaz);
        destruir_pcb(pcb);
        free(nombre_interfaz);
        return;
    }

    log_info(logger_global, "## (%d) - Bloqueado por interfaz: %s", pcb->pid, nombre_interfaz);

    pthread_mutex_lock(&(io->m_cola));
    t_io_generico_args* task = malloc(sizeof(t_io_generico_args));
    task->pcb = pcb;
    task->p1 = param1;
    task->p2 = param2;
    list_add(io->cola_bloqueados, task);

    // --- LANZAMOS EL TIMER DE SUSPENSIÓN ---
    pthread_t thread_timer;
    pthread_create(&thread_timer, NULL, hilo_timer_suspension, (void*)task);
    pthread_detach(thread_timer);

    if (list_size(io->cola_bloqueados) == 1) {
        lanzar_hilo_io(io, task);
    }
    pthread_mutex_unlock(&(io->m_cola));
    marcar_cpu_libre(socket_cpu);
    sem_post(&(contexto_global->sem_cpu_libre));
    free(nombre_interfaz);
}


void lanzar_hilo_io(void* io_void, void* task_void) {
    // 1. Casteamos a los tipos reales según tus estructuras
    t_io_informacion* io = (t_io_informacion*) io_void;
    t_io_generico_args* task = (t_io_generico_args*) task_void;

    // 2. Preparamos los argumentos para el hilo
    t_io_thread_args* thread_args = malloc(sizeof(t_io_thread_args));
    thread_args->io = io;
    thread_args->task = task;

    pthread_t thread;
    void* (*handler)(void*);

    // 3. Seleccionamos el manejador según el nombre de la interfaz
    if (strcmp(io->nombre, "SLEEP") == 0) handler = hilo_io_sleep;
    else if (strcmp(io->nombre, "STDIN") == 0) handler = hilo_io_stdin;
    else if (strcmp(io->nombre, "STDOUT") == 0) handler = hilo_io_stdout;
    else {
        free(thread_args);
        return;
    }

    pthread_create(&thread, NULL, handler, (void*)thread_args);
    pthread_detach(thread);
}

void finalizar_y_replanificar_io(void* io_void, void* pcb_void) {
    t_io_informacion* io = (t_io_informacion*) io_void;
    t_pcb* pcb = (t_pcb*) pcb_void;

    pthread_mutex_lock(&(io->m_cola));
    list_remove(io->cola_bloqueados, 0); 
    if (!list_is_empty(io->cola_bloqueados)) {
        t_io_generico_args* next_task = list_get(io->cola_bloqueados, 0);
        lanzar_hilo_io(io, next_task);
    }
    pthread_mutex_unlock(&(io->m_cola));

    if (pcb->estado_actual == BLOCK) {
        log_info(logger_global, "## (%d) finalizó IO y pasa a READY", pcb->pid);
        log_info(logger_global, "## (%d) Pasa del estado BLOCK al estado READY", pcb->pid);
        pcb->estado_actual = READY;

       agregar_proceso_a_ready(contexto_global, pcb);

        sem_post(&(contexto_global->sem_procesos_ready));
    } 
    else if (pcb->estado_actual == SUSP_BLOCK) {
        // --- USANDO TUS NOMBRES: buzon_procesos_finalizados_espera y m_buzon_eventos ---
        log_info(logger_global, "## (%d) finalizó IO y pasa a SUSP_READY", pcb->pid); 
        log_info(logger_global, "## (%d) Pasa del estado SUSP_BLOCK al estado SUSP_READY", pcb->pid);
        pcb->estado_actual = SUSP_READY;

        pthread_mutex_lock(&(contexto_global->m_buzon_eventos));
        queue_push(contexto_global->buzon_procesos_finalizados_espera, pcb);
        pthread_mutex_unlock(&(contexto_global->m_buzon_eventos));

        sem_post(&(contexto_global->sem_evento_en_buzon));
    }
}
void* hilo_io_sleep(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_io_informacion* io = thread_data->io;
    t_io_generico_args* task = thread_data->task;

    // 1. Mandamos la orden al proceso externo de IO
    enviar_codigo_operacion(io->socket, IO_SYSCALL);
    send(io->socket, &(task->pcb->pid), sizeof(uint32_t), 0);
    send(io->socket, &(task->p1), sizeof(uint32_t), 0); // ms

    // 2. Esperamos que el módulo externo termine su usleep()
    recibir_operacion(io->socket); // Espera el IO_FIN_OK

    uint32_t pid_basura;
    recv(io->socket, &pid_basura, sizeof(uint32_t), MSG_WAITALL);
    // -------------------------------------------------------

    // 3. Finalizar y pasar al siguiente en la fila
    finalizar_y_replanificar_io(io, task->pcb);
    
    free(task); free(thread_data);
    return NULL;
}

void* hilo_io_stdin(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_pcb* pcb = thread_data->task->pcb;
    uint32_t dir_logica = thread_data->task->p1;
    uint32_t tamanio = thread_data->task->p2;

    // 1. Traducir Dir. Lógica a lista de Dir. Físicas (MMU)
    t_list* accesos = translate_logical_to_list(pcb, dir_logica, tamanio);
    
    // --- PROTECCIÓN CONTRA SEGFAULT ---
    if (accesos == NULL) {
        // La MMU ya mató al proceso, pero debemos avanzar la cola de la interfaz IO
        finalizar_y_replanificar_io(thread_data->io, pcb);
        free(thread_data->task); 
        free(thread_data);
        return NULL;
    }

    // 2. Pedir al módulo STDIN que pida al usuario el texto por consola
    enviar_codigo_operacion(thread_data->io->socket, IO_SYSCALL);
    send(thread_data->io->socket, &(pcb->pid), sizeof(uint32_t), 0);
    send(thread_data->io->socket, &tamanio, sizeof(uint32_t), 0); 
    
    // 3. Vaciamos el OpCode
    int respuesta_io = recibir_operacion(thread_data->io->socket); 
    
    if(respuesta_io == RESPUESTA_OK || respuesta_io == MENSAJE) { 
        char* texto_leido = recv_string(thread_data->io->socket);

        // 2. Enviamos el paquete de escritura usando la función limpia de protocolo
        enviar_pedido_escritura_io(contexto_global->socket_km_operaciones, pcb->pid, dir_logica, tamanio, texto_leido);
        
        // 3. Esperar confirmación de Memoria
        int respuesta_km = recibir_operacion(contexto_global->socket_km_operaciones); 

        if (respuesta_km == RESPUESTA_OK) {
            // 4. Finalizar con exito y replanificar
            finalizar_y_replanificar_io(thread_data->io, pcb);
        } else {
            log_error(logger_global, "Error: Kernel Memory rechazó la escritura de STDIN para PID %d", pcb->pid);
            
            //Si la memoria devuelve SEG_FAULT, finalizamos el proceso
            pcb->estado_actual = EXIT;
            pthread_mutex_lock(&(contexto_global->m_cola_exit));
            queue_push(contexto_global->cola_exit, pcb);
            pthread_mutex_unlock(&(contexto_global->m_cola_exit));
            
            finalizar_y_replanificar_io(thread_data->io, pcb);
        }
        
        free(texto_leido);
    } else {
        log_error(logger_global, "Error STDIN: Llegó OpCode %d inesperado", respuesta_io);
        finalizar_y_replanificar_io(thread_data->io, pcb);
    }
    
    // Liberar las estructuras del hilo
    free(thread_data->task); 
    free(thread_data);
    return NULL;
}

void* hilo_io_stdout(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_pcb* pcb = thread_data->task->pcb;
    uint32_t dir_logica = thread_data->task->p1;
    uint32_t tamanio = thread_data->task->p2;

    // 1. Traducir Dir. Lógica a lista de Dir. Físicas (MMU)
    t_list* accesos = translate_logical_to_list(pcb, dir_logica, tamanio);
    
    // --- PROTECCIÓN CONTRA SEGFAULT ---
    if (accesos == NULL) {
        // La MMU ya mató al proceso, pero debemos avanzar la cola de la interfaz IO
        finalizar_y_replanificar_io(thread_data->io, pcb);
        free(thread_data->task); 
        free(thread_data);
        return NULL;
    }

    // 2. Pedir a KERNEL MEMORY los datos de esas direcciones físicas
    send_memory_read_request(contexto_global->socket_km_operaciones, pcb->pid, accesos, tamanio);

    // 3. Esperar confirmación y datos de Kernel Memory
    int respuesta_km = recibir_operacion(contexto_global->socket_km_operaciones);
    
    if (respuesta_km == RESPUESTA_OK) {
        void* datos_leidos = recv_memory_buffer(contexto_global->socket_km_operaciones, tamanio);

        // El modulo IO STDOUT espera imprimir un string, 
        // lo convertimos al mismo formato y hacemos que termine en caracter nulo (\0)
        char* texto_a_imprimir = malloc(tamanio + 1);
        memcpy(texto_a_imprimir, datos_leidos, tamanio);
        texto_a_imprimir[tamanio] = '\0';

        // 4. Mandar esos datos formateados al modulo STDOUT fisico
        enviar_codigo_operacion(thread_data->io->socket, IO_SYSCALL);
        send(thread_data->io->socket, &(pcb->pid), sizeof(uint32_t), 0);
        send_message(thread_data->io->socket, texto_a_imprimir);
        
        // Esperamos que la consola nos devuelva el OK de que ya imprimió
        recibir_operacion(thread_data->io->socket); 

        // 5. Limpieza de buffers y replanificación del proceso
        finalizar_y_replanificar_io(thread_data->io, pcb);
        
        free(datos_leidos);
        free(texto_a_imprimir);
    } else {
        log_error(logger_global, "Error: Kernel Memory rechazó la lectura de STDOUT para PID %d", pcb->pid);
        
        // Si la memoria aborta, mandamos el proceso a EXIT 
        pcb->estado_actual = EXIT;
        
        pthread_mutex_lock(&(contexto_global->m_cola_exit));
        queue_push(contexto_global->cola_exit, pcb);
        pthread_mutex_unlock(&(contexto_global->m_cola_exit));

        finalizar_y_replanificar_io(thread_data->io, pcb);
    }

    // Liberamos las estructuras
    list_destroy_and_destroy_elements(accesos, free);
    free(thread_data->task); 
    free(thread_data);
    
    return NULL;
}

void* hilo_timer_suspension(void* arg) {
    t_io_generico_args* task = (t_io_generico_args*) arg;
    t_pcb* pcb = task->pcb;

    usleep(contexto_global->suspension_timeout * 1000);

    if (pcb->estado_actual == BLOCK) {
        log_warning(logger_global, "## PID: %d - Tiempo excedido. Pasando a SUSP_BLOCK", pcb->pid);
        pcb->estado_actual = SUSP_BLOCK;

        // Avisamos a memoria para que libere espacio (...
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, SUSPENDER_PROCESO);

        // Avisamos a memoria para que libere espacio (CP3) 
        send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
        recibir_operacion(contexto_global->socket_km_operaciones); 
    }
    return NULL;
}
