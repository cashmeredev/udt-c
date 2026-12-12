#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "packet.h"
#include "buffer.h"
#include "core.h"
#include "util.h"

void packet_deserialize(packet_t *packet)
{
    uint32_t *block = &(packet -> header._head0);
    for (int i = 0; i < PACKET_HEADER_SIZE; ++i) {
        *block = ntohl(*block);
        block++;
    }
}

void packet_serialize(packet_t *packet)
{
    uint32_t *block = &(packet -> header._head0);
    for (int i = 0; i < PACKET_HEADER_SIZE; ++i) {
        *block = htonl(*block);
        block++;
    }
}

int packet_new(packet_t *packet, char *buffer, int len)
{
    if (len > sizeof(packet -> data)) return -1;

    memset(packet -> data, 0, sizeof(packet -> data));
    memcpy(packet -> data, buffer, len);
    packet_serialize(packet);

    return len;
}

int packet_new_handshake(packet_t *packet, conn_t *conn)
{
    char buffer[8 * sizeof(uint32_t)];
    uint32_t *p = NULL;
    uint32_t flight_flag_size = 10,
             id = 10,
             req_type = 0,
             cookie = 10;

    packet_clear_header (*packet);
    packet_set_ctrl     (*packet);
    packet_set_type     (*packet, PACKET_TYPE_HANDSHAKE);
    packet_set_timestamp(*packet, 0);
    packet_set_id       (*packet, 0);

    p = (uint32_t *) buffer;
    *p++ = UDT_VERSION;
    *p++ = conn->type;
    *p++ = 0x123123;          /* TODO: Generate random number */
    *p++ = MAX_PACKET_SIZE;
    *p++ = flight_flag_size;
    *p++ = req_type;
    *p++ = id;
    *p++ = cookie;

    p = (uint32_t *) (packet -> data);
    for (int i = 0; i < 8; ++i) {
        *p = htonl(*p);
        p++;
    }

    return packet_new(packet, buffer, sizeof(buffer));
}

void packet_parse(packet_t packet, conn_t *conn)
{
    packet_deserialize(&packet);
    if (packet_is_control(packet)) {                    /* control packet */
        switch (packet_get_type(packet)) {

        case PACKET_TYPE_HANDSHAKE:             /* handshake */
            console_log("packet: handshake");
            if (conn->is_client) {
                handshake_terminate(conn);
                break;
            }
            packet_new_handshake(&packet, conn);
            send_packet_buffer_write(&packet);
            conn->is_connected = true;
            break;

        case PACKET_TYPE_KEEPALIVE:             /* keep-alive */
            console_log("packet: keep alive");
            break;

        case PACKET_TYPE_ACK:                   /* ack */
            console_log("packet: ack");
            break;

        case PACKET_TYPE_NAK:                   /* nak */
            console_log("packet: nak");
            send_file_nak(&packet);
            break;

        case PACKET_TYPE_CONGDELAY:             /* congestion-delay warn */
            console_log("packet: congestion delay");
            break;

        case PACKET_TYPE_SHUTDOWN:              /* shutdown */
            console_log("packet: shutdown");
            conn->is_open      = false;
            conn->is_connected = false;
            break;

        case PACKET_TYPE_ACK2:                  /* ack of ack */
            console_log("packet: ack of ack");
            send_file_done();
            break;

        case PACKET_TYPE_DROPREQ:               /* message drop request */
            console_log("packet: drop request");
            break;

        case PACKET_TYPE_ERRSIG:                /* error signal */
            console_log("packet: error signal");
            break;

        default:                                /* unsupported packet type */
            console_log("packet: unknown");

        }
    } else {                                            /* data packet */

        console_log("packet: data");
        if (recv_file_active()) {
          recv_file_write(&packet);
        }

        else if (packet.header._head1 & 0x80000000 &&
            packet.header._head1 & 0x40000000)      /* solo packet */
            recv_buffer_write(packet.data, PACKET_DATA_SIZE);

        else if (packet.header._head1 & 0x40000000) /* last packet */
            recv_buffer_write(packet.data, PACKET_DATA_SIZE);

        else if (packet.header._head1 & 0x80000000) /* first packet */
            recv_buffer_write(packet.data, -1);

        else                                        /* middle packet */
            recv_buffer_write(packet.data, -1);
    }
    return;
}
