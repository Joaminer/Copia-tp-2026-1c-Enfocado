#include "../include/syscalls_cpu.h"
#include "../../utils/src/utils/protocolo.h"
#include <string.h>


#include "../include/limpieza.h"         // Para destruir_pcb
#include "../include/planificadores.h"   // Para chequear_desalojo, lanzar_hilo_io, finalizar_y_replanificar_io
#include "../include/memoria.h"          // Para translate_logical_to_list

void* hilo_io_sleep(void* args);
void* hilo_io_stdin(void* args);
void* hilo_io_stdout(void* args);

// --- GESTIÓN DE PROCESOS ---

void atender_init_proc(t_args_cliente* args) {
    // 1. Recibir los parámetros del nuevo proceso
    char* path_nuevo = recv_string(args->socket_cliente);
    uint32_t prioridad_nueva = recv_uint32(args->socket_cliente);

    // 2. Recibir el PCB del proceso que llamó a la syscall (el "Padre")
    t_pcb* pcb_solicitante = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Syscall: INIT_PROC - Creando: %s (Prio: %u)", 
             pcb_solicitante->pid, path_nuevo, prioridad_nueva);

    // 3. Crear el "Pedido" (el ticket para el Planificador de Largo Plazo)
    t_pedido* pedido = malloc(sizeof(t_pedido));
    pedido->path = strdup(path_nuevo);
    pedido->prioridad = prioridad_nueva;

    // 4. Meter en cola y avisar al jefe (Largo Plazo)
    pthread_mutex_lock(&(contexto_global->m_pedidos));
    queue_push(contexto_global->cola_pedidos, pedido);
    pthread_mutex_unlock(&(contexto_global->m_pedidos));

    sem_post(&(contexto_global->sem_procesos_new));

    // 5. IMPORTANTE: El proceso que pidió la creación NO SE BLOQUEA.
    // Le devolvemos su PCB a la CPU para que continúe ejecutando.
    enviar_pcb(args->socket_cliente, pcb_solicitante, PCB_DISPATCH);

    // Limpieza
    free(path_nuevo);
    destruir_pcb(pcb_solicitante);
}















void atender_exit(t_args_cliente* args) {

    // 1. RECIBIMOS LA VALIJA (PCB)
    t_pcb* pcb = recibir_pcb(args->socket_cliente);
    if (pcb == NULL) return;

    // 2. CAMBIO DE ESTADO 
    pcb->estado_actual = EXIT;

    // 3. LOG OBLIGATORIO (Página 12 del PDF)
    log_info(args->logger, "## (%d) finalizó su ejecución con motivo de SUCCESS", pcb->pid);

    // Le avisamos a la Memoria que borre el Almacén y la Foto de ese PID
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, FINALIZAR_PROCESO);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    
    //leer el pdf , creo que hay un posible error...
    recibir_operacion(contexto_global->socket_km_operaciones); 

    // 5. MOVIMIENTO DE COLAS
    pthread_mutex_lock(&(contexto_global->m_cola_exit));
    queue_push(contexto_global->cola_exit, pcb);
    pthread_mutex_unlock(&(contexto_global->m_cola_exit));

    // 6. LIBERACIÓN DE RECURSOS (Semáforos)
    sem_post(&(contexto_global->sem_cpu_libre));

    
    log_info(args->logger, "Proceso %d movido a la cola de EXIT y CPU liberada.", pcb->pid);
}





// --- SINCRONIZACIÓN (MUTEX) ---

