#include "protocolo.h"

/**
 * @brief Envia solamente un codigo de operacion
 */
void enviar_codigo_operacion(int socket_cliente, op_code codigo) {
    send(socket_cliente, &codigo, sizeof(op_code), 0); 
    //send(socket_destino, puntero_al_dato, tamaño_del_dato, flags)
}

/**
 * @brief Se queda esperando a recibir un codigo de operacion.
 * @return El codigo recibido, o -1 si hubo un error o el cliente se desconectó.
 */
int recibir_operacion(int socket_cliente) {
    op_code codigo;

    //"recv()"" devuelve la cantidad de bytes leidos (Si es 0, el cliente se desconecto)
    if (recv(socket_cliente, &codigo, sizeof(op_code), MSG_WAITALL) > 0) {
        return codigo; // Usamos MSG_WAITALL para obligar al SO a esperar que lleguen todos los bytes
    }
    else {
        close(socket_cliente);
        return -1;
    }
}

/**
 * @brief Empaqueta y envia un string dinamico por la red.
 * Estructura del paquete: [OP_CODE] + [TAMAÑO_DEL_STRING] + [STRING]
 */
void enviar_mensaje(char *mensaje, int socket_cliente) {
    op_code codigo = MENSAJE;

    int tamaño_mensaje = strlen(mensaje) + 1;

    //Calculamos el tamaño total del paquete que vamos a enviar
    int tamaño_paquete = sizeof(op_code) + sizeof(int) + tamaño_mensaje;

    //Reservamos la memoria exacta para el paquete
    void *stream = malloc(tamaño_paquete);
    int offset = 0; //Ubicacion del puntero

    //Copiamos el codigo de operación
    memcpy(stream + offset, &codigo, sizeof(op_code));
    offset += sizeof(op_code); //Movemos el puntero

    //Copiamos el tamaño del mensaje
    memcpy(stream + offset, &tamaño_mensaje, sizeof(int));
    offset += sizeof(int); // Movemos el puntero

    //Copiamos el mensaje real
    memcpy(stream + offset, mensaje, tamaño_mensaje);

    //Enviamos el bloque de memoria
    send(socket_cliente, stream, tamaño_paquete, 0);
    free(stream);
}

/**
 * @brief Empaqueta y envia el handshake inicial del Memory Stick al Kernel Memory.
 * Estructura del paquete: [OP_CODE] + [TAMAÑO_MEMORIA]
 */
void enviar_handshake_memory_stick(int socket_cliente, int tamaño_memoria) {
    op_code codigo = HANDSHAKE_MS_MEMORIA;

    //Calculamos el tamaño total: lo que pesa el "enum" + lo que pesa el "int"
    int tamaño_paquete = sizeof(op_code) + sizeof(int);

    //Reservamos la memoria
    void *stream = malloc(tamaño_paquete);
    int offset = 0; //Puntero de desplazamiento

    //Copiamos el codigo de operacion
    memcpy(stream + offset, &codigo, sizeof(op_code));
    offset += sizeof(op_code);

    //Copiamos el tamaño de la memoria
    memcpy(stream + offset, &tamaño_memoria, sizeof(int));

    //Enviamos todo el paquete junto
    send(socket_cliente, stream, tamaño_paquete, 0);
    free(stream);
}

/**
 * @brief Serializa un PCB en un buffer para enviarlo por la red.
 * @param pcb El PCB a serializar.
 * @return Un puntero al buffer serializado.
 */
