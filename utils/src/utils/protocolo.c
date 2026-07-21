#include "protocolo.h"

/**
 * @brief Envia solamente un codigo de operacion
 */
void enviar_codigo_operacion(int socket_cliente, op_code codigo)
{
    // send(socket_destino, puntero_al_dato, tamaño_del_dato, flags)
    send(socket_cliente, &codigo, sizeof(op_code), 0);
}

/*
 * Función auxiliar utilizada por las colecciones de las commons (listas/colas) 
 * para liberar la memoria dinámica de un Bloque de Control de Proceso (PCB).
 */
void destruir_pcb(void* elemento) {
    t_pcb* pcb = (t_pcb*) elemento;
    
    if (pcb->path_script != NULL) {
        free(pcb->path_script);
    }
    
    if (pcb->tabla_segmentos != NULL) {
        list_destroy_and_destroy_elements(pcb->tabla_segmentos, free);
    }
    
    free(pcb);
}
/**
 * @brief Se queda esperando a recibir un codigo de operacion.
 * @return El codigo recibido, o -1 si hubo un error o el cliente se desconectó.
 */
int recibir_operacion(int socket_cliente)
{
    op_code codigo;

    // recv() devuelve la cantidad de bytes leidos (Si es 0, el cliente se desconecto)
    // Usamos MSG_WAITALL para obligar al SO a esperar que lleguen todos los bytes
    if (recv(socket_cliente, &codigo, sizeof(op_code), MSG_WAITALL) > 0)
    {
        return codigo;
    }
    else
    {
        close(socket_cliente);
        return -1;
    }
}

/**
 * @brief Empaqueta y envia un string dinamico por la red.
 * Estructura del paquete: [OP_CODE] + [TAMAÑO_DEL_STRING] + [STRING]
 */
void enviar_mensaje(char *mensaje, int socket_cliente)
{
    op_code codigo = MENSAJE;

    int tamaño_mensaje = strlen(mensaje) + 1;

    // Calculamos el tamaño total del paquete que vamos a enviar
    int tamaño_paquete = sizeof(op_code) + sizeof(int) + tamaño_mensaje;

    // Reservamos la memoria exacta para el paquete
    void *stream = malloc(tamaño_paquete);
    int offset = 0; // Ubicacion del puntero

    // Copiamos el codigo de operación
    memcpy(stream + offset, &codigo, sizeof(op_code));
    offset += sizeof(op_code); // Movemos el puntero

    // Copiamos el tamaño del mensaje
    memcpy(stream + offset, &tamaño_mensaje, sizeof(int));
    offset += sizeof(int); // Movemos el puntero

    // Copiamos el mensaje real
    memcpy(stream + offset, mensaje, tamaño_mensaje);

    // Enviamos el bloque de memoria
    send(socket_cliente, stream, tamaño_paquete, 0);

    free(stream);
}

/**
 * @brief Empaqueta y envia el handshake inicial del Memory Stick al Kernel Memory.
 * Estructura del paquete: [OP_CODE] + [TAMAÑO_MEMORIA]
 */
void enviar_handshake_memory_stick(int socket_cliente, int tamaño_memoria)
{
    op_code codigo = HANDSHAKE_MS_MEMORIA;

    // Calculamos el tamaño total: lo que pesa el enum + lo que pesa el int
    int tamaño_paquete = sizeof(op_code) + sizeof(int);

    // Reservamos la memoria exacta
    void *stream = malloc(tamaño_paquete);
    int offset = 0; // Puntero de desplazamiento

    // 1. Copiamos el código de operación
    memcpy(stream + offset, &codigo, sizeof(op_code));
    offset += sizeof(op_code);

    // 2. Copiamos el tamaño de la memoria
    memcpy(stream + offset, &tamaño_memoria, sizeof(int));

    // Enviamos todo el paquete junto
    send(socket_cliente, stream, tamaño_paquete, 0);

    free(stream);
}
// SERIALIZACIÓN DEL PCB
t_buffer *pcb_serializar(t_pcb *pcb)
{
    // 1. Calculamos el tamaño fijo (Base + Registros)
    // ---> CORRECCIÓN: Cambiamos sizeof(uint32_t) * 2 por * 3 para hacerle lugar al motivo_exit
    uint32_t size_base = sizeof(uint32_t) * 3 + sizeof(t_estado) + (sizeof(uint8_t) * 4) + (sizeof(uint32_t) * 6);

    // 2. Calculamos el tamaño dinámico de la tabla de segmentos
    uint32_t cant_segmentos = (pcb->tabla_segmentos != NULL) ? list_size(pcb->tabla_segmentos) : 0;
    // Cada segmento pesa: int (id) + uint32_t (base) + uint32_t (tamaño)
    uint32_t size_segmentos = sizeof(uint32_t) + (cant_segmentos * (sizeof(int) + sizeof(uint32_t) * 2));

    // 3. Creamos el buffer
    t_buffer *buffer = buffer_create(size_base + size_segmentos);

    // 4. Agregamos los datos fijos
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
    
    // 5. Agregamos la tabla de segmentos
    buffer_add_uint32(buffer, cant_segmentos);
    for (uint32_t i = 0; i < cant_segmentos; i++)
    {
        t_segmento *seg = list_get(pcb->tabla_segmentos, i);
        buffer_add(buffer, &(seg->id_segmento), sizeof(int));
        buffer_add_uint32(buffer, seg->base_fisica);
        buffer_add_uint32(buffer, seg->tamanio);
    }
    
    // ---> CORRECCIÓN: Agregado el punto y coma
    buffer_add_uint32(buffer, pcb->motivo_exit);
    
    return buffer;
}

