#ifndef PLANIFICADORES_H
#define PLANIFICADORES_H

#include "globales.h"

void* planificador_largo_plazo(void *arg);
void* planificador_mediano_plazo(void* arg);
void* planificador_corto_plazo(void *arg);
void* hilo_contador_quantum(void* arg);
t_pcb* crear_pcb(uint32_t pid, uint32_t prioridad, char *path);

#endif