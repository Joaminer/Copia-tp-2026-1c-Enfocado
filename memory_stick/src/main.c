#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/config.h>

#include "../../utils/src/utils/sockets.h"
#include "../../utils/src/utils/protocolo.h"
#include "../../utils/src/utils/estructuras.h"

//Variables globales
void* memoria_fisica;
int retardo_memoria;

/**
 * @brief Lógica que atiende la lectura de la CPU en la memoria física (malloc) del Memory Stick
 */
void atender_lectura_cpu(int socket_cpu, t_log* logger) {
    uint32_t direccion_fisica;
    uint32_t tamanio_a_leer;
    
    //Recibimos que es lo que quiere leer la CPU
    recv(socket_cpu, &direccion_fisica, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cpu, &tamanio_a_leer, sizeof(uint32_t), MSG_WAITALL);
    
    //Simulamos el tiempo de acceso al Hardware
    usleep(retardo_memoria * 1000); //En microsegundos
    
    log_info(logger, "## Lectura de %u bytes", tamanio_a_leer);     //LOG OBLIGATORIO!
    
    //Copiamos la memoria fisica (malloc) hacia un buffer
    void* buffer_lectura = malloc(tamanio_a_leer);
    memcpy(buffer_lectura, memoria_fisica + direccion_fisica, tamanio_a_leer);
    
    //Se lo mandamos a la CPU
    enviar_codigo_operacion(socket_cpu, RESPUESTA_OK);
    send(socket_cpu, buffer_lectura, tamanio_a_leer, 0);
    
    free(buffer_lectura);
}

/**
 * @brief Lógica que atiende la escritura de la CPU en la memoria física (malloc) del Memory Stick
 */
void atender_escritura_cpu(int socket_cpu, t_log* logger) {
    uint32_t direccion_fisica;
    uint32_t tamanio_a_escribir;
    
    //Recibimos donde quiere escribir la CPU
    recv(socket_cpu, &direccion_fisica, sizeof(uint32_t), MSG_WAITALL);
    recv(socket_cpu, &tamanio_a_escribir, sizeof(uint32_t), MSG_WAITALL);
    
    //Recibimos los datos a escribir
    void* buffer_escritura = malloc(tamanio_a_escribir);
    recv(socket_cpu, buffer_escritura, tamanio_a_escribir, MSG_WAITALL);
    
    //Simulamos el tiempo de acceso al Hardware
    usleep(retardo_memoria * 1000); //En microsegundos
    
    log_info(logger, "## Escritura de %u bytes", tamanio_a_escribir);     //LOG OBLIGATORIO!
    
    //Pegamos los datos en la memoria física (malloc)
    memcpy(memoria_fisica + direccion_fisica, buffer_escritura, tamanio_a_escribir);
    
    //Todo Ok!
    enviar_codigo_operacion(socket_cpu, RESPUESTA_OK);
    
    free(buffer_escritura);
}

/**
 * @brief Lógica que ejecuta cada hilo cuando una CPU se conecta al Memory Stick
 */
void* manejar_cliente_cpu(void* void_args) {
    t_args_cliente* args = (t_args_cliente*) void_args;
    int socket_cliente = args->socket_cliente;
    t_log* logger = args->logger;
    free(args);

    //Mantenemos la conexion viva con la CPU
    while (1) {
        int codigo_operacion = recibir_operacion(socket_cliente);
        
        if (codigo_operacion == -1) {
            log_warning(logger, "La CPU se desconectó.");
            break;
        }

        switch (codigo_operacion) {
            case HANDSHAKE_CPU_MEMORY_STICK: {
                int id_cpu;
                recv(socket_cliente, &id_cpu, sizeof(int), MSG_WAITALL);
                log_info(logger, "## CPU %d Conectada", id_cpu); //Log obligatorio
                break;
            }
            case LECTURA_MEMORIA:
                atender_lectura_cpu(socket_cliente, logger);
                break;
            case ESCRITURA_MEMORIA:
                atender_escritura_cpu(socket_cliente, logger);
                break;
            default:
                log_warning(logger, "Operación desconocida de la CPU. Código: %d", codigo_operacion);
                break;
        }
    }

    close(socket_cliente);
    return NULL;
}

int main(int argc, char* argv[]) {
    // Validamos los parámetros de entrada
    if (argc < 3) {
        printf("Uso: ./bin/memory_stick [Archivo Config] [Tamaño]\n");
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    int tam_memoria = atoi(argv[2]);

    //Iniciamos y reservamos la memoria física (malloc)
    t_log* logger = log_create("memory_stick.log", "MEMORY_STICK", 1, LOG_LEVEL_INFO);
    t_config* config = config_create(path_config);

    if (config == NULL) {
        log_error(logger, "No se pudo leer el archivo de configuración: %s", path_config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    retardo_memoria = config_get_int_value(config, "MEMORY_DELAY");
    char* puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");
    char* ip_escucha = config_get_string_value(config, "IP_ESCUCHA");
    char* ip_kernel_memory = config_get_string_value(config, "IP_KERNEL_MEMORY");
    char* puerto_kernel_memory = config_get_string_value(config, "PUERTO_KERNEL_MEMORY");

    //Hacemos malloc de la memoria física según el tamaño pasado por parametro
    memoria_fisica = malloc(tam_memoria);
    if (memoria_fisica == NULL) {
        log_error(logger, "Error al reservar %d bytes de memoria con malloc", tam_memoria);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    //Llenamos la memoria de ceros (por seguridad)
    memset(memoria_fisica, 0, tam_memoria);
    log_info(logger, "Memoria inicializada con %d bytes", tam_memoria);

    //Conectamos con el Kernel Memory
    int conexion_km = crear_conexion(ip_kernel_memory, puerto_kernel_memory);
    if (conexion_km != -1) {
        log_info(logger, "## Conectado a Kernel Memory");
        enviar_codigo_operacion(conexion_km, HANDSHAKE_MS_MEMORIA);
        send(conexion_km, &tam_memoria, sizeof(int), 0);

        //Informamos a KM dónde escuchamos, para que las CPUs puedan conectarse directo
        enviar_string(conexion_km, ip_escucha);
        enviar_string(conexion_km, puerto_escucha);

        //Escuchamos los pedidos de lectura/escritura del Kernel Memory
        t_args_cliente* args_km = malloc(sizeof(t_args_cliente));
        args_km->socket_cliente = conexion_km;
        args_km->logger = logger;
        
        pthread_t hilo_km;
        pthread_create(&hilo_km, NULL, manejar_cliente_cpu, (void*)args_km);
        pthread_detach(hilo_km);

    } else {
        log_error(logger, "Fallo la conexión con Kernel Memory en %s:%s", ip_kernel_memory, puerto_kernel_memory);
        free(memoria_fisica);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    //Iniciamos el servidor para escuchar a las CPUs
    int socket_servidor = iniciar_servidor(NULL, puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor (¿Puerto ocupado?). Cerrando módulo.");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_info(logger, "Memory Stick listo escuchando a las CPUs en el puerto %s", puerto_escucha);     //LOG OBLIGATORIO!

    //Atender CPUs
    atender_clientes_multihilo(socket_servidor, logger, NULL, manejar_cliente_cpu);

    //Limpieza
    free(memoria_fisica);
    log_destroy(logger);
    config_destroy(config);
    return EXIT_SUCCESS;
}