#include "../include/limpieza.h"
#include <stdlib.h>
#include <stdio.h>

/*
 * Función auxiliar utilizada por las colecciones de las commons (listas/colas) 
 * para liberar la memoria dinámica de un Bloque de Control de Proceso (PCB).
 */
void destruir_pcb(void* elemento) {
    t_pcb* pcb = (t_pcb*) elemento;
    
    // 1. Liberar el string del path
    if (pcb->path_script != NULL) {
        free(pcb->path_script);
    }
    
    // 2. Liberar la tabla de segmentos y cada segmento adentro
    if (pcb->tabla_segmentos != NULL) {
        list_destroy_and_destroy_elements(pcb->tabla_segmentos, free);
    }
    
    // 3. Matar la estructura principal
    free(pcb);
}

/*
 * Libera de forma segura los recursos asociados a la representación 
 * de una CPU dentro de las estructuras del planificador.
 */
void destruir_cpu(void* elemento) {
    t_cpu_informacion* cpu = (t_cpu_informacion*) elemento;
    if (cpu->identificador != NULL) free(cpu->identificador);
    free(cpu);
}

/*
 * Elimina la estructura de una interfaz de entrada/salida (I/O).
 */
void destruir_io(void* elemento) {
    t_io_informacion* io = (t_io_informacion*) elemento;
    if (io->cola_bloqueados != NULL) {
        list_destroy_and_destroy_elements(io->cola_bloqueados, free);
    }
    free(io->nombre);
    free(io->tipo);
    free(io);
}

void destruir_pedido(void* elemento) {
    t_pedido* pedido = (t_pedido*) elemento;
    if (pedido->path != NULL) {
        free(pedido->path);
    }
    free(pedido);
}
/*
 * Rutina central de "Apagado Seguro" (Graceful Shutdown).
 */
void terminar_programa(int señal) {
    log_warning(logger_global, "¡Apagando el Scheduler de forma segura!");

    if (contexto_global != NULL) {
        
        // 1. Limpieza de Sockets
        if(contexto_global->socket_km_operaciones != -1) close(contexto_global->socket_km_operaciones);
        if(contexto_global->socket_km_alertas != -1) close(contexto_global->socket_km_alertas);

        // 2. Liberar Diccionarios (Sin destruir los elementos internos, ya que se destruyen en las colas)
        if (contexto_global->diccionario_pcbs != NULL)
            dictionary_destroy(contexto_global->diccionario_pcbs);
            
        if (contexto_global->diccionario_mutexes != NULL)
            dictionary_destroy(contexto_global->diccionario_mutexes);

        // 3. Vaciar Colas de Procesos Simples
        if (contexto_global->cola_ready != NULL)
            list_destroy_and_destroy_elements(contexto_global->cola_ready, destruir_pcb);
            
        if (contexto_global->cola_exit != NULL)
            queue_destroy_and_destroy_elements(contexto_global->cola_exit, destruir_pcb);
            
        if (contexto_global->lista_susp_ready != NULL)
            list_destroy_and_destroy_elements(contexto_global->lista_susp_ready, destruir_pcb);

        if (contexto_global->cola_pedidos != NULL)
            queue_destroy_and_destroy_elements(contexto_global->cola_pedidos, destruir_pedido);
            
        if (contexto_global->buzon_procesos_finalizados_espera != NULL)
            queue_destroy_and_destroy_elements(contexto_global->buzon_procesos_finalizados_espera, destruir_pcb);

        // 4. Limpieza Estructuras Multinivel (CMN)
        if (contexto_global->colas_ready != NULL) {
            for (int i = 0; i < contexto_global->cantidad_prioridades; i++) {
                if (contexto_global->colas_ready[i] != NULL) {
                    list_destroy_and_destroy_elements(contexto_global->colas_ready[i], destruir_pcb);
                }
                pthread_mutex_destroy(&(contexto_global->m_colas_ready[i]));
            }
            free(contexto_global->colas_ready);
            free(contexto_global->m_colas_ready);
        }

        // 5. Hardware (CPU e IO)
        if (contexto_global->diccionario_io != NULL)
            dictionary_destroy_and_destroy_elements(contexto_global->diccionario_io, destruir_io);
            
        if (contexto_global->cpus_conectadas != NULL)
            list_destroy_and_destroy_elements(contexto_global->cpus_conectadas, destruir_cpu);

        // 6. Sincronización (Mutex y Semáforos)
        pthread_mutex_destroy(&(contexto_global->m_cola_ready));
        pthread_mutex_destroy(&(contexto_global->m_cola_exit));
        pthread_mutex_destroy(&(contexto_global->m_pedidos)); 
        pthread_mutex_destroy(&(contexto_global->m_pid));     
        pthread_mutex_destroy(&(contexto_global->m_cpus));
        pthread_mutex_destroy(&(contexto_global->m_diccionario_io));
        pthread_mutex_destroy(&(contexto_global->m_susp_ready));
        pthread_mutex_destroy(&(contexto_global->m_buzon_eventos));
        pthread_mutex_destroy(&(contexto_global->m_pausa_planificacion));
        
        sem_destroy(&(contexto_global->sem_procesos_ready));
        sem_destroy(&(contexto_global->sem_cpu_libre));
        sem_destroy(&(contexto_global->sem_procesos_new));
        sem_destroy(&(contexto_global->sem_compactacion));
        sem_destroy(&(contexto_global->sem_evento_en_buzon));
        sem_destroy(&(contexto_global->sem_recursos_liberados));

        // 7. Liberar el contenedor principal 
        free(contexto_global);
        contexto_global = NULL;
    }

    if (logger_global != NULL) log_destroy(logger_global);
    if (config_global != NULL) config_destroy(config_global);
    
    printf("Apagado completo. ¡Adiós!\n");
    exit(EXIT_SUCCESS); 
}