#include "sockets.h"

int iniciar_servidor(char* ip, char* puerto, t_log* logger) {
    int socket_servidor;
    struct addrinfo hints, *servinfo;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    getaddrinfo(ip, puerto, &hints, &servinfo);

    socket_servidor = socket(servinfo->ai_family, servinfo->ai_socktype, servinfo->ai_protocol);

    int yes = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    if (bind(socket_servidor, servinfo->ai_addr, servinfo->ai_addrlen) == -1) {
        log_error(logger, "Error al intentar hacer bind en el puerto %s", puerto);
        freeaddrinfo(servinfo);
        return -1;
    }

    listen(socket_servidor, SOMAXCONN);

    log_info(logger, "Servidor levantado correctamente en el puerto %s", puerto);

    freeaddrinfo(servinfo);

    return socket_servidor;
}

int esperar_cliente(int socket_servidor, t_log* logger) {
    int socket_cliente = accept(socket_servidor, NULL, NULL);

    if (socket_cliente != -1) {
        log_info(logger, "¡Se conectó un nuevo cliente! (FD: %d)", socket_cliente);
    } else {
        log_error(logger, "Error al aceptar una nueva conexión de cliente");
    }

    return socket_cliente;
}

int crear_conexion(char* ip, char* puerto) {
    struct addrinfo hints, *servinfo;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    getaddrinfo(ip, puerto, &hints, &servinfo);

    int socket_cliente = socket(servinfo->ai_family, servinfo->ai_socktype, servinfo->ai_protocol);

    if (connect(socket_cliente, servinfo->ai_addr, servinfo->ai_addrlen) == -1)
    {
        freeaddrinfo(servinfo);
        return -1;
    }

    freeaddrinfo(servinfo);
    return socket_cliente;
}

void liberar_conexion(int socket_cliente) {
    close(socket_cliente);
}

void atender_clientes_multihilo(int socket_servidor, t_log* logger, void* ctx, void* (*handler_cliente)(void*)) {
    while (1) {
        int socket_cliente = esperar_cliente(socket_servidor, logger);

        if (socket_cliente != -1) {
            t_args_cliente* args = malloc(sizeof(t_args_cliente));
            args->socket_cliente = socket_cliente;
            args->logger = logger;
            args->ctx = ctx;

            pthread_t hilo_cliente;
            pthread_create(&hilo_cliente, NULL, handler_cliente, (void*) args);
            pthread_detach(hilo_cliente);
        }
    }
}
