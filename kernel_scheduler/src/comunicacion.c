#include "../include/comunicacion.h"
#include "../include/limpieza.h" 
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../utils/src/utils/sockets.h"
#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/protocolo.h"
#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/estructuras.h"
#include "../include/planificadores.h"

/*
 * Actúa como un enrutador inicial para cada cliente que se conecta.
 */
void *router_de_clientes(void *arg) {
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket = args->socket_cliente;

    int codigo_operacion = recibir_operacion(socket);

    switch (codigo_operacion) {
        case HANDSHAKE_CPU_DISPATCH:
            manejar_cpu_dispatch(args); 
            break;
        case HANDSHAKE_CPU_INTERRUPT:     
            manejar_cpu_interrupt(args);
            break;
        case HANDSHAKE_IO_KERNEL:
            manejar_io(args); 
            break;
        default:
            log_error(args->logger, "Cliente desconocido intentó conectarse (Opcode: %d)", codigo_operacion);
            close(socket);
            free(args);
    }
    return NULL;
}


// =========================================================================
void manejar_cpu_dispatch(t_args_cliente* args) {
    int id_num;
    recv(args->socket_cliente, &id_num, sizeof(int), MSG_WAITALL);
    
    char buffer_id[20];
    sprintf(buffer_id, "CPU_%d", id_num);
    char* id_cpu = strdup(buffer_id);

    log_info(args->logger, "## CPU %d Conectada", id_num);
    registrar_cpu_en_listado(id_cpu, args->socket_cliente, contexto_global);
    
    while(1) {
        int cod = recibir_operacion(args->socket_cliente);
        log_info(args->logger, "DEBUG: Recibí código de operación: %d", cod); 


        if (cod == -1) {
            log_warning(args->logger, "%s desconectada", id_cpu);
            break;
        }

        // El proceso dejó su ráfaga de ejecución (syscall o retorno): invalidamos el quantum
        // en curso para que no dispare un desalojo mientras se atiende la syscall (p. ej. compactación).
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* c = list_get(contexto_global->cpus_conectadas, i);
            if (c->socket_dispatch == args->socket_cliente) {
                c->quantum_generacion++;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));

        switch(cod) {
          
            case INIT_PROC:
                atender_init_proc(args); //OK
                break;
            case EXIT:
                atender_exit(args);//OK
                break;

            // --- SINCRONIZACIÓN (MUTEX) ---
            case MUTEX_CREATE:
                atender_mutex_create(args);//OK
                break;
            case MUTEX_LOCK:
                atender_mutex_lock(args);//OK
                break;
            case MUTEX_UNLOCK:
                atender_mutex_unlock(args);//ok
                break;




            // --- MEMORIA ---
            case MEM_ALLOC:
                atender_mem_alloc(args);//ok
                break;
            case MEM_FREE:
                atender_mem_free(args);//ok
                break;

            // --- ENTRADA / SALIDA ---
            case IO_SYSCALL:   
                atender_io_syscall(args);
                break;

            // --- CONTROL DE PLANIFICACIÓN ---
            case PCB_DISPATCH: 
               logica_proceso_devuelto(args); 
               break;
            default:
                log_error(args->logger, "Código de operación desconocido desde CPU: %d", cod);
                break;
        }
    }
    
    eliminar_cpu_de_listado(id_cpu, contexto_global);
    free(id_cpu);
    close(args->socket_cliente);
    free(args);
}



//AHORA TENGO QUE REPENSAR LA FUNCION DE ABAJOOOOO
void manejar_cpu_interrupt(t_args_cliente* args) {
    int id_num;
    recv(args->socket_cliente, &id_num, sizeof(int), MSG_WAITALL);
    
    char buffer_id[20];
    sprintf(buffer_id, "CPU_%d", id_num);
    log_debug(args->logger, "%s conectada al canal de interrupt", buffer_id);

    bool cpu_encontrada = false;
    for(int intentos = 0; intentos < 100; intentos++) {
        pthread_mutex_lock(&(contexto_global->m_cpus));
        for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
            t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
            if(strcmp(cpu->identificador, buffer_id) == 0) {
                cpu->socket_interrupt = args->socket_cliente;
                cpu_encontrada = true;
                break;
            }
        }
        pthread_mutex_unlock(&(contexto_global->m_cpus));
        
        if (cpu_encontrada) break;
        usleep(10000); 
    }

    if (cpu_encontrada) {
        sem_post(&(contexto_global->sem_cpu_libre)); 
    } else {
        log_error(args->logger, "Llegó un Interrupt de %s pero nunca se conectó por Dispatch!", buffer_id);
    }
    
    free(args); 
}

