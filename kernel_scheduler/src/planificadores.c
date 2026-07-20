#include "../include/planificadores.h"
#include "../include/syscalls_cpu.h"
#include "../include/comunicacion.h" // Para usar enviar_pcb() y enviar_solicitud_creacion()
#include "../include/limpieza.h"
#include "../../utils/src/utils/protocolo.h"
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "../include/planificadores.h"
#include "../include/syscalls_cpu.h" // Porque ahí están las definiciones de los hilos IO
#include "../include/globales.h"
#include <commons/collections/list.h>
#include <commons/string.h>
#include <string.h>

t_cpu_informacion *obtener_y_ocupar_cpu_libre(t_informacion_planificador *ctx, uint32_t pid)
{
    t_cpu_informacion *cpu_asignada = NULL;

    pthread_mutex_lock(&(ctx->m_cpus));
    // Recorremos la lista de CPUs conectadas buscando una libre
    for (int i = 0; i < list_size(ctx->cpus_conectadas); i++)
    {
        t_cpu_informacion *cpu = list_get(ctx->cpus_conectadas, i);
        if (cpu->esta_libre)
        {
            cpu->esta_libre = false;   // La marcamos como ocupada
            cpu->pid_ejecutando = pid; // Le anotamos qué proceso va a ejecutar
            cpu_asignada = cpu;
            break; // Ya encontramos una, salimos del ciclo
        }
    }
    pthread_mutex_unlock(&(ctx->m_cpus));

    return cpu_asignada;
}
/*
 * Gestiona las transiciones de los procesos desde su estado de espera
 * (bloqueado por I/O) hacia la cola de listos (READY).
 */
