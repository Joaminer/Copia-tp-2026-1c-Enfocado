#include "../include/limpieza.h"
#include <stdlib.h>
#include <stdio.h>

/*
 * Función auxiliar utilizada por las colecciones de las commons (listas/colas) 
 * para liberar la memoria dinámica de un Bloque de Control de Proceso (PCB).
 * Evita la pérdida de memoria al liberar primero los atributos internos (como strings)
 * antes de destruir la estructura principal.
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
 * Se encarga de vaciar y destruir la cola interna de procesos bloqueados
 * antes de liberar las cadenas de texto dinámicas y la estructura en sí.
 */
void destruir_io(void* elemento) {
    t_io_informacion* io = (t_io_informacion*) elemento;
    list_destroy_and_destroy_elements(io->cola_bloqueados, free);
    free(io->nombre);
    free(io->tipo);
    free(io);
}

void destruir_recurso(void* arg) {
    t_recurso* recurso = (t_recurso*) arg;
    
    // 1. Liberamos el string del nombre del recurso
    if (recurso->nombre_recurso != NULL) {
        free(recurso->nombre_recurso);
    }
    
    if (recurso->cola_bloqueados != NULL) {
        queue_destroy_and_destroy_elements(recurso->cola_bloqueados, destruir_pcb);
    }
    
    // 3. Liberamos el contenedor del recurso
    free(recurso);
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
 * Se ejecuta automáticamente al interceptar una señal del sistema operativo (como SIGINT / Ctrl+C).
 * Su objetivo es recorrer todas las estructuras globales y desasignar la memoria 
 * paso a paso, garantizando que Valgrind no reporte fugas de memoria al finalizar la ejecución.
 */
void terminar_programa(int señal) {
    log_warning(logger_global, "¡Apagando el Scheduler de forma segura!");

    if (contexto_global != NULL) {
        
        // 1. Vacía las colas de estados
        // 1. Limpieza de Sockets (¡NUEVO!)
        // Cerramos los dos cables hacia la memoria
        if(contexto_global->socket_km_operaciones != -1) close(contexto_global->socket_km_operaciones);
        if(contexto_global->socket_km_alertas != -1) close(contexto_global->socket_km_alertas);

        // 2. Vaciar Colas de Procesos
        if (contexto_global->cola_ready != NULL)
            list_destroy_and_destroy_elements(contexto_global->cola_ready, destruir_pcb);
            
        // (¡NUEVO!) Limpiamos la cola de pedidos que usa el Largo Plazo
        if (contexto_global->cola_pedidos != NULL)
            queue_destroy_and_destroy_elements(contexto_global->cola_pedidos, destruir_pedido);
            
        if (contexto_global->cola_exit != NULL)
            queue_destroy_and_destroy_elements(contexto_global->cola_exit, destruir_pcb);

        if (contexto_global->buzon_procesos_finalizados_espera != NULL)
            queue_destroy_and_destroy_elements(contexto_global->buzon_procesos_finalizados_espera, destruir_pcb);

        // 3. Hardware (CPU e IO)
        if (contexto_global->diccionario_io != NULL)
            dictionary_destroy_and_destroy_elements(contexto_global->diccionario_io, destruir_io);
        
        
        if (contexto_global->diccionario_mutexes != NULL)
            dictionary_destroy_and_destroy_elements(contexto_global->diccionario_mutexes, destruir_recurso);
        // -------------------
            
        if (contexto_global->cpus_conectadas != NULL)
            list_destroy_and_destroy_elements(contexto_global->cpus_conectadas, destruir_cpu);

        // 3. Desactiva las primitivas de sincronización
        pthread_mutex_destroy(&(contexto_global->m_cola_ready));
        pthread_mutex_destroy(&(contexto_global->m_cola_new));
        pthread_mutex_destroy(&(contexto_global->m_cola_exit));
        pthread_mutex_destroy(&(contexto_global->m_cpus));
 
        pthread_mutex_destroy(&(contexto_global->m_mutexes));
        // --------------------

        // 4. Sincronización (Mutex y Semáforos)
        pthread_mutex_destroy(&(contexto_global->m_cola_ready));
        pthread_mutex_destroy(&(contexto_global->m_pedidos)); // ¡NUEVO!
        pthread_mutex_destroy(&(contexto_global->m_pid));     // ¡NUEVO!
        pthread_mutex_destroy(&(contexto_global->m_cpus));
        
        sem_destroy(&(contexto_global->sem_procesos_ready));
        sem_destroy(&(contexto_global->sem_cpu_libre));
        sem_destroy(&(contexto_global->sem_procesos_new));

        // Finalmente, libera el bloque contenedor principal
        // 5. Liberar el contenedor principal
        free(contexto_global);
    }

    log_destroy(logger_global);
    config_destroy(config_global);
    
    printf("Apagado completo. ¡Adiós!\n");
    exit(EXIT_SUCCESS); 
}