#include "../include/inicializacion.h"
#include <stdlib.h>
#include <stdio.h>
#include "../../utils/src/utils/sockets.h"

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

    if (ctx->info_planificacion == NULL)
    {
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

    ctx->logger = log_create("kernel_scheduler.log", "KERNEL", true, LOG_LEVEL_INFO);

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

t_informacion_planificador *cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[])
{
    t_informacion_planificador *info = malloc(sizeof(t_informacion_planificador));

    info->diccionario_pcbs = dictionary_create();

    info->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
    info->algoritmo = config_get_string_value(ctx->config, "PLANIFICATION_ALGORITHM");
    info->path_inicial = argv[2];

    info->suspension_timeout = config_get_int_value(ctx->config, "SUSPENSION_TIMEOUT");

    char *ip_mem = config_get_string_value(ctx->config, "IP_KERNEL_MEMORY");
    char *puerto_mem = config_get_string_value(ctx->config, "PUERTO_KERNEL_MEMORY");

    info->socket_km_operaciones = crear_conexion(ip_mem, puerto_mem);
    if (info->socket_km_operaciones == -1)
        return NULL;
    enviar_codigo_operacion(info->socket_km_operaciones, HANDSHAKE_KM_OPERACIONES);
    log_info(ctx->logger, "## Conectado a Kernel Memory");

    info->socket_km_alertas = crear_conexion(ip_mem, puerto_mem);
    if (info->socket_km_alertas == -1)
        return NULL;
    enviar_codigo_operacion(info->socket_km_alertas, HANDSHAKE_KM_ALERTAS);

    pthread_t hilo_bsod;
    pthread_create(&hilo_bsod, NULL, hilo_escucha_alertas_memoria, (void *)info);
    pthread_detach(hilo_bsod);

    enviar_codigo_operacion(info->socket_km_operaciones, PEDIDO_TAM_PAGINA);
    recv(info->socket_km_operaciones, &(info->tam_pagina), sizeof(int), MSG_WAITALL);

    char **algoritmos_colas = config_get_array_value(ctx->config, "QUEUES_ALGORITHMS");

    int cant = 0;
    while (algoritmos_colas[cant] != NULL)
    {
        cant++;
    }

    info->cantidad_prioridades = cant;
    info->algoritmos_por_cola = algoritmos_colas;

    char *preempt = config_get_string_value(ctx->config, "QUEUE_PREEMPTION");
    info->preemption_enabled = (strcmp(preempt, "TRUE") == 0);

    info->colas_ready = malloc(sizeof(t_list *) * cant);
    info->m_colas_ready = malloc(sizeof(pthread_mutex_t) * cant);
    for (int i = 0; i < cant; i++)
    {
        info->colas_ready[i] = list_create();
        pthread_mutex_init(&(info->m_colas_ready[i]), NULL);
    }

    info->cola_pedidos = queue_create();
    pthread_mutex_init(&(info->m_pedidos), NULL);

    info->cola_exit = queue_create();
    info->cola_ready = list_create();
    pthread_mutex_init(&(info->m_cola_ready), NULL);
    pthread_mutex_init(&(info->m_cola_exit), NULL);

    info->diccionario_mutexes = dictionary_create();
    pthread_mutex_init(&(info->m_mutexes), NULL);
    pthread_mutex_init(&(info->m_socket_km_operaciones), NULL);
    info->lista_susp_ready = list_create();
    pthread_mutex_init(&(info->m_susp_ready), NULL);

    info->proximo_pid = 0;
    pthread_mutex_init(&(info->m_pid), NULL);

    info->cpus_conectadas = list_create();
    pthread_mutex_init(&(info->m_cpus), NULL);
    info->diccionario_io = dictionary_create();
    pthread_mutex_init(&(info->m_diccionario_io), NULL);

    sem_init(&(info->sem_procesos_new), 0, 0);
    sem_init(&(info->sem_procesos_ready), 0, 0);
    sem_init(&(info->sem_cpu_libre), 0, 0);

    info->planificacion_pausada = false;
    pthread_mutex_init(&(info->m_pausa_planificacion), NULL);
    sem_init(&(info->sem_compactacion), 0, 0);

    sem_init(&(info->sem_recursos_liberados), 0, 0);

    contexto_global = info;
    return info;
}
