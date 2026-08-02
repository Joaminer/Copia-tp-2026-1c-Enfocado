#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/protocolo.h"
#include <string.h>
#include <time.h>
#include <errno.h>

#include "../include/limpieza.h"         
#include "../include/planificadores.h"        

void* hilo_io_sleep(void* args);
void* hilo_io_stdin(void* args);
void* hilo_io_stdout(void* args);


void reemplazar_pcb_viejo(t_pcb* pcb_nuevo) {
    if (pcb_nuevo == NULL) return;
    
    char pid_str[15];
    sprintf(pid_str, "%d", pcb_nuevo->pid);
    
    // 1. Sacamos el PCB viejo del diccionario global
    t_pcb* pcb_viejo = (t_pcb*) dictionary_remove(contexto_global->diccionario_pcbs, pid_str);

    // 2. Lo destruimos completamente para liberar sus 520 bytes
    if (pcb_viejo != NULL) {
        // La CPU no serializa los campos que administra el Scheduler (prioridad, quantum,
        // path_script), por lo que el PCB que vuelve los trae en 0/NULL. Los conservamos del
        // PCB viejo para no perder la prioridad (y la herencia) tras cada syscall/desalojo.
        pcb_nuevo->prioridad = pcb_viejo->prioridad;
        pcb_nuevo->prioridad_original = pcb_viejo->prioridad_original;
        pcb_nuevo->quantum = pcb_viejo->quantum;
        if (pcb_nuevo->path_script == NULL && pcb_viejo->path_script != NULL) {
            pcb_nuevo->path_script = pcb_viejo->path_script; // transferimos la propiedad
            pcb_viejo->path_script = NULL; // evitamos el doble free
        }
        destruir_pcb(pcb_viejo);
    }
    
    // 4. Guardamos el PCB nuevo y completo en el diccionario
    dictionary_put(contexto_global->diccionario_pcbs, pid_str, pcb_nuevo);
}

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
    reemplazar_pcb_viejo(pcb_solicitante);

    log_info(args->logger, "## (%d) - Solicitó syscall: INIT_PROC", pcb_solicitante->pid);

    // 3. Crear el Pedido
    t_pedido* pedido = malloc(sizeof(t_pedido));
    pedido->path = strdup(path_nuevo);
    pedido->prioridad = prioridad_nueva;

    // 4. Meter en cola y avisar al Largo Plazo (Igual)
    pthread_mutex_lock(&(contexto_global->m_pedidos));
    queue_push(contexto_global->cola_pedidos, pedido);
    pthread_mutex_unlock(&(contexto_global->m_pedidos));

    sem_post(&(contexto_global->sem_procesos_new));

    // 5. El proceso solicitante vuelve a READY
    agregar_proceso_a_ready(contexto_global, pcb_solicitante);

    marcar_cpu_libre(args->socket_cliente);

    // 6. AVISAR A LOS PLANIFICADORES
    sem_post(&(contexto_global->sem_procesos_ready)); 
    sem_post(&(contexto_global->sem_cpu_libre));      

    // Limpieza
    free(path_nuevo);
}


void atender_exit(t_args_cliente* args) {
    // 1. Recibimos el PCB que mandó la CPU 
    t_pcb* pcb = recibir_pcb(args->socket_cliente);
    if (pcb == NULL) return;
    log_info(args->logger, "## (%d) - Solicitó syscall: EXIT", pcb->pid);

    //  DESTRUCCIÓN DEL PCB VIEJO (CASO ESPECIAL EXIT) 
    // Como el proceso muere, lo sacamos del diccionario pero NO volvemos a meter el nuevo.
    char pid_str[15];
    sprintf(pid_str, "%d", pcb->pid);
    t_pcb* pcb_viejo = (t_pcb*) dictionary_remove(contexto_global->diccionario_pcbs, pid_str);
    if (pcb_viejo != NULL) {
        destruir_pcb(pcb_viejo);
    }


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
    pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    recibir_operacion(contexto_global->socket_km_operaciones);
    pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

    // 5. Mover el PCB (el nuevo) a la cola de EXIT global
    pthread_mutex_lock(&(contexto_global->m_cola_exit));
    queue_push(contexto_global->cola_exit, pcb);
    pthread_mutex_unlock(&(contexto_global->m_cola_exit));
    
    marcar_cpu_libre(args->socket_cliente);

    // 7. LIBERAR LA CPU
    sem_post(&(contexto_global->sem_cpu_libre));

    // El proceso finalizó y liberó su memoria: reevaluar los procesos suspendidos
    sem_post(&(contexto_global->sem_recursos_liberados));
}