void atender_mutex_create(t_args_cliente* args) {
    // 1. Sacamos el nombre del mutex que mandó la CPU
    char* nombre_mutex = recv_string(args->socket_cliente);
    
    // 2. Sacamos el PCB (la valija) para actualizar el estado del proceso
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Solicitó crear Mutex: %s", pcb->pid, nombre_mutex);

    // 3. Entramos al Diccionario de Mutexes de forma segura
    pthread_mutex_lock(&(contexto_global->m_mutexes));

    // 4. ¿Ya existe?
    if (dictionary_has_key(contexto_global->diccionario_mutexes, nombre_mutex)) {
        log_warning(args->logger, "El mutex %s ya existía. No se hace nada.", nombre_mutex);
    } else {
        // 5. SI NO EXISTE, LO FABRICAMOS
        t_mutex_simulado* nuevo_mutex = malloc(sizeof(t_mutex_simulado));
        nuevo_mutex->nombre = strdup(nombre_mutex);
        nuevo_mutex->valor = 1;         // Arranca LIBRE
        nuevo_mutex->pid_duenio = -1;    // Nadie lo tiene
        nuevo_mutex->cola_bloqueados = queue_create(); // Nadie espera todavía

        // Lo guardamos en el diccionario global
        dictionary_put(contexto_global->diccionario_mutexes, nombre_mutex, nuevo_mutex);
        
        log_info(args->logger, "Mutex %s registrado en el sistema.", nombre_mutex);
    }

    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // 6. MUY IMPORTANTE: El proceso que pidió crear el mutex NO SE BLOQUEA.
    // Le devolvemos el PCB a la CPU inmediatamente para que siga con la línea de abajo.
    enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);

    // Limpiamos la memoria local
    free(nombre_mutex);
    destruir_pcb(pcb); 
}







void atender_mutex_lock(t_args_cliente* args) {
    // 1. Recibimos el nombre del Mutex y el PCB (la valija actualizada)
    char* nombre_mutex = recv_string(args->socket_cliente);
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Solicitó MUTEX_LOCK: %s", pcb->pid, nombre_mutex);

    // 2. Buscamos el Mutex en el diccionario (Protegido con Mutex de C)
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_mutex_simulado* mutex = dictionary_get(contexto_global->diccionario_mutexes, nombre_mutex);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // Caso de error: El mutex no existe (no se hizo MUTEX_CREATE antes)
    if (mutex == NULL) {
        log_error(args->logger, "Error: El mutex %s no existe.", nombre_mutex);
        enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH); // Lo devolvemos para que no se trabe
        free(nombre_mutex); destruir_pcb(pcb);
        return;
    }

    // 3. DECISIÓN: ¿Está libre o está ocupado?
    
    // CASO A: EL MUTEX ESTÁ LIBRE
    if (mutex->valor == 1) {
        mutex->valor = 0;          // Lo marcamos como ocupado
        mutex->pid_duenio = pcb->pid; // Anotamos quién es el dueño
        
        log_info(args->logger, "Mutex %s asignado al PID %d", nombre_mutex, pcb->pid);

        // El proceso NO cambia de estado, sigue siendo EXEC.
        // Se lo devolvemos a la CPU inmediatamente para que no pare.
        enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
    } 
    
    // CASO B: EL MUTEX ESTÁ OCUPADO (BLOQUEO)
    else {
        log_info(args->logger, "## (%d) - Bloqueado por: %s", pcb->pid, nombre_mutex);
        
        // 1. CAMBIO DE ESTADO (EXEC -> BLOCK)
        pcb->estado_actual = BLOCK;

        // 2. LO METEMOS EN LA FILA DE ESPERA DEL MUTEX
        queue_push(mutex->cola_bloqueados, pcb);

        // 3. LIBERAMOS LA CPU (IMPORTANTE)
        // No le devolvemos nada a la CPU por el socket de Dispatch.
        // En su lugar, avisamos que la CPU quedó vacía.
        sem_post(&(contexto_global->sem_cpu_libre));
        
        // El Planificador de Corto Plazo ahora verá que sem_cpu_libre > 0
        // y mandará al siguiente de la cola READY a esta CPU.
    }

    free(nombre_mutex);
    // No destruimos el PCB si se bloqueó, porque ahora vive en la cola del Mutex.
    if (pcb->estado_actual != BLOCK) {
        destruir_pcb(pcb);
    }
}






