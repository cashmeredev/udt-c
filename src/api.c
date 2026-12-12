#include <sys/socket.h>
#include <unistd.h>
#include <stdbool.h>

#include "udt.h"
#include "core.h"
#include "receiver.h"
#include "sender.h"
#include "util.h"
#include "buffer.h"

int udt_startup() {
    send_buffer_init();
    recv_buffer_init();
    return 0;
}

bool udt_socket(conn_t *conn, af_type af, sock_type type, int protocol)
{
  /* if socket is defined right, we set the connection socket to the socket */
    if (type != SOCK_STREAM && type != SOCK_DGRAM) {
        errno = 5003;  /* bad params */
        return false;
    }
    conn->type = type;

    conn->sock = socket(af, conn->type, 0);
    if (conn->sock < 0) return false;

    int rcvbuf = 8 * 1024 * 1024;
    setsockopt(conn->sock, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));
    return true;
}

int udt_bind (conn_t *conn, sockaddr_t *addr, int len)
{
    int result = 0;

    result = bind(conn->sock, (struct sockaddr *)addr, len);
    if (result == -1) return result;

    conn->is_open = true;
    conn->addrlen = len;
    conn->is_connected = false;
    conn->is_client = false;

    thread_start((thread_worker_t) receiver_start, conn);
    thread_start((thread_worker_t) sender_start,   conn);

    return result;
}

int udt_connect(conn_t *conn, const sockaddr_t *addr, int len)
{
    int result = 0;

    result = connect(conn->sock, (struct sockaddr *)addr, len);
    if (result == -1) return result;

    conn->addr         = *addr;
    conn->addrlen      = len;
    conn->is_open      = true;
    conn->is_connected = false;
    conn->is_client    = true;

    thread_start((thread_worker_t) receiver_start, conn);
    thread_start((thread_worker_t) sender_start,   conn);

    handshake_init(conn);

    while (!conn->is_connected);
    return result;
}

int udt_accept(conn_t *conn, sockaddr_t *addr, int *addr_len)
{
    return accept(conn->sock, addr, (unsigned int *) addr_len);
}

int udt_listen(conn_t *conn, int backlog)
{
    return listen(conn->sock, backlog);
}

int udt_recv(conn_t *conn, char *buffer, int len, int flags)
{
    int num_read;

    do {
        if (conn->is_open == false && conn->is_connected == false)
            return 0;

        num_read = recv_buffer_read(buffer, len);
    } while (num_read == 0);

    return num_read;
}

int udt_send(conn_t *conn, char *buffer, int len, int flags)
{
    if (!conn->is_connected) return -1;
    return send_buffer_write(buffer, len);
}

int udt_close(conn_t *conn)
{
    connection_close(conn);
    while (conn->is_open);
    return close(conn->sock);
}

int64_t udt_recvfile(conn_t *conn, int file, int64_t *offset, int64_t filesize,
                     int blocksize)
{
    if (recv_file_start(file, *offset, filesize) == -1)
        return -1;

    while (!recv_file_complete()) {
        recv_file_send_nak();
        usleep(20000);
    }

    recv_file_stop();
    recv_file_send_done();

    *offset += filesize;
    return filesize;
}

int64_t udt_sendfile(conn_t *conn, int file, int64_t offset, int64_t filesize,
                     int blocksize)
{
    if (!conn->is_connected) return -1;
    if (send_file_start(file, offset, filesize) == -1) return -1;

    int64_t sent = send_file_buffer_write(file, offset, filesize, blocksize);
    bool done = send_file_wait();

    send_file_stop();
    return done ? sent : -1;
}
