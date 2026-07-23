#include "operaciones.h"
t_informacion_planificador *contexto=NULL;
t_log* logger = NULL;
// Variable global nueva (para saber a quién interrumpir)
uint32_t pid_en_ejecucion = -1;



void *manejar_cliente_scheduler(void *arg)
{
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket_cliente = args->socket_cliente;
    t_log *logger = args->logger;
    free(args);

    // AGREGAMOS EL BUCLE INFINITO
    while (1)
    {
        int codigo_operacion = recibir_operacion(socket_cliente);

        if (codigo_operacion == -1)
        {
            log_warning(logger, "Un cliente se desconectó del Scheduler.");
            break; // Rompemos el while para terminar el hilo
        }

        switch (codigo_operacion)
        {

        
        // --- LA CPU NOS DEVUELVE EL PROCESO ---
        case PCB_DISPATCH:
            t_pcb *pcb_recibido = recibir_pcb(socket_cliente);
            if (pcb_recibido != NULL)
            {
                // Evaluamos POR QUÉ la CPU nos devolvió el proceso
                switch(pcb_recibido->estado_actual) {
                    
                    case EXIT:
                        log_info(logger, "Finaliza el proceso %d - Motivo: SUCCESS", pcb_recibido->pid);
                        
                        //  Lo mandamos a la cola de EXIT para que descanse en paz
                        pthread_mutex_lock(&(contexto->m_cola_exit));
                        queue_push(contexto->cola_exit, pcb_recibido);
                        pthread_mutex_unlock(&(contexto->m_cola_exit));

                        // TODO: Acá en el futuro hay que mandarle un mensaje a KERNEL MEMORY 
                        // para que libere las estructuras de este proceso.

                        
                        // Como el proceso terminó y se fue de la RAM, liberamos un "cupo".
                        // Esto despierta automáticamente al Planificador de Largo Plazo que estaba trabado
                        // esperando lugar, y le permite meter un proceso de NEW a READY.
                        sem_post(&(contexto->sem_multiprogramacion));
                        break;

                    case BLOCK:
                        log_info(logger, "PID: %d - Estado Anterior: EXEC - Estado Actual: BLOCK", pcb_recibido->pid);
                        // TODO: Acá más adelante hay meterlo en la cola de la I/O correspondiente
                        break;

                    case READY:
                        // Esto pasa cuando se le acaba el tiempo (Quantum) en RR
                        log_info(logger, "PID: %d - Desalojado por Fin de Quantum", pcb_recibido->pid);
                        // TODO: Meterlo al final de la cola READY de nuevo y hacer sem_post(&sem_procesos_ready)
                        break;

                    default:
                        log_warning(logger, "La CPU devolvió el PID %d con un estado desconocido.", pcb_recibido->pid);
                        break;
                }

                
                // Sin importar si el proceso terminó, se bloqueó, o se le acabó el tiempo
                // La CPU AHORA ESTÁ LIBRE Despertamos al Corto Plazo para que mande el siguiente.
                sem_post(&(contexto->sem_cpu_libre));
            }
            break;
        //  LA CPU SE CONECTA POR DISPATCH 
        case HANDSHAKE_CPU_DISPATCH:
            log_info(logger, "¡Se conectó la CPU al puerto de Dispatch!");
            contexto->socket_cpu_dispatch = socket_cliente;
            // Drenamos el id_cpu que manda la CPU
            int id_cpu_dispatch;
            recv(socket_cliente, &id_cpu_dispatch, sizeof(int), MSG_WAITALL);
            break;

        case HANDSHAKE_CPU_INTERRUPT:
            log_info(logger, "¡Se conectó la CPU al puerto de Interrupciones!");
            contexto->socket_cpu_interrupt = socket_cliente;
            // Drenamos el id_cpu que manda la CPU
            int id_cpu_int;
            recv(socket_cliente, &id_cpu_int, sizeof(int), MSG_WAITALL);
            sem_post(&(contexto->sem_cpu_libre));
            break;

        case HANDSHAKE_IO_KERNEL:
            log_info(logger, "¡Se conectó una Interfaz de Entrada/Salida (IO)!");
            // La IO manda un send_message justo después del handshake.
            // send_message envía: [OP_CODE (MENSAJE)] + [TAMAÑO] + [STRING]. Hay que consumirlo entero.
            int op_mensaje = recibir_operacion(socket_cliente);
            if (op_mensaje == MENSAJE) {
                uint32_t size;
                recv(socket_cliente, &size, sizeof(uint32_t), MSG_WAITALL);
                char* nombre_io = malloc(size);
                recv(socket_cliente, nombre_io, size, MSG_WAITALL);
                log_info(logger, "Interfaz IO identificada como: %s", nombre_io);
                // Guardamos el socket para poder mandarle cosas después
                if (strcmp(nombre_io, "SLEEP") == 0) contexto->socket_io_sleep = socket_cliente;
                else if (strcmp(nombre_io, "STDIN") == 0) contexto->socket_io_stdin = socket_cliente;
                else if (strcmp(nombre_io, "STDOUT") == 0) contexto->socket_io_stdout = socket_cliente;
                free(nombre_io);
            }
        break;

        // LOGICA PARA EL IO
        case IO_SYSCALL: {
            //Recibimos la interfaz que se pidio SLEEP, STDIN o STDOUT
            char* interface = recv_string(socket_cliente);
            if (interface == NULL) {
                log_error(logger, "Error al recibir la interfaz de IO. Ignorando Syscall...");
                break;
            }
            if (strcmp(interface, "SLEEP") == 0) {
                uint32_t time = recv_uint32(socket_cliente);
                
                //Esperamos el PCB
                recibir_operacion(socket_cliente); //Consumimos el PCB_DISPATCH
                t_pcb* pcb = recibir_pcb(socket_cliente);
                
                t_io_sleep_args* args = malloc(sizeof(t_io_sleep_args));
                args->pcb = pcb;
                args->sleep_time_ms = time;
                
                pthread_t thread;
                pthread_create(&thread, NULL, handle_io_sleep, (void*)args);
                pthread_detach(thread);
            } 
            else if (strcmp(interface, "STDIN") == 0 || strcmp(interface, "STDOUT") == 0) {
                uint32_t addr = recv_uint32(socket_cliente);
                uint32_t size = recv_uint32(socket_cliente);
                
                recibir_operacion(socket_cliente);
                t_pcb* pcb = recibir_pcb(socket_cliente);
                
                t_io_std_args* args = malloc(sizeof(t_io_std_args));
                args->pcb = pcb;
                args->size = size;

                //El Scheduler deberia generar la lista de accesos, en base a la dir_logica
                args->memory_accesses = translate_logical_to_list(pcb, addr, size); 

                /**
                 * HAY QUE DESARROLLA "translate_logical_to_list": Este debe crear el struct "t_memory_access" con la dirección logica y tamaño
                 * Asi el KERNEL MEMORY se encarga de traduccir a "Direccion Logica" cuando reciba el pedido
                 */
                
                pthread_t thread;
                void* (*handler)(void*) = (strcmp(interface, "STDIN") == 0) ? handle_io_stdin : handle_io_stdout;
                pthread_create(&thread, NULL, handler, (void*)args);
                pthread_detach(thread);
            }
            
            free(interface);
            sem_post(&(contexto->sem_cpu_libre)); //La CPU queda libre para el siguiente proceso
            break;
        }
        case RESPUESTA_OK: {
            uint32_t pid_despierto;
            // Leemos qué PID acaba de terminar su IO
            recv(socket_cliente, &pid_despierto, sizeof(uint32_t), MSG_WAITALL);
            
            t_pcb* pcb_a_despertar = NULL;

            // Lo buscamos en la lista de bloqueados de forma Thread-Safe
            pthread_mutex_lock(&(contexto->m_procesos_bloqueados));
            for(int i = 0; i < list_size(contexto->procesos_bloqueados); i++) {
                t_pcb* pcb = list_get(contexto->procesos_bloqueados, i);
                if(pcb->pid == pid_despierto) {
                    pcb_a_despertar = pcb;
                    list_remove(contexto->procesos_bloqueados, i);
                    break;
                }
            }
            pthread_mutex_unlock(&(contexto->m_procesos_bloqueados));

            if (pcb_a_despertar != NULL) {
                log_info(logger, "## (%d) finalizó IO y pasa a READY", pcb_a_despertar->pid);
                
                pthread_mutex_lock(&(contexto->m_cola_ready));
                pcb_a_despertar->estado_actual = READY;
                queue_push(contexto->cola_ready, pcb_a_despertar);
                pthread_mutex_unlock(&(contexto->m_cola_ready));
                
                // Le avisamos al Dispatcher que hay comida nueva
                sem_post(&(contexto->sem_procesos_ready));
            } else {
                log_error(logger, "Llegó un OK para el PID %d pero no estaba bloqueado", pid_despierto);
            }
            break;
        }
        default:
            log_warning(logger, "Operación desconocida en Scheduler. Código: %d", codigo_operacion);
            break;
        }
    }
    return NULL;
}