void *planificador_mediano_plazo(void *arg)
{
    while (1)
    {
        // 1. Aguarda pasivamente a que alguna interfaz física (I/O) notifique un PCB en el buzón
        sem_wait(&(contexto_global->sem_evento_en_buzon));

        // 2. Extrae el PCB del buzón con exclusión mutua
        pthread_mutex_lock(&(contexto_global->m_buzon_eventos));
        t_pcb *pcb_despierto = queue_pop(contexto_global->buzon_procesos_finalizados_espera);
        pthread_mutex_unlock(&(contexto_global->m_buzon_eventos));

        if (pcb_despierto != NULL)
        {
            // --- LÓGICA DE DES-SUSPENSIÓN (FASE 2) ---
            if (pcb_despierto->estado_actual == SUSP_READY) {
                log_info(logger_global, "## PID: %d - Detectado en SUSP_READY. Solicitando carga desde SWAP", pcb_despierto->pid);

                int reintentar_carga = 1;
                while (reintentar_carga) {
                    pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
                    enviar_codigo_operacion(contexto_global->socket_km_operaciones, DES_SUSPENDER_PROCESO);
                    send(contexto_global->socket_km_operaciones, &(pcb_despierto->pid), sizeof(uint32_t), 0);
                    op_code respuesta = recibir_operacion(contexto_global->socket_km_operaciones);
                    pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

                    if (respuesta == REQUIERE_COMPACTACION) {
                        // --- BARRERA DE COMPACTACIÓN (Igual a la de MEM_ALLOC) ---
                        log_info(logger_global, "## Inicio de compactación");
                        
                        pthread_mutex_lock(&(contexto_global->m_pausa_planificacion));
                        contexto_global->planificacion_pausada = true;

                        pthread_mutex_lock(&(contexto_global->m_cpus));
                        int cpus_a_esperar = 0;
                        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
                            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
                            if(!cpu->esta_libre) {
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
                        
                        // Sincronización masiva de tablas para todos los procesos
                        t_list* todos_los_pcbs = dictionary_elements(contexto_global->diccionario_pcbs);
                        for (int i = 0; i < list_size(todos_los_pcbs); i++) {
                            t_pcb* p = list_get(todos_los_pcbs, i);
                            pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
                            enviar_codigo_operacion(contexto_global->socket_km_operaciones, PEDIDO_TABLA_SEGMENTOS);
                            send(contexto_global->socket_km_operaciones, &(p->pid), sizeof(uint32_t), 0);
                            if (recibir_operacion(contexto_global->socket_km_operaciones) == RESPUESTA_OK) {
                                uint32_t cant;
                                recv(contexto_global->socket_km_operaciones, &cant, sizeof(uint32_t), MSG_WAITALL);
                                list_clean_and_destroy_elements(p->tabla_segmentos, free);
                                for (uint32_t j = 0; j < cant; j++) {
                                    t_segmento* s = malloc(sizeof(t_segmento));
                                    recv(contexto_global->socket_km_operaciones, &(s->id_segmento), sizeof(int), MSG_WAITALL);
                                    recv(contexto_global->socket_km_operaciones, &(s->base_fisica), sizeof(uint32_t), MSG_WAITALL);
                                    recv(contexto_global->socket_km_operaciones, &(s->tamanio), sizeof(uint32_t), MSG_WAITALL);
                                    s->bloques_swap = list_create();
                                    list_add(p->tabla_segmentos, s);
                                }
                            }
                            pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
                        }
                        list_destroy(todos_los_pcbs);

                        contexto_global->planificacion_pausada = false;
                        pthread_mutex_unlock(&(contexto_global->m_pausa_planificacion));
                        log_info(logger_global, "## Fin de compactación");
                        // El ciclo 'while' volverá a pedir DES_SUSPENDER_PROCESO
                    } else {
                        // Fue RESPUESTA_OK, salimos del reintento
                        reintentar_carga = 0;
                    }
                }
            }

            // Log obligatorio de cambio de estado (des-suspensión: SUSP_READY -> READY)
            if (pcb_despierto->estado_actual == SUSP_READY) {
                log_info(logger_global, "## (%d) Pasa del estado SUSP_READY al estado READY", pcb_despierto->pid);
            }
            log_info(logger_global, "## (%d) finalizó espera (Mediano Plazo) y pasa a READY", pcb_despierto->pid);
            pcb_despierto->estado_actual = READY;

            // 3. Reincorpora el proceso a la competencia por el uso del procesador.
            agregar_proceso_a_ready(contexto_global, pcb_despierto);

            // 4. Incrementa el semáforo para notificar al planificador de corto plazo
            sem_post(&(contexto_global->sem_procesos_ready));
        }
    }
    return NULL;
}

void *planificador_largo_plazo(void *arg)
{
    while (1)
    {
        // 1. Espera un pedido (del main o de INIT_PROC)
        sem_wait(&(contexto_global->sem_procesos_new));

        pthread_mutex_lock(&(contexto_global->m_pedidos));
        t_pedido *pedido = queue_pop(contexto_global->cola_pedidos);
        pthread_mutex_unlock(&(contexto_global->m_pedidos));

        // 2. Asignación de PID segura
        pthread_mutex_lock(&(contexto_global->m_pid));
        uint32_t nuevo_pid = contexto_global->proximo_pid++;
        pthread_mutex_unlock(&(contexto_global->m_pid));

        // 3. Creación física del PCB
        t_pcb *pcb = crear_pcb(nuevo_pid, pedido->prioridad, pedido->path);

        // 3.5 Herencia
        char pid_str[15];
        sprintf(pid_str, "%d", pcb->pid);
        dictionary_put(contexto_global->diccionario_pcbs, pid_str, pcb);

        log_info(logger_global, "## (%d) Se crea el proceso - Estado: NEW", pcb->pid);

        // 4. Avisar a Kernel Memory para que registre el proceso
        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_solicitud_creacion(contexto_global->socket_km_operaciones, pcb->pid, pcb->path_script);

        op_code respuesta;
        int recv_ret = recv(contexto_global->socket_km_operaciones, &respuesta, sizeof(op_code), MSG_WAITALL);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
        if (recv_ret > 0)
        {

            if (respuesta == RESPUESTA_OK)
            {
                // 5. Transición NEW -> READY
               agregar_proceso_a_ready(contexto_global, pcb);

                // --- LOG OBLIGATORIO: CAMBIO DE ESTADO (Pág 12) ---
                log_info(logger_global, "## (%d) Pasa del estado NEW al estado READY", pcb->pid);

                // Despertamos al Corto Plazo
                sem_post(&(contexto_global->sem_procesos_ready));
            }
            else
            {
                log_error(logger_global, "Error: Memoria rechazó la creación del PID %d", pcb->pid);
                destruir_pcb(pcb); // Limpieza para evitar fugas
            }
        }
        else
        {
            log_error(logger_global, "Error: Desconexión de Memoria al intentar crear PID %d", pcb->pid);
            destruir_pcb(pcb);
        }

        // 6. Limpieza del pedido (el "ticket" de entrada)
        free(pedido->path);
        free(pedido);
    }
    return NULL;
}

/*
 * Instancia e inicializa la estructura de datos que representa
 * todo el contexto de ejecución de un programa en el sistema.
 */
t_pcb *crear_pcb(uint32_t pid, uint32_t prioridad, char *path)
{
    t_pcb *pcb = malloc(sizeof(t_pcb));
    memset(pcb, 0, sizeof(t_pcb));
    pcb->pid = pid;
    pcb->prioridad = prioridad;
    pcb->prioridad_original = prioridad; // Herencia
    pcb->estado_actual = NEW;
    pcb->motivo_exit = MOTIVO_SUCCESS;

    // Almacena una copia segura e independiente
    pcb->path_script = strdup(path);

    pcb->program_counter = 0;
    
    // <-- INICIALIZACIÓN DE LA TABLA DE SEGMENTOS Y REGISTROS -->
    pcb->tabla_segmentos = list_create();
    
    // El memset ya blanquea todos los registros (AX, BX, EAX, SI, DI, etc.) a 0
    memset(&(pcb->registros_cpu), 0, sizeof(t_registros));
    
    return pcb;
}

t_algoritmo_tipo obtener_tipo_algoritmo(char *algoritmo) {
    if (string_starts_with(algoritmo, "FIFO")) return FIFO;
    if (string_starts_with(algoritmo, "RR")) return RR;
    if (string_starts_with(algoritmo, "CMN")) return CMN;
    return DESCONOCIDO;
}

void *hilo_contador_quantum(void *arg)
{
    t_quantum_arg datos = *(t_quantum_arg *)arg;
    free(arg);
    int tiempo_ms = contexto_global->quantum;
    usleep(tiempo_ms * 1000);

    t_cpu_informacion *cpu_del_proceso = NULL;
    pthread_mutex_lock(&(contexto_global->m_cpus));
    for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++)
    {
        t_cpu_informacion *cpu = list_get(contexto_global->cpus_conectadas, i);
        // Solo desalojamos si el proceso sigue en la MISMA ráfaga: mismo pid y misma
        // generación de quantum. Si entró a una syscall, la generación cambió y no desalojamos.
        if (!cpu->esta_libre && cpu->pid_ejecutando == datos.pid && cpu->quantum_generacion == datos.generacion)
        {
            cpu_del_proceso = cpu;
            break;
        }
    }

    if (cpu_del_proceso != NULL)
    {
        log_info(logger_global, "## (%d) - Desalojado por fin de quantum", datos.pid);
        enviar_codigo_operacion(cpu_del_proceso->socket_interrupt, INTERRUPCION_QUANTUM);
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));
    return NULL;
}

