#include "../include/operaciones.h"

int main(int argc, char *argv[])
{
    //OK
    t_kernel_info_inicial *ctx = inicializar_kernel(argc, argv);
    if (ctx == NULL) {
        printf("Fallo crítico al inicializar el Kernel Scheduler. Cerrando...\n");
        return EXIT_FAILURE;
    }
    //OK
    int servidor = iniciar_servidor(NULL, ctx->puerto_escucha, ctx->logger);
    //OK
    if (servidor == -1){
        log_error(ctx->logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        config_destroy(ctx->config);
        log_destroy(ctx->logger);
        free(ctx);
        return EXIT_FAILURE;
    }

    //ok
    pthread_t hilo_planificador_largo, hilo_planificador_corto, hilo_planificador_mediano;
    pthread_create(&hilo_planificador_largo, NULL, planificador_largo_plazo, ctx->info_planificacion);

    pthread_create(&hilo_planificador_mediano, NULL, planificador_mediano_plazo, ctx->info_planificacion); 

    pthread_create(&hilo_planificador_corto, NULL, planificador_corto_plazo, ctx->info_planificacion);

    // CREAMOS EL PROCESO INICIAL (PID 0)
    // log_info(ctx->logger, "Creando proceso inicial desde script: %s", ctx->info_planificacion->path_inicial);
    
    // // Asignamos PID 0 y Prioridad 0 
    // t_pcb* pcb_inicial = crear_pcb(0, 0, ctx->info_planificacion->path_inicial);

    // // Lo metemos de forma segura en la cola de NEW
    // pthread_mutex_lock(&(ctx->info_planificacion->m_cola_new));
    // queue_push(ctx->info_planificacion->cola_new, pcb_inicial);
    // pthread_mutex_unlock(&(ctx->info_planificacion->m_cola_new));

    // // Despertamos al Planificador de Largo Plazo
    // sem_post(&(ctx->info_planificacion->sem_procesos_new));
    
    //TEST: 3 PROCESOS INICIALES (PID 0, 1 y 2)
    for(int i = 0; i < 3; i++) {
        log_info(ctx->logger, "Creando proceso inicial PID %d", i);
        
        t_pcb* pcb_inicial = crear_pcb(i, 0, ctx->info_planificacion->path_inicial);
        
        // Lo metemos de forma segura en la cola de NEW
        pthread_mutex_lock(&(ctx->info_planificacion->m_cola_new));
        queue_push(ctx->info_planificacion->cola_new, pcb_inicial);
        pthread_mutex_unlock(&(ctx->info_planificacion->m_cola_new));
        
        // Despertamos al Planificador de Largo Plazo (una vez por proceso)
        sem_post(&(ctx->info_planificacion->sem_procesos_new));
    }
    // Usamos el nuevo cerebro del scheduler
    ctx->servidor = servidor;
    atender_clientes_multihilo(servidor, ctx->logger, ctx, router_de_clientes);

    pthread_join(hilo_planificador_corto, NULL);
    pthread_join(hilo_planificador_largo, NULL);

    config_destroy(ctx->config);
    log_destroy(ctx->logger);
    free(ctx);

    return 0;
}
