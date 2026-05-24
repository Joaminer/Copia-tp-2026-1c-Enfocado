// void *planificador_corto_plazo(void *arg) {
//     t_informacion_planificador* ctx = (t_informacion_planificador*) arg;

//     while (1) {
//         // Esperas de vacante y candidato
//         sem_wait(&(ctx->sem_procesos_ready));
//         sem_wait(&(ctx->sem_cpu_libre)); 

//         t_pcb* pcb = seleccionar_proximo_proceso(ctx);

//         if (pcb == NULL) {
//             sem_post(&(ctx->sem_cpu_libre)); 
//             continue;
//         }

//         t_cpu_informacion* cpu_destino = obtener_y_ocupar_cpu_libre(ctx, pcb->pid);

    
//         if (cpu_destino == NULL) {
//             log_error(logger_global, "Error: Se esperaba una CPU libre pero no se encontró.");
//             pthread_mutex_lock(&(ctx->m_cola_ready));
//             list_add_in_index(ctx->cola_ready, 0, pcb); // Devolvemos el proceso al inicio
//             pthread_mutex_unlock(&(ctx->m_cola_ready));
//             sem_post(&(ctx->sem_procesos_ready));
//             sem_post(&(ctx->sem_cpu_libre));
//             continue;
//         }

//         pcb->estado_actual = EXEC;
//         log_info(logger_global, "## (%d) Pasa del estado READY al estado EXEC", pcb->pid);

//         enviar_pcb(cpu_destino->socket_dispatch, pcb, PCB_DISPATCH);
//         //SE ACTIVA EN CASO DE QUE EL ALGORITMO SEA RR , DEBIDO AL QUANTUM... 
//         if (obtener_tipo_algoritmo(ctx->algoritmo) == RR) {
//             pthread_t hilo_quantum;
//             uint32_t* pid_copy = malloc(sizeof(uint32_t));
//             *pid_copy = pcb->pid;
//             pthread_create(&hilo_quantum, NULL, hilo_contador_quantum, (void*)pid_copy);
//             pthread_detach(hilo_quantum);
//         }

//     }
//     return NULL;
// }


// //OK?
// void* hilo_contador_quantum(void* arg) {
   
//     uint32_t target_pid = *(uint32_t*)arg;
//     free(arg); 

//     int tiempo_ms = contexto_global->quantum;

//     usleep(tiempo_ms * 1000);

//     // 4. PASÓ EL TIEMPO. Ahora hay que ver si el proceso sigue "ahí"
//     // Buscamos en la lista de CPUs si alguna todavía tiene a nuestro PID
//     t_cpu_informacion* cpu_del_proceso = NULL;

//     pthread_mutex_lock(&(contexto_global->m_cpus));
//     for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {

//         t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
        
//         // Si la CPU no está libre y el PID que tiene coincide con el nuestro...
//         if (!cpu->esta_libre && cpu->pid_ejecutando == target_pid) {
//             cpu_del_proceso = cpu;
//             break;
//         }
//     }

   
//     if (cpu_del_proceso != NULL) {
//         log_info(logger_global, "## (%d) - Desalojado por fin de quantum", target_pid);

//         enviar_codigo_operacion(cpu_del_proceso->socket_interrupt, INTERRUPCION_QUANTUM);
//     } 
//     else {
//         // Si llegamos acá, significa que el proceso terminó o se bloqueó 
//         // ANTES de que se le acabe el tiempo. El hilo simplemente muere feliz.
//     }

//     pthread_mutex_unlock(&(contexto_global->m_cpus));

//     return NULL;
// }


// t_pcb* seleccionar_proximo_proceso(t_informacion_planificador* ctx) {
//     t_pcb* seleccionado = NULL;
//     t_algoritmo_tipo tipo = obtener_tipo_algoritmo(ctx->algoritmo);

//     pthread_mutex_lock(&(ctx->m_cola_ready));
    
//     if (list_is_empty(ctx->cola_ready)) {
//         pthread_mutex_unlock(&(ctx->m_cola_ready));
//         return NULL;
//     }