t_buffer *pcb_serializar(t_pcb *pcb) {
    //Calculamos el tamaño fijo (Base + Registros)
    uint32_t size_base = sizeof(uint32_t) * 3 + sizeof(t_estado) + (sizeof(uint8_t) * 4) + (sizeof(uint32_t) * 6); //El "* 3 " es para hacerle lugar al "motivo_exit"

    //Calculamos el tamaño dinamico de la tabla de segmentos
    uint32_t cant_segmentos = (pcb->tabla_segmentos != NULL) ? list_size(pcb->tabla_segmentos) : 0; // Cada segmento pesa: int (id) + uint32_t (base) + uint32_t (tamaño)
    uint32_t size_segmentos = sizeof(uint32_t) + (cant_segmentos * (sizeof(int) + sizeof(uint32_t) * 2)); 

    //Creamos el buffer
    t_buffer *buffer = buffer_create(size_base + size_segmentos);

    //Agregamos los datos fijos
    buffer_add_uint32(buffer, pcb->pid);
    buffer_add_uint32(buffer, pcb->program_counter);
    buffer_add(buffer, &(pcb->estado_actual), sizeof(t_estado));
    buffer_add(buffer, &(pcb->registros_cpu.AX), sizeof(uint8_t));
    buffer_add(buffer, &(pcb->registros_cpu.BX), sizeof(uint8_t));
    buffer_add(buffer, &(pcb->registros_cpu.CX), sizeof(uint8_t));
    buffer_add(buffer, &(pcb->registros_cpu.DX), sizeof(uint8_t));
    buffer_add_uint32(buffer, pcb->registros_cpu.EAX);
    buffer_add_uint32(buffer, pcb->registros_cpu.EBX);
    buffer_add_uint32(buffer, pcb->registros_cpu.ECX);
    buffer_add_uint32(buffer, pcb->registros_cpu.EDX);
    buffer_add_uint32(buffer, pcb->registros_cpu.SI);
    buffer_add_uint32(buffer, pcb->registros_cpu.DI);
    
    //Agregamos la tabla de segmentos
    buffer_add_uint32(buffer, cant_segmentos);
    for (uint32_t i = 0; i < cant_segmentos; i++) {
        t_segmento *seg = list_get(pcb->tabla_segmentos, i);
        buffer_add(buffer, &(seg->id_segmento), sizeof(int));
        buffer_add_uint32(buffer, seg->base_fisica);
        buffer_add_uint32(buffer, seg->tamanio);
    }
    
    buffer_add_uint32(buffer, pcb->motivo_exit);
    return buffer;
}

/**
 * @brief Deserializa un buffer recibido por la red en un PCB.
 * @param buffer El buffer recibido.
 * @return Un puntero al PCB deserializado.
 */
t_pcb *pcb_deserializar(t_buffer *buffer)
{
    t_pcb *pcb = calloc(1, sizeof(t_pcb)); 
    buffer->offset = 0;

    //Extraemos los fijos
    pcb->pid = buffer_read_uint32(buffer);
    pcb->program_counter = buffer_read_uint32(buffer);
    buffer_read(buffer, &(pcb->estado_actual), sizeof(t_estado));
    buffer_read(buffer, &(pcb->registros_cpu.AX), sizeof(uint8_t));
    buffer_read(buffer, &(pcb->registros_cpu.BX), sizeof(uint8_t));
    buffer_read(buffer, &(pcb->registros_cpu.CX), sizeof(uint8_t));
    buffer_read(buffer, &(pcb->registros_cpu.DX), sizeof(uint8_t));
    pcb->registros_cpu.EAX = buffer_read_uint32(buffer);
    pcb->registros_cpu.EBX = buffer_read_uint32(buffer);
    pcb->registros_cpu.ECX = buffer_read_uint32(buffer);
    pcb->registros_cpu.EDX = buffer_read_uint32(buffer);
    pcb->registros_cpu.SI = buffer_read_uint32(buffer);
    pcb->registros_cpu.DI = buffer_read_uint32(buffer);

    //Extraemos la tabla de segmentos dinámica
    uint32_t cant_segmentos = buffer_read_uint32(buffer);
    pcb->tabla_segmentos = list_create(); 

    for (uint32_t i = 0; i < cant_segmentos; i++)
    {
        t_segmento *seg = malloc(sizeof(t_segmento));
        //Y por las dudas, también limpiamos el segmento
        memset(seg, 0, sizeof(t_segmento)); 

        buffer_read(buffer, &(seg->id_segmento), sizeof(int));
        seg->base_fisica = buffer_read_uint32(buffer);
        seg->tamanio = buffer_read_uint32(buffer);
        list_add(pcb->tabla_segmentos, seg);
    }
    
    pcb->motivo_exit = buffer_read_uint32(buffer);
    return pcb;
}

/**
 * @brief Crea un buffer dinámico con un tamaño específico.
 * @param size El tamaño del buffer a crear.
 * @return Un puntero al buffer creado.
 */
