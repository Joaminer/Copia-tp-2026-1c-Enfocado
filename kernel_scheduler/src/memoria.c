#include "../include/memoria.h"
#include <stdlib.h>
#include "../../utils/src/utils/sockets.h"

t_list* translate_logical_to_list(t_pcb* pcb, uint32_t dir_logica, uint32_t tamanio) {
    t_list* lista_accesos = list_create();
    uint32_t bytes_restantes = tamanio;
    uint32_t direccion_actual = dir_logica;

    while (bytes_restantes > 0) {
        int numero_pagina = direccion_actual / contexto_global->tam_pagina;
        int offset = direccion_actual % contexto_global->tam_pagina;

        uint32_t bytes_disponibles_en_pagina = contexto_global->tam_pagina - offset;
        uint32_t bytes_a_operar = (bytes_restantes < bytes_disponibles_en_pagina) ? bytes_restantes : bytes_disponibles_en_pagina;

        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_codigo_operacion(contexto_global->socket_km_operaciones, PEDIDO_MARCO);
        send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
        send(contexto_global->socket_km_operaciones, &numero_pagina, sizeof(int), 0);

        int marco_fisico;
        recibir_operacion(contexto_global->socket_km_operaciones);
        recv(contexto_global->socket_km_operaciones, &marco_fisico, sizeof(int), MSG_WAITALL);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

        log_info(logger_global, "Traducción MMU (PID %d): Pag. Lógica %d -> Marco Físico %d", pcb->pid, numero_pagina, marco_fisico);
        if (marco_fisico == -1) {
            log_error(logger_global, "## PID: %d - Segmentation Fault - Cancelando ejecución.", pcb->pid);

            pcb->estado_actual = EXIT;
            pthread_mutex_lock(&(contexto_global->m_cola_exit));
            queue_push(contexto_global->cola_exit, pcb);
            pthread_mutex_unlock(&(contexto_global->m_cola_exit));

            pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
            enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
            send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
            recibir_operacion(contexto_global->socket_km_operaciones);
            pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

            list_destroy_and_destroy_elements(lista_accesos, free);
            return NULL;
        }
        uint32_t direccion_fisica = (marco_fisico * contexto_global->tam_pagina) + offset;

        t_acceso_memoria* acceso = malloc(sizeof(t_acceso_memoria));
        acceso->direccion_fisica = direccion_fisica;
        acceso->tamanio = bytes_a_operar;
        list_add(lista_accesos, acceso);

        bytes_restantes -= bytes_a_operar;
        direccion_actual += bytes_a_operar;
    }

    return lista_accesos;
}