void atender_mutex_unlock(t_args_cliente* args) {
    // 1. Recibimos el nombre del Mutex y el PCB (la valija actualizada)
    char* nombre_mutex = recv_string(args->socket_cliente);
    t_pcb* pcb_llamador = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Solicitó MUTEX_UNLOCK: %s", pcb_llamador->pid, nombre_mutex);

    // 2. Buscamos el Mutex en el diccionario
    pthread_mutex_lock(&(contexto_global->m_mutexes));
    t_mutex_simulado* mutex = dictionary_get(contexto_global->diccionario_mutexes, nombre_mutex);
    pthread_mutex_unlock(&(contexto_global->m_mutexes));

    // Seguridad: Si el mutex no existe o el que pide UNLOCK no es el dueño, ignoramos
    if (mutex == NULL || mutex->pid_duenio != pcb_llamador->pid) {
        log_error(args->logger, "Error: PID %d intentó liberar mutex %s sin ser el dueño.", pcb_llamador->pid, nombre_mutex);
        enviar_pcb(args->socket_cliente, pcb_llamador, PCB_DISPATCH); // Sigue ejecutando igual
        free(nombre_mutex); destruir_pcb(pcb_llamador);
        return;
    }

    // 3. LOG OBLIGATORIO (Página 12)
    log_info(args->logger, "## (%d) Libera el Mutex %s", pcb_llamador->pid, nombre_mutex);

    // 4. ¿HAY PROCESOS ESPERANDO?
    if (!queue_is_empty(mutex->cola_bloqueados)) {
        // SACAMOS AL PRIMERO DE LA FILA (El que más tiempo lleva esperando)
        t_pcb* pcb_despierto = queue_pop(mutex->cola_bloqueados);
        
        // El nuevo dueño es este proceso que acabamos de despertar
        mutex->pid_duenio = pcb_despierto->pid;
        
        log_info(args->logger, "Mutex %s asignado al PID %d (estaba bloqueado)", nombre_mutex, pcb_despierto->pid);

        // --- AQUÍ ACTÚA LA PLANIFICACIÓN ---
        // 5. CAMBIO DE ESTADO (BLOCK -> READY)
        pcb_despierto->estado_actual = READY;

        // 6. LO MANDAMOS A LA COLA READY GLOBAL
        pthread_mutex_lock(&(contexto_global->m_cola_ready));
        list_add(contexto_global->cola_ready, pcb_despierto);
        pthread_mutex_unlock(&(contexto_global->m_cola_ready));

        // 7. AVISAMOS AL SISTEMA (sem_post)
        // El Planificador de Corto Plazo ahora sabe que hay alguien nuevo para ejecutar
        sem_post(&(contexto_global->sem_procesos_ready));
        chequear_desalojo_por_prioridad(pcb_despierto);
    } 
    else {
        // Si nadie esperaba, el mutex queda LIBRE
        mutex->valor = 1;
        mutex->pid_duenio = -1;
        log_info(args->logger, "Mutex %s queda libre.", nombre_mutex);
    }

    // 8. EL QUE HIZO EL UNLOCK SIGUE EJECUTANDO
    // Le devolvemos su PCB a la CPU para que pase a la siguiente línea del script
    enviar_pcb(args->socket_cliente, pcb_llamador, PCB_DISPATCH);

    free(nombre_mutex);
    destruir_pcb(pcb_llamador);
}















