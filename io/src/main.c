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
./testear_todo.sh
========================================
🔨 COMPILANDO MÓDULOS...
========================================
--> Limpiando y compilando utils...
In file included from src/utils/protocolo.h:4,
                 from src/utils/protocolo.c:1:
src/utils/sockets.h:20:5: error: unknown type name ‘t_config’
   20 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:42:5: error: unknown type name ‘t_config’
   42 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from src/utils/protocolo.h:5,
                 from src/utils/protocolo.c:1:
src/utils/estructuras.h:79:5: error: unknown type name ‘t_list’
   79 |     t_list* recursos_asignados;// (No se manda a la CPU, solo se usa local)
      |     ^~~~~~
In file included from src/utils/protocolo.c:1:
src/utils/protocolo.h:46:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   46 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list);
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.h:47:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   47 | t_list* buffer_read_access_list(t_buffer* buffer);
      | ^~~~~~
      | va_list
src/utils/protocolo.h:50:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   50 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size);
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.h:51:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   51 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size);
      |                                                                 ^~~~~~
      |                                                                 va_list
src/utils/protocolo.c:385:56: error: unknown type name ‘t_acceso_memoria’
  385 | static void buffer_add_memory_access(t_buffer* buffer, t_acceso_memoria* access) {
      |                                                        ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:390:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  390 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list) {
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.c:400:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  400 | t_list* buffer_read_access_list(t_buffer* buffer) {
      | ^~~~~~
      | va_list
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:402:5: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  402 |     t_list* list = list_create();
      |     ^~~~~~
      |     va_list
src/utils/protocolo.c:402:20: warning: implicit declaration of function ‘list_create’; did you mean ‘log_create’? [-Wimplicit-function-declaration]
  402 |     t_list* list = list_create();
      |                    ^~~~~~~~~~~
      |                    log_create
src/utils/protocolo.c:402:20: warning: initialization of ‘int *’ from ‘int’ makes pointer from integer without a cast [-Wint-conversion]
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c:405:9: error: unknown type name ‘t_acceso_memoria’
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |         ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: error: ‘t_acceso_memoria’ undeclared (first use in this function)
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |                                                  ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/protocolo.c:406:15: error: request for member ‘direccion_fisica’ in something not a structure or union
  406 |         access->direccion_fisica = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:407:15: error: request for member ‘tamanio’ in something not a structure or union
  407 |         access->tamanio = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:408:9: warning: implicit declaration of function ‘list_add’ [-Wimplicit-function-declaration]
  408 |         list_add(list, access);
      |         ^~~~~~~~
src/utils/protocolo.c: At top level:
src/utils/protocolo.c:414:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  414 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size) {
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.c:440:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  440 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size) {
      |                                                                 ^~~~~~
      |                                                                 va_list
make: *** [Makefile:28: obj/protocolo.o] Error 1
--> Limpiando y compilando kernel_memory...
In file included from src/utils/protocolo.h:4,
                 from src/utils/protocolo.c:1:
src/utils/sockets.h:20:5: error: unknown type name ‘t_config’
   20 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:42:5: error: unknown type name ‘t_config’
   42 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from src/utils/protocolo.h:5,
                 from src/utils/protocolo.c:1:
src/utils/estructuras.h:79:5: error: unknown type name ‘t_list’
   79 |     t_list* recursos_asignados;// (No se manda a la CPU, solo se usa local)
      |     ^~~~~~
In file included from src/utils/protocolo.c:1:
src/utils/protocolo.h:46:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   46 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list);
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.h:47:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   47 | t_list* buffer_read_access_list(t_buffer* buffer);
      | ^~~~~~
      | va_list
src/utils/protocolo.h:50:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   50 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size);
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.h:51:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   51 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size);
      |                                                                 ^~~~~~
      |                                                                 va_list
