#include "../include/globales.h"
#include "../include/limpieza.h"
#include <signal.h>

// Callback para loguear la finalización por BSOD de un PCB del diccionario de procesos
static void loguear_finalizacion_bsod(char* pid_str, void* elemento) {
    t_pcb* pcb = (t_pcb*) elemento;
    log_info(logger_global, "## (%d) finalizó su ejecución con motivo de %s", pcb->pid, "BSOD");
}

// Recorre todos los procesos vivos (los del diccionario, sin importar su estado:
// NEW/READY/EXEC/BLOCK/SUSP) y les loguea el fin obligatorio con motivo BSOD.
// Solo loguea: los PCBs los libera después terminar_programa (evitamos el doble free).
void finalizar_todos_por_bsod(void) {
    if (contexto_global == NULL || contexto_global->diccionario_pcbs == NULL) return;
    dictionary_iterator(contexto_global->diccionario_pcbs, loguear_finalizacion_bsod);
}

void* hilo_escucha_alertas_memoria(void* arg) {
    t_informacion_planificador* info = (t_informacion_planificador*) arg;
    op_code alerta;
    while(1) {
        int bytes = recv(info->socket_km_alertas, &alerta, sizeof(op_code), MSG_WAITALL);
        if (bytes <= 0 || alerta == MEMORIA_CORRUPTA) {
            log_error(logger_global, ">>> [BSOD] - CORRUPCIÓN DE MEMORIA <<<");
            finalizar_todos_por_bsod();
            terminar_programa(SIGINT    );
            break;
        }

        if (alerta == NOTIFICAR_MEMORIA_DISPONIBLE) {
            // Se sumó un Memory Stick: despertamos el barrido de des-suspensión
            sem_post(&(info->sem_recursos_liberados));
        }
    }
    return NULL;
}