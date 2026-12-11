#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <netdb.h>
#include <fcntl.h>
#include <unistd.h>
#include "../include/udt.h"

#define HOST "127.0.0.1"
#define PORT "8000"
#define BUFFER_SIZE 10240
#define FILE_SIZE   (250LL * 1024 * 1024)

int main(int argc, char *argv[])
{
  conn_t conn;
  int             err;
  struct addrinfo hints,
    *result;

  udt_startup();

  /* get address info */
  memset(&hints, 0, sizeof(hints));
  hints.ai_flags = AI_PASSIVE;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  /*hints.ai_socktype = SOCK_STREAM;*/

  if ((err = getaddrinfo(HOST, PORT, &hints, &result)) != 0) {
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
    exit(errno);
  } else {
    fprintf(stderr, "Connected\n");
  }

  freeaddrinfo(result);

  /* get file names */
  char reqfile[BUFFER_SIZE];
  char filename[BUFFER_SIZE];
  if (argc > 0) {
    strcpy(reqfile, argv[1]);
  } else {
    printf("\n\tGet file: ");
    scanf("%s", reqfile);
  }
  if (argc > 1) {
    strcpy(filename, argv[2]);
  } else {
    printf("\tSave as: ");
    scanf("%s", filename);
  }
  udt_send(&conn, reqfile, strlen(reqfile), 0);

  /* recv file */
  int filefd = open(filename, O_WRONLY | O_TRUNC | O_CREAT, 0644);
  int64_t offset = 0;
  if (filefd < -1) return 2;
  if (udt_recvfile(&conn, filefd, &offset, FILE_SIZE, 0) < 0) return 1;
  close(filefd);

  printf("Disconnected\n");

  /* close the connection */
  udt_close(&conn);
  return 0;
}
