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
        // 1. Aguarda pasivamente a que alguna interfaz física (I/O) o recurso
        // notifique que ha depositado un PCB en el buzón global de eventos.
        sem_wait(&(contexto_global->sem_evento_en_buzon));

        // 2. Extrae el PCB del buzón utilizando exclusión mutua para evitar
        // condiciones de carrera con los múltiples hilos de las interfaces I/O.
        pthread_mutex_lock(&(contexto_global->m_buzon_eventos));
        t_pcb *pcb_despierto = queue_pop(contexto_global->buzon_procesos_finalizados_espera);
        pthread_mutex_unlock(&(contexto_global->m_buzon_eventos));

        if (pcb_despierto != NULL)
        {
            log_info(logger_global, "## (%d) finalizó espera (Mediano Plazo) y pasa a READY", pcb_despierto->pid);

            // 3. Reincorpora el proceso a la competencia por el uso del procesador.
            agregar_proceso_a_ready(contexto_global, pcb_despierto);

            // 4. Incrementa el semáforo para notificar al planificador de
            // corto plazo que hay un nuevo proceso disponible para ser despachado.
            sem_post(&(contexto_global->sem_procesos_ready));
        }
    }
    return NULL;
}

/*
 * Funciona como un temporizador independiente (watchdog) utilizado
 * exclusivamente bajo la política de planificación Round Robin.
 */
// void* hilo_contador_quantum(void* arg) {
//     t_pcb* pcb = (t_pcb*)arg;
//     int tiempo_quantum = contexto_global->quantum; // Tiempo expresado en milisegundos

//     log_info(logger_global, "Iniciando Quantum de %d ms para el PID %d", tiempo_quantum, pcb->pid);

//     // Suspende la ejecución del hilo durante el tiempo exacto del quantum.
//     // La función usleep opera en microsegundos, por lo cual se aplica el factor de conversión.
//     usleep(tiempo_quantum * 1000);

//     // VERIFICACIÓN CLAVE: Confirma si el proceso que disparó este temporizador
//     // todavía conserva la CPU, o si ya la entregó voluntariamente (por I/O o finalización).
//     if (pid_en_ejecucion == pcb->pid) {
//         log_info(logger_global, "Fin de Quantum para PID %d. Mandando interrupción a la CPU...", pcb->pid);

//         // Recorre el inventario de CPUs conectadas para localizar exactamente
//         // cuál de ellas está ejecutando al proceso cuyo tiempo ha expirado.
//         t_cpu_informacion* cpu_usada = NULL;
//         pthread_mutex_lock(&(contexto_global->m_cpus));
//         for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
//             t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
//             if(cpu->pid_ejecutando == pcb->pid) {
//                 cpu_usada = cpu;
//                 break;
//             }
//         }
//         pthread_mutex_unlock(&(contexto_global->m_cpus));

//         // Si se encuentra la CPU y su puerto de interrupción está debidamente enlazado,
//         // emite la señal de desalojo hacia el procesador físico.
//         if(cpu_usada != NULL && cpu_usada->socket_interrupt != -1) {
//             enviar_codigo_operacion(cpu_usada->socket_interrupt, INTERRUPCION_QUANTUM);
//         }
//     } else {
//         // Si el PID global no coincide, el proceso ya transitó a estado BLOCK o EXIT
//         // antes de agotarse su ventana de tiempo. El hilo simplemente muere sin emitir señales.
//     }

//     return NULL;
// }

