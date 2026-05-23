#include "../include/planificadores.h"
#include "../include/comunicacion.h" // Para usar enviar_pcb() y enviar_solicitud_creacion()
#include <stdlib.h>
#include <string.h>
#include <unistd.h> 

/*
 * Gestiona las transiciones de los procesos desde su estado de espera 
 * (bloqueado por I/O) hacia la cola de listos (READY).
 */
void* planificador_mediano_plazo(void* arg) {
    
    while (1) {
        // 1. Aguarda pasivamente a que alguna interfaz física (I/O) o recurso 
        // notifique que ha depositado un PCB en el buzón global de eventos.
        sem_wait(&(contexto_global->sem_evento_en_buzon));

        // 2. Extrae el PCB del buzón utilizando exclusión mutua para evitar 
        // condiciones de carrera con los múltiples hilos de las interfaces I/O.
        pthread_mutex_lock(&(contexto_global->m_buzon_eventos));
        t_pcb* pcb_despierto = queue_pop(contexto_global->buzon_procesos_finalizados_espera);
        pthread_mutex_unlock(&(contexto_global->m_buzon_eventos));

        if (pcb_despierto != NULL) {
            log_info(logger_global, "## (%d) finalizó espera (Mediano Plazo) y pasa a READY", pcb_despierto->pid);

            // 3. Reincorpora el proceso a la competencia por el uso del procesador.
            pthread_mutex_lock(&(contexto_global->m_cola_ready));
            pcb_despierto->estado_actual = READY;
            list_add(contexto_global->cola_ready, pcb_despierto); 
            pthread_mutex_unlock(&(contexto_global->m_cola_ready));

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
void* hilo_contador_quantum(void* arg) {
    t_pcb* pcb = (t_pcb*)arg;
    int tiempo_quantum = contexto_global->quantum; // Tiempo expresado en milisegundos

    log_info(logger_global, "Iniciando Quantum de %d ms para el PID %d", tiempo_quantum, pcb->pid);

    // Suspende la ejecución del hilo durante el tiempo exacto del quantum.
    // La función usleep opera en microsegundos, por lo cual se aplica el factor de conversión.
    usleep(tiempo_quantum * 1000);

    // VERIFICACIÓN CLAVE: Confirma si el proceso que disparó este temporizador 
    // todavía conserva la CPU, o si ya la entregó voluntariamente (por I/O o finalización).
    if (pid_en_ejecucion == pcb->pid) {
        log_info(logger_global, "Fin de Quantum para PID %d. Mandando interrupción a la CPU...", pcb->pid);
        
        // Recorre el inventario de CPUs conectadas para localizar exactamente 
        // cuál de ellas está ejecutando al proceso cuyo tiempo ha expirado.
        t_cpu_informacion* cpu_usada = NULL;
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
            if(cpu->pid_ejecutando == pcb->pid) {
                cpu_usada = cpu;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));

        // Si se encuentra la CPU y su puerto de interrupción está debidamente enlazado,
        // emite la señal de desalojo hacia el procesador físico.
        if(cpu_usada != NULL && cpu_usada->socket_interrupt != -1) {
            enviar_codigo_operacion(cpu_usada->socket_interrupt, INTERRUPCION_QUANTUM);
        }
    } else {
        // Si el PID global no coincide, el proceso ya transitó a estado BLOCK o EXIT
        // antes de agotarse su ventana de tiempo. El hilo simplemente muere sin emitir señales.
    }

    return NULL;
}

/*
 * Regula la admisión de nuevos procesos al sistema (transición de NEW a READY)
 * y delega la creación de las estructuras de memoria correspondientes.
 */
void *planificador_largo_plazo(void *arg)
{
    while (1)
    {
        // Bloquea su ejecución hasta detectar el ingreso de un nuevo PCB al sistema.
        sem_wait(&(contexto_global->sem_procesos_new));

        // BARRERA DE MULTIPROGRAMACIÓN (Comentada actualmente): 
        // Controlaría el límite de procesos activos compitiendo en la memoria RAM.
        // sem_wait(&(contexto_global->sem_multiprogramacion));

        // Extrae el primer proceso ingresado respetando el orden de llegada (FIFO inicial).
        pthread_mutex_lock(&(contexto_global->m_cola_new));
        t_pcb *pcb = queue_pop(contexto_global->cola_new);
        pthread_mutex_unlock(&(contexto_global->m_cola_new));

        // Realiza una petición fundamental hacia Kernel Memory para que éste instancie 
        // la Tabla de Páginas/Segmentos real que pertenecerá al proceso.
        enviar_solicitud_creacion(contexto_global->socket_kernel_memory, pcb->pid, pcb->path_script);

        op_code respuesta;
        if (recv(contexto_global->socket_kernel_memory, &respuesta, sizeof(op_code), MSG_WAITALL) > 0)
        {
            if (respuesta == RESPUESTA_OK) 
            {
                // Solo si la memoria aprueba la creación, el proceso se admite formalmente 
                // y se posiciona en la cola principal de ejecución.
                pthread_mutex_lock(&(contexto_global->m_cola_ready));
                pcb->estado_actual = READY;
                list_add(contexto_global->cola_ready, pcb);
                pthread_mutex_unlock(&(contexto_global->m_cola_ready));

                log_info(logger_global, "## (%d) Pasa del estado NEW al estado READY", pcb->pid);

                // Dispara al planificador de corto plazo para que evalúe si debe despacharlo.
                sem_post(&(contexto_global->sem_procesos_ready));
            }
            else
            {
                log_error(logger_global, "Error: Memoria rechazó la creación del PID %d", pcb->pid);
                // En caso de rechazo o falta de recursos, se restituye el cupo del sistema.
                // sem_post(&(contexto_global->sem_multiprogramacion));
            }
        }
    }
    return NULL;
}

/*
 * Ejerce como el núcleo despachador (Dispatcher). Su responsabilidad es 
 * asignar la unidad de procesamiento (CPU) a los procesos que aguardan en READY.
 */
void *planificador_corto_plazo(void *arg)
{
    while (1)
    {
        // Exige el cumplimiento de dos condiciones simultáneas antes de avanzar:
        // 1. Debe existir al menos un proceso esperando en la cola READY.
        sem_wait(&(contexto_global->sem_procesos_ready));

        // 2. Debe existir al menos una CPU conectada y sin tareas asignadas.
        sem_wait(&(contexto_global->sem_cpu_libre));

        // Retira el proceso de mayor prioridad (o el más antiguo según la política implementada).
        pthread_mutex_lock(&(contexto_global->m_cola_ready));
        t_pcb *pcb_a_ejecutar = list_remove(contexto_global->cola_ready, 0);
        pthread_mutex_unlock(&(contexto_global->m_cola_ready));

        pcb_a_ejecutar->estado_actual = EXEC;
        
        // Asienta el identificador en una variable global atómica. 
        // Esto permite que rutinas periféricas (como el temporizador Quantum) validen la ejecución.
        pid_en_ejecucion = pcb_a_ejecutar->pid; 

        log_info(logger_global, "PID: %d - Estado Anterior: READY - Estado Actual: EXEC", pcb_a_ejecutar->pid);

        // Explora la colección de hardware conectado para apoderarse de un procesador libre.
        t_cpu_informacion* cpu_libre = NULL;
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
            if(cpu->esta_libre) {
                cpu_libre = cpu;
                cpu->esta_libre = false; // La marca inmediatamente como ocupada
                cpu->pid_ejecutando = pcb_a_ejecutar->pid;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));

        // Transfiere el Bloque de Control de Proceso (PCB) completo hacia el módulo físico.
        if(cpu_libre != NULL) {
            enviar_pcb(cpu_libre->socket_dispatch, pcb_a_ejecutar, PCB_DISPATCH);
        } else {
            log_error(logger_global, "No hay CPUs libres a pesar del semáforo!");
        }

        // Si la arquitectura exige la política de Round Robin, se insta a un 
        // vigilante temporal dedicado exclusivamente a controlar este despacho particular.
        if (strcmp(contexto_global->algoritmo, "RR") == 0) {
            pthread_t hilo_quantum;
            pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void*)pcb_a_ejecutar);
            // El atributo "detach" previene la acumulación de recursos (hilos zombis),
            // permitiendo que el sistema operativo limpie su rastro al finalizar la rutina.
            pthread_detach(hilo_quantum); 
        }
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
    
    return pcb;
}