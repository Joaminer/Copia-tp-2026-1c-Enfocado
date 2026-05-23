#ifndef LIMPIEZA_H
#define LIMPIEZA_H

#include "globales.h"

void terminar_programa(int señal);
void destruir_pcb(void* elemento);
void destruir_cpu(void* elemento);
void destruir_io(void* elemento);
void destruir_recurso(void* arg) ;
#endif