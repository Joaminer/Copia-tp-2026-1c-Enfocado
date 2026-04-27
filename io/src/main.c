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

    kernel_socket = connect_to_server(ip, port);
    if (kernel_socket == -1) {
        log_error(logger, "Failed to connect to Kernel Scheduler at %s:%s", ip, port);
        exit(EXIT_FAILURE);
    }
    
    //Enviamos Handshake identificandonos
    send_op_code(kernel_socket, HANDSHAKE_IO_KERNEL);
    send_message(kernel_socket, io_name); //Enviamos el nombre para que el Kernel nos reconozca
    
    log_info(logger, "## Conectado a Kernel Scheduler");
}

void cleanup_module() {
    log_destroy(logger);
    config_destroy(config);
    if (kernel_socket != -1) close_connection(kernel_socket);
}

void process_sleep() {
    uint32_t pid = recv_uint32(kernel_socket);
    uint32_t sleep_ms = recv_uint32(kernel_socket);

    log_info(logger, "## PID: %u Inicio de IO", pid);
    log_info(logger, "## PID: %u Haciendo sleep por %u milisegundos.", pid, sleep_ms);

    usleep(sleep_ms * 1000); //usleep trabaja con microsegundos tenemos que pasarlo a milisegundos

    log_info(logger, "## PID: %u Fin de IO", pid);
    
    //Avisamos al Kernel que terminamos
    send_op_code(kernel_socket, RESPONSE_OK); 
}

void process_stdin() {
    uint32_t pid = recv_uint32(kernel_socket);
    uint32_t size_to_read = recv_uint32(kernel_socket);

    log_info(logger, "## PID: %u Inicio de IO", pid);
    log_info(logger, "## PID: %u Ingrese %u caracteres:", pid, size_to_read);

    //Usamos calloc para asegurarnos de que la memoria extra este llena de "\0"
    char* input_buffer = calloc(1, size_to_read + 2); //Un +2 para manejar el \n y el truncado

    if (fgets(input_buffer, size_to_read + 2, stdin) != NULL) {
        //Limpiamos el salto de linea del Enter
        input_buffer[strcspn(input_buffer, "\n")] = '\0';
    }

    //Cortamos en size_to_read si se ingreso de mas(Truncamiento)
    input_buffer[size_to_read] = '\0';

    //Enviamos los caracteres leidos al Kernel Scheduler
    send_op_code(kernel_socket, RESPONSE_OK);
    send_message(kernel_socket, input_buffer);

    log_info(logger, "## PID: %u Fin de IO", pid);
    free(input_buffer);
}

void process_stdout() {
    uint32_t pid = recv_uint32(kernel_socket);
    char* content = recv_string(kernel_socket);

    log_info(logger, "## PID: %u Inicio de IO", pid);
    
    log_info(logger, "## PID: %u %s", pid, content);
    
    log_info(logger, "## PID: %u Fin de IO", pid);

    //Avisamos al Kernel que terminamos la escritura
    send_op_code(kernel_socket, RESPONSE_OK);
    free(content);
}