// --- MEMORIA ---
//REVISAR
void atender_mem_alloc(t_args_cliente* args) {
    // 1. Recibimos los datos que mandó la CPU
    // La instrucción es: MEM_ALLOC (id_segmento, tamaño)
    int id_segmento = recv_uint32(args->socket_cliente); // El ID que elige el proceso
    uint32_t tamanio = recv_uint32(args->socket_cliente); // Cuántos bytes quiere
    
    // Recibimos el PCB para no perder el hilo de ejecución
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Syscall: MEM_ALLOC - ID: %d - Tamaño: %d", 
             pcb->pid, id_segmento, tamanio);

    // 2. TRÁMITE CON EL KERNEL MEMORY (Página 15 del PDF)
    // El Scheduler actúa como intermediario. Le pedimos a Memoria que cree el segmento.
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, CREACION_SEGMENTO);
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(int), 0);
    send(contexto_global->socket_km_operaciones, &tamanio, sizeof(uint32_t), 0);

    // 3. ESPERAR RESPUESTA DE MEMORIA
    // Memoria nos dirá si pudo crear el segmento o si no hay espacio (Out of Memory)
    op_code respuesta = recibir_operacion(contexto_global->socket_km_operaciones);

    if (respuesta == RESPUESTA_OK) {
        log_info(args->logger, "Segmento %d creado exitosamente para PID %d", id_segmento, pcb->pid);
        
        // --- IMPORTANTE: NO BLOQUEANTE ---
        // Como la memoria dio el OK, el proceso NO cambia de estado.
        // Se lo devolvemos a la CPU para que siga ejecutando la siguiente línea.
        enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
    } 
    else if (respuesta == ERROR_OUT_OF_MEMORY) {
        // Si no hay espacio, el PDF suele pedir que se finalice el proceso (Pág 10/16)
        log_error(args->logger, "Out of Memory para PID %d. Finalizando proceso...", pcb->pid);
        
        // Lo mandamos a EXIT (podrías llamar a atender_exit internamente o delegarlo)
        // pcb->estado_actual = EXIT;
        // ... lógica de finalización ...
        sem_post(&(contexto_global->sem_cpu_libre)); // Liberamos la CPU porque el proceso murió
    }

    // Limpieza de memoria local del hilo
    destruir_pcb(pcb);
}





void atender_io_syscall(t_args_cliente* args) {
    int socket_cpu = args->socket_cliente;

    // 1. Recibimos qué interfaz quiere usar y el PCB
    char* nombre_interfaz = recv_string(socket_cpu);
    
    // Dependiendo del tipo, recibimos parámetros extra
    uint32_t param1 = 0, param2 = 0;
    if (strcmp(nombre_interfaz, "SLEEP") == 0) {
        param1 = recv_uint32(socket_cpu); // Tiempo en ms
    } else {
        param1 = recv_uint32(socket_cpu); // Dirección lógica
        param2 = recv_uint32(socket_cpu); // Tamaño
    }

    // Recibimos el PCB que la CPU nos devuelve porque se bloqueó
    t_pcb* pcb = recibir_pcb(socket_cpu);
    pcb->estado_actual = BLOCK;

    // 2. Buscamos la interfaz en el diccionario
    pthread_mutex_lock(&(contexto_global->m_diccionario_io));
    t_io_informacion* io = dictionary_get(contexto_global->diccionario_io, nombre_interfaz);
    pthread_mutex_unlock(&(contexto_global->m_diccionario_io));

    if (io == NULL) {
        log_error(logger_global, "Interfaz %s no encontrada", nombre_interfaz);
        destruir_pcb(pcb);
        free(nombre_interfaz);
        return;
    }

    log_info(logger_global, "## (%d) - Bloqueado por interfaz: %s", pcb->pid, nombre_interfaz);


    pthread_mutex_lock(&(io->m_cola));
    
    // Metemos el proceso en la cola de la interfaz
    // Guardamos los parámetros dentro del PCB o en una estructura auxiliar
    t_io_generico_args* task = malloc(sizeof(t_io_generico_args));
    task->pcb = pcb;
    task->p1 = param1;
    task->p2 = param2;
    list_add(io->cola_bloqueados, task);

    // Si la cola tenía solo 1 (el que acabamos de meter), significa que la IO estaba LIBRE
    if (list_size(io->cola_bloqueados) == 1) {
        lanzar_hilo_io(io, task);
    }
    
    pthread_mutex_unlock(&(io->m_cola));

    // 5. LIBERAMOS LA CPU
    sem_post(&(contexto_global->sem_cpu_libre));
    free(nombre_interfaz);
}












