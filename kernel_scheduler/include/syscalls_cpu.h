#ifndef SYSCALLS_H
#define SYSCALLS_H

#include "globales.h"

void atender_init_proc(t_args_cliente* args);
void atender_exit(t_args_cliente* args);
void atender_mutex_create(t_args_cliente* args);
void atender_mutex_lock(t_args_cliente* args);
void atender_mutex_unlock(t_args_cliente* args);
void atender_mem_alloc(t_args_cliente* args);
void atender_mem_free(t_args_cliente* args);
void atender_io_syscall(t_args_cliente* args);

void chequear_desalojo_por_prioridad(t_pcb* pcb);

void lanzar_hilo_io(void* io, void* task);
void finalizar_y_replanificar_io(void* io, void* pcb);
void* hilo_timer_suspension(void* arg); 

//Manejo de pedidos
void* hilo_io_stdout(void* args);
void* hilo_io_stdin(void* args);
void reemplazar_pcb_viejo(t_pcb* pcb_nuevo);
#endif