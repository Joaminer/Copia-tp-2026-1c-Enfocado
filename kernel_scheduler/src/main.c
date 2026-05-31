#include "../include/globales.h"
#include "../include/inicializacion.h"
#include "../include/planificadores.h"
#include "../include/comunicacion.h"
#include "../include/limpieza.h"
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include "../../utils/src/utils/sockets.h" 

/*
 * Definición física de los punteros globales.
 * Al estar declarados como 'extern' en globales.h, requieren una única
 * instanciación real en memoria, la cual se centraliza en este archivo principal.
 */
t_informacion_planificador* contexto_global = NULL;
t_log* logger_global = NULL;
t_config* config_global = NULL;
uint32_t pid_en_ejecucion = -1; //porque -1?

extern void terminar_programa(int señal); 



int main(int argc, char *argv[]) {
    // Registra el manejador de señales para interceptar la interrupción del usuario (Ctrl+C)
    // y derivar el flujo de ejecución hacia la rutina de apagado seguro, evitando fugas de memoria.
    signal(SIGINT, terminar_programa);
    
    // Ejecuta la secuencia de arranque, validando argumentos y construyendo 
    // las estructuras base de configuración y registro (logger).
    t_kernel_info_inicial *ctx = inicializar_kernel(argc, argv);

    if (ctx == NULL) {
        printf("Fallo crítico al inicializar el Kernel Scheduler. Cerrando...\n");
        return EXIT_FAILURE;
    }
    
    // Enlaza los punteros locales generados durante la inicialización 
    // con las variables globales, haciéndolos accesibles para todo el módulo.
    logger_global = ctx->logger;
    config_global = ctx->config;
    contexto_global = ctx->info_planificacion; 
 
    // Levanta el socket servidor principal que actuará como punto de anclaje 
    // para las conexiones entrantes dinámicas de las CPUs y las interfaces I/O.
    int servidor = iniciar_servidor(NULL, ctx->puerto_escucha, ctx->logger);

    if (servidor == -1){
        log_error(ctx->logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        config_destroy(ctx->config);
        log_destroy(ctx->logger);
        free(ctx);
        return EXIT_FAILURE;
    }
    ctx->servidor = servidor;

    // Instancia y lanza los hilos dedicados a cada nivel de planificación,
    // permitiendo que evalúen el estado del sistema de forma paralela y concurrente.
    pthread_t hilo_largo, hilo_corto, hilo_mediano;
    pthread_create(&hilo_largo, NULL, planificador_largo_plazo, ctx->info_planificacion);
    pthread_create(&hilo_mediano, NULL, planificador_mediano_plazo, ctx->info_planificacion); 
    pthread_create(&hilo_corto, NULL, planificador_corto_plazo, ctx->info_planificacion);

    // Bloque de prueba temporal: Inyecta un lote de procesos iniciales en el sistema
    // para estimular el funcionamiento del planificador de largo plazo de forma inmediata.
    for(int i = 0; i < 3; i++) {
        log_info(ctx->logger, "Creando proceso inicial PID %d", i);
        t_pcb* pcb_inicial = crear_pcb(i, 0, ctx->info_planificacion->path_inicial); //deberia pasarle i? o dentro de la funcion
        
        pthread_mutex_lock(&(ctx->info_planificacion->m_cola_new));
        queue_push(ctx->info_planificacion->cola_new, pcb_inicial);
        pthread_mutex_unlock(&(ctx->info_planificacion->m_cola_new));
        
        // Notifica al hilo de largo plazo que existe una nueva carga de trabajo en NEW.
        sem_post(&(ctx->info_planificacion->sem_procesos_new));
    }

    // Transfiere el control del hilo principal a la función de red,
    // la cual bloquea la ejecución en un ciclo infinito esperando y derivando nuevos clientes.
    //ATIENDE A LA CPUS
    atender_clientes_multihilo(servidor, ctx->logger, ctx, router_de_clientes);

    // Aguarda la finalización de los hilos de planificación antes de terminar el proceso,
    // aunque en la práctica el flujo nunca alcanza este punto debido al ciclo infinito anterior.
    pthread_join(hilo_corto, NULL);
    pthread_join(hilo_largo, NULL);

    return 0;
}