// //OK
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

        log_info(logger_global, "## (%d) Se crea el proceso - Estado: NEW", pcb->pid);

        // 4. Avisar a Kernel Memory para que registre el proceso
        enviar_solicitud_creacion(contexto_global->socket_km_operaciones, pcb->pid, pcb->path_script);

        op_code respuesta;
        if (recv(contexto_global->socket_km_operaciones, &respuesta, sizeof(op_code), MSG_WAITALL) > 0)
        {

            if (respuesta == RESPUESTA_OK)
            {
                // 5. Transición NEW -> READY
               agregar_proceso_a_ready(contexto_global, pcb);

                // --- LOG OBLIGATORIO: CAMBIO DE ESTADO (Pág 12) ---
                log_info(logger_global, "## (%d) Pasa del estado NEW al estado READY", pcb->pid);

                // Despertamos al Corto Plazo
                sem_post(&(contexto_global->sem_procesos_ready));
                chequear_desalojo_por_prioridad(pcb);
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
 * Ejerce como el núcleo despachador (Dispatcher). Su responsabilidad es
 * asignar la unidad de procesamiento (CPU) a los procesos que aguardan en READY.
 */
// void *planificador_corto_plazo(void *arg)
// {
//     while (1)
//     {
//         // Exige el cumplimiento de dos condiciones simultáneas antes de avanzar:
//         // 1. Debe existir al menos un proceso esperando en la cola READY.
//         sem_wait(&(contexto_global->sem_procesos_ready));

//         // 2. Debe existir al menos una CPU conectada y sin tareas asignadas.
//         sem_wait(&(contexto_global->sem_cpu_libre));

//         // Retira el proceso de mayor prioridad (o el más antiguo según la política implementada).
//         pthread_mutex_lock(&(contexto_global->m_cola_ready));
//         t_pcb *pcb_a_ejecutar = list_remove(contexto_global->cola_ready, 0);
//         pthread_mutex_unlock(&(contexto_global->m_cola_ready));

//         pcb_a_ejecutar->estado_actual = EXEC;

//         // Asienta el identificador en una variable global atómica.
//         // Esto permite que rutinas periféricas (como el temporizador Quantum) validen la ejecución.
//         pid_en_ejecucion = pcb_a_ejecutar->pid;

//         log_info(logger_global, "PID: %d - Estado Anterior: READY - Estado Actual: EXEC", pcb_a_ejecutar->pid);

//         // Explora la colección de hardware conectado para apoderarse de un procesador libre.
//         t_cpu_informacion* cpu_libre = NULL;
//         pthread_mutex_lock(&(contexto_global->m_cpus));

//         for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
//             t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
//             if(cpu->esta_libre) {
//                 cpu_libre = cpu;
//                 cpu->esta_libre = false; // La marca inmediatamente como ocupada
//                 cpu->pid_ejecutando = pcb_a_ejecutar->pid;
//                 break;
//             }
//         }
//         pthread_mutex_unlock(&(contexto_global->m_cpus));

//         // Transfiere el Bloque de Control de Proceso (PCB) completo hacia el módulo físico.
//         if(cpu_libre != NULL) {
//             enviar_pcb(cpu_libre->socket_dispatch, pcb_a_ejecutar, PCB_DISPATCH);
//         } else {
//             log_error(logger_global, "No hay CPUs libres a pesar del semáforo!");
//         }

//         // Si la arquitectura exige la política de Round Robin, se insta a un
//         // vigilante temporal dedicado exclusivamente a controlar este despacho particular.
//         if (strcmp(contexto_global->algoritmo, "RR") == 0) {
//             pthread_t hilo_quantum;
//             pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void*)pcb_a_ejecutar);
//             // El atributo "detach" previene la acumulación de recursos (hilos zombis),
//             // permitiendo que el sistema operativo limpie su rastro al finalizar la rutina.
//             pthread_detach(hilo_quantum);
//         }
//     }
//     return NULL;
// }

/*
 * Instancia e inicializa la estructura de datos que representa
 * todo el contexto de ejecución de un programa en el sistema.
 */
t_pcb *crear_pcb(uint32_t pid, uint32_t prioridad, char *path)
{
    t_pcb *pcb = malloc(sizeof(t_pcb));
    pcb->pid = pid;
    pcb->prioridad = prioridad;
    pcb->estado_actual = NEW;

    // Almacena una copia segura e independiente de la cadena de texto
    // para prevenir corrupción de memoria si la variable de origen se destruye.
    pcb->path_script = strdup(path);

    // Establece el contador de programa y blanquea los registros internos simulados.
    pcb->program_counter = 0;
    pcb->registros_cpu.AX = 0;
    pcb->registros_cpu.BX = 0;
    pcb->registros_cpu.CX = 0;
    pcb->registros_cpu.DX = 0;

    // <-- INICIALIZACIÓN DE LA TABLA DE SEGMENTOS -->
    pcb->tabla_segmentos = list_create();

    return pcb;
}

t_algoritmo_tipo obtener_tipo_algoritmo(char *algoritmo)
{
    if (strcmp(algoritmo, "FIFO") == 0)
        return FIFO;
    if (strcmp(algoritmo, "RR") == 0)
        return RR;
    if (strcmp(algoritmo, "CMN") == 0)
        return CMN;
    return DESCONOCIDO;
}

//t_pcb *seleccionar_proximo_proceso(t_informacion_planificador *ctx)
//{
  //  t_pcb *seleccionado = NULL;
    //t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

    //pthread_mutex_lock(&(ctx->m_cola_ready));

    //if (list_is_empty(ctx->cola_ready))
    //{
      //  pthread_mutex_unlock(&(ctx->m_cola_ready));
        //return NULL;
    //}

    //switch (tipo)
    //{
    //case FIFO:
   // case RR:
  //      seleccionado = list_remove(ctx->cola_ready, 0);
 //       break;
//    case CMN:
    //{
        //int index_mejor = 0;
        //t_pcb *mejor_pcb = list_get(ctx->cola_ready, 0);

        //for (int i = 1; i < list_size(ctx->cola_ready); i++)
      ////  {
    //        t_pcb *temp = list_get(ctx->cola_ready, i);
  //          if (temp->prioridad < mejor_pcb->prioridad)
//            {
              //  mejor_pcb = temp;
            //    index_mejor = i;
          //  }
        //}
        //seleccionado = list_remove(ctx->cola_ready, index_mejor);
      //  break;
    //}
    //default:
       // log_error(logger_global, "Algoritmo desconocido: %s", ctx->algoritmo);
        //seleccionado = list_remove(ctx->cola_ready, 0);
     //   break;
    //}

    //pthread_mutex_unlock(&(ctx->m_cola_ready));
  //  return seleccionado;
//}
//
void *hilo_contador_quantum(void *arg)
{
    uint32_t target_pid = *(uint32_t *)arg;
    free(arg);
    int tiempo_ms = contexto_global->quantum;
    usleep(tiempo_ms * 1000);

    t_cpu_informacion *cpu_del_proceso = NULL;
    pthread_mutex_lock(&(contexto_global->m_cpus));
    for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++)
    {
        t_cpu_informacion *cpu = list_get(contexto_global->cpus_conectadas, i);
        if (!cpu->esta_libre && cpu->pid_ejecutando == target_pid)
        {
            cpu_del_proceso = cpu;
            break;
        }
    }

    if (cpu_del_proceso != NULL)
    {
        log_info(logger_global, "## (%d) - Desalojado por fin de quantum", target_pid);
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
        log_info(logger_global, "## Desalojo por Prioridad: PID %d (Prio %d) desaloja a PID %d (Prio %d) en CPU %s",
                 pcb_recien_llegado->pid, pcb_recien_llegado->prioridad,
                 cpu_victima->pid_ejecutando, cpu_victima->prioridad_ejecutando,
                 cpu_victima->identificador);
        enviar_codigo_operacion(cpu_victima->socket_interrupt, INTERRUPCION_QUANTUM);
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));
}