void chequear_desalojo_por_prioridad(t_pcb *pcb_recien_llegado)
{
    if (strcmp(contexto_global->algoritmo, "CMN") != 0 || !contexto_global->preemption_enabled)
    {
        return;
    }

    t_cpu_informacion *cpu_victima = NULL;
    uint32_t peor_prioridad_encontrada = 0;

    pthread_mutex_lock(&(contexto_global->m_cpus));
    for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++)
    {
        t_cpu_informacion *cpu = list_get(contexto_global->cpus_conectadas, i);

        if (!cpu->esta_libre)
        {
            if (cpu->prioridad_ejecutando > peor_prioridad_encontrada)
            {
                peor_prioridad_encontrada = cpu->prioridad_ejecutando;
                cpu_victima = cpu;
            }
        }
        else
        {
            pthread_mutex_unlock(&(contexto_global->m_cpus));
            return;
        }
    }

    if (cpu_victima != NULL && pcb_recien_llegado->prioridad < peor_prioridad_encontrada)
    {
        log_info(logger_global, "## (%d) Prioridad: %d - Desalojado por cola más prioritaria por el proceso %d con prioridad %d",
                 cpu_victima->pid_ejecutando, cpu_victima->prioridad_ejecutando,
                 pcb_recien_llegado->pid, pcb_recien_llegado->prioridad);
        enviar_codigo_operacion(cpu_victima->socket_interrupt, INTERRUPCION_QUANTUM);
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));
}