void lanzar_hilo_io(void* io_void, void* task_void) {
    // 1. Casteamos a los tipos reales según tus estructuras
    t_io_informacion* io = (t_io_informacion*) io_void;
    t_io_generico_args* task = (t_io_generico_args*) task_void;

    // 2. Preparamos los argumentos para el hilo
    t_io_thread_args* thread_args = malloc(sizeof(t_io_thread_args));
    thread_args->io = io;
    thread_args->task = task;

    pthread_t thread;
    void* (*handler)(void*);

    // 3. Seleccionamos el manejador según el nombre de la interfaz
    if (strcmp(io->nombre, "SLEEP") == 0) handler = hilo_io_sleep;
    else if (strcmp(io->nombre, "STDIN") == 0) handler = hilo_io_stdin;
    else if (strcmp(io->nombre, "STDOUT") == 0) handler = hilo_io_stdout;
    else {
        free(thread_args);
        return;
    }

    pthread_create(&thread, NULL, handler, (void*)thread_args);
    pthread_detach(thread);
}

void finalizar_y_replanificar_io(void* io_void, void* pcb_void) {
    t_io_informacion* io = (t_io_informacion*) io_void;
    t_pcb* pcb = (t_pcb*) pcb_void;

    pthread_mutex_lock(&(io->m_cola));
    // Eliminamos la tarea de la lista (asumiendo que es la primera en la cola de bloqueados de la IO)
    // Nota: hilos guardan la task, debemos borrar la task correspondiente
    list_remove(io->cola_bloqueados, 0); 
    
    // Si hay alguien más esperando en la cola, lanzamos el siguiente hilo
    if (!list_is_empty(io->cola_bloqueados)) {
        t_io_generico_args* next_task = list_get(io->cola_bloqueados, 0);
        lanzar_hilo_io(io, next_task);
    }
    pthread_mutex_unlock(&(io->m_cola));

    // Pasamos el proceso a READY y avisamos al planificador
    pthread_mutex_lock(&(contexto_global->m_cola_ready));
    pcb->estado_actual = READY;
    list_add(contexto_global->cola_ready, pcb);
    pthread_mutex_unlock(&(contexto_global->m_cola_ready));
    
    sem_post(&(contexto_global->sem_procesos_ready));
}









void* hilo_io_sleep(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    t_io_informacion* io = thread_data->io;
    t_io_generico_args* task = thread_data->task;

    // 1. Mandamos la orden al proceso externo de IO
    enviar_codigo_operacion(io->socket, IO_SYSCALL);
    send(io->socket, &(task->pcb->pid), sizeof(uint32_t), 0);
    send(io->socket, &(task->p1), sizeof(uint32_t), 0); // ms

    // 2. Esperamos que el módulo externo termine su usleep()
    recibir_operacion(io->socket); // Espera el IO_FIN_OK

    // 3. Finalizar y pasar al siguiente en la fila
    finalizar_y_replanificar_io(io, task->pcb);
    
    free(task); free(thread_data);
    return NULL;
}