int main(int argc, char* argv[]) {
    
    if (argc < 3) { //Validacion según el documento: ./bin/io [Archivo Config] [Tipo]
        fprintf(stderr, "Uso correcto: %s [PATH_CONFIG] [TIPO_IO]\n", argv[0]);
        fprintf(stderr, "Ejemplo: %s ./config/io.config STDIN\n", argv[0]);
        return EXIT_FAILURE;
    }

    io_name = argv[2]; //Ej: STDIN, STDOUT, SLEEP

    load_config(argv[1]);
    init_logger();
    connect_to_kernel();

    log_info(logger, "Módulo de IO (%s) listo y a la espera de peticiones.", io_name);

    while (1) {
        int op_code_recv = recv_op_code(kernel_socket);

        if (op_code_recv <= 0) {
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
utnso@utnso:~/Documents/tp-2026-1c-Enfocado$ ./testear_todo.sh
========================================
🔨 COMPILANDO MÓDULOS...
========================================
--> Limpiando y compilando utils...
src/utils/protocolo.c: In function ‘buffer_add_access_list’:
src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  394 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/sockets.c:47:29: error: unknown type name ‘t_kernel_info_inicial’
   47 | int iniciar_servidor_kernel(t_kernel_info_inicial *ctx) {
      |                             ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.c: In function ‘atender_clientes_multihilo’:
src/utils/sockets.c:149:13: error: unknown type name ‘t_args_cliente’
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |             ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: error: ‘t_args_cliente’ undeclared (first use in this function)
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |                                                  ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/sockets.c:150:17: error: request for member ‘socket_cliente’ in something not a structure or union
  150 |             args->socket_cliente = socket_cliente;
      |                 ^~
src/utils/sockets.c:151:17: error: request for member ‘logger’ in something not a structure or union
  151 |             args->logger = logger;
      |                 ^~
make: *** [Makefile:28: obj/sockets.o] Error 1
--> Limpiando y compilando kernel_memory...
src/utils/protocolo.c: In function ‘buffer_add_access_list’:
src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  394 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/sockets.c:47:29: error: unknown type name ‘t_kernel_info_inicial’
   47 | int iniciar_servidor_kernel(t_kernel_info_inicial *ctx) {
      |                             ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.c: In function ‘atender_clientes_multihilo’:
src/utils/sockets.c:149:13: error: unknown type name ‘t_args_cliente’
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |             ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: error: ‘t_args_cliente’ undeclared (first use in this function)
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |                                                  ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/sockets.c:150:17: error: request for member ‘socket_cliente’ in something not a structure or union
  150 |             args->socket_cliente = socket_cliente;
      |                 ^~
src/utils/sockets.c:151:17: error: request for member ‘logger’ in something not a structure or union
  151 |             args->logger = logger;
      |                 ^~
make[1]: *** [Makefile:28: obj/sockets.o] Error 1
make: *** [Makefile:61: ../utils/libutils.a] Error 2
--> Limpiando y compilando kernel_scheduler...
src/utils/protocolo.c: In function ‘buffer_add_access_list’:
src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  394 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/sockets.c:47:29: error: unknown type name ‘t_kernel_info_inicial’
   47 | int iniciar_servidor_kernel(t_kernel_info_inicial *ctx) {
      |                             ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.c: In function ‘atender_clientes_multihilo’:
src/utils/sockets.c:149:13: error: unknown type name ‘t_args_cliente’
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |             ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: error: ‘t_args_cliente’ undeclared (first use in this function)
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |                                                  ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/sockets.c:150:17: error: request for member ‘socket_cliente’ in something not a structure or union
  150 |             args->socket_cliente = socket_cliente;
      |                 ^~
src/utils/sockets.c:151:17: error: request for member ‘logger’ in something not a structure or union
  151 |             args->logger = logger;
      |                 ^~
make[1]: *** [Makefile:28: obj/sockets.o] Error 1
make: *** [Makefile:66: ../utils/libutils.a] Error 2
--> Limpiando y compilando memory_stick...
/usr/bin/ld: cannot find -lutils: No such file or directory
collect2: error: ld returned 1 exit status
make: *** [Makefile:22: bin/memory_stick] Error 1
--> Limpiando y compilando swap...
Compilando src/utils/protocolo.c...
gcc -Wall -Wextra -g -I./src -c src/utils/protocolo.c -o obj/protocolo.o
../utils/src/utils/protocolo.c: In function ‘buffer_add_access_list’:
../utils/src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  394 |     for(int i = 0; i < count; i++) {
      |                      ^
../utils/src/utils/protocolo.c: In function ‘buffer_read_access_list’:
../utils/src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
Compilando src/utils/sockets.c...
gcc -Wall -Wextra -g -I./src -c src/utils/sockets.c -o obj/sockets.o
../utils/src/utils/sockets.c:47:29: error: unknown type name ‘t_kernel_info_inicial’
   47 | int iniciar_servidor_kernel(t_kernel_info_inicial *ctx) {
      |                             ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.c: In function ‘atender_clientes_multihilo’:
../utils/src/utils/sockets.c:149:13: error: unknown type name ‘t_args_cliente’
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |             ^~~~~~~~~~~~~~
../utils/src/utils/sockets.c:149:50: error: ‘t_args_cliente’ undeclared (first use in this function)
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |                                                  ^~~~~~~~~~~~~~
../utils/src/utils/sockets.c:149:50: note: each undeclared identifier is reported only once for each function it appears in
../utils/src/utils/sockets.c:150:17: error: request for member ‘socket_cliente’ in something not a structure or union
  150 |             args->socket_cliente = socket_cliente;
      |                 ^~
../utils/src/utils/sockets.c:151:17: error: request for member ‘logger’ in something not a structure or union
  151 |             args->logger = logger;
      |                 ^~
make[1]: *** [Makefile:28: obj/sockets.o] Error 1
/usr/bin/ld: cannot find -lutils: No such file or directory
collect2: error: ld returned 1 exit status
make: *** [Makefile:84: bin/swap] Error 1
--> Limpiando y compilando cpu...
src/main.c: In function ‘main’:
src/main.c:96:33: warning: implicit declaration of function ‘string_split’ [-Wimplicit-function-declaration]
   96 |                 char** tokens = string_split(instruccion_completa, " ");
      |                                 ^~~~~~~~~~~~
src/main.c:96:33: warning: initialization of ‘char **’ from ‘int’ makes pointer from integer without a cast [-Wint-conversion]
src/main.c:112:21: warning: implicit declaration of function ‘send_message’ [-Wimplicit-function-declaration]
  112 |                     send_message(conexion_dispatch, "SLEEP");
      |                     ^~~~~~~~~~~~
src/main.c:117:43: warning: implicit declaration of function ‘get_valor_registro’ [-Wimplicit-function-declaration]
  117 |                     uint32_t dir_logica = get_valor_registro(pcb_actual, tokens[1]);
      |                                           ^~~~~~~~~~~~~~~~~~
src/main.c:149:17: warning: implicit declaration of function ‘string_array_destroy’ [-Wimplicit-function-declaration]
  149 |                 string_array_destroy(tokens);
      |                 ^~~~~~~~~~~~~~~~~~~~
/usr/bin/ld: cannot find -lutils: No such file or directory
collect2: error: ld returned 1 exit status
make: *** [Makefile:13: bin/cpu] Error 1
--> Limpiando y compilando io...
src/utils/protocolo.c: In function ‘buffer_add_access_list’:
src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  394 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/sockets.c:47:29: error: unknown type name ‘t_kernel_info_inicial’
   47 | int iniciar_servidor_kernel(t_kernel_info_inicial *ctx) {
      |                             ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.c: In function ‘atender_clientes_multihilo’:
src/utils/sockets.c:149:13: error: unknown type name ‘t_args_cliente’
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |             ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: error: ‘t_args_cliente’ undeclared (first use in this function)
  149 |             t_args_cliente* args = malloc(sizeof(t_args_cliente));
      |                                                  ^~~~~~~~~~~~~~
src/utils/sockets.c:149:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/sockets.c:150:17: error: request for member ‘socket_cliente’ in something not a structure or union
  150 |             args->socket_cliente = socket_cliente;
      |                 ^~
src/utils/sockets.c:151:17: error: request for member ‘logger’ in something not a structure or union
  151 |             args->logger = logger;
      |                 ^~
make[1]: *** [Makefile:28: obj/sockets.o] Error 1
make: *** [Makefile:61: ../utils/libutils.a] Error 2
✅ ¡Todo compilado con éxito!
========================================
🚀 LEVANTANDO EL SISTEMA...
========================================
⏳ Esperando 2 segundos para que los Kernels escuchen...
⏳ Esperando 2 segundos para que la Memoria atienda...
🎉 ¡Sistema completo levantado y ejecutándose!