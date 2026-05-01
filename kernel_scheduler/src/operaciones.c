#include "operaciones.h"



t_informacion_planificador *contexto=NULL;
t_log* logger = NULL;
// Variable global nueva (para saber a quién interrumpir)
uint32_t pid_en_ejecucion = -1;

void* hilo_contador_quantum(void* arg) {
    t_pcb* pcb = (t_pcb*)arg;
    int tiempo_quantum = contexto->quantum; // En milisegundos

    log_info(logger, "Iniciando Quantum de %d ms para el PID %d", tiempo_quantum, pcb->pid);

    // Dormimos este hilo el tiempo exacto del quantum
    // usleep usa microsegundos, así que multiplicamos por 1000
    usleep(tiempo_quantum * 1000);

    // Se acabo el tiempo
    // VERIFICACIÓN CLAVE: El proceso sigue en la CPU o ya terminó por su cuenta?
    if (pid_en_ejecucion == pcb->pid) {
        log_info(logger, "Fin de Quantum para PID %d. Mandando interrupción a la CPU...", pcb->pid);
        
        // Le mandamos el código de interrupción a CPU por el socket_cpu_interrupt
        enviar_codigo_operacion(contexto->socket_cpu_interrupt, INTERRUPCION_QUANTUM);
    } else {
        // Si el PID no coincide, significa que el proceso ya había hecho EXIT o BLOCK
        // antes de que termine su tiempo. No hacemos nada.
    }

    return NULL;
}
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
            recv(socket_cliente, &pid_despierto, sizeof(uint32_t), MSG_WAITALL);

            log_info(logger, "## (%d) finalizó IO y pasa a READY", pid_despierto);

            //  Buscar en la lista de procesos Bloqueados 
            // cuál es el PCB que tiene pcb->pid == pid_despierto.
            // Una vez que una vez encontrado,se saca de Bloqueados, se pone estado READY, 
            // se pone en cola_ready y hacemos el sem_post de procesos_ready.
            break;
        }
        default:
            log_warning(logger, "Operación desconocida en Scheduler. Código: %d", codigo_operacion);
            break;
        }
    }
    return NULL;
}





//--------------------------------------------------------------------------------------------------------------------------------------------------------
//Separe las funciones para hacerlo mas mantenible y escalable, era muy confuso cuando estaba todo en una funcion ,como si de una clase good se tratara xd
void *router_de_clientes(void *arg) {
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket = args->socket_cliente;

    int codigo_operacion = recibir_operacion(socket);

    switch (codigo_operacion) {
        case HANDSHAKE_CPU_DISPATCH:
            manejar_cpu_dispatch(args); 
            break;
        case HANDSHAKE_IO_KERNEL:
            manejar_io(args); 
            break;
        default:
            log_error(args->logger, "Cliente desconocido intentó conectarse");
            close(socket);
            free(args);
    }
    return NULL;
}

void manejar_cpu_dispatch(t_args_cliente* args) {
    
    char* id_cpu = recv_string(args->socket_cliente);

    log_info(args->logger, "## CPU %s Conectada", id_cpu);

    // 3. La registramos en nuestra lista dinámica
    registrar_cpu_en_listado(id_cpu, args->socket_cliente, args->contexto);//--falta
    
    while(1) {
        int cod = recibir_operacion(args->socket_cliente);
        if (cod == -1) {
            log_warning(args->logger, "CPU %s desconectada", id_cpu);
            break;
        }

        switch(cod) {
            case MUTEX_LOCK:   logica_mutex_lock(args);   break;
            case IO_SYSCALL:   logica_io_syscall(args);   break;
            case PCB_DISPATCH: logica_proceso_devuelto(args); break;
        }
    }
    

    eliminar_cpu_de_listado(id_cpu, args->contexto);//--falta
    free(id_cpu);
    close(args->socket_cliente);
    free(args);
}

void registrar_cpu_en_listado(char* id, int socket, t_informacion_planificador* contexto) {

    t_cpu_informacion* nueva_cpu = malloc(sizeof(t_cpu_informacion));
    
    nueva_cpu->id = strdup(id); 
    nueva_cpu->socket_dispatch = socket;
    nueva_cpu->socket_interrupt = -1; // Se completará cuando se conecte por el otro puerto//ESTOY DUDOSO ....
    nueva_cpu->esta_libre = true;
    nueva_cpu->pid_ejecutando = -1;

    pthread_mutex_lock(&(contexto->m_cpus));
    list_add(contexto->cpus_conectadas, nueva_cpu);
    pthread_mutex_unlock(&(contexto->m_cpus));
}