//Funciones para cargar recursos y datos en la estructura necesesaria 


// Esta función debe leer el límite de 
// multiprogramación del archivo de configuración 
// e inicializar los semáforos correctamente




//  FUNCIONES PARA EL IO

void* handle_io_sleep(void* args) {
    t_io_sleep_args* sleep_args = (t_io_sleep_args*)args;
    
    // Metemos el proceso en la lista de bloqueados antes de mandarlo a IO
    pthread_mutex_lock(&(contexto->m_procesos_bloqueados));
    list_add(contexto->procesos_bloqueados, sleep_args->pcb);
    pthread_mutex_unlock(&(contexto->m_procesos_bloqueados));

    // Le mandamos el trabajo al IO
    enviar_codigo_operacion(contexto->socket_io_sleep, IO_SYSCALL);
    send(contexto->socket_io_sleep, &(sleep_args->pcb->pid), sizeof(uint32_t), 0);
    send(contexto->socket_io_sleep, &(sleep_args->sleep_time_ms), sizeof(uint32_t), 0);

    free(sleep_args);
    return NULL; // El hilo muere acá, no espera.
}

void* handle_io_stdin(void* args) {
    t_io_std_args* std_args = (t_io_std_args*)args;

    //Le pedimos al IO STDIN que lea del teclado
    enviar_codigo_operacion(contexto->socket_io_stdin, MENSAJE);
    send(contexto->socket_io_stdin, &(std_args->pcb->pid), sizeof(uint32_t), 0);
    send(contexto->socket_io_stdin, &(std_args->size), sizeof(uint32_t), 0);

    //Esperamos que el usuario ingrese la info y el IO la devuelva
    if(recibir_operacion(contexto->socket_io_stdin) == RESPUESTA_OK) {
        char* input_usuario = recv_string(contexto->socket_io_stdin);
        
        //Kernel Scheduler: Manda la peticion a Kernel Memory
        send_memory_write_request(contexto->socket_cliente_kernel_memory, std_args->pcb->pid, std_args->memory_accesses, input_usuario, std_args->size);
        
        //Asumiendo que la Memory responde OK
        if (recibir_operacion(contexto->socket_cliente_kernel_memory) == RESPUESTA_OK) {
            log_info(logger, "## (%d) finalizó IO (STDIN) y pasa a READY", std_args->pcb->pid);
            
            pthread_mutex_lock(&(contexto->m_cola_ready));
            std_args->pcb->estado_actual = READY;
            queue_push(contexto->cola_ready, std_args->pcb);
            pthread_mutex_unlock(&(contexto->m_cola_ready));
            sem_post(&(contexto->sem_procesos_ready));
        }
        
        free(input_usuario);
    }
    
    list_destroy_and_destroy_elements(std_args->memory_accesses, free);
    free(std_args);
    return NULL;
}

