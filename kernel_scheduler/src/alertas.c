#include "../include/globales.h"
#include "../include/limpieza.h"
#include <signal.h> 

void* hilo_escucha_alertas_memoria(void* arg) {
    t_informacion_planificador* info = (t_informacion_planificador*) arg;
    op_code alerta;
    while(1) {
        int bytes = recv(info->socket_km_alertas, &alerta, sizeof(op_code), MSG_WAITALL);
        if (bytes <= 0 || alerta == MEMORIA_CORRUPTA) {
            log_error(logger_global, ">>> [BSOD] - CORRUPCIÓN DE MEMORIA <<<");
            terminar_programa(SIGINT    ); 
            break;
        }
    }
    return NULL;
}