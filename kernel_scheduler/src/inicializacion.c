#include "../include/inicializacion.h"
#include <stdlib.h>
#include <stdio.h>
#include "../../utils/src/utils/sockets.h"

/*
 * Actúa como la rutina principal de arranque del módulo Kernel Scheduler.
 * Verifica que los parámetros ingresados por consola sean correctos y
 * delega la creación de las estructuras globales en funciones auxiliares.
 */
t_kernel_info_inicial *inicializar_kernel(int argc, char *argv[])
{
    if (argc < 3)
    {
        printf("Error: Uso ./bin/kernel_scheduler [Config] [Path Script]\n");
        return NULL;
    }

    t_kernel_info_inicial *ctx = cargar_info_inicial(argv);
    if (ctx == NULL)
        return NULL;

    ctx->info_planificacion = cargar_informacion_planificador(ctx, argv);

    // Si la planificación falla (ej: memoria apagada), ejecuta una rutina
    // de limpieza temprana para evitar fugas de memoria antes de abortar.
    if (ctx->info_planificacion == NULL)
    {
        config_destroy(ctx->config);
        log_destroy(ctx->logger);
        free(ctx);
        return NULL;
    }

    return ctx;
}

/*
 * Instancia la estructura base de inicialización, levanta el archivo
 * de configuración y configura el logger global para el sistema.
 */
t_kernel_info_inicial *cargar_info_inicial(char *argv[])
{
    t_kernel_info_inicial *ctx = malloc(sizeof(t_kernel_info_inicial));
    // FALTA LA IPPPPPPPPPP

    ctx->logger = log_create("kernel_scheduler.log", "KERNEL", true, LOG_LEVEL_INFO);

    // Asigna el logger recién creado al puntero global para que pueda ser
    // accedido desde cualquier otro archivo del módulo sin pasarlo por parámetro.
    logger_global = ctx->logger;

    ctx->config = config_create(argv[1]);
    if (ctx->config == NULL)
    {
        log_error(ctx->logger, "No se encontró el archivo de configuración.");
        log_destroy(ctx->logger);
        free(ctx);
        return NULL;
    }

    ctx->puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    return ctx;
}

/*
 * Lee los parámetros operativos desde el archivo de configuración, establece
 * la conexión vital con la Memoria e inicializa todas las estructuras de sincronización.
 */