void* handle_io_stdout(void* args) {
    t_io_std_args* std_args = (t_io_std_args*)args;

    //Kernel Scheduler pide los datos al Kernel Memory
    send_memory_read_request(contexto->socket_cliente_kernel_memory, std_args->pcb->pid, std_args->memory_accesses, std_args->size);
    
    //Esperamos la respuesta de la Memory con el buffer de datos
    if (recibir_operacion(contexto->socket_cliente_kernel_memory) == RESPUESTA_OK) {
        char* data_from_memory = (char*)recv_memory_buffer(contexto->socket_cliente_kernel_memory, std_args->size);
        
        //Aseguramos que sea un string terminando en nulo para mandarlo al IO
        char* safe_string = calloc(1, std_args->size + 1);
        memcpy(safe_string, data_from_memory, std_args->size);
        
        //Le mandamos los datos extraidos al IO STDOUT
        enviar_codigo_operacion(contexto->socket_io_stdout, MENSAJE);
        send(contexto->socket_io_stdout, &(std_args->pcb->pid), sizeof(uint32_t), 0);
        send_message(contexto->socket_io_stdout, safe_string);
        
        //Esperamos que el STDOUT imprima y confirme
        if(recibir_operacion(contexto->socket_io_stdout) == RESPUESTA_OK) {
            log_info(logger, "## (%d) finalizó IO (STDOUT) y pasa a READY", std_args->pcb->pid);
            
            pthread_mutex_lock(&(contexto->m_cola_ready));
            std_args->pcb->estado_actual = READY;
            queue_push(contexto->cola_ready, std_args->pcb);
            pthread_mutex_unlock(&(contexto->m_cola_ready));
            sem_post(&(contexto->sem_procesos_ready));
        }

        free(data_from_memory);
        free(safe_string);
    }

    list_destroy_and_destroy_elements(std_args->memory_accesses, free);
    free(std_args);
    return NULL;
}



