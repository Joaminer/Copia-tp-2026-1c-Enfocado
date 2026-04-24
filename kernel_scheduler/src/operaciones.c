#include "operaciones.h"

void *manejar_cliente_scheduler(void *arg)
{
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket_cliente = args->socket_cliente;
    t_log *logger = args->logger;
    free(args);

    // AGREGAMOS EL BUCLE INFINITO
    while (1)
    {
        int codigo_operacion = recibir_operacion(socket_cliente);

        if (codigo_operacion == -1)
        {
            log_warning(logger, "Un cliente se desconectó del Scheduler.");
            break; // Rompemos el while para terminar el hilo
        }

        switch (codigo_operacion)
        {
        case HANDSHAKE_CPU_KERNEL:
            log_info(logger, "¡Se conectó una CPU al Kernel Scheduler!");
            int id_cpu_recibido;
            if (recv(socket_cliente, &id_cpu_recibido, sizeof(int), MSG_WAITALL) > 0)
            {
                log_info(logger, "Es la CPU con ID: %d", id_cpu_recibido);
            }
            break;

        //  TEST RECIBIR PCB
        case PCB_DISPATCH:
            t_pcb *pcb_recibido = recibir_pcb(socket_cliente);
            if (pcb_recibido != NULL)
            {
                log_info(logger, "Scheduler recibió PCB. AX original: %d", pcb_recibido->registros_cpu.AX);

                // Lo modificamos simulando que el Scheduler hizo algo
                pcb_recibido->registros_cpu.AX = 9999;
                pcb_recibido->estado_actual = READY;

                log_info(logger, "Devolviendo PCB modificado a la CPU...");
                enviar_pcb(socket_cliente, pcb_recibido, PCB_DISPATCH);

                free(pcb_recibido);
            }
            break;
        case HANDSHAKE_IO_KERNEL:
            log_info(logger, "¡Se conectó una Interfaz de Entrada/Salida (IO)!");
            break;
        default:
            log_warning(logger, "Operación desconocida en Scheduler. Código: %d", codigo_operacion);
            break;
        }
    }
    return NULL;
}



//Funciones para cargar recursos y datos en la estructura necesesaria 

t_kernel_info_inicial *inicializar_kernel(int argc, char *argv[])
{
    if (argc < 3) {
        printf("Error: Uso ./bin/kernel_scheduler [Config] [Path Script]\n");
        return NULL;
    }

    t_kernel_info_inicial *ctx = cargar_info_inicial(argv);
    if (ctx == NULL) return NULL;


    ctx->info_planificacion = cargar_informacion_planificador(ctx, argv);
    
    if (ctx->info_planificacion == NULL) {
        config_destroy(ctx->config);
        log_destroy(ctx->logger);
        free(ctx);
        return NULL;
    }

    return ctx;
}

t_kernel_info_inicial *cargar_info_inicial(char *argv[])
{
    t_kernel_info_inicial *ctx = malloc(sizeof(t_kernel_info_inicial));
    //FALTA LA IPPPPPPPPPP
    ctx->logger = log_create("kernel_scheduler.log", "KERNEL", true, LOG_LEVEL_INFO);
    ctx->config = config_create(argv[1]);

    if (ctx->config == NULL) {
        log_error(ctx->logger, "No se encontró el archivo de configuración.");
        log_destroy(ctx->logger);
        free(ctx);
        return NULL;
    }

    ctx->puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    return ctx;
}

// Esta función debe leer el límite de 
// multiprogramación del archivo de configuración 
// e inicializar los semáforos correctamente

