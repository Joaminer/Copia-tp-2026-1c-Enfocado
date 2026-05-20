#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets.h>
#include <utils/protocolo.h>

//Variables globales
t_log* logger;
t_config* config;
int kernel_socket;
char* io_name; 

//Cargamos la Config
void load_config(char* path) {
    config = config_create(path);
    if (config == NULL) {
        perror("Error: Error al abrir el archivo config.");
        exit(EXIT_FAILURE);
    }
}

void init_logger() {
    char* log_level_str = config_get_string_value(config, "LOG_LEVEL");
    t_log_level level = log_level_from_string(log_level_str);
    
    //Nombramos el archivo de log segun la interfaz (ej: STDIN.log)
    char log_filename[64];
    snprintf(log_filename, sizeof(log_filename), "%s.log", io_name);
    
    logger = log_create(log_filename, io_name, 1, level);
}

void connect_to_kernel() {
    char* ip = config_get_string_value(config, "IP_KERNEL");
    char* port = config_get_string_value(config, "PUERTO_KERNEL");

    kernel_socket = crear_conexion(ip, port);
    if (kernel_socket == -1) {
        log_error(logger, "Failed to connect to Kernel Scheduler at %s:%s", ip, port);
        exit(EXIT_FAILURE);
    }
    
    //Enviamos Handshake identificandonos
    enviar_codigo_operacion(kernel_socket, HANDSHAKE_IO_KERNEL);
    send_message(kernel_socket, io_name); //Enviamos el nombre para que el Kernel nos reconozca
    
    log_info(logger, "## Conectado a Kernel Scheduler");
}

void cleanup_module() {
    log_destroy(logger);
    config_destroy(config);
    if (kernel_socket != -1) liberar_conexion(kernel_socket);
}

void process_sleep() {
    uint32_t pid = recv_uint32(kernel_socket);
    uint32_t sleep_ms = recv_uint32(kernel_socket);

    log_info(logger, "## PID: %u Inicio de IO", pid);
    log_info(logger, "## PID: %u Haciendo sleep por %u milisegundos.", pid, sleep_ms);

    usleep(sleep_ms * 1000); //usleep trabaja con microsegundos tenemos que pasarlo a milisegundos

    log_info(logger, "## PID: %u Fin de IO", pid);
    
    //Avisamos al Kernel que terminamos
    enviar_codigo_operacion(kernel_socket, IO_FIN_OK); 
    send(kernel_socket, &pid, sizeof(uint32_t), 0);
}

void process_stdin() {
    uint32_t pid = recv_uint32(kernel_socket);
    uint32_t size_to_read = recv_uint32(kernel_socket);

    log_info(logger, "## PID: %u Inicio de IO", pid);
    log_info(logger, "## PID: %u Ingrese %u caracteres:", pid, size_to_read);

    char* input_buffer = calloc(1, size_to_read + 2); 

    if (fgets(input_buffer, size_to_read + 2, stdin) != NULL) {
        input_buffer[strcspn(input_buffer, "\n")] = '\0';
    }
    input_buffer[size_to_read] = '\0';

    
    // Solo mandamos el OpCode y el string puro (sin PID y sin el OpCode extra de send_message)
    // porque el Scheduler espera exactamente eso.
    enviar_codigo_operacion(kernel_socket, RESPUESTA_OK);
    
    // Armamos manualmente lo que espera recv_string: [TAMAÑO] + [CARACTERES]
    uint32_t length = strlen(input_buffer) + 1; // +1 para el \0
    send(kernel_socket, &length, sizeof(uint32_t), 0);
    send(kernel_socket, input_buffer, length, 0);

    log_info(logger, "## PID: %u Fin de IO", pid);
    free(input_buffer);
}

void process_stdout() {
    uint32_t pid = recv_uint32(kernel_socket);
    
    // El Scheduler usó send_message(), lo cual inyectó un OpCode (MENSAJE) extra en el buffer.
    // Tenemos que "drenarlo" o sacarlo del tubo antes de intentar leer el string real.
    recibir_operacion(kernel_socket); 

    char* content = recv_string(kernel_socket);

    log_info(logger, "## PID: %u Inicio de IO", pid);
    log_info(logger, "## PID: %u %s", pid, content);
    log_info(logger, "## PID: %u Fin de IO", pid);

    // El Scheduler NO hace recv(&pid) para STDOUT en handle_io_stdout, 
    // solo espera el OpCode de confirmación. Si mandamos el PID, corrompemos el socket.
    enviar_codigo_operacion(kernel_socket, RESPUESTA_OK);
    
    free(content);
}


int main(int argc, char* argv[]) {
    
    if (argc < 3) { //Validacion : ./bin/io [Archivo Config] [Tipo]
        fprintf(stderr, "Uso correcto: %s [PATH_CONFIG] [TIPO_IO]\n", argv[0]);
        fprintf(stderr, "Ejemplo: %s ./config/io.config STDIN\n", argv[0]);
        return EXIT_FAILURE;
    }

    io_name = argv[2]; //STDIN, STDOUT, SLEEP

    load_config(argv[1]);
    init_logger();
    connect_to_kernel();

    log_info(logger, "Módulo de IO (%s) listo y a la espera de peticiones.", io_name);

    while (1) {
        int op_code_recv = recibir_operacion(kernel_socket);

        if (op_code_recv == -1) {
            log_error(logger, "Desconexión inesperada del Kernel Scheduler. Cerrando módulo...");
            break;
        }

        //Delegamos según el tipo de interfaz
        if (strcmp(io_name, "SLEEP") == 0) {
            process_sleep();
        } 
        else if (strcmp(io_name, "STDIN") == 0) {
            process_stdin();
        } 
        else if (strcmp(io_name, "STDOUT") == 0) {
            process_stdout();
        } 
        else {
            log_error(logger, "Tipo de IO desconocido o no implementado: %s", io_name);
            break;
        }
    }

    cleanup_module();
    return EXIT_SUCCESS;
}
