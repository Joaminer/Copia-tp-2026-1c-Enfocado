#ifndef OPERACIONES_MEMORIA_H_
#define OPERACIONES_MEMORIA_H_

#include <commons/log.h>
#include <stdint.h>

typedef struct {
    uint32_t dir;
    uint32_t tam;
} t_acceso_temp;

void procesar_des_suspension(int socket_cliente, t_log* logger);
void registrar_memory_stick(int socket_cliente, t_log* logger);
void enviar_lista_sticks(int socket_cliente, t_log* logger);
void obtener_y_enviar_instruccion(int socket_cliente, uint32_t pid, char* path_archivo, uint32_t program_counter, t_log* logger);
void crear_proceso_en_memoria(int socket_cliente, uint32_t pid, t_log* logger);
void procesar_creacion_segmento(int socket_cliente, t_log* logger);
void procesar_eliminacion_segmento(int socket_cliente, t_log* logger);
void procesar_pedido_marco(int socket_cliente, t_log* logger);
void procesar_lectura_memoria(int socket_cliente, t_log* logger);
void procesar_escritura_memoria(int socket_cliente, t_log* logger);
void procesar_lectura_io(int socket_cliente, t_log* logger);
void procesar_escritura_io(int socket_cliente, t_log* logger);
int traducir_logica_a_fisica_io(uint32_t pid, uint32_t dir_logica, t_log* logger);
void rutear_escritura_a_sticks(uint32_t dir_fisica_global, uint32_t tamanio_total, void* buffer_origen, t_log* logger);

void rutear_lectura_a_sticks(uint32_t dir_fisica_global, uint32_t tamanio_total, void* buffer_destino, t_log* logger);

int buscar_indice_bloque_libre(uint32_t tamanio_buscado);
void ejecutar_compactacion(int socket_cliente, t_log* logger);
void enviar_tabla_segmentos(int socket_cliente, t_log* logger);

void procesar_suspension_proceso(int socket_cliente, t_log* logger);
void liberar_espacio_fisico_memoria(uint32_t pid, int id_seg, t_log* logger);
void notificar_memoria_corrupta(void);
#endif
