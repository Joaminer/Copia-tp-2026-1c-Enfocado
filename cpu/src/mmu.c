
#include <stdint.h> //Para que funcione el uint32_t
#include <commons/collections/list.h>
#include "../include/globales_cpu.h"
#include "../../utils/src/utils/protocolo.h"

/**
 * @brief Traduce una dirección lógica a una dirección física usando la tabla de segmentos del PCB.
 */
int mmu_traducir(t_pcb* pcb, uint32_t dir_logica, uint32_t tamanio_a_leer_escribir, uint32_t tam_max_segmento) {
    
    //Calculamos segmento y desplazamiento
    int num_segmento = dir_logica / tam_max_segmento;
    int desplazamiento = dir_logica % tam_max_segmento;

    log_info(logger, "DEBUG MMU: Traduciendo Dir. Lógica %u -> Seg: %d, Offset: %d", dir_logica, num_segmento, desplazamiento);

    //Buscamos el segmento en la tabla del proceso
    t_segmento* segmento_encontrado = NULL;
    if (pcb->tabla_segmentos != NULL) {
        for (int i = 0; i < list_size(pcb->tabla_segmentos); i++) {
            t_segmento* seg = list_get(pcb->tabla_segmentos, i);
            if (seg->id_segmento == num_segmento) {
                segmento_encontrado = seg;
                break;
            }
        }
    }

    //Validación de Segmentation Fault
    if (segmento_encontrado == NULL) {
        log_error(logger, "SEG_FAULT: PID %d intentó acceder al segmento %d que no existe.", pcb->pid, num_segmento);
        return -1;
    }

    if ((desplazamiento + tamanio_a_leer_escribir) > segmento_encontrado->tamanio) {
        log_error(logger, "SEG_FAULT: PID %d offset %d + tam %u supera el limite %d del segmento %d", pcb->pid, desplazamiento, tamanio_a_leer_escribir, segmento_encontrado->tamanio, num_segmento);
        return -1; 
    }

    //Calculo final de la dirección física
    uint32_t direccion_fisica = segmento_encontrado->base_fisica + desplazamiento;
    
    return direccion_fisica;
}