//     switch (tipo) {
//         case FIFO:
//         case RR:
        
//             seleccionado = list_remove(ctx->cola_ready, 0);
//             break;

//         case CMN: {

//             int index_mejor = 0;
//             t_pcb* mejor_pcb = list_get(ctx->cola_ready, 0);

//             for (int i = 1; i < list_size(ctx->cola_ready); i++) {
//                 t_pcb* temp = list_get(ctx->cola_ready, i);
//                 if (temp->prioridad < mejor_pcb->prioridad) {
//                     mejor_pcb = temp;
//                     index_mejor = i;
//                 }
//             }
//             seleccionado = list_remove(ctx->cola_ready, index_mejor);
//             break;
//         }

//         default:
//             log_error(logger_global, "Algoritmo desconocido: %s", ctx->algoritmo);
//             seleccionado = list_remove(ctx->cola_ready, 0); 
//             break;
//     }

//     pthread_mutex_unlock(&(ctx->m_cola_ready));
//     return seleccionado;
// }



// typedef enum {
//     FIFO,
//     RR,
//     CMN,
//     DESCONOCIDO
// } t_algoritmo_tipo;

// t_algoritmo_tipo obtener_tipo_algoritmo(char* algoritmo) {
//     if (strcmp(algoritmo, "FIFO") == 0) return FIFO;
//     if (strcmp(algoritmo, "RR") == 0) return RR;
//     if (strcmp(algoritmo, "CMN") == 0) return CMN;
//     return DESCONOCIDO;
// }






// void chequear_desalojo_por_prioridad(t_pcb* pcb_recien_llegado) {
//     // 1. Solo actuamos si el algoritmo es CMN y el desalojo está habilitado en el config
//     // (Asumimos que tenés un booleano 'preemption_enabled' en tu config)
//     if (strcmp(contexto_global->algoritmo, "CMN") != 0 || !contexto_global->preemption_enabled) {
//         return;
//     }

//     t_cpu_informacion* cpu_victima = NULL;
//     uint32_t peor_prioridad_encontrada = 0; 

//     pthread_mutex_lock(&(contexto_global->m_cpus));
    
//     // 2. Buscamos entre todas las CPUs cuál tiene al proceso "menos importante"
//     for (int i = 0; i < list_size(contexto_global->cpus_conectadas); i++) {
//         t_cpu_informacion* cpu = list_get(contexto_global->cpus_conectadas, i);
        
//         if (!cpu->esta_libre) {
//             // En CMN, el número más grande es la prioridad más baja (peor)
//             if (cpu->prioridad_ejecutando > peor_prioridad_encontrada) {
//                 peor_prioridad_encontrada = cpu->prioridad_ejecutando;
//                 cpu_victima = cpu;
//             }
//         } else {
//             // Si hay aunque sea una CPU libre, no hace falta desalojar a nadie.
//             // El Planificador de Corto Plazo se encargará de subirlo normalmente.
//             pthread_mutex_unlock(&(contexto_global->m_cpus));
//             return;
//         }
//     }

//     // 3. COMPARACIÓN CRÍTICA
//     // ¿El que acaba de llegar es más importante (nro menor) que el peor que está ejecutando?
//     if (cpu_victima != NULL && pcb_recien_llegado->prioridad < peor_prioridad_encontrada) {
        
//         log_info(logger_global, "## Desalojo por Prioridad: PID %d (Prio %d) desaloja a PID %d (Prio %d) en CPU %s",
//                  pcb_recien_llegado->pid, pcb_recien_llegado->prioridad,
//                  cpu_victima->pid_ejecutando, cpu_victima->prioridad_ejecutando,
//                  cpu_victima->identificador);

//         // MANDAMOS LA INTERRUPCIÓN
//         enviar_codigo_operacion(cpu_victima->socket_interrupt, INTERRUPCION_QUANTUM);
//     }

//     pthread_mutex_unlock(&(contexto_global->m_cpus));
// }