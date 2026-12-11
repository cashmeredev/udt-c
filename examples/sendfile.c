#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>

#include "../include/udt.h"

#define BACKLOG     5
#define HOST        "127.0.0.1"
#define PORT        "6969"
#define BUFFER_SIZE 10240
#define FILE_SIZE   (250LL * 1024 * 1024)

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

  /* bind to address */
  if (udt_bind(&conn, result -> ai_addr, result -> ai_addrlen) == -1) {
    fprintf(stderr, "Could not bind socket\n");
    exit(errno);
  }

  freeaddrinfo(result);

  if (hints.ai_socktype == SOCK_STREAM) {

    /* listen for connections */
    if (udt_listen(&conn, BACKLOG) == -1) {
      fprintf(stderr, "Could not listen on socket\n");
      exit(errno);
    } else {
      fprintf(stdout, "Listening on %s\n", PORT);
    }

    /* get a connection */
    if (udt_accept(&conn, NULL, NULL) == -1) {
      fprintf(stderr, "Connection failed\n");
      return 1;
    } else {
      fprintf(stdout, "New connection\n");
    }

  } else {
    fprintf(stdout, "Active on %s\n", PORT);
  }

  /* send, recv filename */
  char filename[BUFFER_SIZE];
  memset(filename, 0, sizeof(filename));
  udt_recv(&conn, filename, BUFFER_SIZE, 0);
  printf("\tFilename: %s\n\n", filename);

  /* send file */
  int filefd = open(filename, O_RDONLY);
  int64_t offset = 0;
  if (filefd < 0) return 2;
  if (udt_sendfile(&conn, filefd, offset, FILE_SIZE, 0) < 0) return 1;
  close(filefd);

  printf("\nClient disconnected\n");

  /* close connection */
  if (udt_close(&conn) == -1) {
    fprintf(stderr, "Could not close socket\n");
    exit(errno);
  }

  return 0;
}
