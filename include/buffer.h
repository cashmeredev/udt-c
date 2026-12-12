#ifndef BUFFER_H_IBSOFJRY
#define BUFFER_H_IBSOFJRY

#include <pthread.h>
#include "packet.h"
#include <stdbool.h>

typedef struct _block block_t;
struct _block {
    char *data;
    int len;
    int last;
    block_t *next;
};

typedef struct _packet_block packet_block_t;
struct _packet_block {
    packet_t packet;
    int len;
    packet_block_t *next;
};

typedef struct _buffer buffer_t;
struct _buffer {
    void *first;
    void *last;
    int size;
    pthread_mutex_t mutex;
};

int buffer_init         (buffer_t *);
int send_buffer_init    ();
int recv_buffer_init    ();

int buffer_write        (buffer_t *, char *, int);
int buffer_write_packet (buffer_t *, packet_t *);
int buffer_read         (buffer_t *, char *, int);
int buffer_read_packet  (buffer_t *, packet_t *);

int recv_buffer_write   (char *data, int len);
int recv_buffer_read    (char *data, int len);

int  recv_file_start (int, int64_t, int64_t);
void recv_file_stop  (void);
void recv_file_write (packet_t *);
bool recv_file_active(void);
bool recv_file_complete(void);
void recv_file_send_nak(void);
void recv_file_send_done(void);

int send_buffer_write           (char *data, int len);
int send_packet_buffer_write    (packet_t *);
int send_packet_buffer_read     (packet_t *);

int  send_file_start (int, int64_t, int64_t);
void send_file_stop  (void);
void send_file_nak   (packet_t *);
int  send_file_next  (packet_t *);
void send_file_done  (void);
bool send_file_wait  (void);
void send_pace_wait  (void);

int64_t recv_file_buffer_read   (int, int64_t *, int64_t, int64_t);
int64_t send_file_buffer_write  (int, int64_t, int64_t, int64_t);

int recv_file_start(int, int64_t, int64_t);
void recv_file_stop(void);
void recv_file_write(packet_t *);

#endif /* end of include guard: BUFFER_H_IBSOFJRY */
