#include "../include/planificadores.h"
#include "../include/syscalls_cpu.h"
#include "../include/comunicacion.h"
#include "../include/limpieza.h"
#include "../include/globales.h"
#include "../../utils/src/utils/protocolo.h"
#include <unistd.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <commons/string.h>
#include <commons/collections/list.h>

t_cpu_informacion *obtener_y_ocupar_cpu_libre(t_informacion_planificador *ctx, uint32_t pid)
{
    t_cpu_informacion *cpu_asignada = NULL;

    pthread_mutex_lock(&(ctx->m_cpus));
    for (int i = 0; i < list_size(ctx->cpus_conectadas); i++)
    {
        t_cpu_informacion *cpu = list_get(ctx->cpus_conectadas, i);
        if (cpu->esta_libre)
        {
            cpu->esta_libre = false;
            cpu->pid_ejecutando = pid;
            cpu_asignada = cpu;
            break;
        }
    }
    pthread_mutex_unlock(&(ctx->m_cpus));

    return cpu_asignada;
}
void barrer_suspendidos(void){
    pthread_mutex_lock(&(contexto_global->m_pausa_planificacion));
    pthread_mutex_unlock(&(contexto_global->m_pausa_planificacion));

    pthread_mutex_lock(&(contexto_global->m_susp_ready));
    t_list *candidatos = list_duplicate(contexto_global->lista_susp_ready);
    pthread_mutex_unlock(&(contexto_global->m_susp_ready));

    if (list_is_empty(candidatos)) {
        list_destroy(candidatos);
        return;
    }

    uint32_t prioridad_max = 0;
    for (int i = 0; i < list_size(candidatos); i++) {
        t_pcb *p = list_get(candidatos, i);
        if (p->prioridad > prioridad_max) prioridad_max = p->prioridad;
    }

    for (uint32_t prioridad = 0; prioridad <= prioridad_max; prioridad++) {
        for (int i = 0; i < list_size(candidatos); i++) {
            t_pcb *pcb = list_get(candidatos, i);
            if (pcb->prioridad != prioridad) continue;

            pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
            enviar_codigo_operacion(contexto_global->socket_km_operaciones, DES_SUSPENDER_PROCESO);
            send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
            op_code respuesta = recibir_operacion(contexto_global->socket_km_operaciones);
            pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

            if (respuesta == RESPUESTA_OK) {
                refrescar_tabla_segmentos(pcb);

                pthread_mutex_lock(&(contexto_global->m_susp_ready));
                list_remove_element(contexto_global->lista_susp_ready, pcb);
                pthread_mutex_unlock(&(contexto_global->m_susp_ready));

                pcb->estado_actual = READY;
                log_info(logger_global, "## (%d) Pasa del estado SUSP_READY al estado READY", pcb->pid);
                agregar_proceso_a_ready(contexto_global, pcb);
                sem_post(&(contexto_global->sem_procesos_ready));
            }
        }
    }

    list_destroy(candidatos);
}

void *planificador_mediano_plazo(void *arg)
{
    while (1)
    {
        sem_wait(&(contexto_global->sem_recursos_liberados));
        barrer_suspendidos();
    }
    return NULL;
}