//  SINCRONIZACIÓN (MUTEX) 

void atender_mutex_create(t_args_cliente* args) {
    char* nombre_mutex = recv_string(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    if (pcb == NULL) {
        log_error(args->logger, "Error al recibir PCB en MUTEX_CREATE");
        free(nombre_mutex);
        return;
    }
    
    reemplazar_pcb_viejo(pcb);

    log_info(args->logger, "## (%d) - Solicitó syscall: MUTEX_CREATE", pcb->pid);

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

    agregar_proceso_a_ready(contexto_global, pcb);
    marcar_cpu_libre(args->socket_cliente);

    sem_post(&(contexto_global->sem_procesos_ready));
    sem_post(&(contexto_global->sem_cpu_libre)); 

    free(nombre_mutex);
}

void atender_mutex_lock(t_args_cliente* args) {
    char* nombre_mutex = recv_string(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    reemplazar_pcb_viejo(pcb);

    log_info(args->logger, "## (%d) - Solicitó syscall: MUTEX_LOCK", pcb->pid);

    // Sostenemos m_mutexes sobre TODA la sección crítica (no lo soltamos tras el get):
    // así el mutex y la herencia de prioridad se manipulan sin race.
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_mutex_simulado* mutex = dictionary_get(contexto_global->diccionario_mutexes, nombre_mutex);

    if (mutex == NULL) {
        pthread_mutex_unlock(&(contexto_global->m_mutexes));
        log_error(args->logger, "Error: El mutex %s no existe.", nombre_mutex);
        agregar_proceso_a_ready(contexto_global, pcb);
        sem_post(&(contexto_global->sem_procesos_ready));
        sem_post(&(contexto_global->sem_cpu_libre));
        free(nombre_mutex);
        return;
    }

    if (mutex->valor == 1) {
        mutex->valor = 0;
        mutex->pid_duenio = pcb->pid;

        log_info(args->logger, "## (%d) Toma el Mutex %s", pcb->pid, nombre_mutex);

        agregar_proceso_a_ready(contexto_global, pcb);
        sem_post(&(contexto_global->sem_procesos_ready));
    }
    else {
        log_info(args->logger, "## (%d) - Bloqueado por: %s", pcb->pid, nombre_mutex);
        pcb->estado_actual = BLOCK;
        queue_push(mutex->cola_bloqueados, pcb);

        char pid_duenio_str[15];
        sprintf(pid_duenio_str, "%d", mutex->pid_duenio);
        t_pcb* pcb_duenio = dictionary_get(contexto_global->diccionario_pcbs, pid_duenio_str);

        if (pcb_duenio != NULL) {
            // Recalculamos la prioridad heredada mirando TODOS los mutex del dueño (un solo nivel).
            uint32_t nueva = recalcular_prioridad_heredada(pcb_duenio->pid, pcb_duenio->prioridad_original);
            if (nueva != pcb_duenio->prioridad) {
                uint32_t vieja = pcb_duenio->prioridad;
                log_info(args->logger, "## Inversión de prioridad: PID %d hereda prioridad %d del PID %d",
                    pcb_duenio->pid, nueva, pcb->pid);
                log_info(args->logger, "## %d Cambio de prioridad: %d - %d", pcb_duenio->pid, vieja, nueva);
                pcb_duenio->prioridad = nueva;
                aplicar_efecto_por_estado(pcb_duenio, vieja, nueva);
            }
        }
    }

    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    marcar_cpu_libre(args->socket_cliente);
    sem_post(&(contexto_global->sem_cpu_libre));

    free(nombre_mutex);
}

void atender_mutex_unlock(t_args_cliente* args) {
    char* nombre_mutex = recv_string(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    t_pcb* pcb_llamador = recibir_pcb(args->socket_cliente); 

    reemplazar_pcb_viejo(pcb_llamador);

    log_info(args->logger, "## (%d) - Solicitó syscall: MUTEX_UNLOCK", pcb_llamador->pid);

    // Sostenemos m_mutexes sobre TODA la sección crítica (reasignación de dueño + recálculo
    // de herencia), y lo soltamos recién antes de encolar al llamador.
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_mutex_simulado* mutex = dictionary_get(contexto_global->diccionario_mutexes, nombre_mutex);

    if (mutex == NULL || mutex->pid_duenio != pcb_llamador->pid) {
        pthread_mutex_unlock(&(contexto_global->m_mutexes));
        log_error(args->logger, "Error: PID %d no es dueño de %s o no existe.", pcb_llamador->pid, nombre_mutex);
        agregar_proceso_a_ready(contexto_global, pcb_llamador);
        sem_post(&(contexto_global->sem_procesos_ready));
        sem_post(&(contexto_global->sem_cpu_libre));
        free(nombre_mutex);
        return;
    }

    log_info(args->logger, "## (%d) Libera el Mutex %s", pcb_llamador->pid, nombre_mutex);

    if (!queue_is_empty(mutex->cola_bloqueados)) {
        t_pcb* pcb_despierto = queue_pop(mutex->cola_bloqueados);
        mutex->pid_duenio = pcb_despierto->pid;

        log_info(args->logger, "## (%d) Toma el Mutex %s", pcb_despierto->pid, nombre_mutex);

        // El nuevo dueño puede heredar prioridad de los que sigan esperando (este u otros mutex).
        // Recalculamos ANTES de encolar, así entra directo a la cola correcta con un solo
        // chequeo de desalojo (igual que el llamador); no hace falta reubicar.
        uint32_t nueva_nd = recalcular_prioridad_heredada(pcb_despierto->pid, pcb_despierto->prioridad_original);
        if (nueva_nd != pcb_despierto->prioridad) {
            log_info(args->logger, "## %d Cambio de prioridad: %d - %d", pcb_despierto->pid, pcb_despierto->prioridad, nueva_nd);
            pcb_despierto->prioridad = nueva_nd;
        }

        agregar_proceso_a_ready(contexto_global, pcb_despierto);
        sem_post(&(contexto_global->sem_procesos_ready));
    }
    else {
        mutex->valor = 1;
        mutex->pid_duenio = -1;
        log_info(args->logger, "Mutex %s queda libre.", nombre_mutex);
    }

    // Recalculamos la prioridad del que LIBERA con los mutex que TODAVÍA conserva (no volvemos
    // ciego a prioridad_original: puede seguir heredando de otros mutex que aún posee).
    uint32_t nueva_ll = recalcular_prioridad_heredada(pcb_llamador->pid, pcb_llamador->prioridad_original);
    if (nueva_ll != pcb_llamador->prioridad) {
        log_info(args->logger, "## %d Cambio de prioridad: %d - %d", pcb_llamador->pid, pcb_llamador->prioridad, nueva_ll);
        pcb_llamador->prioridad = nueva_ll;
    }

    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // El llamador se encola DESPUÉS de recalcular, así entra directo a la cola correcta.
    agregar_proceso_a_ready(contexto_global, pcb_llamador);
    marcar_cpu_libre(args->socket_cliente);

    sem_post(&(contexto_global->sem_procesos_ready));
    sem_post(&(contexto_global->sem_cpu_libre));

    free(nombre_mutex);
}
void destructor_segmento_completo(void* elemento) {
    t_segmento* s = (t_segmento*) elemento;
    if (s->bloques_swap != NULL) {
        list_destroy(s->bloques_swap); // Borra la lista interna
    }
    free(s);
}

/*
 * Vuelve a pedirle a Kernel Memory la tabla de segmentos de un Proceso y la deja
 * actualizada en su PCB.
 * Hace falta cada vez que KM reubica los segmentos: tanto al compactar como al
 * des-suspender. KM actualiza su propia copia y responde OK, pero la base física que
 * quedó en el PCB sigue siendo la vieja; si no se refresca, la MMU traduce con una
 * base incorrecta (y si el proceso venía suspendido, con la base centinela -1).
 * Toma m_socket_km_operaciones: el que llama NO debe tenerlo tomado.
 */
void refrescar_tabla_segmentos(t_pcb* pcb) {
    if (pcb == NULL) return;
    if (pcb->tabla_segmentos == NULL) pcb->tabla_segmentos = list_create();

    pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, PEDIDO_TABLA_SEGMENTOS);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);

    if (recibir_operacion(contexto_global->socket_km_operaciones) == RESPUESTA_OK) {
        uint32_t cant;
        recv(contexto_global->socket_km_operaciones, &cant, sizeof(uint32_t), MSG_WAITALL);

        list_clean_and_destroy_elements(pcb->tabla_segmentos, destructor_segmento_completo);
        for (uint32_t j = 0; j < cant; j++) {
            t_segmento* s = malloc(sizeof(t_segmento));
            recv(contexto_global->socket_km_operaciones, &(s->id_segmento), sizeof(int), MSG_WAITALL);
            recv(contexto_global->socket_km_operaciones, &(s->base_fisica), sizeof(uint32_t), MSG_WAITALL);
            recv(contexto_global->socket_km_operaciones, &(s->tamanio), sizeof(uint32_t), MSG_WAITALL);
            s->bloques_swap = list_create();
            list_add(pcb->tabla_segmentos, s);
        }
    }
    pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
}


void atender_mem_alloc(t_args_cliente* args) {
    uint32_t id_segmento = recv_uint32(args->socket_cliente);
    uint32_t tamanio = recv_uint32(args->socket_cliente); 
    recibir_operacion(args->socket_cliente); 
    t_pcb* pcb_actual = recibir_pcb(args->socket_cliente);

    reemplazar_pcb_viejo(pcb_actual);

    log_info(args->logger, "## (%d) - Solicitó syscall: MEM_ALLOC", pcb_actual->pid);

    pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, CREACION_SEGMENTO);
    send(contexto_global->socket_km_operaciones, &(pcb_actual->pid), sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &tamanio, sizeof(uint32_t), 0);
    op_code respuesta = recibir_operacion(contexto_global->socket_km_operaciones);
    pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

    bool se_compacto = false;
    if (respuesta == REQUIERE_COMPACTACION) {
        se_compacto = true;
        log_info(logger_global, "## Inicio de compactación");
        
        pthread_mutex_lock(&(contexto_global->m_pausa_planificacion));
        contexto_global->planificacion_pausada = true;

        // --- NUEVO: ESPERAR A QUE TERMINEN LAS IO EN CURSO ---
        pthread_mutex_lock(&(contexto_global->mx_barrera_io));
        contexto_global->compactacion_pendiente = true; // Nadie más entra a IO
        pthread_mutex_unlock(&(contexto_global->mx_barrera_io));

        while (1) {
            pthread_mutex_lock(&(contexto_global->mx_barrera_io));
            if (contexto_global->procesos_en_io == 0) {
                pthread_mutex_unlock(&(contexto_global->mx_barrera_io));
                break;
            }
            pthread_mutex_unlock(&(contexto_global->mx_barrera_io));
            usleep(20000); // Polling 20ms
        }
        // -----------------------------------------------------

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

        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, EJECUTAR_COMPACTACION);
        recibir_operacion(contexto_global->socket_km_operaciones); 
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
        log_info(logger_global, "## Fin de compactación");

        // La compactación movió todos los segmentos: cada PCB necesita su tabla al día.
        t_list* todos_los_pcbs = dictionary_elements(contexto_global->diccionario_pcbs);
        for (int i = 0; i < list_size(todos_los_pcbs); i++) {
            refrescar_tabla_segmentos(list_get(todos_los_pcbs, i));
        }
        list_destroy(todos_los_pcbs);

        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, CREACION_SEGMENTO);
        send(contexto_global->socket_km_operaciones, &(pcb_actual->pid), sizeof(uint32_t), 0);
        send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(uint32_t), 0);
        send(contexto_global->socket_km_operaciones, &tamanio, sizeof(uint32_t), 0);
        respuesta = recibir_operacion(contexto_global->socket_km_operaciones);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        contexto_global->planificacion_pausada = false;
        pthread_mutex_unlock(&(contexto_global->m_pausa_planificacion));

        // --- NUEVO: LIBERAR LA COMPUERTA PARA NUEVAS IO ---
        pthread_mutex_lock(&(contexto_global->mx_barrera_io));
        contexto_global->compactacion_pendiente = false;
        pthread_mutex_unlock(&(contexto_global->mx_barrera_io));
        // -------------------------------------------------
    } // ¡Acá estaba la llave duplicada que rompía todo!

    if (respuesta == RESPUESTA_OK) {
        uint32_t base_fisica_recibida;
        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        recv(contexto_global->socket_km_operaciones, &base_fisica_recibida, sizeof(uint32_t), MSG_WAITALL);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        t_segmento* nuevo_segmento = malloc(sizeof(t_segmento));
        nuevo_segmento->id_segmento = id_segmento;
        nuevo_segmento->tamanio = tamanio;
        nuevo_segmento->base_fisica = base_fisica_recibida;
        nuevo_segmento->bloques_swap = list_create();
        
        list_add(pcb_actual->tabla_segmentos, nuevo_segmento);

        enviar_pcb(args->socket_cliente, pcb_actual, PCB_DISPATCH);
        // Re-despacho del mismo proceso: bajo RR arranca un quantum nuevo
        lanzar_quantum_si_corresponde(args->socket_cliente, pcb_actual);
    }
    else {
        // No hay espacio ni siquiera compactando: el proceso finaliza por Out Of Memory.
        pcb_actual->estado_actual = EXIT;
        pcb_actual->motivo_exit = MOTIVO_OUT_OF_MEMORY;

        log_info(args->logger, "## (%d) finalizó su ejecución con motivo de OUT_OF_MEMORY", pcb_actual->pid);

        // Avisar a Kernel Memory para que libere las estructuras del proceso.
        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
        send(contexto_global->socket_km_operaciones, &(pcb_actual->pid), sizeof(uint32_t), 0);
        recibir_operacion(contexto_global->socket_km_operaciones);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        // Sacar del diccionario (el proceso muere) antes de moverlo a EXIT.
        char pid_str_oom[15];
        sprintf(pid_str_oom, "%d", pcb_actual->pid);
        dictionary_remove(contexto_global->diccionario_pcbs, pid_str_oom);

        pthread_mutex_lock(&(contexto_global->m_cola_exit));
        queue_push(contexto_global->cola_exit, pcb_actual);
        pthread_mutex_unlock(&(contexto_global->m_cola_exit));
        marcar_cpu_libre(args->socket_cliente);
        sem_post(&(contexto_global->sem_cpu_libre));

        // El proceso finalizó por OOM y liberó su memoria: reevaluar los suspendidos
        sem_post(&(contexto_global->sem_recursos_liberados));
    }

    // Si hubo compactación, la memoria se defragmentó: reevaluar los suspendidos
    if (se_compacto) sem_post(&(contexto_global->sem_recursos_liberados));
}

