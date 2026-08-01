#ifndef REGISTROS_H
#define REGISTROS_H

#include <stdint.h>
#include "../../utils/src/utils/estructuras.h"

uint32_t get_valor_registro(t_pcb* pcb, char* registro);
void set_valor_registro(t_pcb* pcb, char* registro, uint32_t valor);

#endif