t_buffer *buffer_create(uint32_t size) {
    t_buffer *buffer = malloc(sizeof(t_buffer));
    buffer->size = size;
    buffer->offset = 0;
    buffer->stream = malloc(size);
    return buffer;
}

/**
 * @brief Libera la memoria ocupada por un buffer dinámico.
 * @param buffer El buffer a destruir.
 */
void buffer_destroy(t_buffer *buffer) {
    free(buffer->stream);
    free(buffer);
}

/**
 * @brief Agrega datos a un buffer dinámico.
 * @param buffer El buffer al cual agregar los datos.
 * @param data Puntero a los datos a agregar.
 * @param size El tamaño de los datos a agregar.
 */
void buffer_add(t_buffer *buffer, void *data, uint32_t size) {
    memcpy(buffer->stream + buffer->offset, data, size);
    buffer->offset += size;
}

/**
 * @brief Agrega un entero de 32 bits a un buffer dinámico.
 * @param buffer El buffer al cual agregar el entero.
 * @param data El entero a agregar.
 */
void buffer_add_uint32(t_buffer *buffer, uint32_t data) {
    buffer_add(buffer, &data, sizeof(uint32_t));
}

/**
 * @brief Lee datos de un buffer dinámico.
 * @param buffer El buffer del cual leer los datos.
 * @param data Puntero a donde almacenar los datos leídos.
 * @param size El tamaño de los datos a leer.
 */
void buffer_read(t_buffer *buffer, void *data, uint32_t size) {
    memcpy(data, buffer->stream + buffer->offset, size);
    buffer->offset += size;
}

/**
 * @brief Lee un entero de 32 bits de un buffer dinámico.
 * @param buffer El buffer del cual leer el entero.
 * @return El entero leído.
 */
uint32_t buffer_read_uint32(t_buffer *buffer) {
    uint32_t data;
    buffer_read(buffer, &data, sizeof(uint32_t));
    return data;
}

/**
 * @brief Envía un PCB por un socket.
 * @param socket El socket por el cual enviar.
 * @param pcb El PCB a enviar.
 * @param codigo_operacion El código de operación.
 */
void enviar_pcb(int socket, t_pcb *pcb, op_code codigo_operacion) {
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo_operacion;
    paquete->buffer = pcb_serializar(pcb);

    //Armamos el stream final a enviar
    int bytes_a_enviar = paquete->buffer->size + sizeof(op_code) + sizeof(uint32_t);
    void *a_enviar = malloc(bytes_a_enviar);
    int offset = 0;

    memcpy(a_enviar + offset, &(paquete->codigo_operacion), sizeof(op_code));
    offset += sizeof(op_code);
    memcpy(a_enviar + offset, &(paquete->buffer->size), sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);

    //Enviamos el paquete completo por el socket
    send(socket, a_enviar, bytes_a_enviar, 0);

    //Limpiamos memoria
    free(a_enviar);
    buffer_destroy(paquete->buffer);
    free(paquete);
}

/**
 * @brief Envía una solicitud de creación de proceso por un socket.
 * @param socket El socket por el cual enviar.
 * @param pid El PID del proceso a crear.
 * @param path La ruta del archivo a ejecutar.
 */
void enviar_solicitud_creacion(int socket, uint32_t pid, char *path) {
    //Creamos el buffer para el stream (el contenido del paquete)
    t_buffer *buffer = malloc(sizeof(t_buffer));

    //Calculamos el tamaño necesario: PID (4 bytes) + Tam Path (4 bytes) + Path (N bytes)
    uint32_t tam_path = strlen(path) + 1; //"+1" por el "\0"
    buffer->size = sizeof(uint32_t) + sizeof(uint32_t) + tam_path;
    buffer->stream = malloc(buffer->size);

    //Serializamos (metemos los datos en el stream)
    int offset = 0;
    memcpy(buffer->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, &tam_path, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, path, tam_path);

    //Armamos el paquete final para enviar
    int bytes_totales = sizeof(op_code) + sizeof(uint32_t) + buffer->size; // Estructura: [OP_CODE] [TAM_BUFFER] [STREAM]
    void *a_enviar = malloc(bytes_totales);

    int offset_paquete = 0;
    op_code codigo = CREAR_PROCESO;

    memcpy(a_enviar + offset_paquete, &codigo, sizeof(op_code));
    offset_paquete += sizeof(op_code);
    memcpy(a_enviar + offset_paquete, &(buffer->size), sizeof(uint32_t));
    offset_paquete += sizeof(uint32_t);
    memcpy(a_enviar + offset_paquete, buffer->stream, buffer->size);

    //Enviamos por el socket
    send(socket, a_enviar, bytes_totales, 0);

    //Limpiamos absolutamente todo
    free(a_enviar);
    free(buffer->stream);
    free(buffer);
}

