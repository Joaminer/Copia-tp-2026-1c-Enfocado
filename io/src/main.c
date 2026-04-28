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
    enviar_codigo_operacion(kernel_socket, RESPUESTA_OK); 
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
    enviar_codigo_operacion(kernel_socket, RESPUESTA_OK);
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
    enviar_codigo_operacion(kernel_socket, RESPUESTA_OK);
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
        int op_code_recv = recibir_operacion(kernel_socket);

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
// // utnso@utnso:~/Documents/tp-2026-1c-Enfocado$ ./testear_todo.sh
// ========================================
// 🔨 COMPILANDO MÓDULOS...
// ========================================
// --> Limpiando y compilando utils...
// src/utils/protocolo.c: In function ‘buffer_add_access_list’:
// src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   394 |     for(int i = 0; i < count; i++) {
//       |                      ^
// src/utils/protocolo.c: In function ‘buffer_read_access_list’:
// src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   404 |     for(int i = 0; i < count; i++) {
//       |                      ^
// --> Limpiando y compilando kernel_memory...
// src/utils/protocolo.c: In function ‘buffer_add_access_list’:
// src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   394 |     for(int i = 0; i < count; i++) {
//       |                      ^
// src/utils/protocolo.c: In function ‘buffer_read_access_list’:
// src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   404 |     for(int i = 0; i < count; i++) {
//       |                      ^
// src/main.c: In function ‘manejar_cliente_memoria’:
// src/main.c:59:26: error: redeclaration of ‘pid’ with no linkage
//    59 |                 uint32_t pid;
//       |                          ^~~
// src/main.c:45:26: note: previous declaration of ‘pid’ with type ‘uint32_t’ {aka ‘unsigned int’}
//    45 |                 uint32_t pid;
//       |                          ^~~
// src/main.c:77:26: error: redeclaration of ‘pid’ with no linkage
//    77 |                 uint32_t pid;
//       |                          ^~~
// src/main.c:59:26: note: previous declaration of ‘pid’ with type ‘uint32_t’ {aka ‘unsigned int’}
//    59 |                 uint32_t pid;
//       |                          ^~~
// src/main.c:86:26: error: redeclaration of ‘pid’ with no linkage
//    86 |                 uint32_t pid;
//       |                          ^~~
// src/main.c:77:26: note: previous declaration of ‘pid’ with type ‘uint32_t’ {aka ‘unsigned int’}
//    77 |                 uint32_t pid;
//       |                          ^~~
// make: *** [Makefile:57: obj/main.o] Error 1
// --> Limpiando y compilando kernel_scheduler...
// src/utils/protocolo.c: In function ‘buffer_add_access_list’:
// src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   394 |     for(int i = 0; i < count; i++) {
//       |                      ^
// src/utils/protocolo.c: In function ‘buffer_read_access_list’:
// src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   404 |     for(int i = 0; i < count; i++) {
//       |                      ^
// In file included from src/main.c:1:
// src/../include/operaciones.h:16:5: error: unknown type name ‘t_informacion_planificador’
//    16 |     t_informacion_planificador *info_planificacion;
//       |     ^~~~~~~~~~~~~~~~~~~~~~~~~~
// src/../include/operaciones.h:28:5: error: unknown type name ‘sem_t’
//    28 |     sem_t sem_multiprogramacion;
//       |     ^~~~~
// src/../include/operaciones.h:41:5: error: unknown type name ‘sem_t’
//    41 |     sem_t sem_cpu_libre; // <-- NUEVO: Para saber si la CPU está trabajando
//       |     ^~~~~
// src/../include/operaciones.h:54:5: error: unknown type name ‘sem_t’
//    54 |     sem_t sem_procesos_new;       // Avisa que hay procesos esperando en NEW
//       |     ^~~~~
// src/../include/operaciones.h:55:5: error: unknown type name ‘sem_t’
//    55 |     sem_t sem_procesos_ready;     // Avisa al Corto Plazo que hay trabajo
//       |     ^~~~~
// src/../include/operaciones.h:56:5: error: unknown type name ‘sem_t’
//    56 |     sem_t sem_multiprogramacion;  // Controla el grado de multiprogramación
//       |     ^~~~~
// src/../include/operaciones.h:57:3: error: conflicting types for ‘t_informacion_planificador’; have ‘struct <anonymous>’
//    57 | } t_informacion_planificador;
//       |   ^~~~~~~~~~~~~~~~~~~~~~~~~~
// src/../include/operaciones.h:29:2: note: previous declaration of ‘t_informacion_planificador’ with type ‘t_informacion_planificador’
//    29 | }t_informacion_planificador;
//       |  ^~~~~~~~~~~~~~~~~~~~~~~~~~
// src/main.c: In function ‘main’:
// src/main.c:9:20: warning: implicit declaration of function ‘iniciar_servidor_kernel’; did you mean ‘iniciar_servidor’? [-Wimplicit-function-declaration]
//     9 |     int servidor = iniciar_servidor_kernel(ctx);
//       |                    ^~~~~~~~~~~~~~~~~~~~~~~
//       |                    iniciar_servidor
// src/main.c:21:52: error: ‘planificador_largo_plazo’ undeclared (first use in this function)
//    21 |     pthread_create(&hilo_planificador_largo, NULL, planificador_largo_plazo, ctx->info_planificacion);
//       |                                                    ^~~~~~~~~~~~~~~~~~~~~~~~
// src/main.c:21:52: note: each undeclared identifier is reported only once for each function it appears in
// src/main.c:25:52: error: ‘planificador_corto_plazo’ undeclared (first use in this function)
//    25 |     pthread_create(&hilo_planificador_corto, NULL, planificador_corto_plazo, ctx->info_planificacion);
//       |                                                    ^~~~~~~~~~~~~~~~~~~~~~~~
// src/main.c:31:5: error: too few arguments to function ‘pthread_join’
//    31 |     pthread_join(hilo_planificador_corto);
//       |     ^~~~~~~~~~~~
// In file included from ../utils/src/utils/sockets.h:6,
//                  from ../utils/src/utils/protocolo.h:4,
//                  from src/../include/operaciones.h:4,
//                  from src/main.c:1:
// /usr/include/pthread.h:219:12: note: declared here
//   219 | extern int pthread_join (pthread_t __th, void **__thread_return);
//       |            ^~~~~~~~~~~~
// src/main.c:32:5: error: too few arguments to function ‘pthread_join’
//    32 |     pthread_join(hilo_planificador_largo);
//       |     ^~~~~~~~~~~~
// In file included from ../utils/src/utils/sockets.h:6,
//                  from ../utils/src/utils/protocolo.h:4,
//                  from src/../include/operaciones.h:4,
//                  from src/main.c:1:
// /usr/include/pthread.h:219:12: note: declared here
//   219 | extern int pthread_join (pthread_t __th, void **__thread_return);
//       |            ^~~~~~~~~~~~
// make: *** [Makefile:62: obj/main.o] Error 1
// --> Limpiando y compilando memory_stick...
// --> Limpiando y compilando swap...
// Compilando src/utils/protocolo.c...
// gcc -Wall -Wextra -g -I./src -c src/utils/protocolo.c -o obj/protocolo.o
// ../utils/src/utils/protocolo.c: In function ‘buffer_add_access_list’:
// ../utils/src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   394 |     for(int i = 0; i < count; i++) {
//       |                      ^
// ../utils/src/utils/protocolo.c: In function ‘buffer_read_access_list’:
// ../utils/src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   404 |     for(int i = 0; i < count; i++) {
//       |                      ^
// Compilando src/utils/sockets.c...
// gcc -Wall -Wextra -g -I./src -c src/utils/sockets.c -o obj/sockets.o
// Empaquetando la biblioteca libutils.a...
// ar rcs libutils.a obj/protocolo.o obj/sockets.o
// ¡utils compilado con éxito!
// --> Limpiando y compilando cpu...
// /usr/bin/ld: src/main.o: in function `main':
// /home/utnso/Documents/tp-2026-1c-Enfocado/cpu/src/main.c:119: undefined reference to `send_message'
// /usr/bin/ld: /home/utnso/Documents/tp-2026-1c-Enfocado/cpu/src/main.c:133: undefined reference to `send_message'
// collect2: error: ld returned 1 exit status
// make: *** [Makefile:13: bin/cpu] Error 1
// --> Limpiando y compilando io...
// src/utils/protocolo.c: In function ‘buffer_add_access_list’:
// src/utils/protocolo.c:394:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   394 |     for(int i = 0; i < count; i++) {
//       |                      ^
// src/utils/protocolo.c: In function ‘buffer_read_access_list’:
// src/utils/protocolo.c:404:22: warning: comparison of integer expressions of different signedness: ‘int’ and ‘uint32_t’ {aka ‘unsigned int’} [-Wsign-compare]
//   404 |     for(int i = 0; i < count; i++) {
//       |                      ^
// src/main.c: In function ‘connect_to_kernel’:
// src/main.c:40:21: warning: implicit declaration of function ‘connect_to_server’; did you mean ‘connect_to_kernel’? [-Wimplicit-function-declaration]
//    40 |     kernel_socket = connect_to_server(ip, port);
//       |                     ^~~~~~~~~~~~~~~~~
//       |                     connect_to_kernel
// src/main.c:47:5: warning: implicit declaration of function ‘send_op_code’ [-Wimplicit-function-declaration]
//    47 |     send_op_code(kernel_socket, HANDSHAKE_IO_KERNEL);
//       |     ^~~~~~~~~~~~
// src/main.c: In function ‘cleanup_module’:
// src/main.c:56:30: warning: implicit declaration of function ‘close_connection’ [-Wimplicit-function-declaration]
//    56 |     if (kernel_socket != -1) close_connection(kernel_socket);
//       |                              ^~~~~~~~~~~~~~~~
// src/main.c: In function ‘process_sleep’:
// src/main.c:71:33: error: ‘RESPONSE_OK’ undeclared (first use in this function); did you mean ‘RESPUESTA_OK’?
//    71 |     send_op_code(kernel_socket, RESPONSE_OK);
//       |                                 ^~~~~~~~~~~
//       |                                 RESPUESTA_OK
// src/main.c:71:33: note: each undeclared identifier is reported only once for each function it appears in
// src/main.c: In function ‘process_stdin’:
// src/main.c:93:33: error: ‘RESPONSE_OK’ undeclared (first use in this function); did you mean ‘RESPUESTA_OK’?
//    93 |     send_op_code(kernel_socket, RESPONSE_OK);
//       |                                 ^~~~~~~~~~~
//       |                                 RESPUESTA_OK
// src/main.c: In function ‘process_stdout’:
// src/main.c:111:33: error: ‘RESPONSE_OK’ undeclared (first use in this function); did you mean ‘RESPUESTA_OK’?
//   111 |     send_op_code(kernel_socket, RESPONSE_OK);
//       |                                 ^~~~~~~~~~~
//       |                                 RESPUESTA_OK
// src/main.c: In function ‘main’:
// src/main.c:133:28: warning: implicit declaration of function ‘recv_op_code’ [-Wimplicit-function-declaration]
//   133 |         int op_code_recv = recv_op_code(kernel_socket);
//       |                            ^~~~~~~~~~~~
// make: *** [Makefile:57: obj/main.o] Error 1
// ✅ ¡Todo compilado con éxito!
// ========================================
// 🚀 LEVANTANDO EL SISTEMA...
// ========================================
// ⏳ Esperando 2 segundos para que los Kernels escuchen...
// ⏳ Esperando 2 segundos para que la Memoria atienda...
// 🎉 ¡Sistema completo levantado y ejecutándose!