void* hilo_io_stdin(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;
    
    // 1. Traducir Dir. Lógica a lista de Dir. Físicas (MMU)
    t_list* accesos = translate_logical_to_list(thread_data->task->pcb, thread_data->task->p1, thread_data->task->p2);

    // 2. Pedir al módulo STDIN que lea del teclado
    enviar_codigo_operacion(thread_data->io->socket, IO_SYSCALL);
    send(thread_data->io->socket, &(thread_data->task->pcb->pid), sizeof(uint32_t), 0);
    send(thread_data->io->socket, &(thread_data->task->p2), sizeof(uint32_t), 0); // tamaño

    // 3. Recibir el texto que escribió el usuario
    char* texto_leido = recv_string(thread_data->io->socket);

    // 4. Mandar ese texto a KERNEL MEMORY para que lo guarde en las dir_fisicas
    send_memory_write_request(contexto_global->socket_km_operaciones, thread_data->task->pcb->pid, accesos, texto_leido, thread_data->task->p2);
    recibir_operacion(contexto_global->socket_km_operaciones); // Esperar OK de memoria

    // 5. Finalizar
    finalizar_y_replanificar_io(thread_data->io, thread_data->task->pcb);
    
    list_destroy_and_destroy_elements(accesos, free);
    free(texto_leido);
    return NULL;
}




void* hilo_io_stdout(void* args) {
    t_io_thread_args* thread_data = (t_io_thread_args*) args;

    // 1. Traducir (MMU)
    t_list* accesos = translate_logical_to_list(thread_data->task->pcb, thread_data->task->p1, thread_data->task->p2);

    // 2. Pedir a KERNEL MEMORY los datos que hay en esas direcciones
    send_memory_read_request(contexto_global->socket_km_operaciones, thread_data->task->pcb->pid, accesos, thread_data->task->p2);
    void* datos_leidos = recv_memory_buffer(contexto_global->socket_km_operaciones, thread_data->task->p2);

    // 3. Mandar esos datos al módulo STDOUT para que los imprima
    enviar_codigo_operacion(thread_data->io->socket, IO_SYSCALL);
    send(thread_data->io->socket, &(thread_data->task->pcb->pid), sizeof(uint32_t), 0);
    send_message(thread_data->io->socket, (char*)datos_leidos);
    recibir_operacion(thread_data->io->socket); // Esperar OK de la pantalla

    // 4. Finalizar
    finalizar_y_replanificar_io(thread_data->io, thread_data->task->pcb);

    list_destroy_and_destroy_elements(accesos, free);
    free(datos_leidos);
    return NULL;
}































void atender_mem_free(t_args_cliente* args) {
    // 1. Recibimos los datos de la CPU
    // La instrucción es: MEM_FREE (id_segmento)
    int id_segmento = recv_uint32(args->socket_cliente);
    t_pcb* pcb = recibir_pcb(args->socket_cliente);

    log_info(args->logger, "## PID: %d - Syscall: MEM_FREE - ID Segmento: %d", pcb->pid, id_segmento);

    // 2. COMUNICACIÓN CON KERNEL MEMORY (Página 16 del PDF)
    // Le enviamos la orden de eliminar el segmento específico de ese proceso
    enviar_codigo_operacion(contexto_global->socket_km_operaciones, ELIMINACION_SEGMENTO); ///completar
    send(contexto_global->socket_km_operaciones, &(pcb->pid), sizeof(uint32_t), 0);
    send(contexto_global->socket_km_operaciones, &id_segmento, sizeof(int), 0);

    // 3. ESPERAR CONFIRMACIÓN
    // Es vital esperar a que la Memoria nos diga "OK, ya lo borré" 
    // para mantener la consistencia del sistema.
    op_code respuesta = recibir_operacion(contexto_global->socket_km_operaciones);

    if (respuesta == RESPUESTA_OK) {
        log_info(args->logger, "Segmento %d liberado para PID %d", id_segmento, pcb->pid);
        
        // --- NO BLOQUEANTE ---
        // El proceso sigue en EXEC. Se lo devolvemos a la CPU para la siguiente instrucción.
        enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
    } else {
        log_error(args->logger, "Error al intentar liberar el segmento %d del PID %d", id_segmento, pcb->pid);
        // Aun si falla, le devolvemos el proceso para que no se trabe la CPU
        enviar_pcb(args->socket_cliente, pcb, PCB_DISPATCH);
    }

    // Limpieza de memoria local
    destruir_pcb(pcb);
}




