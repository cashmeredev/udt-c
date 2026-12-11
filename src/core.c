#include "core.h"
#include "packet.h"
#include "buffer.h"

void handshake_init(conn_t *conn)
{
    packet_t packet;

    packet_new_handshake(&packet, conn);
    send_packet_buffer_write(&packet);
}

void handshake_terminate(conn_t *conn)
{
    conn->is_connected = true;
}

void connection_close(conn_t *conn)
{
    packet_t packet;

    packet_clear_header (packet);
    packet_set_ctrl     (packet);
    packet_set_type     (packet, PACKET_TYPE_SHUTDOWN);

    packet_new(&packet, NULL, 0);
    send_packet_buffer_write(&packet);
}
