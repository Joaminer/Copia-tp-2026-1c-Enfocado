#ifndef COMUNICACION_H
#define COMUNICACION_H

#include "globales.h"

void* router_de_clientes(void *arg);
void manejar_cpu_dispatch(t_args_cliente* args);
void manejar_cpu_interrupt(t_args_cliente* args);
void manejar_io(t_args_cliente* args);
void registrar_cpu_en_listado(char* id, int socket, t_informacion_planificador* contexto);
void eliminar_cpu_de_listado(char* id, t_informacion_planificador* contexto);
void registrar_io_en_diccionario(char* nombre, char* tipo, int socket, t_informacion_planificador* contexto);
void logica_io_syscall(t_args_cliente* args);
void logica_proceso_devuelto(t_args_cliente* args);
void logica_mutex_create(t_args_cliente* args);
void logica_mutex_lock(t_args_cliente* args);
void logica_mutex_unlock(t_args_cliente* args);
void* handle_io_stdin(void* args);
void* handle_io_stdout(void* args);

#endif