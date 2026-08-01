#ifndef INICIALIZACION_H
#define INICIALIZACION_H

#include "globales.h"

t_kernel_info_inicial* inicializar_kernel(int argc, char *argv[]);
t_kernel_info_inicial* cargar_info_inicial(char *argv[]);
t_informacion_planificador* cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[]);

#endif