// void *planificador_corto_plazo(void *arg) {
//     t_informacion_planificador* ctx = (t_informacion_planificador*) arg;

//     while (1) {
//         sem_wait(&(ctx->sem_procesos_ready));
//         sem_wait(&(ctx->sem_cpu_libre));
//         //log_info(logger_global, "DEBUG: Semáforo CPU tiene valor: %d", sem_cpu_libre);
//         t_pcb* pcb = seleccionar_proximo_proceso(ctx);

//         if (pcb == NULL) {
//             sem_post(&(ctx->sem_cpu_libre));
//             continue;
//         }

//         // Asegurate de que la funcion obtener_y_ocupar_cpu_libre exista en tu código!
//         t_cpu_informacion* cpu_destino = obtener_y_ocupar_cpu_libre(ctx, pcb->pid);

//         if (cpu_destino == NULL) {
//             log_error(logger_global, "Error: Se esperaba una CPU libre pero no se encontró.");
//             usleep(2000);
//             pthread_mutex_lock(&(ctx->m_cola_ready));
//             list_add_in_index(ctx->cola_ready, 0, pcb);
//             pthread_mutex_unlock(&(ctx->m_cola_ready));
//             sem_post(&(ctx->sem_procesos_ready));
//             sem_post(&(ctx->sem_cpu_libre));
//             continue;
//         }

