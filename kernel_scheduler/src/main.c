#include "../include/operaciones.h"
#include <signal.h> // Para las señales

t_informacion_planificador* contexto_global; // El puntero global
t_log* logger_global;
t_config* config_global;

void terminar_programa(int señal); // Firma de nuestra función de limpieza


void destruir_cpu(void* elemento) {
    t_cpu_informacion* cpu = (t_cpu_informacion*) elemento;
    if (cpu->identificador != NULL) free(cpu->identificador);
    free(cpu);
}
int main(int argc, char *argv[])
{
    // Si tiran Ctrl+C (SIGINT), ejecutá terminar_programa
    signal(SIGINT, terminar_programa);
    
  
  
    //OK
    t_kernel_info_inicial *ctx = inicializar_kernel(argc, argv);
    if (ctx == NULL) {
        printf("Fallo crítico al inicializar el Kernel Scheduler. Cerrando...\n");
        return EXIT_FAILURE;
    }
     logger_global = ctx->logger;
     config_global = ctx->config;
     ctx->info_planificacion;
 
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
// Funciones auxiliares para liberar las estructuras
void destruir_io(void* elemento) {
    t_io_informacion* io = (t_io_informacion*) elemento;
    list_destroy_and_destroy_elements(io->cola_bloqueados, free); // Libera los PCBs trabados acá
    free(io->nombre);
    free(io->tipo);
    free(io);
}

void terminar_programa(int señal) {
    log_warning(logger_global, "¡Ctrl+C detectado! Apagando el Scheduler de forma segura...");

    if (contexto_global != NULL) {
        // 1. Destruimos listas y liberamos los PCBs que quedaron adentro
        if (contexto_global->cola_ready != NULL)
            list_destroy_and_destroy_elements(contexto_global->cola_ready, destruir_pcb);
            
        if (contexto_global->cola_new != NULL)
            queue_destroy_and_destroy_elements(contexto_global->cola_new, destruir_pcb);
            
        if (contexto_global->buzon_procesos_finalizados_espera != NULL)
            queue_destroy_and_destroy_elements(contexto_global->buzon_procesos_finalizados_espera, destruir_pcb);

        // 2. Destruimos diccionario de IO y lista de CPUs 
        if (contexto_global->diccionario_io != NULL)
            dictionary_destroy_and_destroy_elements(contexto_global->diccionario_io, destruir_io);
            
        if (contexto_global->cpus_conectadas != NULL)
            list_destroy_and_destroy_elements(contexto_global->cpus_conectadas, destruir_cpu);

        // 3. (Opcional) Acá destruir los mutex y semáforos
        // pthread_mutex_destroy(&(contexto_global->m_cola_ready));
        // sem_destroy(&(contexto_global->sem_procesos_ready));

        free(contexto_global);
    }

    log_destroy(logger_global);
    config_destroy(config_global);
    
    printf("Apagado completo. ¡Adiós!\n");
    exit(EXIT_SUCCESS); 
}