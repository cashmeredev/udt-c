#include <string.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <stdio.h>
#include <time.h>

#include "core.h"
#include "sender.h"
#include "buffer.h"
#include "packet.h"

void sender_start (void *arg)
{
    conn_t *conn = (conn_t *) arg;
    packet_t packet;

    while (1) {
        int have = 0;
        if (conn -> is_open == 1)
            have = send_file_next(&packet) || send_packet_buffer_read(&packet);

        if (!have) {
            struct timespec idle = { 0, 50000 };
            nanosleep(&idle, NULL);
            continue;
        }

        send_pace_wait();
        if (sendto(conn -> sock, &packet, sizeof(packet_t), 0,
                   &(conn -> addr), sizeof(sockaddr_t)) <= 0)
            exit(errno);

        /* shutdown message */
        if (packet.header._head0 == 1408)
            conn -> is_open = 0;

        memset(&packet, 0, sizeof(packet_t));
    }
}
