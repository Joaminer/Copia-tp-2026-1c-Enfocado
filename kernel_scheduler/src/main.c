#include "../include/operaciones.h"

int main(int argc, char *argv[])
{
    //OK
    t_kernel_info_inicial *ctx = inicializar_kernel(argc, argv);

    //OK
    int servidor = iniciar_servidor_kernel(ctx);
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

    pthread_create(&hilo_planificador, NULL, planificador_mediano_plazo, ctx->info_planificacion);

    pthread_create(&hilo_planificador_corto, NULL, planificador_corto_plazo, ctx->info_planificacion);


    // Usamos el nuevo cerebro del scheduler
    atender_clientes_multihilo(servidor, kernel_context->logger, manejar_cliente_scheduler);

    pthread_join(hilo_planificador_corto);
    pthread_join(hilo_planificador_largo);

    config_destroy(kernel_context->config);
    log_destroy(kernel_context->logger);
    free(kernel_context);

    return 0;
}