t_pcb *pcb_deserializar(t_buffer *buffer)
{

    t_pcb *pcb = calloc(1, sizeof(t_pcb)); 
    
    buffer->offset = 0;

    // 1. Extraemos los fijos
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

    // 2. Extraemos la tabla de segmentos dinámica
    uint32_t cant_segmentos = buffer_read_uint32(buffer);
    pcb->tabla_segmentos = list_create(); 

    for (uint32_t i = 0; i < cant_segmentos; i++)
    {
        t_segmento *seg = malloc(sizeof(t_segmento));
        // Y por las dudas, también limpiamos el segmento recién nacido
        memset(seg, 0, sizeof(t_segmento)); 

        buffer_read(buffer, &(seg->id_segmento), sizeof(int));
        seg->base_fisica = buffer_read_uint32(buffer);
        seg->tamanio = buffer_read_uint32(buffer);
        list_add(pcb->tabla_segmentos, seg);
    }
    
    pcb->motivo_exit = buffer_read_uint32(buffer);
    
    return pcb;
}


// =========================================================================
//  FUNCIONES DE ABSTRACCIÓN DE BUFFER (Caja de Herramientas)
t_buffer *buffer_create(uint32_t size)
{
    t_buffer *buffer = malloc(sizeof(t_buffer));
    buffer->size = size;
    buffer->offset = 0;
    buffer->stream = malloc(size);
    return buffer;
}

void buffer_destroy(t_buffer *buffer)
{
    free(buffer->stream);
    free(buffer);
}

// Para empaquetar (Escribir en el buffer)
void buffer_add(t_buffer *buffer, void *data, uint32_t size)
{
    memcpy(buffer->stream + buffer->offset, data, size);
    buffer->offset += size;
}

void buffer_add_uint32(t_buffer *buffer, uint32_t data)
{
    buffer_add(buffer, &data, sizeof(uint32_t));
}

// Para desempaquetar (Leer del buffer)
void buffer_read(t_buffer *buffer, void *data, uint32_t size)
{
    memcpy(data, buffer->stream + buffer->offset, size);
    buffer->offset += size;
}

uint32_t buffer_read_uint32(t_buffer *buffer)
{
    uint32_t data;
    buffer_read(buffer, &data, sizeof(uint32_t));
    return data;
}

void enviar_pcb(int socket, t_pcb *pcb, op_code codigo_operacion)
{
    // 1. Creamos el paquete y le asignamos el buffer serializado
    t_paquete *paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo_operacion;
    paquete->buffer = pcb_serializar(pcb);

    // 2. Armamos el stream final a enviar
    int bytes_a_enviar = paquete->buffer->size + sizeof(op_code) + sizeof(uint32_t);
    void *a_enviar = malloc(bytes_a_enviar);
    int offset = 0;

    memcpy(a_enviar + offset, &(paquete->codigo_operacion), sizeof(op_code));
    offset += sizeof(op_code);
    memcpy(a_enviar + offset, &(paquete->buffer->size), sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);

    // 3. Enviamos
    send(socket, a_enviar, bytes_a_enviar, 0);

    // 4. Limpiamos memoria
    free(a_enviar);
    buffer_destroy(paquete->buffer); // Usamos nuestra función destructora
    free(paquete);
}