/**
 * @brief Se llama DESPUÉS de haber leído el código de operación con recibir_operacion().
 * Recibe el tamaño del buffer, luego el stream de datos, y lo deserializa.
 */
t_pcb *recibir_pcb(int socket) {
    uint32_t size;

    //Usamos MSG_WAITALL para asegurarnos de que lleguen los 4 bytes completos del "uint32_t"
    if (recv(socket, &size, sizeof(uint32_t), MSG_WAITALL) <= 0) {
        //Si hubo un error o el cliente se desconectó a la mitad
        return NULL;
    }

    //Creamos un buffer temporal
    t_buffer *buffer = buffer_create(size);

    if (recv(socket, buffer->stream, size, MSG_WAITALL) <= 0) {
        buffer_destroy(buffer);
        return NULL;
    }

    //Transformamos el buffer
    t_pcb *pcb = pcb_deserializar(buffer);

    buffer_destroy(buffer);
    return pcb;
}

/**
 * @brief Agrega un string a un buffer dinámico, incluyendo su longitud.
 * @param buffer El buffer al cual agregar el string.
 * @param length La longitud del string.
 * @param string El string a agregar.
 */
void buffer_add_string(t_buffer *buffer, uint32_t length, char *string) {
    //Guardamos el int con el tamaño
    buffer_add_uint32(buffer, length);
    //Guardamos el texto en si
    buffer_add(buffer, string, length);
}

/**
 * @brief Lee un string de un buffer dinámico, incluyendo su longitud.
 * @param buffer El buffer del cual leer el string.
 * @param length Puntero a donde almacenar la longitud del string leído.
 * @return Un puntero al string leído (debe ser liberado por el llamador
 */
char *buffer_read_string(t_buffer *buffer, uint32_t *length) {
    //Leemos cuanto mide el texto
    *length = buffer_read_uint32(buffer);

    //Reservamos la memoria
    char *string = malloc(*length);

    //Leemos los caracteres
    buffer_read(buffer, string, *length);

    return string;
}

//KERNEL MEMORY a CPU
/**
 * @brief Envía una instrucción (string) a través de un socket.
 * @param socket El socket por el cual enviar.
 * @param instruccion El string de la instrucción a enviar.
 */
void enviar_instruccion(int socket, char *instruccion) {

    uint32_t longitud = strlen(instruccion) + 1;

    //Armamos el paquete
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = INSTRUCCION;
    paquete->buffer = buffer_create(sizeof(uint32_t) + longitud);
    buffer_add_string(paquete->buffer, longitud, instruccion);

    int bytes_a_enviar = paquete->buffer->size + sizeof(op_code) + sizeof(uint32_t);
    void *a_enviar = malloc(bytes_a_enviar);
    int offset = 0;

    memcpy(a_enviar + offset, &(paquete->codigo_operacion), sizeof(op_code));
    offset += sizeof(op_code);
    memcpy(a_enviar + offset, &(paquete->buffer->size), sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);

    send(socket, a_enviar, bytes_a_enviar, 0);

    //Limpiamos todo
    free(a_enviar);
    buffer_destroy(paquete->buffer);
    free(paquete);
}

/**
 * La usa la CPU después de leer el OP_CODE, para extraer el texto.
 */
char *recibir_instruccion(int socket) {
    uint32_t size;

    //Recibimos el tamaño del payload
    if (recv(socket, &size, sizeof(uint32_t), MSG_WAITALL) <= 0)
        return NULL;

    //Recibimos el buffer entero
    t_buffer *buffer = buffer_create(size);
    if (recv(socket, buffer->stream, size, MSG_WAITALL) <= 0)
    {
        buffer_destroy(buffer);
        return NULL;
    }

    //Extraemos el string (nos encargamos del malloc internamente)
    uint32_t longitud_string;
    char *instruccion = buffer_read_string(buffer, &longitud_string);

    buffer_destroy(buffer);
    return instruccion;
}

