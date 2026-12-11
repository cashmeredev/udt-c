#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>
#include "../include/udt.h"

#define HOST "127.0.0.1"
#define PORT "9000"
#define BUFFER_SIZE 10240

int main(int argc, char *argv[])
{

  conn_t conn;
  int err;
  struct addrinfo hints, *result;

  udt_startup();

  /* get address info */
  memset(&hints, 0, sizeof(hints));
  hints.ai_flags = AI_PASSIVE;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  /*hints.ai_socktype = SOCK_STREAM;*/

  if ((err = getaddrinfo(NULL, PORT, &hints, &result)) != 0) {
    fprintf(stderr, "Error: %s\n", gai_strerror(err));
    exit(err);
  }

  /* create a socket */
  if (!udt_socket(&conn, result -> ai_family, result -> ai_socktype, result -> ai_protocol)) {
    fprintf(stderr, "Could not create socket\n");
    return 1;
  }

  /* connect to server */
  if (udt_connect(&conn, result -> ai_addr, result -> ai_addrlen) == -1) {
    fprintf(stderr, "Could not connect to socket\n");
    return 1;
  } else {
    fprintf(stdout, "Connected\n");
  }

  freeaddrinfo(result);

  /* send file */
  int filefd = open("assets/sendfile", O_RDONLY);
  if (filefd < -1) return 2;
  if (udt_sendfile(&conn, filefd, 0, 10, 0) < 0) return 1;
  close(filefd);

  /* send, recv */
  size_t size;
  char *line;
  udt_send(&conn, "\tClient wants to talk", 22, 0);
  while (1) {
    printf("\t\n>> ");
    size = 0;
    size = getline(&line, &size, stdin);
    if (size == 1) break;
    *(line + size - 1) = '\0';
    udt_send(&conn, line, size, 0);
    free(line);
  }

  printf("Disconnected\n");

  /* close the connection */
  udt_close(&conn);
  return 0;
}