void registrar_cpu_en_listado(char* id, int socket, t_informacion_planificador* contexto_global) {
    t_cpu_informacion* nueva_cpu = malloc(sizeof(t_cpu_informacion));
    
    nueva_cpu->identificador = strdup(id);
    nueva_cpu->socket_dispatch = socket;
    nueva_cpu->socket_interrupt = -1; 
    nueva_cpu->esta_libre = true;
    nueva_cpu->pid_ejecutando = -1;
    nueva_cpu->prioridad_ejecutando = 0;
    nueva_cpu->quantum_generacion = 0;

    pthread_mutex_lock(&(contexto_global->m_cpus));
    list_add(contexto_global->cpus_conectadas, nueva_cpu);
    pthread_mutex_unlock(&(contexto_global->m_cpus));
}

void eliminar_cpu_de_listado(char* id, t_informacion_planificador* contexto_global) {
    bool es_la_cpu_buscada(void* elemento) {
        t_cpu_informacion* cpu = (t_cpu_informacion*) elemento;
        return strcmp(cpu->identificador, id) == 0; 
     }

    pthread_mutex_lock(&(contexto_global->m_cpus));
    t_cpu_informacion* cpu_a_borrar = list_remove_by_condition(contexto_global->cpus_conectadas, es_la_cpu_buscada);
    pthread_mutex_unlock(&(contexto_global->m_cpus));

    if (cpu_a_borrar != NULL) {
        free(cpu_a_borrar->identificador);
        free(cpu_a_borrar);
    }
}

// --- FUNCIONES DE I/O CORREGIDAS (SIN DUPLICADOS) ---

void registrar_io_en_diccionario(char* nombre, char* tipo, int socket, t_informacion_planificador* contexto_global) {
    t_io_informacion* nueva_io = malloc(sizeof(t_io_informacion));
    nueva_io->nombre = strdup(nombre);
    nueva_io->tipo = strdup(tipo);
    nueva_io->socket = socket;
    nueva_io->cola_bloqueados = list_create(); 
    pthread_mutex_init(&(nueva_io->m_cola), NULL);
    // pthread_mutex_init(&(nueva_io->m_uso_interfaz), NULL); // Cerrojo de uso

    pthread_mutex_lock(&(contexto_global->m_diccionario_io)); 
    dictionary_put(contexto_global->diccionario_io, nombre, nueva_io);
    pthread_mutex_unlock(&(contexto_global->m_diccionario_io)); 

    log_info(logger_global, "## IO %s conectada - Tipo: %s", nombre, tipo);
}

void manejar_io(t_args_cliente* args) {
    // 1. Drenamos el OpCode 'MENSAJE'
    int op = recibir_operacion(args->socket_cliente);
    if (op != MENSAJE) return;

    // 2. Registramos la IO
    uint32_t size;
    recv(args->socket_cliente, &size, sizeof(uint32_t), MSG_WAITALL);
    char* nombre_io = malloc(size);
    recv(args->socket_cliente, nombre_io, size, MSG_WAITALL);
    char* tipo = strdup(nombre_io); 

    registrar_io_en_diccionario(nombre_io, tipo, args->socket_cliente, contexto_global);
    
    // El socket queda vivo y libre para que los hilos lo usen.
    free(nombre_io); free(tipo);
    free(args);
}

