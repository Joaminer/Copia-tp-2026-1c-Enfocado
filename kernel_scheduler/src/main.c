#include "../include/operaciones.h"

int main(int argc, char *argv[])
{
    //OK
    t_kernel_info_inicial *ctx = inicializar_kernel(argc, argv);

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

    //pthread_create(&hilo_planificador, NULL, planificador_mediano_plazo, ctx->info_planificacion); -- A desarrollar --

    pthread_create(&hilo_planificador_corto, NULL, planificador_corto_plazo, ctx->info_planificacion);


    // Usamos el nuevo cerebro del scheduler
    atender_clientes_multihilo(servidor, ctx->logger, manejar_cliente_scheduler);

    pthread_join(hilo_planificador_corto, NULL);
    pthread_join(hilo_planificador_largo, NULL);

    config_destroy(ctx->config);
    log_destroy(ctx->logger);
    free(ctx);

    return 0;
}