void atender_mem_free(t_args_cliente* args) {
    uint32_t id_segmento = recv_uint32(args->socket_cliente);
    int opcode_desalojo = recibir_operacion(args->socket_cliente);
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    reemplazar_pcb_viejo(pcb);

    log_info(args->logger, "## (%d) - Solicitó syscall: MEM_FREE", pcb->pid);

    pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, ELIMINACION_SEGMENTO);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(int), 0);
    recibir_operacion(contexto_global->socket_km_operaciones); 
    pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

    log_info(args->logger, "Segmento %d liberado para PID %d", id_segmento, pcb->pid);

    enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
    // Re-despacho del mismo proceso: bajo RR arranca un quantum nuevo
    lanzar_quantum_si_corresponde(args->socket_cliente, pcb);

    // Se liberó memoria: reevaluar los procesos suspendidos
    sem_post(&(contexto_global->sem_recursos_liberados));
}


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
    log_info(args->logger, "## (%d) - Solicitó syscall: %s", pcb->pid, nombre_interfaz);
    reemplazar_pcb_viejo(pcb);

    log_info(logger_global, "## (%d) Pasa del estado EXEC al estado BLOCK", pcb->pid);
    pcb->estado_actual = BLOCK; 

    pthread_mutex_lock(&(contexto_global->m_diccionario_io));
    t_io_informacion* io = dictionary_get(contexto_global->diccionario_io, nombre_interfaz);
    pthread_mutex_unlock(&(contexto_global->m_diccionario_io));

    if (io == NULL) {
        log_error(logger_global, "Interfaz %s no encontrada", nombre_interfaz);
        
        //  LIMPIEZA ADICIONAL SI FALLA LA IO 
        // Como falló la IO, el proceso crashea, lo mandamos a exit
        pcb->estado_actual = EXIT;
        pthread_mutex_lock(&(contexto_global->m_cola_exit));
        queue_push(contexto_global->cola_exit, pcb);
        pthread_mutex_unlock(&(contexto_global->m_cola_exit));
        
        free(nombre_interfaz);
        return;
    }
    log_info(logger_global, "## (%d) - Bloqueado por interfaz: %s", pcb->pid, nombre_interfaz);

    // --- NUEVO: ENTRADA A LA COMPUERTA ---
    pthread_mutex_lock(&(contexto_global->mx_barrera_io));
    while (contexto_global->compactacion_pendiente) {
        pthread_mutex_unlock(&(contexto_global->mx_barrera_io));
        usleep(20000); // Duerme 20ms si hay compactación esperando
        pthread_mutex_lock(&(contexto_global->mx_barrera_io));
    }
    contexto_global->procesos_en_io++;
    pthread_mutex_unlock(&(contexto_global->mx_barrera_io));
    // -------------------------------------

    pthread_mutex_lock(&(io->m_cola));
    t_io_generico_args* task = malloc(sizeof(t_io_generico_args));
    task->pcb = pcb;
    task->p1 = param1;
    task->p2 = param2;
    sem_init(&(task->sem_fin_io), 0, 0);
    list_add(io->cola_bloqueados, task);

    //  LANZAMOS EL TIMER DE SUSPENSIÓN 
    pthread_create(&(task->timer_thread), NULL, hilo_timer_suspension, (void*)task);

    if (list_size(io->cola_bloqueados) == 1) {
        lanzar_hilo_io(io, task);
    }
    pthread_mutex_unlock(&(io->m_cola));
    marcar_cpu_libre(socket_cpu);
    sem_post(&(contexto_global->sem_cpu_libre));
    free(nombre_interfaz);
}