//         // Actualizamos la prioridad en la CPU por si se necesita desalojar luego
//         cpu_destino->prioridad_ejecutando = pcb->prioridad;

//         pcb->estado_actual = EXEC;
//         log_info(logger_global, "## (%d) Pasa del estado READY al estado EXEC", pcb->pid);

//         enviar_pcb(cpu_destino->socket_dispatch, pcb, PCB_DISPATCH);

//         if (obtener_tipo_algoritmo(ctx->algoritmo) == RR) {
//             pthread_t hilo_quantum;
//             uint32_t* pid_copy = malloc(sizeof(uint32_t));
//             *pid_copy = pcb->pid;
//             pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void*)pid_copy);
//             pthread_detach(hilo_quantum);
//         }
//     }
//     return NULL;
// }

void *planificador_corto_plazo(void *arg)
{
    t_informacion_planificador *ctx = (t_informacion_planificador *)arg;

    while (1)
    {
        // 1. ESPERA PASIVA: El hilo se bloquea acá con costo de CPU 0.
        // Solo despierta si hay un proceso EN READY y una CPU LIBRE.
        sem_wait(&(ctx->sem_procesos_ready));
        sem_wait(&(ctx->sem_cpu_libre));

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
            cpu_destino->esta_libre = true;
            sem_post(&(ctx->sem_cpu_libre));
            continue;
        }

        // 4. DESPACHAR
        cpu_destino->pid_ejecutando = pcb->pid;
        cpu_destino->prioridad_ejecutando = pcb->prioridad;

        pcb->estado_actual = EXEC;
        log_info(logger_global, "## (%d) Pasa del estado READY al estado EXEC", pcb->pid);

        enviar_pcb(cpu_destino->socket_dispatch, pcb, PCB_DISPATCH);

        bool necesita_quantum = false;
        t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

        if (tipo == RR)
        {
            necesita_quantum = true;
        }
        else if (tipo == CMN)
        {
            if (strcmp(ctx->algoritmos_por_cola[pcb->prioridad], "RR") == 0)
            {
                necesita_quantum = true;
            }
        }

        if (necesita_quantum)
        {
            pthread_t hilo_quantum;
            uint32_t *pid_copy = malloc(sizeof(uint32_t));
            *pid_copy = pcb->pid;
            pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void *)pid_copy);
            pthread_detach(hilo_quantum);
        }
    }
}

int agregar_proceso_a_ready(t_informacion_planificador *ctx, t_pcb *pcb)
{
    t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

    if (tipo == CMN)
    {
        if (pcb->prioridad >= (uint32_t)ctx->cantidad_prioridades)
        {
            log_error(logger_global, "Prioridad %d fuera de rango (max %d)",
                      pcb->prioridad, ctx->cantidad_prioridades - 1);
            return -1;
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