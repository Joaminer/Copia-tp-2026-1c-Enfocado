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

#endif