void lanzar_hilo_io(void* io_void, void* task_void) {
    t_io_informacion* io = (t_io_informacion*) io_void;
    t_io_generico_args* task = (t_io_generico_args*) task_void;

    t_io_thread_args* thread_args = malloc(sizeof(t_io_thread_args));
    thread_args->io = io;
    thread_args->task = task;

    pthread_t thread;
    void* (*handler)(void*);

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

    // --- NUEVO: SALIDA DE LA COMPUERTA ---
    pthread_mutex_lock(&(contexto_global->mx_barrera_io));
    contexto_global->procesos_en_io--;
    pthread_mutex_unlock(&(contexto_global->mx_barrera_io));
    // -------------------------------------

    pthread_mutex_lock(&(io->m_cola));
    t_io_generico_args* task_finalizado = list_remove(io->cola_bloqueados, 0);
    if (!list_is_empty(io->cola_bloqueados)) {
        t_io_generico_args* next_task = list_get(io->cola_bloqueados, 0);
        lanzar_hilo_io(io, next_task);
    }
    pthread_mutex_unlock(&(io->m_cola));

    if (task_finalizado != NULL) {
        sem_post(&(task_finalizado->sem_fin_io));
        pthread_join(task_finalizado->timer_thread, NULL);
    }

    if (pcb->estado_actual == BLOCK) {
        log_info(logger_global, "## (%d) finalizó IO y pasa a READY", pcb->pid);
        log_info(logger_global, "## (%d) Pasa del estado BLOCK al estado READY", pcb->pid);
        pcb->estado_actual = READY;

        agregar_proceso_a_ready(contexto_global, pcb);

        sem_post(&(contexto_global->sem_procesos_ready));
    } 
    else if (pcb->estado_actual == SUSP_BLOCK) {
        log_info(logger_global, "## (%d) finalizó IO y pasa a SUSP. READY", pcb->pid);
        log_info(logger_global, "## (%d) Pasa del estado SUSP_BLOCK al estado SUSP_READY", pcb->pid);
        pcb->estado_actual = SUSP_READY;

        // Queda como candidato a des-suspender (orden de inserción = antigüedad) y despertamos el barrido
        pthread_mutex_lock(&(contexto_global->m_susp_ready));
        list_add(contexto_global->lista_susp_ready, pcb);
        pthread_mutex_unlock(&(contexto_global->m_susp_ready));

        sem_post(&(contexto_global->sem_recursos_liberados));
    }
}