void liberar_mutexes_proceso(uint32_t pid) {
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    
    t_list* lista_mutexes = dictionary_elements(contexto_global->diccionario_mutexes);
    
    for(int i = 0; i < list_size(lista_mutexes); i++) {
        t_mutex_simulado* m = list_get(lista_mutexes, i);
        if(m->pid_duenio == pid) {
            // Liberamos el mutex (similar a la lógica de UNLOCK)
            if(!queue_is_empty(m->cola_bloqueados)) {
                t_pcb* pcb_despierto = queue_pop(m->cola_bloqueados);
                m->pid_duenio = pcb_despierto->pid;
                
                // Poner el despertado en READY
                agregar_proceso_a_ready(contexto_global, pcb_despierto);

                sem_post(&(contexto_global->sem_procesos_ready));
            } else {
                m->valor = 1;
                m->pid_duenio = -1;
            }
        }
    }
    list_destroy(lista_mutexes);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));
}

void logica_proceso_devuelto(t_args_cliente* args) {
    t_pcb *pcb_recibido = recibir_pcb(args->socket_cliente);
    if (pcb_recibido == NULL) return;

    // Destruye el PCB viejo de la RAM y guarda este nuevo y actualizado.
    reemplazar_pcb_viejo(pcb_recibido);

    switch(pcb_recibido->estado_actual) {
        case EXIT: ;
            // El motivo lo determina la CPU y viaja serializado en el PCB (no inferirlo del PC)
            char* str_motivo = "SUCCESS";
            if (pcb_recibido->motivo_exit == MOTIVO_SEG_FAULT) {
                str_motivo = "SEG_FAULT";
            } else if (pcb_recibido->motivo_exit == MOTIVO_OUT_OF_MEMORY) {
                str_motivo = "OUT_OF_MEMORY";
            }
            log_info(args->logger, "## (%d) finalizó su ejecución con motivo de %s", pcb_recibido->pid, str_motivo);
            
            pthread_mutex_lock(&(contexto_global->m_socket_km_operaciones));
            enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
            send(contexto_global->socket_km_operaciones, &(pcb_recibido->pid), sizeof(uint32_t), 0);
            recibir_operacion(contexto_global->socket_km_operaciones); // Esperamos confirmación
            pthread_mutex_unlock(&(contexto_global->m_socket_km_operaciones));

            // El proceso finalizó y liberó su memoria: reevaluar los procesos suspendidos
            sem_post(&(contexto_global->sem_recursos_liberados));

            // Liberar Mutexes (si el proceso tenía alguno tomado)
            liberar_mutexes_proceso(pcb_recibido->pid);

            // Herencia (Lo sacamos del diccionario porque el proceso muere)
            char pid_str[15];
            sprintf(pid_str, "%d", pcb_recibido->pid);
            dictionary_remove(contexto_global->diccionario_pcbs, pid_str);

            // Mover el PCB a la cola de EXIT
            pthread_mutex_lock(&(contexto_global->m_cola_exit));
            queue_push(contexto_global->cola_exit, pcb_recibido);
            pthread_mutex_unlock(&(contexto_global->m_cola_exit));
            break;

        case READY: 
            log_info(args->logger, "PID: %d - Desalojado de la CPU", pcb_recibido->pid);
            
            // Si TODO se frena de golpe, asumimos que este desalojo es por compactacion
            if (contexto_global->planificacion_pausada) {
                agregar_proceso_a_ready_al_frente(contexto_global, pcb_recibido);
                sem_post(&(contexto_global->sem_compactacion));
            } else {
                agregar_proceso_a_ready(contexto_global, pcb_recibido);
            }
            sem_post(&(contexto_global->sem_procesos_ready));
            break;
            
        default: 
            log_warning(args->logger, "Estado no manejado: %d. Destruyendo PCB para evitar fugas.", pcb_recibido->estado_actual);
            
            // Lo sacamos del diccionario antes de destruirlo para que no quede basura
            char error_str[15];
            sprintf(error_str, "%d", pcb_recibido->pid);
            dictionary_remove(contexto_global->diccionario_pcbs, error_str);
            
            destruir_pcb(pcb_recibido); 
            break;
    }

    pthread_mutex_lock(&(contexto_global->m_cpus));
    for(int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
        t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
        if(cpu->socket_dispatch == args->socket_cliente) {
            cpu->esta_libre = true; 
            cpu->pid_ejecutando = -1;
            break;
        }
    }
    pthread_mutex_unlock(&(contexto_global->m_cpus));
    sem_post(&(contexto_global->sem_cpu_libre));
}