src/utils/protocolo.c:385:56: error: unknown type name ‘t_acceso_memoria’
  385 | static void buffer_add_memory_access(t_buffer* buffer, t_acceso_memoria* access) {
      |                                                        ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:390:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  390 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list) {
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.c:400:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  400 | t_list* buffer_read_access_list(t_buffer* buffer) {
      | ^~~~~~
      | va_list
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:402:5: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  402 |     t_list* list = list_create();
      |     ^~~~~~
      |     va_list
src/utils/protocolo.c:402:20: warning: implicit declaration of function ‘list_create’; did you mean ‘log_create’? [-Wimplicit-function-declaration]
  402 |     t_list* list = list_create();
      |                    ^~~~~~~~~~~
      |                    log_create
src/utils/protocolo.c:402:20: warning: initialization of ‘int *’ from ‘int’ makes pointer from integer without a cast [-Wint-conversion]
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c:405:9: error: unknown type name ‘t_acceso_memoria’
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |         ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: error: ‘t_acceso_memoria’ undeclared (first use in this function)
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |                                                  ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/protocolo.c:406:15: error: request for member ‘direccion_fisica’ in something not a structure or union
  406 |         access->direccion_fisica = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:407:15: error: request for member ‘tamanio’ in something not a structure or union
  407 |         access->tamanio = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:408:9: warning: implicit declaration of function ‘list_add’ [-Wimplicit-function-declaration]
  408 |         list_add(list, access);
      |         ^~~~~~~~
src/utils/protocolo.c: At top level:
src/utils/protocolo.c:414:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  414 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size) {
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.c:440:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  440 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size) {
      |                                                                 ^~~~~~
      |                                                                 va_list
make[1]: *** [Makefile:28: obj/protocolo.o] Error 1
make: *** [Makefile:61: ../utils/libutils.a] Error 2
--> Limpiando y compilando kernel_scheduler...
In file included from src/utils/protocolo.h:4,
                 from src/utils/protocolo.c:1:
src/utils/sockets.h:20:5: error: unknown type name ‘t_config’
   20 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:42:5: error: unknown type name ‘t_config’
   42 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from src/utils/protocolo.h:5,
                 from src/utils/protocolo.c:1:
src/utils/estructuras.h:79:5: error: unknown type name ‘t_list’
   79 |     t_list* recursos_asignados;// (No se manda a la CPU, solo se usa local)
      |     ^~~~~~
In file included from src/utils/protocolo.c:1:
src/utils/protocolo.h:46:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   46 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list);
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.h:47:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   47 | t_list* buffer_read_access_list(t_buffer* buffer);
      | ^~~~~~
      | va_list
src/utils/protocolo.h:50:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   50 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size);
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.h:51:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   51 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size);
      |                                                                 ^~~~~~
      |                                                                 va_list
src/utils/protocolo.c:385:56: error: unknown type name ‘t_acceso_memoria’
  385 | static void buffer_add_memory_access(t_buffer* buffer, t_acceso_memoria* access) {
      |                                                        ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:390:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  390 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list) {
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.c:400:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  400 | t_list* buffer_read_access_list(t_buffer* buffer) {
      | ^~~~~~
      | va_list
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:402:5: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  402 |     t_list* list = list_create();
      |     ^~~~~~
      |     va_list
src/utils/protocolo.c:402:20: warning: implicit declaration of function ‘list_create’; did you mean ‘log_create’? [-Wimplicit-function-declaration]
  402 |     t_list* list = list_create();
      |                    ^~~~~~~~~~~
      |                    log_create
src/utils/protocolo.c:402:20: warning: initialization of ‘int *’ from ‘int’ makes pointer from integer without a cast [-Wint-conversion]
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c:405:9: error: unknown type name ‘t_acceso_memoria’
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |         ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: error: ‘t_acceso_memoria’ undeclared (first use in this function)
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |                                                  ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/protocolo.c:406:15: error: request for member ‘direccion_fisica’ in something not a structure or union
  406 |         access->direccion_fisica = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:407:15: error: request for member ‘tamanio’ in something not a structure or union
  407 |         access->tamanio = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:408:9: warning: implicit declaration of function ‘list_add’ [-Wimplicit-function-declaration]
  408 |         list_add(list, access);
      |         ^~~~~~~~
src/utils/protocolo.c: At top level:
src/utils/protocolo.c:414:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  414 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size) {
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.c:440:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  440 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size) {
      |                                                                 ^~~~~~
      |                                                                 va_list
make[1]: *** [Makefile:28: obj/protocolo.o] Error 1
make: *** [Makefile:66: ../utils/libutils.a] Error 2
--> Limpiando y compilando memory_stick...
/usr/bin/ld: cannot find -lutils: No such file or directory
^Cmake: *** Deleting file 'bin/memory_stick'
make: *** wait: No child processes.  Stop.
make: *** Waiting for unfinished jobs....
make: *** wait: No child processes.  Stop.
--> Limpiando y compilando swap...
Compilando src/utils/protocolo.c...
gcc -Wall -Wextra -g -I./src -c src/utils/protocolo.c -o obj/protocolo.o
In file included from ../utils/src/utils/protocolo.h:4,
                 from ../utils/src/utils/protocolo.c:1:
../utils/src/utils/sockets.h:20:5: error: unknown type name ‘t_config’
   20 |     t_config *config;
      |     ^~~~~~~~
../utils/src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:42:5: error: unknown type name ‘t_config’
   42 |     t_config *config;
      |     ^~~~~~~~
../utils/src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from ../utils/src/utils/protocolo.h:5,
                 from ../utils/src/utils/protocolo.c:1:
../utils/src/utils/estructuras.h:79:5: error: unknown type name ‘t_list’
   79 |     t_list* recursos_asignados;// (No se manda a la CPU, solo se usa local)
      |     ^~~~~~
In file included from ../utils/src/utils/protocolo.c:1:
../utils/src/utils/protocolo.h:46:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   46 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list);
      |                                               ^~~~~~
      |                                               va_list
../utils/src/utils/protocolo.h:47:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   47 | t_list* buffer_read_access_list(t_buffer* buffer);
      | ^~~~~~
      | va_list
../utils/src/utils/protocolo.h:50:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   50 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size);
      |                                                                ^~~~~~
      |                                                                va_list