void* hilo_io_sleep(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_io_informacion* io = thread_data->io;
    t_io_generico_args* task = thread_data->task;

    enviar_codigo_operacion(io->socket, IO_SYSCALL);
    send(io->socket, &(task->pcb->pid), sizeof(uint32_t), 0);
    send(io->socket, &(task->p1), sizeof(uint32_t), 0);

    recibir_operacion(io->socket);

    uint32_t pid_basura;
    recv(io->socket, &pid_basura, sizeof(uint32_t), MSG_WAITALL);

    finalizar_y_replanificar_io(io, task->pcb);

    sem_destroy(&(task->sem_fin_io));
    free(task); free(thread_data);
    return NULL;
}

void* hilo_io_stdin(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_pcb* pcb = thread_data->task->pcb;
    uint32_t dir_fisica = thread_data->task->p1; 
    uint32_t tamanio = thread_data->task->p2;

    enviar_codigo_operacion(thread_data->io->socket, IO_SYSCALL);
    send(thread_data->io->socket, &(pcb->pid), sizeof(uint32_t), 0);
    send(thread_data->io->socket, &tamanio, sizeof(uint32_t), 0); 

    int respuesta_io = recibir_operacion(thread_data->io->socket); 
    
    if(respuesta_io == RESPUESTA_OK || respuesta_io == MENSAJE) { 
        char* texto_leido = recv_string(thread_data->io->socket);

        // El modulo de IO devuelve solo lo que se tipeo, que puede ser menos que los
        // 'tamanio' bytes que pidio el proceso (recv_string reserva justo lo que llego).
        // Copiamos a un buffer del tamaño pedido y completamos con ceros: escribir
        // 'tamanio' bytes tomandolos del buffer chico seria leer fuera de sus limites.
        char* datos = calloc(1, tamanio);
        if (texto_leido != NULL) {
            size_t recibidos = strlen(texto_leido) + 1; // el IO siempre manda el '\0'
            if (recibidos > tamanio) recibidos = tamanio;
            memcpy(datos, texto_leido, recibidos);
        }

        t_list* accesos = list_create();
        t_acceso_memoria* acceso = malloc(sizeof(t_acceso_memoria));
        acceso->direccion_fisica = dir_fisica;
        acceso->tamanio = tamanio;
        list_add(accesos, acceso);

        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        send_memory_write_request(contexto_global->socket_km_operaciones, pcb->pid, accesos, datos, tamanio);
        int respuesta_km = recibir_operacion(contexto_global->socket_km_operaciones); 
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        if (respuesta_km == RESPUESTA_OK) {
            finalizar_y_replanificar_io(thread_data->io, pcb);
        } else {
            log_error(logger_global, "Error: Kernel Memory rechazó la escritura de STDIN para PID %d", pcb->pid);
            pcb->estado_actual = EXIT;
            pthread_mutex_lock(&(contexto_global->m_cola_exit));
            queue_push(contexto_global->cola_exit, pcb);
            pthread_mutex_unlock(&(contexto_global->m_cola_exit));
            
            finalizar_y_replanificar_io(thread_data->io, pcb);
        }
        
        list_destroy_and_destroy_elements(accesos, free);
        free(datos);
        free(texto_leido);
    } else {
        log_error(logger_global, "Error STDIN: Llegó OpCode %d inesperado", respuesta_io);
        finalizar_y_replanificar_io(thread_data->io, pcb);
    }

    sem_destroy(&(thread_data->task->sem_fin_io));
    free(thread_data->task);
    free(thread_data);
    return NULL;
}

