#ifndef MMU_H
#define MMU_H

#include <stdint.h> //Para que funcione "uint32_t"
#include "../include/globales_cpu.h"
#include "../../utils/src/utils/estructuras.h"    
#include "../../utils/src/utils/protocolo.h"

int mmu_traducir(t_pcb* pcb, uint32_t dir_logica, uint32_t tamanio_a_leer_escribir, uint32_t tam_max_segmento);

#endif