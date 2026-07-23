#include "../include/globales.h"
#include "../include/inicializacion.h"
#include "../include/planificadores.h"
#include "../include/comunicacion.h"
#include "../include/limpieza.h"
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include "../../utils/src/utils/sockets.h" 


t_informacion_planificador* contexto_global = NULL;
t_log* logger_global = NULL;
t_config* config_global = NULL;
t_kernel_info_inicial* ctx_global = NULL;
extern void terminar_programa(int señal); 



int main(int argc, char *argv[]) {

    signal(SIGINT, terminar_programa);

    t_kernel_info_inicial *ctx = inicializar_kernel(argc, argv);
    ctx_global = ctx;
    if (ctx == NULL) {
        printf("Fallo crítico al inicializar el Kernel Scheduler. Cerrando...\n");
        return EXIT_FAILURE;
    }
    
  
    logger_global = ctx->logger;
    config_global = ctx->config;
    contexto_global = ctx->info_planificacion; 

    int servidor = iniciar_servidor(NULL, ctx->puerto_escucha, ctx->logger);

    if (servidor == -1){
        log_error(ctx->logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        config_destroy(ctx->config);
        log_destroy(ctx->logger);
        free(ctx);
        return EXIT_FAILURE;
    }
    ctx->servidor = servidor;

    pthread_t hilo_largo, hilo_corto, hilo_mediano;
    pthread_create(&hilo_largo, NULL, planificador_largo_plazo, ctx->info_planificacion);
    pthread_create(&hilo_mediano, NULL, planificador_mediano_plazo, ctx->info_planificacion); 
    pthread_create(&hilo_corto, NULL, planificador_corto_plazo, ctx->info_planificacion);

  


     // ============================================================
    // 2. INYECCIÓN DEL PROCESO INICIAL (PID 0)
    // ============================================================
    t_pedido* pedido_inicial = malloc(sizeof(t_pedido));
    pedido_inicial->path = strdup(contexto_global->path_inicial);
    pedido_inicial->prioridad = 0; 

    
    pthread_mutex_lock(&(contexto_global->m_pedidos));
    queue_push(contexto_global->cola_pedidos, pedido_inicial);
    pthread_mutex_unlock(&(contexto_global->m_pedidos));
    
 
    sem_post(&(contexto_global->sem_procesos_new));
    // ============================================================

    //ATIENDE A LA CPUS
    atender_clientes_multihilo(servidor, ctx->logger, ctx, router_de_clientes);

    pthread_join(hilo_corto, NULL);
    pthread_join(hilo_mediano,NULL);
    pthread_join(hilo_largo, NULL);
    terminar_programa(0); 
    return 0;
}