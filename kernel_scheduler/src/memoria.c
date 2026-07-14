#include "../include/memoria.h"
#include <stdlib.h>
#include "../../utils/src/utils/sockets.h" 

/*
 * Actúa como la Unidad de Manejo de Memoria (MMU) del sistema.
 * Recibe una dirección lógica continua y la traduce en una lista de múltiples 
 * accesos físicos fragmentados, garantizando que ninguna operación sobrepase 
 * los límites del tamaño de página configurado.
 */
t_list* translate_logical_to_list(t_pcb* pcb, uint32_t dir_logica, uint32_t tamanio) {
    t_list* lista_accesos = list_create();
    uint32_t bytes_restantes = tamanio;
    uint32_t direccion_actual = dir_logica;

    while (bytes_restantes > 0) {
        // 1. Calcula el índice de la página (o segmento) y el desplazamiento (offset) 
        // relativo dentro de la misma, dividiendo la dirección lógica actual 
        // por el tamaño de página del sistema.
        int numero_pagina = direccion_actual / contexto_global->tam_pagina;
        int offset = direccion_actual % contexto_global->tam_pagina;

        // 2. Determina la cantidad máxima de bytes que se pueden operar de forma contigua.
        // Si la petición requiere más espacio del que queda en la página actual, 
        // fragmenta la operación tomando únicamente los bytes disponibles hasta el límite.
        uint32_t bytes_disponibles_en_pagina = contexto_global->tam_pagina - offset;
        uint32_t bytes_a_operar = (bytes_restantes < bytes_disponibles_en_pagina) ? bytes_restantes : bytes_disponibles_en_pagina;

        // 3. Emite una petición síncrona hacia el módulo Kernel Memory 
        // para consultar el marco físico real (o base física) asignado a la página del proceso.
        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, PEDIDO_MARCO);
        send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
        send(contexto_global->socket_km_operaciones, &numero_pagina, sizeof(int), 0);

        // Bloquea el hilo a la espera de la respuesta con la ubicación real en hardware.
        int marco_fisico;
        recibir_operacion(contexto_global->socket_km_operaciones); 
        recv(contexto_global->socket_km_operaciones, &marco_fisico, sizeof(int), MSG_WAITALL);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        log_info(logger_global, "Traducción MMU (PID %d): Pag. Lógica %d -> Marco Físico %d", pcb->pid, numero_pagina, marco_fisico);
        if (marco_fisico == -1) {
            log_error(logger_global, "## PID: %d - Segmentation Fault - Cancelando ejecución.", pcb->pid);
            
            // 1. Mandamos el proceso a EXIT
            pcb->estado_actual = EXIT;
            pthread_mutex_lock(&(contexto_global->m_cola_exit));
            queue_push(contexto_global->cola_exit, pcb);
            pthread_mutex_unlock(&(contexto_global->m_cola_exit));

            // 2. Avisamos a Kernel Memory que libere la memoria ocupada
            pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
            enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
            send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
            recibir_operacion(contexto_global->socket_km_operaciones); 
            pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

            // 3. Destruimos la lista de accesos temporal y abortamos
            list_destroy_and_destroy_elements(lista_accesos, free);
            return NULL;
        }
        // Compone la dirección de memoria final en hardware multiplicando el número 
        // de marco por el tamaño de la página, y sumándole el desplazamiento original.
        uint32_t direccion_fisica = (marco_fisico * contexto_global->tam_pagina) + offset;

        // 4. Empaqueta el cálculo físico junto con su respectiva carga de bytes 
        // y lo anexa a la lista de tareas que la CPU o la I/O deberán ejecutar.
        t_acceso_memoria* acceso = malloc(sizeof(t_acceso_memoria));
        acceso->direccion_fisica = direccion_fisica;
        acceso->tamanio = bytes_a_operar;
        list_add(lista_accesos, acceso);

        // 5. Ajusta los punteros lógicos y descuenta los bytes ya procesados 
        // para continuar con el siguiente fragmento en la próxima iteración del ciclo.
        bytes_restantes -= bytes_a_operar;
        direccion_actual += bytes_a_operar;
    }

    return lista_accesos;
}