void eliminar_cpu_de_listado(char* id, t_informacion_planificador* contexto) {
    
    bool es_la_cpu_buscada(void* elemento) {
        t_cpu_informacion* cpu = (t_cpu_informacion*) elemento;
        return strcmp(cpu->id, id) == 0;
     }

    
    pthread_mutex_lock(&(contexto->m_cpus));
    t_cpu_informacion* cpu_a_borrar = list_remove_by_condition(contexto->cpus_conectadas, es_la_cpu_buscada);
    pthread_mutex_unlock(&(contexto->m_cpus));

    

    //-------------------posible caso , investigar
    //if (cpu_a_borrar != NULL) {
        // Si la CPU se desconectó mientras ejecutaba algo, hay que manejar ese PID
      //  if (cpu_a_borrar->pid_ejecutando != -1) {
        //    log_warning(logger, "Se desconectó la CPU %s mientras ejecutaba el PID %d", id, cpu_a_borrar->pid_ejecutando);
            // TODO: Podrías mandar el proceso de vuelta a READY o a EXIT según tu diseño
        //}

        free(cpu_a_borrar->id);
        free(cpu_a_borrar);
    }

void manejar_io(t_args_cliente* args) {
    // 1. Handshake: Recibimos los datos de identidad
    char* nombre = recv_string(args->socket_cliente);
    char* tipo = recv_string(args->socket_cliente);
    
    // Asumimos que args->ctx apunta a t_kernel_info_inicial
    t_informacion_planificador* contexto = args->ctx->info_planificacion;//--OK

    registrar_io_en_diccionario(nombre, tipo, args->socket_cliente, contexto);//--OK
    
    while(1) {
        int cod = recibir_operacion(args->socket_cliente);
        if (cod == -1) break; // Desconexión -----------------------------------------TODO:PENSAR DICHO CASO

        if (cod == IO_FIN_OK) { 
            uint32_t pid_terminado;
            // Recibimos el PID (aunque usaremos el primero de la lista por orden FIFO)
            recv(args->socket_cliente, &pid_terminado, sizeof(uint32_t), MSG_WAITALL);

            // 2. Buscamos la estructura de esta interfaz en el diccionario
            pthread_mutex_lock(&(contexto->m_diccionario_io));
            t_io_informacion* io = dictionary_get(contexto->diccionario_io, nombre);
            pthread_mutex_unlock(&(contexto->m_diccionario_io));

            if (io != NULL) {
                // 3. Sacamos al proceso de su bolsa de bloqueados privada
                pthread_mutex_lock(&(io->m_cola)); // <--- Usamos el mutex de la IO
                t_pcb* pcb = list_remove(io->cola_bloqueados, 0); 
                pthread_mutex_unlock(&(io->m_cola));

                if (pcb != NULL) {
                    // 4. Lo entregamos al Planificador de Mediano Plazo vía el Buzón
                    pthread_mutex_lock(&(contexto->m_buzon_eventos));
                    queue_push(contexto->buzon_procesos_finalizados_espera, pcb);
                    pthread_mutex_unlock(&(contexto->m_buzon_eventos));

                    // 5. Despertamos al Mediano Plazo
                    sem_post(&(contexto->sem_evento_en_buzon));
                }
            }
        }
    }
    
    // Limpieza (Opcional si manejas desconexión)
    free(nombre); free(tipo);
    close(args->socket_cliente);
    free(args);
}
void registrar_io_en_diccionario(char* nombre, char* tipo, int socket, t_informacion_planificador* contexto) {
    t_io_informacion* nueva_io = malloc(sizeof(t_io_informacion));
    nueva_io->nombre = strdup(nombre);
    nueva_io->tipo = strdup(tipo);
    nueva_io->socket = socket;
    nueva_io->cola_bloqueados = list_create(); 
    pthread_mutex_init(&(nueva_io->m_cola), NULL);

    pthread_mutex_lock(&(contexto->m_ios));
    dictionary_put(contexto->diccionario_io, nombre, nueva_io);
    pthread_mutex_unlock(&(contexto->m_ios));

    log_info(logger, "## IO %s conectada - Tipo: %s", nombre, tipo);
}


void* planificador_mediano_plazo(void args*){}




//-----------------------------------------------------------------------------------------------------------------------------------------------------------













//Funciones para cargar recursos y datos en la estructura necesesaria 