t_informacion_planificador *cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[])
{
    t_informacion_planificador *info = malloc(sizeof(t_informacion_planificador));

    // 1. Cargar datos del Config
    info->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
    info->algoritmo = config_get_string_value(ctx->config, "PLANIFICATION_ALGORITHM");
    info->path_inicial = argv[2]; 
    
    // Obtenemos el grado de multiprogramación
    int grado_mult = config_get_int_value(ctx->config, "GRADO_MULTIPROGRAMACION");

    // 2. Conexión a Memoria
    char *ip_mem = config_get_string_value(ctx->config, "IP_KERNEL_MEMORY");
    char *puerto_mem = config_get_string_value(ctx->config, "PUERTO_KERNEL_MEMORY");
    info->socket_cliente_kernel_memory = crear_conexion(ip_mem, puerto_mem);

    if (info->socket_cliente_kernel_memory == -1) {
        log_error(ctx->logger, "Fallo de conexión inicial a Memoria.");
        free(info);
        return NULL;
    }

    // 3. Inicializar Colas y Mutex
    info->cola_new = queue_create();
    info->cola_ready = queue_create();
    info->cola_exit = queue_create();
    pthread_mutex_init(&(info->m_cola_new), NULL);
    pthread_mutex_init(&(info->m_cola_ready), NULL);
    pthread_mutex_init(&(info->m_cola_exit), NULL);

    // 4. Inicializar Semáforos
    sem_init(&(info->sem_procesos_new), 0, 0);
    sem_init(&(info->sem_procesos_ready), 0, 0);
    // El semáforo de multiprogramación arranca con el valor del config
    sem_init(&(info->sem_multiprogramacion), 0, grado_mult); 

    return info; 
}


// El hilo se bloquea en sem_multiprogramacion. 
// Si la memoria está llena, no sacará a nadie de NEW hasta 
// que un proceso termine (EXIT) o se suspenda.
void *planificador_largo_plazo(void *arg)
{
    t_informacion_planificador *contexto = (t_informacion_planificador *)arg;

    while (1)
    {
        //Esperamos que haya un proceso en NEW
        sem_wait(&(contexto->sem_procesos_new));

        //  BARRERA DE MULTIPROGRAMACIÓN: ¿Hay lugar en RAM?
        sem_wait(&(contexto->sem_multiprogramacion));

        //  Sacamos de NEW de forma segura
        pthread_mutex_lock(&(contexto->m_cola_new));
        t_pcb *pcb = queue_pop(contexto->cola_new);
        pthread_mutex_unlock(&(contexto->m_cola_new));

        //  Le pedimos a Memoria que inicialice las estructuras del proceso
        enviar_solicitud_creacion(contexto->socket_cliente_kernel_memory, pcb->pid, pcb->path_script);

        op_code respuesta;
        if (recv(contexto->socket_cliente_kernel_memory, &respuesta, sizeof(op_code), MSG_WAITALL) > 0)
        {
            if (respuesta == RESPUESTA_OK) 
            {
                // Lo pasamos a READY
                pthread_mutex_lock(&(contexto->m_cola_ready));
                pcb->estado_actual = READY;
                queue_push(contexto->cola_ready, pcb);
                pthread_mutex_unlock(&(contexto->m_cola_ready));

                // Log obligatorio 
                log_info(logger, "## (%d) Pasa del estado NEW al estado READY", pcb->pid);

                // Avisamos al Corto Plazo que hay alguien listo para ejecutar
                sem_post(&(contexto->sem_procesos_ready));
            }
            else
            {
                log_error(logger, "Error: Memoria rechazó la creación del PID %d", pcb->pid);
                // Si falla, deberíamos devolver el "token" de multiprogramación
                sem_post(&(contexto->sem_multiprogramacion));
            }
        }
    }
    return NULL;
}

void planificador_corto_plazo(void *arg)
{
}

t_pcb_v2 *crear_pcb(uint32_t pid, uint32_t prioridad, char *path)
{
    t_pcb_v2 *pcb = malloc(sizeof(t_pcb));
    pcb->pid = pid;
    pcb->prioridad = prioridad;
    pcb->estado_actual = NEW;
    pcb->path_script = strdup(path); // Duplicamos el string para que no se pierda
    // pcb->recursos_asignados = list_create();
    //  El quantum lo tomás del archivo de configuración
    // pcb->quantum = config_get_int_value(config, "RR_QUANTUM");
    return pcb;
}