void *planificador_corto_plazo(void *arg)
{
    t_informacion_planificador *ctx = (t_informacion_planificador *)arg;

    while (1)
    {
        // 1. ESPERA PASIVA: El hilo se bloquea acá con costo de CPU 0.
        // Solo despierta si hay un proceso EN READY y una CPU LIBRE.
        sem_wait(&(ctx->sem_procesos_ready));
        sem_wait(&(ctx->sem_cpu_libre));

        // BARRERA COMPACTACION
        pthread_mutex_lock(&(ctx->m_pausa_planificacion));
        pthread_mutex_unlock(&(ctx->m_pausa_planificacion)); // Si hay compactacion, el hilo se queda trabado aca esperando que el protocolo termine

        // 2. BUSCAR LA CPU: Si pasamos los semáforos, es GARANTÍA MATEMÁTICA
        // de que al menos una CPU está libre. No hace falta while ni usleep.
        t_cpu_informacion *cpu_destino = NULL;

        pthread_mutex_lock(&(ctx->m_cpus));
        for (int i = 0; i < list_size(ctx->cpus_conectadas); i++)
        {
            t_cpu_informacion *cpu = list_get(ctx->cpus_conectadas, i);
            if (cpu->esta_libre)
            {
                cpu->esta_libre = false; // La ocupamos atómicamente
                cpu_destino = cpu;
                break;
            }
        }
        pthread_mutex_unlock(&(ctx->m_cpus));

        // 3. SELECCIONAR PROCESO
        t_pcb *pcb = extraer_proximo_de_ready(ctx);

        if (pcb == NULL)
        {
            // Si por algún error de colas no había proceso, devolvemos la CPU y volvemos a esperar
            pthread_mutex_lock(&(ctx->m_cpus));
            cpu_destino->esta_libre = true;
            pthread_mutex_unlock(&(ctx->m_cpus));
            sem_post(&(ctx->sem_cpu_libre));
            continue;
        }

        // 4. DESPACHAR
        pthread_mutex_lock(&(ctx->m_cpus));
        cpu_destino->pid_ejecutando = pcb->pid;
        cpu_destino->prioridad_ejecutando = pcb->prioridad;
        pthread_mutex_unlock(&(ctx->m_cpus));

        pcb->estado_actual = EXEC;
        log_info(logger_global, "## (%d) Pasa del estado READY al estado EXEC", pcb->pid);

        enviar_pcb(cpu_destino->socket_dispatch, pcb, PCB_DISPATCH);

        bool necesita_quantum = false;
        t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

        if (tipo == RR) {
            necesita_quantum = true;
        } else if (tipo == CMN) {
            
            if (string_starts_with(ctx->algoritmos_por_cola[pcb->prioridad], "RR")) {
                necesita_quantum = true;
            }
        }

        if (necesita_quantum)
        {
            pthread_t hilo_quantum;
            t_quantum_arg *qarg = malloc(sizeof(t_quantum_arg));
            qarg->pid = pcb->pid;
            pthread_mutex_lock(&(ctx->m_cpus));
            qarg->generacion = cpu_destino->quantum_generacion; // generación de esta ráfaga
            pthread_mutex_unlock(&(ctx->m_cpus));
            pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void *)qarg);
            pthread_detach(hilo_quantum);
        }
    }
}

int agregar_proceso_a_ready(t_informacion_planificador *ctx, t_pcb *pcb)
{
    t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

    if (tipo == CMN)
    {
        if (pcb->prioridad >= (uint32_t)ctx->cantidad_prioridades) {
                log_warning(logger_global, "Prioridad %d fuera de rango. Topando a %d", pcb->prioridad, ctx->cantidad_prioridades - 1);
                pcb->prioridad = ctx->cantidad_prioridades - 1; 
        }
        pthread_mutex_lock(&ctx->m_colas_ready[pcb->prioridad]);
        list_add(ctx->colas_ready[pcb->prioridad], pcb);
        pthread_mutex_unlock(&ctx->m_colas_ready[pcb->prioridad]);
    }
    else
    {
        pthread_mutex_lock(&ctx->m_cola_ready);
        list_add(ctx->cola_ready, pcb);
        pthread_mutex_unlock(&ctx->m_cola_ready);
    }

    pcb->estado_actual = READY;

    // Lo llamamos SIEMPRE que alguien entra a READY
    chequear_desalojo_por_prioridad(pcb);
    return 0;
}

t_pcb *extraer_proximo_de_ready(t_informacion_planificador *ctx)
{
    t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);
    t_pcb *seleccionado = NULL;

    if (tipo == CMN)
    {
        for (int i = 0; i < ctx->cantidad_prioridades; i++)
        {
            pthread_mutex_lock(&ctx->m_colas_ready[i]);
            if (!list_is_empty(ctx->colas_ready[i]))
            {
                seleccionado = list_remove(ctx->colas_ready[i], 0);
                pthread_mutex_unlock(&ctx->m_colas_ready[i]);
                return seleccionado;
            }
            pthread_mutex_unlock(&ctx->m_colas_ready[i]);
        }
        return NULL;
    }

    pthread_mutex_lock(&ctx->m_cola_ready);
    if (!list_is_empty(ctx->cola_ready))
    {
        seleccionado = list_remove(ctx->cola_ready, 0);
    }
    pthread_mutex_unlock(&ctx->m_cola_ready);
    return seleccionado;
}

int agregar_proceso_a_ready_al_frente(t_informacion_planificador *ctx, t_pcb *pcb) {
    t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

    if (tipo == CMN) {
        if (pcb->prioridad >= (uint32_t)ctx->cantidad_prioridades) pcb->prioridad = ctx->cantidad_prioridades - 1;
        
        pthread_mutex_lock(&ctx->m_colas_ready[pcb->prioridad]);
        list_add_in_index(ctx->colas_ready[pcb->prioridad], 0, pcb); 
        pthread_mutex_unlock(&ctx->m_colas_ready[pcb->prioridad]);
    } else {
        pthread_mutex_lock(&ctx->m_cola_ready);
        list_add_in_index(ctx->cola_ready, 0, pcb); 
        pthread_mutex_unlock(&ctx->m_cola_ready);
    }
    pcb->estado_actual = READY;
    chequear_desalojo_por_prioridad(pcb);
    return 0;
}