t_kernel_info_inicial *inicializar_kernel(int argc, char *argv[])
{
    if (argc < 3) {
        printf("Error: Uso ./bin/kernel_scheduler [Config] [Path Script]\n");
        return NULL;
    }

    t_kernel_info_inicial *ctx = cargar_info_inicial(argv);
    if (ctx == NULL) return NULL;


    ctx->info_planificacion = cargar_informacion_planificador(ctx, argv);
    
    if (ctx->info_planificacion == NULL) {
        config_destroy(ctx->config);
        log_destroy(ctx->logger);
        free(ctx);
        return NULL;
    }

    return ctx;
}

t_kernel_info_inicial *cargar_info_inicial(char *argv[])
{
    t_kernel_info_inicial *ctx = malloc(sizeof(t_kernel_info_inicial));
    //FALTA LA IPPPPPPPPPP
    ctx->logger = log_create("kernel_scheduler.log", "KERNEL", true, LOG_LEVEL_INFO);
    logger = ctx->logger;
    ctx->config = config_create(argv[1]);  
    if (ctx->config == NULL) {
        log_error(ctx->logger, "No se encontró el archivo de configuración.");
        log_destroy(ctx->logger);
        free(ctx);
        return NULL;
    }

    ctx->puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    return ctx;
}

// Esta función debe leer el límite de 
// multiprogramación del archivo de configuración 
// e inicializar los semáforos correctamente

t_informacion_planificador *cargar_informacion_planificador(t_kernel_info_inicial *ctx, char *argv[])
{
    t_informacion_planificador *info = malloc(sizeof(t_informacion_planificador));

    // 1. Cargar datos del Config
    info->quantum = config_get_int_value(ctx->config, "QUANTUM");
    info->algoritmo = config_get_string_value(ctx->config, "ALGORITMO");
    info->path_inicial = argv[2]; 
    
    // Obtenemos el grado de multiprogramación
    int grado_mult = config_get_int_value(ctx->config, "GRADO_MULTIPROGRAMACION");

    // 2. Conexión a Memoria
    char *ip_mem = config_get_string_value(ctx->config, "IP_KERNEL_MEMORY");
    char *puerto_mem = config_get_string_value(ctx->config, "PUERTO_KERNEL_MEMORY");
    info->socket_cliente_kernel_memory = crear_conexion(ip_mem, puerto_mem);

    if (info->socket_cliente_kernel_memory == -1) {
        log_error(ctx->logger, "Fallo de conexión inicial a Memoria.");
        free(info);
        return NULL;
    }

    // 3. Inicializar Colas y Mutex
    info->cola_new = queue_create();
    info->cola_ready = queue_create();
    info->cola_exit = queue_create();
    pthread_mutex_init(&(info->m_cola_new), NULL);
    pthread_mutex_init(&(info->m_cola_ready), NULL);
    pthread_mutex_init(&(info->m_cola_exit), NULL);

    // 4. Inicializar Semáforos
    sem_init(&(info->sem_procesos_new), 0, 0);
    sem_init(&(info->sem_procesos_ready), 0, 0);
    // El semáforo de multiprogramación arranca con el valor del config
    sem_init(&(info->sem_multiprogramacion), 0, grado_mult); 

    
    sem_init(&(info->sem_cpu_libre), 0, 0); // Arranca en 0 y se pone en 1 cuando la CPU se conecta
    
    contexto = info; 
    
    return info;
}


// El hilo se bloquea en sem_multiprogramacion. 
// Si la memoria está llena, no sacará a nadie de NEW hasta 
// que un proceso termine (EXIT) o se suspenda.
void *planificador_largo_plazo(void *arg)
{
    t_informacion_planificador *contexto = (t_informacion_planificador *)arg;

    while (1)
    {
        //Esperamos que haya un proceso en NEW
        sem_wait(&(contexto->sem_procesos_new));

        //  BARRERA DE MULTIPROGRAMACIÓN: ¿Hay lugar en RAM?
        sem_wait(&(contexto->sem_multiprogramacion));

        //  Sacamos de NEW de forma segura
        pthread_mutex_lock(&(contexto->m_cola_new));
        t_pcb *pcb = queue_pop(contexto->cola_new);
        pthread_mutex_unlock(&(contexto->m_cola_new));

        //  Le pedimos a Memoria que inicialice las estructuras del proceso
        enviar_solicitud_creacion(contexto->socket_cliente_kernel_memory, pcb->pid, pcb->path_script);

        op_code respuesta;
        if (recv(contexto->socket_cliente_kernel_memory, &respuesta, sizeof(op_code), MSG_WAITALL) > 0)
        {
            if (respuesta == RESPUESTA_OK) 
            {
                // Lo pasamos a READY
                pthread_mutex_lock(&(contexto->m_cola_ready));
                pcb->estado_actual = READY;
                queue_push(contexto->cola_ready, pcb);
                pthread_mutex_unlock(&(contexto->m_cola_ready));

                // Log obligatorio 
                log_info(logger, "## (%d) Pasa del estado NEW al estado READY", pcb->pid);

                // Avisamos al Corto Plazo que hay alguien listo para ejecutar
                sem_post(&(contexto->sem_procesos_ready));
            }
            else
            {
                log_error(logger, "Error: Memoria rechazó la creación del PID %d", pcb->pid);
                // Si falla, deberíamos devolver el "token" de multiprogramación
                sem_post(&(contexto->sem_multiprogramacion));
            }
        }
    }
    return NULL;
}