void enviar_solicitud_creacion(int socket, uint32_t pid, char *path)
{
    // 1. Creamos el buffer para el stream (el contenido del paquete)
    t_buffer *buffer = malloc(sizeof(t_buffer));

    // Calculamos el tamaño necesario: PID (4 bytes) + Tam Path (4 bytes) + Path (N bytes)
    uint32_t tam_path = strlen(path) + 1; // +1 por el '\0'
    buffer->size = sizeof(uint32_t) + sizeof(uint32_t) + tam_path;
    buffer->stream = malloc(buffer->size);

    // Serializamos (metemos los datos en el stream)
    int offset = 0;
    memcpy(buffer->stream + offset, &pid, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, &tam_path, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(buffer->stream + offset, path, tam_path);

    // 2. Armamos el paquete final para enviar
    // Estructura: [OP_CODE] [TAM_BUFFER] [STREAM]
    int bytes_totales = sizeof(op_code) + sizeof(uint32_t) + buffer->size;
    void *a_enviar = malloc(bytes_totales);

    int offset_paquete = 0;
    op_code codigo = CREAR_PROCESO;

    memcpy(a_enviar + offset_paquete, &codigo, sizeof(op_code));
    offset_paquete += sizeof(op_code);
    memcpy(a_enviar + offset_paquete, &(buffer->size), sizeof(uint32_t));
    offset_paquete += sizeof(uint32_t);
    memcpy(a_enviar + offset_paquete, buffer->stream, buffer->size);

    // 3. Enviamos por el socket
    send(socket, a_enviar, bytes_totales, 0);

    // 4. Limpiamos absolutamente todo
    free(a_enviar);
    free(buffer->stream);
    free(buffer);
}

/**
 * @brief Se llama DESPUÉS de haber leído el código de operación con recibir_operacion().
 * Recibe el tamaño del buffer, luego el stream de datos, y lo deserializa.
 */
t_pcb *recibir_pcb(int socket)
{
    uint32_t size;

    // Usamos MSG_WAITALL para asegurarnos de que lleguen los 4 bytes completos del uint32_t
    if (recv(socket, &size, sizeof(uint32_t), MSG_WAITALL) <= 0)
    {
        // hubo un error o el cliente se desconectó a la mitad
        return NULL;
    }

    // Creamos un buffer temporal
    t_buffer *buffer = buffer_create(size);

    if (recv(socket, buffer->stream, size, MSG_WAITALL) <= 0)
    {
        buffer_destroy(buffer);
        return NULL;
    }

    //  Transformamos el buffer
    t_pcb *pcb = pcb_deserializar(buffer);

    buffer_destroy(buffer);

    return pcb;
}

// --- FUNCIONES PARA TEXTOS VARIABLES ---

/**
 * Agrega un string al buffer. Automáticamente guarda la longitud primero.
 */
void buffer_add_string(t_buffer *buffer, uint32_t length, char *string)
{
    // Primero guardamos el int con el tamaño
    buffer_add_uint32(buffer, length);
    // Después guardamos el texto en sí
    buffer_add(buffer, string, length);
}

char *buffer_read_string(t_buffer *buffer, uint32_t *length)
{
    // Primero leemos cuánto mide el texto
    *length = buffer_read_uint32(buffer);

    // Reservamos la memoria
    char *string = malloc(*length);

    // Leemos los caracteres
    buffer_read(buffer, string, *length);

    return string;
}

// ENVÍO Y RECEPCIÓN DE INSTRUCCIONES VARIABLES

//   La usa Kernel Memory para mandarle la instrucción a la CPU

void enviar_instruccion(int socket, char *instruccion)
{

    uint32_t longitud = strlen(instruccion) + 1;

    //  Armamos el paquete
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

    //  Limpiamos todo
    free(a_enviar);
    buffer_destroy(paquete->buffer);
    free(paquete);
}

/**
 * La usa la CPU después de leer el OP_CODE, para extraer el texto.
 */
char *recibir_instruccion(int socket)
{
    uint32_t size;

    // 1. Recibimos el tamaño del payload
    if (recv(socket, &size, sizeof(uint32_t), MSG_WAITALL) <= 0)
        return NULL;

    // 2. Recibimos el buffer entero
    t_buffer *buffer = buffer_create(size);
    if (recv(socket, buffer->stream, size, MSG_WAITALL) <= 0)
    {
        buffer_destroy(buffer);
        return NULL;
    }

    // 3. Extraemos el string (nuestra función se encarga del malloc internamente)
    uint32_t longitud_string;
    char *instruccion = buffer_read_string(buffer, &longitud_string);

    buffer_destroy(buffer);

    return instruccion;
}

// =====================================================================
//                 FUNCIONES NUEVAS (MÓDULO IO - EN INGLÉS)
// =====================================================================

uint32_t recv_uint32(int socket_origin)
{
    uint32_t value;
    if (recv(socket_origin, &value, sizeof(uint32_t), MSG_WAITALL) <= 0)
    {
        return 0;
    }
    return value;
}

char *recv_string(int socket_origin)
{
    uint32_t size;

    // Recibimos el tamaño del string
    if (recv(socket_origin, &size, sizeof(uint32_t), MSG_WAITALL) <= 0)
    {
        return NULL;
    }

    // Reservamos la memoria y recibimos los caracteres
    char *buffer = malloc(size);
    if (recv(socket_origin, buffer, size, MSG_WAITALL) <= 0)
    {
        free(buffer);
        return NULL;
    }
    return buffer;
}

// Contraparte de recv_string: envía primero el tamaño y después los bytes (incluyendo el '\0')
void enviar_string(int socket_destino, char *string)
{
    uint32_t size = strlen(string) + 1;
    send(socket_destino, &size, sizeof(uint32_t), 0);
    send(socket_destino, string, size, 0);
}

// Helper interno para empaquetar un solo acceso
static void buffer_add_memory_access(t_buffer *buffer, t_acceso_memoria *access)
{
    buffer_add_uint32(buffer, access->direccion_fisica);
    buffer_add_uint32(buffer, access->tamanio);
}
void buffer_add_access_list(t_buffer *buffer, t_list *access_list)
{
    uint32_t count = list_size(access_list);
    buffer_add_uint32(buffer, count);

    for (uint32_t i = 0; i < count; i++)
    {
        t_acceso_memoria *access = list_get(access_list, i);
        buffer_add_memory_access(buffer, access);
    }
}

t_list *buffer_read_access_list(t_buffer *buffer)
{
    uint32_t count = buffer_read_uint32(buffer);
    t_list *list = list_create();

    for (uint32_t i = 0; i < count; i++)
    {
        t_acceso_memoria *access = malloc(sizeof(t_acceso_memoria));
        access->direccion_fisica = buffer_read_uint32(buffer);
        access->tamanio = buffer_read_uint32(buffer);
        list_add(list, access);
    }
    return list;
}

void send_memory_write_request(int socket, uint32_t pid, t_list *memory_accesses, void *data, uint32_t size)
{
    // 1. Avisamos qué vamos a hacer (Escribir)
    enviar_codigo_operacion(socket, ESCRITURA_MEMORIA);

    // 2. Mandamos PID, Tamaño Total y Cantidad de Accesos
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
    int cant_acc = list_size(memory_accesses);
    send(socket, &cant_acc, sizeof(int), 0);

    // 3. Iteramos y mandamos todos los accesos de la lista (Dir y Tam)
    for(int i = 0; i < cant_acc; i++) {
        t_acceso_memoria *acceso = list_get(memory_accesses, i);
        send(socket, &(acceso->direccion_fisica), sizeof(uint32_t), 0);
        send(socket, &(acceso->tamanio), sizeof(uint32_t), 0);
    }

    // 4. Finalmente, mandamos la data cruda
    send(socket, data, size, 0);
}

void send_memory_read_request(int socket, uint32_t pid, t_list *memory_accesses, uint32_t size)
{
    // 1. Avisamos qué vamos a hacer (Leer)
    enviar_codigo_operacion(socket, LECTURA_MEMORIA);

    // 2. Mandamos PID, Tamaño Total y Cantidad de Accesos
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
    int cant_acc = list_size(memory_accesses);
    send(socket, &cant_acc, sizeof(int), 0);

    // 3. Iteramos y mandamos todos los accesos de la lista (Dir y Tam)
    for(int i = 0; i < cant_acc; i++) {
        t_acceso_memoria *acceso = list_get(memory_accesses, i);
        send(socket, &(acceso->direccion_fisica), sizeof(uint32_t), 0);
        send(socket, &(acceso->tamanio), sizeof(uint32_t), 0);
    }
}
void *recv_memory_buffer(int memory_socket, uint32_t size)
{
    void *buffer = malloc(size);
    if (recv(memory_socket, buffer, size, MSG_WAITALL) <= 0)
    {
        free(buffer);
        return NULL;
    }
    return buffer;
}

void send_message(int socket, char *mensaje)
{
    enviar_mensaje(mensaje, socket);
}

void enviar_pedido_lectura_io(int socket, uint32_t pid, uint32_t dir_logica, uint32_t size)
{
    enviar_codigo_operacion(socket, LECTURA_IO);
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &dir_logica, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
}

void enviar_pedido_escritura_io(int socket, uint32_t pid, uint32_t dir_logica, uint32_t size, void *data)
{
    enviar_codigo_operacion(socket, ESCRITURA_IO);
    send(socket, &pid, sizeof(uint32_t), 0);
    send(socket, &dir_logica, sizeof(uint32_t), 0);
    send(socket, &size, sizeof(uint32_t), 0);
    send(socket, data, size, 0); // Mandamos el texto tipeado por el usuario
}