//IO
/**
 * @brief Recibe un entero de 32 bits desde un socket.
 * @param socket_origin El socket desde el cual recibir.
 * @return El entero recibido, o 0 si hubo un error o el cliente se descon
 */
uint32_t recv_uint32(int socket_origin) {
    uint32_t value;
    if (recv(socket_origin, &value, sizeof(uint32_t), MSG_WAITALL) <= 0) {
        return 0;
    }
    return value;
}

/**
 * @brief Recibe un string dinámico desde un socket.
 * @param socket_origin El socket desde el cual recibir.
 */
char *recv_string(int socket_origin) {
    uint32_t size;

    //Recibimos el tamaño del string
    if (recv(socket_origin, &size, sizeof(uint32_t), MSG_WAITALL) <= 0) {
        return NULL;
    }

    //Reservamos la memoria y recibimos los caracteres
    char *buffer = malloc(size);
    if (recv(socket_origin, buffer, size, MSG_WAITALL) <= 0) {
        free(buffer);
        return NULL;
    }
    return buffer;
}

/**
 * @brief Agrega un acceso a memoria a un buffer dinámico.
 * @param buffer El buffer al cual agregar el acceso.
 * @param access El acceso a memoria a agregar.
 */
static void buffer_add_memory_access(t_buffer *buffer, t_acceso_memoria *access) {
    buffer_add_uint32(buffer, access->direccion_fisica);
    buffer_add_uint32(buffer, access->tamanio);
}

/**
 * @brief Agrega una lista de accesos a memoria a un buffer dinámico.
 * @param buffer El buffer al cual agregar la lista de accesos.
 * @param access_list La lista de accesos a memoria a agregar.
 */
void buffer_add_access_list(t_buffer *buffer, t_list *access_list) {
    uint32_t count = list_size(access_list);
    buffer_add_uint32(buffer, count);

    for (uint32_t i = 0; i < count; i++) {
        t_acceso_memoria *access = list_get(access_list, i);
        buffer_add_memory_access(buffer, access);
    }
}

/**
 * @brief Lee una lista de accesos a memoria desde un buffer dinámico.
 * @param buffer El buffer desde el cual leer la lista de accesos.
 * @return Una lista de accesos a memoria leída del buffer.
 */
t_list *buffer_read_access_list(t_buffer *buffer) {
    uint32_t count = buffer_read_uint32(buffer);
    t_list *list = list_create();

    for (uint32_t i = 0; i < count; i++) {
        t_acceso_memoria *access = malloc(sizeof(t_acceso_memoria));
        access->direccion_fisica = buffer_read_uint32(buffer);
        access->tamanio = buffer_read_uint32(buffer);
        list_add(list, access);
    }
    return list;
}

/**
 * @brief Envía una solicitud de escritura de memoria a través de un socket.
 * @param socket El socket por el cual enviar.
 * @param pid El PID del proceso que solicita la escritura.
 */
void send_memory_write_request(int socket, uint32_t pid, t_list *memory_accesses, void *data, uint32_t size) {
    //Avisamos qué vamos a hacer (Escribir)
    enviar_codigo_operacion(socket, ESCRITURA_MEMORIA);

    //Mandamos PID, Tamaño Total y Cantidad de Accesos
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
    int cant_acc = list_size(memory_accesses);
    send(socket, &cant_acc, sizeof(int), 0);

    //Iteramos y mandamos todos los accesos de la lista (Dir y Tam)
    for(int i = 0; i < cant_acc; i++) {
        t_acceso_memoria *acceso = list_get(memory_accesses, i);
        send(socket, &(acceso->direccion_fisica), sizeof(uint32_t), 0);
        send(socket, &(acceso->tamanio), sizeof(uint32_t), 0);
    }

    //mandamos la data
    send(socket, data, size, 0);
}

/**
 * @brief Envía una solicitud de lectura de memoria a través de un socket.
 * @param socket El socket por el cual enviar.
 * @param pid El PID del proceso que solicita la lectura.
 * @param memory_accesses La lista de accesos a memoria.
 * @param size El tamaño total de los datos a leer.
 */