void *planificador_corto_plazo(void *arg)
{
    t_informacion_planificador *contexto = (t_informacion_planificador *)arg;

    while (1)
    {
        //Esperamos a que haya procesos en la cola READY
        sem_wait(&(contexto->sem_procesos_ready));

        //  Esperamos a que la CPU me confirme que está libre y sin procesos
        sem_wait(&(contexto->sem_cpu_libre));

        //  Sacamos el proceso de READY de forma segura
        pthread_mutex_lock(&(contexto->m_cola_ready));
        t_pcb *pcb_a_ejecutar = queue_pop(contexto->cola_ready);
        pthread_mutex_unlock(&(contexto->m_cola_ready));
        
        

        // Cambiamos su estado a EXEC
        pcb_a_ejecutar->estado_actual = EXEC;
        
        // Marcamos globalmente quién está usando la CPU para que el Quantum sepa
        pid_en_ejecucion = pcb_a_ejecutar->pid; 

        // El LOG obligatorio de cambio de estado
        // (Revisar cómo acceder al logger, si es por contexto global)
        printf("[LOG] PID: %d - Estado Anterior: READY - Estado Actual: EXEC\n", pcb_a_ejecutar->pid);

        // Se lo mandamos a la CPU por el canal de Dispatch
        enviar_pcb(contexto->socket_cpu_dispatch, pcb_a_ejecutar, PCB_DISPATCH);

        // Si es Round Robin,ENtonces-
        if (strcmp(contexto->algoritmo, "RR") == 0) {
            pthread_t hilo_quantum;
            pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void*)pcb_a_ejecutar);
            pthread_detach(hilo_quantum); // Detach para que el hilo muera solo y no deje basura
        }
    }
    return NULL;
}

t_pcb *crear_pcb(uint32_t pid, uint32_t prioridad, char *path)
{
    t_pcb *pcb = malloc(sizeof(t_pcb));
    pcb->pid = pid;
    pcb->prioridad = prioridad;
    pcb->estado_actual = NEW;
    pcb->path_script = strdup(path); // Duplicamos el string para que no se pierda
    // pcb->recursos_asignados = list_create();
    //  El quantum lo tomás del archivo de configuración
    // pcb->quantum = config_get_int_value(config, "RR_QUANTUM");

    pcb->program_counter = 0;
    pcb->registros_cpu.AX = 0;
    pcb->registros_cpu.BX = 0;
    pcb->registros_cpu.CX = 0;
    pcb->registros_cpu.DX = 0;
    return pcb;
}


//  FUNCIONES PARA EL IO

void* handle_io_sleep(void* args) {
    t_io_sleep_args* sleep_args = (t_io_sleep_args*)args;
    
    //Le mandamos al IO correspondiente
    enviar_codigo_operacion(contexto->socket_io_sleep, MENSAJE); // Usamos MESSAGE temporalmente o uno nuevo
    send(contexto->socket_io_sleep, &(sleep_args->pcb->pid), sizeof(uint32_t), 0);
    send(contexto->socket_io_sleep, &(sleep_args->sleep_time_ms), sizeof(uint32_t), 0);

    //Esperamos el OK
    
    free(sleep_args);
    return NULL;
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




t_list* translate_logical_to_list(t_pcb* pcb, uint32_t dir_logica, uint32_t tamanio) {
    t_list* lista_accesos = list_create();

    t_acceso_memoria* acceso = malloc(sizeof(t_acceso_memoria));
    acceso->direccion_fisica = dir_logica; // En esta entrega usamos la lógica directo
    acceso->tamanio = tamanio;

    list_add(lista_accesos, acceso);
    // NOTA : En entregas futuras, si el TP usa Paginación,
    // acá vamos a tener que hacer un while() calculando si el 'tamanio' 
    // supera el fin de la página actual, y en ese caso, crear múltiples 
    // 't_memory_access' y agregarlos a la lista.
    return lista_accesos;
}