void *planificador_largo_plazo(void *arg)
{
    while (1)
    {
        sem_wait(&(contexto_global->sem_procesos_new));

        pthread_mutex_lock(&(contexto_global->m_pedidos));
        t_pedido *pedido = queue_pop(contexto_global->cola_pedidos);
        pthread_mutex_unlock(&(contexto_global->m_pedidos));

        pthread_mutex_lock(&(contexto_global->m_pid));
        uint32_t nuevo_pid = contexto_global->proximo_pid++;
        pthread_mutex_unlock(&(contexto_global->m_pid));

        t_pcb *pcb = crear_pcb(nuevo_pid, pedido->prioridad, pedido->path);

        char pid_str[15];
        sprintf(pid_str, "%d", pcb->pid);
        dictionary_put(contexto_global->diccionario_pcbs, pid_str, pcb);

        log_info(logger_global, "## (%d) Se crea el proceso - Estado: NEW", pcb->pid);

        pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
        enviar_solicitud_creacion(contexto_global->socket_km_operaciones, pcb->pid, pcb->path_script);

        op_code respuesta;
        int recv_ret = recv(contexto_global->socket_km_operaciones, &respuesta, sizeof(op_code), MSG_WAITALL);
        pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));
        if (recv_ret > 0)
        {

            if (respuesta == RESPUESTA_OK)
            {
               agregar_proceso_a_ready(contexto_global, pcb);

                log_info(logger_global, "## (%d) Pasa del estado NEW al estado READY", pcb->pid);

                sem_post(&(contexto_global->sem_procesos_ready));
            }
            else
            {
                log_error(logger_global, "Error: Memoria rechazó la creación del PID %d", pcb->pid);
                destruir_pcb(pcb);
            }
        }
        else
        {
            log_error(logger_global, "Error: Desconexión de Memoria al intentar crear PID %d", pcb->pid);
            destruir_pcb(pcb);
        }

        free(pedido->path);
        free(pedido);
    }
    return NULL;
}

t_pcb *crear_pcb(uint32_t pid, uint32_t prioridad, char *path)
{
    t_pcb *pcb = malloc(sizeof(t_pcb));
    memset(pcb, 0, sizeof(t_pcb));
    pcb->pid = pid;
    pcb->prioridad = prioridad;
    pcb->prioridad_original = prioridad;
    pcb->estado_actual = NEW;
    pcb->motivo_exit = MOTIVO_SUCCESS;

    pcb->path_script = strdup(path);

    pcb->program_counter = 0;

    pcb->tabla_segmentos = list_create();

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

void lanzar_quantum_si_corresponde(int socket_dispatch, t_pcb *pcb)
{
    bool necesita_quantum = false;
    t_algoritmo_tipo tipo = obtener_tipo_algoritmo(contexto_global->algoritmo);

    if (tipo == RR) {
        necesita_quantum = true;
    } else if (tipo == CMN) {
        if (string_starts_with(contexto_global->algoritmos_por_cola[pcb->prioridad], "RR")) {
            necesita_quantum = true;
        }
    }

    if (!necesita_quantum) return;

    uint32_t generacion = 0;
    bool encontrada = false;
    pthread_mutex_lock(&(contexto_global->m_cpus));
    for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
        t_cpu_informacion *cpu = list_get(contexto_global->cpus_conectadas, i);
        if (cpu->socket_dispatch == socket_dispatch) {
            generacion = cpu->quantum_generacion;
            encontrada = true;
            break;
        }
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));

    if (!encontrada) return;

    pthread_t hilo_quantum;
    t_quantum_arg *qarg = malloc(sizeof(t_quantum_arg));
    qarg->pid = pcb->pid;
    qarg->generacion = generacion;
    pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void *)qarg);
    pthread_detach(hilo_quantum);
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
        sem_wait(&(ctx->sem_procesos_ready));
        sem_wait(&(ctx->sem_cpu_libre));

        pthread_mutex_lock(&(ctx->m_pausa_planificacion));
        pthread_mutex_unlock(&(ctx->m_pausa_planificacion));

        t_cpu_informacion *cpu_destino = NULL;

        pthread_mutex_lock(&(ctx->m_cpus));
        for (int i = 0; i < list_size(ctx->cpus_conectadas); i++)
        {
            t_cpu_informacion *cpu = list_get(ctx->cpus_conectadas, i);
            if (cpu->esta_libre)
            {
                cpu->esta_libre = false;
                cpu_destino = cpu;
                break;
            }
        }
        pthread_mutex_unlock(&(ctx->m_cpus));

        t_pcb *pcb = extraer_proximo_de_ready(ctx);

        if (pcb == NULL)
        {
            pthread_mutex_lock(&(ctx->m_cpus));
            cpu_destino->esta_libre = true;
            pthread_mutex_unlock(&(ctx->m_cpus));
            sem_post(&(ctx->sem_cpu_libre));
            continue;
        }

        pthread_mutex_lock(&(ctx->m_cpus));
        cpu_destino->pid_ejecutando = pcb->pid;
        cpu_destino->prioridad_ejecutando = pcb->prioridad;
        pthread_mutex_unlock(&(ctx->m_cpus));

        pcb->estado_actual = EXEC;
        log_info(logger_global, "## (%d) Pasa del estado READY al estado EXEC", pcb->pid);

        enviar_pcb(cpu_destino->socket_dispatch, pcb, PCB_DISPATCH);

        lanzar_quantum_si_corresponde(cpu_destino->socket_dispatch, pcb);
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