void send_memory_read_request(int socket, uint32_t pid, t_list *memory_accesses, uint32_t size) {
    //Avisamos qué vamos a hacer (Leer)
    enviar_codigo_operacion(socket, LECTURA_MEMORIA);

    //Mandamos PID, Tamaño Total y Cantidad de Accesos
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
    int cant_acc = list_size(memory_accesses);
    send(socket, &cant_acc, sizeof(int), 0);

    //Iteramos y mandamos todos los accesos de la lista (Dir y Tam)
    for(int i = 0; i < cant_acc; i++) {
        t_acceso_memoria *acceso = list_get(memory_accesses, i);
        send(socket, &(acceso->direccion_fisica), sizeof(uint32_t), 0);
        send(socket, &(acceso->tamanio), sizeof(uint32_t), 0);
    }
}

/**
 * @brief Recibe un buffer de memoria de un socket.
 * @param memory_socket El socket desde el cual recibir.
 * @param size El tamaño del buffer a recibir.
 * @return Un puntero al buffer recibido, o NULL si hubo un error.
 */
void *recv_memory_buffer(int memory_socket, uint32_t size) {
    void *buffer = malloc(size);
    if (recv(memory_socket, buffer, size, MSG_WAITALL) <= 0) {
        free(buffer);
        return NULL;
    }
    return buffer;
}

/**
 * @brief Envía un mensaje a través de un socket.
 * @param socket El socket por el cual enviar.
 * @param mensaje El mensaje a enviar.
 */
void send_message(int socket, char *mensaje) {
    enviar_mensaje(mensaje, socket);
}

/**
 * @brief Envía una solicitud de lectura de I/O a través de un socket.
 * @param socket El socket por el cual enviar.
 * @param pid El PID del proceso que solicita la lectura.
 * @param dir_logica La dirección lógica desde la cual leer.
 * @param size El tamaño de los datos a leer.
 */
void enviar_pedido_lectura_io(int socket, uint32_t pid, uint32_t dir_logica, uint32_t size) {
    enviar_codigo_operacion(socket, LECTURA_IO);
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &dir_logica, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
}

/**
 * @brief Envía una solicitud de escritura de I/O a través de un socket.
 * @param socket El socket por el cual enviar.
 * @param pid El PID del proceso que solicita la escritura.
 * @param dir_logica La dirección lógica a la cual escribir.
 * @param size El tamaño de los datos a escribir.
 * @param data Puntero a los datos a escribir. 
 */
void enviar_pedido_escritura_io(int socket, uint32_t pid, uint32_t dir_logica, uint32_t size, void *data) {
    enviar_codigo_operacion(socket, ESCRITURA_IO);
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &dir_logica, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
    send(socket, data, size, 0); //Mandamos el texto del usuario
}

/**
 * @brief Libera un t_segmento junto con su lista interna de bloques de SWAP.
 * Con un free() pelado se pierde la lista de bloques_swap (16 bytes por segmento).
 */
static void destruir_segmento_de_pcb(void* elemento) {
    t_segmento* seg = (t_segmento*) elemento;

    if (seg->bloques_swap != NULL) {
        list_destroy(seg->bloques_swap);
    }

    free(seg);
}

/**
 * @brief Libera la memoria ocupada por un PCB.
 * @param elemento Puntero al PCB a destruir.
 */
void destruir_pcb(void* elemento) {
    t_pcb* pcb = (t_pcb*) elemento;

    if (pcb->path_script != NULL) {
        free(pcb->path_script);
    }

    if (pcb->tabla_segmentos != NULL) {
        list_destroy_and_destroy_elements(pcb->tabla_segmentos, destruir_segmento_de_pcb);
    }

    free(pcb);
}

/**
 * @brief Envía un string dinámico a través de un socket.
 * @param socket_destino El socket por el cual enviar.
 * @param string El string a enviar.
 */
void enviar_string(int socket_destino, char *string) //Contraparte de recv_string










{
    uint32_t size = strlen(string) + 1; 
    
    send(socket_destino, &size, sizeof(uint32_t), 0);
    send(socket_destino, string, size, 0); //Envía primero el tamaño y después los bytes (incluyendo el '\0')
}