../utils/src/utils/protocolo.h:51:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   51 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size);
      |                                                                 ^~~~~~
      |                                                                 va_list
../utils/src/utils/protocolo.c:385:56: error: unknown type name ‘t_acceso_memoria’
  385 | static void buffer_add_memory_access(t_buffer* buffer, t_acceso_memoria* access) {
      |                                                        ^~~~~~~~~~~~~~~~
../utils/src/utils/protocolo.c:390:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  390 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list) {
      |                                               ^~~~~~
      |                                               va_list
../utils/src/utils/protocolo.c:400:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  400 | t_list* buffer_read_access_list(t_buffer* buffer) {
      | ^~~~~~
      | va_list
../utils/src/utils/protocolo.c: In function ‘buffer_read_access_list’:
../utils/src/utils/protocolo.c:402:5: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  402 |     t_list* list = list_create();
      |     ^~~~~~
      |     va_list
../utils/src/utils/protocolo.c:402:20: warning: implicit declaration of function ‘list_create’; did you mean ‘log_create’? [-Wimplicit-function-declaration]
  402 |     t_list* list = list_create();
      |                    ^~~~~~~~~~~
      |                    log_create
../utils/src/utils/protocolo.c:402:20: warning: initialization of ‘int *’ from ‘int’ makes pointer from integer without a cast [-Wint-conversion]
../utils/src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
../utils/src/utils/protocolo.c:405:9: error: unknown type name ‘t_acceso_memoria’
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |         ^~~~~~~~~~~~~~~~
../utils/src/utils/protocolo.c:405:50: error: ‘t_acceso_memoria’ undeclared (first use in this function)
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |                                                  ^~~~~~~~~~~~~~~~
../utils/src/utils/protocolo.c:405:50: note: each undeclared identifier is reported only once for each function it appears in
../utils/src/utils/protocolo.c:406:15: error: request for member ‘direccion_fisica’ in something not a structure or union
  406 |         access->direccion_fisica = buffer_read_uint32(buffer);
      |               ^~
../utils/src/utils/protocolo.c:407:15: error: request for member ‘tamanio’ in something not a structure or union
  407 |         access->tamanio = buffer_read_uint32(buffer);
      |               ^~
../utils/src/utils/protocolo.c:408:9: warning: implicit declaration of function ‘list_add’ [-Wimplicit-function-declaration]
  408 |         list_add(list, access);
      |         ^~~~~~~~
../utils/src/utils/protocolo.c: At top level:
../utils/src/utils/protocolo.c:414:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  414 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size) {
      |                                                                ^~~~~~
      |                                                                va_list
../utils/src/utils/protocolo.c:440:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  440 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size) {
      |                                                                 ^~~~~~
      |                                                                 va_list
make[1]: *** [Makefile:28: obj/protocolo.o] Error 1
In file included from src/main.c:1:
../utils/src/utils/sockets.h:20:5: error: unknown type name ‘t_config’
   20 |     t_config *config;
      |     ^~~~~~~~
../utils/src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:42:5: error: unknown type name ‘t_config’
   42 |     t_config *config;
      |     ^~~~~~~~
../utils/src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
make: *** [Makefile:90: obj/main.o] Error 1
--> Limpiando y compilando cpu...
In file included from src/main.c:8:
../utils/src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
../utils/src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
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
make: *** [Makefile:18: src/main.o] Error 1
--> Limpiando y compilando io...
In file included from src/utils/protocolo.h:4,
                 from src/utils/protocolo.c:1:
src/utils/sockets.h:20:5: error: unknown type name ‘t_config’
   20 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:24:5: error: unknown type name ‘t_informacion_planificador’
   24 |     t_informacion_planificador *info_planificacion;
      |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:42:5: error: unknown type name ‘t_config’
   42 |     t_config *config;
      |     ^~~~~~~~
src/utils/sockets.h:47:3: error: conflicting types for ‘t_kernel_info_inicial’; have ‘struct <anonymous>’
   47 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:25:3: note: previous declaration of ‘t_kernel_info_inicial’ with type ‘t_kernel_info_inicial’
   25 | } t_kernel_info_inicial;
      |   ^~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:59:2: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
   59 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
src/utils/sockets.h:37:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
   37 | }t_informacion_planificador;
      |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from src/utils/protocolo.h:5,
                 from src/utils/protocolo.c:1:
src/utils/estructuras.h:79:5: error: unknown type name ‘t_list’
   79 |     t_list* recursos_asignados;// (No se manda a la CPU, solo se usa local)
      |     ^~~~~~
In file included from src/utils/protocolo.c:1:
src/utils/protocolo.h:46:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   46 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list);
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.h:47:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   47 | t_list* buffer_read_access_list(t_buffer* buffer);
      | ^~~~~~
      | va_list
src/utils/protocolo.h:50:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   50 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size);
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.h:51:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
   51 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size);
      |                                                                 ^~~~~~
      |                                                                 va_list
src/utils/protocolo.c:385:56: error: unknown type name ‘t_acceso_memoria’
  385 | static void buffer_add_memory_access(t_buffer* buffer, t_acceso_memoria* access) {
      |                                                        ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:390:47: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  390 | void buffer_add_access_list(t_buffer* buffer, t_list* access_list) {
      |                                               ^~~~~~
      |                                               va_list
src/utils/protocolo.c:400:1: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  400 | t_list* buffer_read_access_list(t_buffer* buffer) {
      | ^~~~~~
      | va_list
src/utils/protocolo.c: In function ‘buffer_read_access_list’:
src/utils/protocolo.c:402:5: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  402 |     t_list* list = list_create();
      |     ^~~~~~
      |     va_list
src/utils/protocolo.c:402:20: warning: implicit declaration of function ‘list_create’; did you mean ‘log_create’? [-Wimplicit-function-declaration]
  402 |     t_list* list = list_create();
      |                    ^~~~~~~~~~~
      |                    log_create
src/utils/protocolo.c:402:20: warning: initialization of ‘int *’ from ‘int’ makes pointer from integer without a cast [-Wint-conversion]
src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
  404 |     for(int i = 0; i < count; i++) {
      |                      ^
src/utils/protocolo.c:405:9: error: unknown type name ‘t_acceso_memoria’
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |         ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: error: ‘t_acceso_memoria’ undeclared (first use in this function)
  405 |         t_acceso_memoria* access = malloc(sizeof(t_acceso_memoria));
      |                                                  ^~~~~~~~~~~~~~~~
src/utils/protocolo.c:405:50: note: each undeclared identifier is reported only once for each function it appears in
src/utils/protocolo.c:406:15: error: request for member ‘direccion_fisica’ in something not a structure or union
  406 |         access->direccion_fisica = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:407:15: error: request for member ‘tamanio’ in something not a structure or union
  407 |         access->tamanio = buffer_read_uint32(buffer);
      |               ^~
src/utils/protocolo.c:408:9: warning: implicit declaration of function ‘list_add’ [-Wimplicit-function-declaration]
  408 |         list_add(list, access);
      |         ^~~~~~~~
src/utils/protocolo.c: At top level:
src/utils/protocolo.c:414:64: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  414 | void send_memory_read_request(int memory_socket, uint32_t pid, t_list* accesses, uint32_t total_size) {
      |                                                                ^~~~~~
      |                                                                va_list
src/utils/protocolo.c:440:65: error: unknown type name ‘t_list’; did you mean ‘va_list’?
  440 | void send_memory_write_request(int memory_socket, uint32_t pid, t_list* accesses, void* data, uint32_t total_size) {
      |                                                                 ^~~~~~
      |                                                                 va_list
make[1]: *** [Makefile:28: obj/protocolo.o] Error 1
make: *** [Makefile:61: ../utils/libutils.a] Error 2
✅ ¡Todo compilado con éxito!
========================================
🚀 LEVANTANDO EL SISTEMA...
========================================
⏳ Esperando 2 segundos para que los Kernels escuchen...
⏳ Esperando 2 segundos para que la Memoria atienda...
🎉 ¡Sistema completo levantado y ejecutándose!