t_informacion_planificador *cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[])
{
    t_informacion_planificador *info = malloc(sizeof(t_informacion_planificador));

    info->diccionario_pcbs = dictionary_create(); //Herencia

    // 1. Configuración básica
    info->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
    info->algoritmo = config_get_string_value(ctx->config, "PLANIFICATION_ALGORITHM");
    info->path_inicial = argv[2];

    // Carga de timeout para el hilo de suspensión
    info->suspension_timeout = config_get_int_value(ctx->config, "SUSPENSION_TIMEOUT");

    // 2. DOBLE CONEXIÓN A MEMORIA
    char *ip_mem = config_get_string_value(ctx->config, "IP_KERNEL_MEMORY");
    char *puerto_mem = config_get_string_value(ctx->config, "PUERTO_KERNEL_MEMORY");

    info->socket_km_operaciones = crear_conexion(ip_mem, puerto_mem);
    if (info->socket_km_operaciones == -1)
        return NULL;
    enviar_codigo_operacion(info->socket_km_operaciones, HANDSHAKE_KM_OPERACIONES);

    info->socket_km_alertas = crear_conexion(ip_mem, puerto_mem);
    if (info->socket_km_alertas == -1)
        return NULL;
    enviar_codigo_operacion(info->socket_km_alertas, HANDSHAKE_KM_ALERTAS);

    pthread_t hilo_bsod;
    pthread_create(&hilo_bsod, NULL, hilo_escucha_alertas_memoria, (void *)info);
    pthread_detach(hilo_bsod);

    enviar_codigo_operacion(info->socket_km_operaciones, PEDIDO_TAM_PAGINA);
    recv(info->socket_km_operaciones, &(info->tam_pagina), sizeof(int), MSG_WAITALL);

    // 3. ESTRUCTURAS DE PLANIFICACIÓN
   // 1. Conexiones a Kernel Memory (Manejo de BSOD)
    info->socket_km_operaciones = crear_conexion(ip_mem, puerto_mem);
    if (info->socket_km_operaciones == -1) return NULL;
    enviar_codigo_operacion(info->socket_km_operaciones, HANDSHAKE_KM_OPERACIONES);

    info->socket_km_alertas = crear_conexion(ip_mem, puerto_mem);
    if (info->socket_km_alertas == -1) return NULL;
    enviar_codigo_operacion(info->socket_km_alertas, HANDSHAKE_KM_ALERTAS);

    // Lanzamos el hilo que espera la señal MEMORIA_CORRUPTA
    pthread_t hilo_bsod;
    pthread_create(&hilo_bsod, NULL, hilo_escucha_alertas_memoria, (void*)info);
    pthread_detach(hilo_bsod); 

    // Pedimos el tamaño de segmento/página
    enviar_codigo_operacion(info->socket_km_operaciones, PEDIDO_TAM_PAGINA);
    recv(info->socket_km_operaciones, &(info->tam_pagina), sizeof(int), MSG_WAITALL);
    log_info(ctx->logger, "El tamaño de página/segmento recibido es: %d bytes", info->tam_pagina);

    // 2. Configuración del Planificador de Colas Múltiples
    char **algoritmos_colas = config_get_array_value(ctx->config, "QUEUES_ALGORITHMS");
    int cant = 0;
    if (algoritmos_colas != NULL) {
        while (algoritmos_colas[cant] != NULL) {
            cant++;
        }
    }

    info->cantidad_prioridades = cant;
    info->algoritmos_por_cola = algoritmos_colas;

    char *preempt = config_get_string_value(ctx->config, "QUEUE_PREEMPTION");
    if (preempt != NULL) {
        info->preemption_enabled = (strcmp(preempt, "TRUE") == 0);
    }

    // 3. Inicialización de Colas y Mutex
    if (cant > 0) {
        info->colas_ready = malloc(sizeof(t_list *) * cant);
        info->m_colas_ready = malloc(sizeof(pthread_mutex_t) * cant);
        for (int i = 0; i < cant; i++) {
            info->colas_ready[i] = list_create();
            pthread_mutex_init(&(info->m_colas_ready[i]), NULL);
        }
    }

    // Colas universales
    info->cola_pedidos = queue_create();
    pthread_mutex_init(&(info->m_pedidos), NULL);

    info->cola_new = queue_create();
    info->cola_ready = list_create();
    info->cola_exit = queue_create();
    //
    
    pthread_mutex_init(&(info->m_cola_ready), NULL);
    pthread_mutex_init(&(info->m_cola_exit), NULL);

    info->diccionario_mutexes = dictionary_create();
    pthread_mutex_init(&(info->m_mutexes), NULL);
    // --- NUEVO: Estructuras de Mediano Plazo ---
    info->lista_susp_ready = list_create();
    pthread_mutex_init(&(info->m_susp_ready), NULL);

    // 4. SEMÁFOROS
    sem_init(&(info->sem_procesos_new), 0, 0);   
    sem_init(&(info->sem_procesos_ready), 0, 0); 
    sem_init(&(info->sem_cpu_libre), 0, 0);      
    
    // Semáforos para el Mediano Plazo
    sem_init(&(info->sem_evento_en_buzon), 0, 0);
    
    // 4. Semáforos de coordinación
    sem_init(&(info->sem_procesos_new), 0, 0);
    sem_init(&(info->sem_procesos_ready), 0, 0);
    sem_init(&(info->sem_cpu_libre), 0, 0); 
    
    // 4. SEMÁFOROS
    sem_init(&(info->sem_procesos_new), 0, 0);   
    sem_init(&(info->sem_procesos_ready), 0, 0); 
    sem_init(&(info->sem_cpu_libre), 0, 0);      
    

    info->buzon_procesos_finalizados_espera = queue_create();
    pthread_mutex_init(&(info->m_buzon_eventos), NULL);

    // Para el PID autoincremental seguro
    info->proximo_pid = 0;
    pthread_mutex_init(&(info->m_pid), NULL);

    // Listas de hardware
    info->cpus_conectadas = list_create();
    pthread_mutex_init(&(info->m_cpus), NULL);
    info->diccionario_io = dictionary_create();
    pthread_mutex_init(&(info->m_diccionario_io), NULL);

    // 4. SEMÁFOROS
    sem_init(&(info->sem_procesos_new), 0, 0);
    sem_init(&(info->sem_procesos_ready), 0, 0);
    sem_init(&(info->sem_cpu_libre), 0, 0);

    //COMPACTACION
    info->planificacion_pausada = false;
    pthread_mutex_init(&(info->m_pausa_planificacion), NULL);
    sem_init(&(info->sem_compactacion), 0, 0); // Arranca en 0

    // Semáforos para el Mediano Plazo
    sem_init(&(info->sem_evento_en_buzon), 0, 0);
    sem_init(&(info->sem_recursos_liberados), 0, 0);


    
    contexto_global = info;
    return info;
}