void* hilo_io_stdout(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_pcb* pcb = thread_data->task->pcb;
    uint32_t dir_fisica = thread_data->task->p1; 
    uint32_t tamanio = thread_data->task->p2;

    t_list* accesos = list_create();
    t_acceso_memoria* acceso = malloc(sizeof(t_acceso_memoria));
    acceso->direccion_fisica = dir_fisica;
    acceso->tamanio = tamanio;
    list_add(accesos, acceso);

    pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
    send_memory_read_request(contexto_global->socket_km_operaciones, pcb->pid, accesos, tamanio);
    int respuesta_km = recibir_operacion(contexto_global->socket_km_operaciones);
    
    if (respuesta_km == RESPUESTA_OK) {
        void* datos_leidos = recv_memory_buffer(contexto_global->socket_km_operaciones, tamanio);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        char* texto_a_imprimir = malloc(tamanio + 1);
        memcpy(texto_a_imprimir, datos_leidos, tamanio);
        texto_a_imprimir[tamanio] = '\0';

        enviar_codigo_operacion(thread_data->io->socket, IO_SYSCALL);
        send(thread_data->io->socket, &(pcb->pid), sizeof(uint32_t), 0);
        send_message(thread_data->io->socket, texto_a_imprimir);
        
        recibir_operacion(thread_data->io->socket); 

        finalizar_y_replanificar_io(thread_data->io, pcb);
        free(datos_leidos);
        free(texto_a_imprimir);
    } else {
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
        log_error(logger_global, "Error: Kernel Memory rechazó la lectura de STDOUT para PID %d", pcb->pid);
        pcb->estado_actual = EXIT;
        
        pthread_mutex_lock(&(contexto_global->m_cola_exit));
        queue_push(contexto_global->cola_exit, pcb);
        pthread_mutex_unlock(&(contexto_global->m_cola_exit));

        finalizar_y_replanificar_io(thread_data->io, pcb);
    }

    list_destroy_and_destroy_elements(accesos, free);
    sem_destroy(&(thread_data->task->sem_fin_io));
    free(thread_data->task);
    free(thread_data);
    return NULL;
}

void* hilo_timer_suspension(void* arg) {
    t_io_generico_args* task = (t_io_generico_args*) arg;
    t_pcb* pcb = task->pcb;

    struct timespec limite;
    clock_gettime(CLOCK_REALTIME, &limite);
    limite.tv_sec += contexto_global->suspension_timeout / 1000;
    limite.tv_nsec += (contexto_global->suspension_timeout % 1000) * 1000000L;
    if (limite.tv_nsec >= 1000000000L) {
        limite.tv_sec += 1;
        limite.tv_nsec -= 1000000000L;
    }

    int resultado;
    while ((resultado = sem_timedwait(&(task->sem_fin_io), &limite)) == -1 && errno == EINTR);

    if (resultado == 0) {
        return NULL;
    }

    if (pcb->estado_actual == BLOCK) {
        log_info(logger_global, "## (%d) Pasa del estado BLOCK al estado SUSP_BLOCK", pcb->pid);
        pcb->estado_actual = SUSP_BLOCK;

        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, SUSPENDER_PROCESO);
        send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
        recibir_operacion(contexto_global->socket_km_operaciones); 
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
    }
    return NULL;
}
