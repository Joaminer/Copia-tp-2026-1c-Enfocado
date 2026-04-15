#include <utils/hello.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>

int crear_cliente(char *ip, char *puerto)
{
  struct addrinfo hints, *server_info;
  int err;

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  err = getaddrinfo(ip, puerto, &hints, &server_info);
  if (err != 0)
  {
    printf("getaddrinfo: %s\n", gai_strerror(err));
    return -1;
  }

  int fd = socket(server_info->ai_family,
                  server_info->ai_socktype,
                  server_info->ai_protocol);

  if (fd == -1)
  {
    perror("socket");
    freeaddrinfo(server_info);
    return -1;
  }

  if (connect(fd, server_info->ai_addr, server_info->ai_addrlen) == -1)
  {
    perror("connect");
    close(fd);
    freeaddrinfo(server_info);
    return -1;
  }

  freeaddrinfo(server_info);

  return fd;
}

int main(int argc, char *argv[])
{

  char *ip = "127.0.0.1";
  char *puerto = "9098";

  int socket_conexion = crear_cliente(ip, puerto);

  int opcion;

  printf("Elegí opción: ");
  scanf("%d", &opcion);

  send(socket_conexion, &opcion, sizeof(int), 0);
  return 0;
}