uint32_t recalcular_prioridad_heredada(uint32_t pid_duenio, uint32_t prioridad_original)
{
    uint32_t mejor = prioridad_original;

    t_list *mutexes = dictionary_elements(contexto_global->diccionario_mutexes);
    for (int i = 0; i < list_size(mutexes); i++)
    {
        t_mutex_simulado *m = list_get(mutexes, i);
        if (m->pid_duenio != pid_duenio) continue;

        t_list *esperantes = m->cola_bloqueados->elements;
        for (int j = 0; j < list_size(esperantes); j++)
        {
            t_pcb *esperando = list_get(esperantes, j);
            if (esperando->prioridad < mejor) mejor = esperando->prioridad;
        }
    }
    list_destroy(mutexes);

    if (obtener_tipo_algoritmo(contexto_global->algoritmo) == CMN
        && contexto_global->cantidad_prioridades > 0
        && mejor >= (uint32_t)contexto_global->cantidad_prioridades)
    {
        mejor = contexto_global->cantidad_prioridades - 1;
    }

    return mejor;
}

void reubicar_en_cola_ready(t_pcb *pcb, uint32_t prioridad_vieja, uint32_t prioridad_nueva)
{
    if (obtener_tipo_algoritmo(contexto_global->algoritmo) != CMN) return;
    if (prioridad_vieja == prioridad_nueva) return;

    bool estaba = false;
    pthread_mutex_lock(&contexto_global->m_colas_ready[prioridad_vieja]);
    for (int i = 0; i < list_size(contexto_global->colas_ready[prioridad_vieja]); i++)
    {
        if (list_get(contexto_global->colas_ready[prioridad_vieja], i) == pcb)
        {
            list_remove(contexto_global->colas_ready[prioridad_vieja], i);
            estaba = true;
            break;
        }
    }
    pthread_mutex_unlock(&contexto_global->m_colas_ready[prioridad_vieja]);

    if (estaba)
    {
        pthread_mutex_lock(&contexto_global->m_colas_ready[prioridad_nueva]);
        list_add(contexto_global->colas_ready[prioridad_nueva], pcb);
        pthread_mutex_unlock(&contexto_global->m_colas_ready[prioridad_nueva]);
    }
}

void aplicar_efecto_por_estado(t_pcb *pcb, uint32_t prioridad_vieja, uint32_t prioridad_nueva)
{
    switch (pcb->estado_actual)
    {
    case EXEC:
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++)
        {
            t_cpu_informacion *cpu = list_get(contexto_global->cpus_conectadas, i);
            if (!cpu->esta_libre && cpu->pid_ejecutando == pcb->pid)
            {
                cpu->prioridad_ejecutando = prioridad_nueva;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));
        break;

    case READY:
        reubicar_en_cola_ready(pcb, prioridad_vieja, prioridad_nueva);
        chequear_desalojo_por_prioridad(pcb);
        break;

    default:
        break;
    }
}
