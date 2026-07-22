#include "../include/conexion_sticks.h"
#include "../include/globales_cpu.h"
#include "../../utils/src/utils/protocolo.h"
#include <stdlib.h>
#include <stdbool.h>
#include <sys/socket.h>

// ¿La CPU ya está conectada a este Memory Stick?
static bool ya_conectado(int id_stick) {
    for (int i = 0; i < list_size(lista_sticks); i++) {
        t_conexion_stick* conexion = list_get(lista_sticks, i);
        if (conexion->id == id_stick) return true;
    }
    return false;
}

// Un send/recv sobre el socket directo de un Memory Stick falló: se cayó el stick.
// Le avisamos a Kernel Memory por el canal de operaciones para que dispare el BSOD.
static void avisar_memory_stick_caido(void) {
    log_error(logger, "Se cayó la conexión con un Memory Stick. Avisando a Kernel Memory...");
    memory_stick_caido = true;
    if (socket_km_operaciones != -1) {
        enviar_codigo_operacion(socket_km_operaciones, MEMORY_STICK_DESCONECTADO);
    }
}

// Busca a qué Memory Stick pertenece una dirección física global
static t_conexion_stick* stick_de_direccion(uint32_t direccion) {
    for (int i = 0; i < list_size(lista_sticks); i++) {
        t_conexion_stick* conexion = list_get(lista_sticks, i);
        if (direccion >= conexion->base_fisica && direccion <= conexion->limite_fisico) {
            return conexion;
        }
    }
    return NULL;
}

bool leer_desde_sticks(uint32_t dir_fisica, uint32_t tamanio, void* buffer_destino) {
    uint32_t bytes_procesados = 0;
    uint32_t direccion_actual = dir_fisica;

    while (bytes_procesados < tamanio) {
        t_conexion_stick* stick = stick_de_direccion(direccion_actual);
        if (stick == NULL) {
            log_error(logger, "Dirección física de lectura %u fuera de los Memory Sticks conocidos", direccion_actual);
            return false;
        }

        uint32_t offset_interno = direccion_actual - stick->base_fisica;
        uint32_t espacio_disponible = stick->limite_fisico - direccion_actual + 1;
        uint32_t bytes_a_leer = tamanio - bytes_procesados;
        if (bytes_a_leer > espacio_disponible) bytes_a_leer = espacio_disponible;

        enviar_codigo_operacion(stick->socket, LECTURA_MEMORIA);
        if (send(stick->socket, &offset_interno, sizeof(uint32_t), 0) <= 0 ||
            send(stick->socket, &bytes_a_leer, sizeof(uint32_t), 0) <= 0) {
            avisar_memory_stick_caido();
            return false;
        }
        if (recibir_operacion(stick->socket) == -1) { // OK del Memory Stick
            avisar_memory_stick_caido();
            return false;
        }
        if (recv(stick->socket, buffer_destino + bytes_procesados, bytes_a_leer, MSG_WAITALL) <= 0) {
            avisar_memory_stick_caido();
            return false;
        }

        bytes_procesados += bytes_a_leer;
        direccion_actual += bytes_a_leer;
    }
    return true;
}

bool escribir_en_sticks(uint32_t dir_fisica, uint32_t tamanio, void* buffer_origen) {
    uint32_t bytes_procesados = 0;
    uint32_t direccion_actual = dir_fisica;

    while (bytes_procesados < tamanio) {
        t_conexion_stick* stick = stick_de_direccion(direccion_actual);
        if (stick == NULL) {
            log_error(logger, "Dirección física de escritura %u fuera de los Memory Sticks conocidos", direccion_actual);
            return false;
        }

        uint32_t offset_interno = direccion_actual - stick->base_fisica;
        uint32_t espacio_disponible = stick->limite_fisico - direccion_actual + 1;
        uint32_t bytes_a_escribir = tamanio - bytes_procesados;
        if (bytes_a_escribir > espacio_disponible) bytes_a_escribir = espacio_disponible;

        enviar_codigo_operacion(stick->socket, ESCRITURA_MEMORIA);
        if (send(stick->socket, &offset_interno, sizeof(uint32_t), 0) <= 0 ||
            send(stick->socket, &bytes_a_escribir, sizeof(uint32_t), 0) <= 0 ||
            send(stick->socket, buffer_origen + bytes_procesados, bytes_a_escribir, 0) <= 0) {
            avisar_memory_stick_caido();
            return false;
        }
        if (recibir_operacion(stick->socket) == -1) { // OK del Memory Stick
            avisar_memory_stick_caido();
            return false;
        }

        bytes_procesados += bytes_a_escribir;
        direccion_actual += bytes_a_escribir;
    }
    return true;
}

void actualizar_conexiones_sticks(int conexion_memoria, int id_cpu) {
    // 1. Le pedimos la lista de sticks a Kernel Memory
    enviar_codigo_operacion(conexion_memoria, PEDIDO_LISTA_STICKS);

    recibir_operacion(conexion_memoria); // Drena el op_code de la respuesta
    uint32_t size;
    recv(conexion_memoria, &size, sizeof(uint32_t), MSG_WAITALL);
    t_buffer* buffer = buffer_create(size);
    recv(conexion_memoria, buffer->stream, size, MSG_WAITALL);

    // 2. Deserializamos y nos conectamos a los sticks que todavía no tengamos
    uint32_t cantidad = buffer_read_uint32(buffer);
    for (uint32_t i = 0; i < cantidad; i++) {
        int id_stick = buffer_read_uint32(buffer);
        uint32_t largo_ip;
        char* ip = buffer_read_string(buffer, &largo_ip);
        uint32_t largo_puerto;
        char* puerto = buffer_read_string(buffer, &largo_puerto);
        uint32_t base = buffer_read_uint32(buffer);
        uint32_t limite = buffer_read_uint32(buffer);

        if (!ya_conectado(id_stick)) {
            int socket_stick = crear_conexion(ip, puerto);
            if (socket_stick != -1) {
                // Nos presentamos: el stick loguea "## CPU <ID> Conectada"
                enviar_codigo_operacion(socket_stick, HANDSHAKE_CPU_MEMORY_STICK);
                send(socket_stick, &id_cpu, sizeof(int), 0);

                t_conexion_stick* conexion = malloc(sizeof(t_conexion_stick));
                conexion->id = id_stick;
                conexion->socket = socket_stick;
                conexion->base_fisica = base;
                conexion->limite_fisico = limite;
                list_add(lista_sticks, conexion);

                log_info(logger, "Conectada al Memory Stick %d (%s:%s) [base %u - limite %u]",
                         id_stick, ip, puerto, base, limite);
            } else {
                log_error(logger, "No se pudo conectar al Memory Stick %d (%s:%s)", id_stick, ip, puerto);
            }
        }

        free(ip);
        free(puerto);
    }

    buffer_destroy(buffer);
}
