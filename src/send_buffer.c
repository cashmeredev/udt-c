#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>
#include <arpa/inet.h>
#include <sys/prctl.h>

#include "buffer.h"
#include "packet.h"

#define NAK_MAX_ENTRIES (PACKET_DATA_SIZE / sizeof(uint32_t))
#define NS_PER_MS       1000000LL
#define DONE_TIMEOUT_MS 120000
#define PERIOD_START_NS 60000.0
#define PERIOD_MIN_NS   2000.0
#define PERIOD_MAX_NS   1000000.0

static buffer_t buffer;

static volatile int      file_fd = -1;
static int64_t           file_offset;
static int64_t           file_size;
static uint32_t          file_total;
static uint8_t          *file_pending;
static uint32_t         *file_queue;
static uint32_t          queue_head;
static uint32_t          queue_tail;
static pthread_mutex_t   queue_mutex = PTHREAD_MUTEX_INITIALIZER;
static volatile bool     file_done;
static volatile int64_t  file_last_nak;

static double            pace_period = PERIOD_START_NS;
static int64_t           pace_next;
static int64_t           pace_last_adjust;
static volatile int64_t  pace_last_loss;
static volatile int64_t  pace_last_decrease;

static int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t) t.tv_sec * 1000000000LL + t.tv_nsec;
}

int send_buffer_init()
{
    return buffer_init(&buffer);
}

int send_packet_buffer_write(packet_t *packet)
{
    return buffer_write_packet(&buffer, packet);
}

int send_packet_buffer_read(packet_t *packet)
{
    return buffer_read_packet(&buffer, packet);
}

int send_file_start(int fd, int64_t offset, int64_t size)
{
    file_offset = offset;
    file_size = size;
    file_total = (size + PACKET_DATA_SIZE - 1) / PACKET_DATA_SIZE;
    file_pending = calloc(file_total, sizeof(uint8_t));
    file_queue = calloc(file_total, sizeof(uint32_t));
    if (file_pending == NULL || file_queue == NULL) {
        free(file_pending);
        free(file_queue);
        return -1;
    }
    queue_head = 0;
    queue_tail = 0;
    file_done = false;
    file_last_nak = now_ns();
    file_fd = fd;
    return 0;
}

void send_file_stop(void)
{
    pthread_mutex_lock(&queue_mutex);
    file_fd = -1;
    free(file_pending);
    free(file_queue);
    file_pending = NULL;
    file_queue = NULL;
    pthread_mutex_unlock(&queue_mutex);
}

static void pace_loss(void)
{
    int64_t now = now_ns();
    pace_last_loss = now;
    if (now - pace_last_decrease > 50 * NS_PER_MS) {
        pace_period *= 1.125;
        if (pace_period > PERIOD_MAX_NS) {
            pace_period = PERIOD_MAX_NS;
        }
        pace_last_decrease = now;
    }
}

void send_file_nak(packet_t *packet)
{
    uint32_t *list = (uint32_t *) packet->data;

    pthread_mutex_lock(&queue_mutex);
    if (file_fd == -1) {
        pthread_mutex_unlock(&queue_mutex);
        return;
    }
    file_last_nak = now_ns();
    for (uint32_t k = 0; k < NAK_MAX_ENTRIES; k++) {
        uint32_t index = ntohl(list[k]);
        if (k > 0 && index == 0) {
            break;
        }
        if (index >= file_total || file_pending[index]) {
            continue;
        }
        file_pending[index] = 1;
        file_queue[queue_tail % file_total] = index;
        queue_tail++;
    }
    pthread_mutex_unlock(&queue_mutex);

    pace_loss();
}

int send_file_next(packet_t *packet)
{
    char data[PACKET_DATA_SIZE];
    uint32_t index;
    int fd;

    pthread_mutex_lock(&queue_mutex);
    if (file_fd == -1 || queue_head == queue_tail) {
        pthread_mutex_unlock(&queue_mutex);
        return 0;
    }
    index = file_queue[queue_head % file_total];
    queue_head++;
    file_pending[index] = 0;
    fd = file_fd;
    pthread_mutex_unlock(&queue_mutex);

    int64_t pos = (int64_t) index * PACKET_DATA_SIZE;
    int64_t length = file_size - pos;
    if (length > PACKET_DATA_SIZE) {
        length = PACKET_DATA_SIZE;
    }
    if (pread(fd, data, length, file_offset + pos) != length) {
        return 0;
    }

    packet_clear_header (*packet);
    packet_set_data     (*packet);
    packet_set_seqnum   (*packet, PACKET_SEQ_BASE + index);
    packet_set_boundary (*packet, PACKET_BOUNDARY_NONE);
    packet_set_order    (*packet, 1);
    packet_set_msgnum   (*packet, 1);
    packet_set_timestamp(*packet, 0x0000051c); /* TODO: calculate time */
    packet_set_id       (*packet, 0x08c42c74); /* TODO: generate an id */

    packet_new(packet, data, (int) length);
    return 1;
}

void send_file_done(void)
{
    file_done = true;
}

bool send_file_wait(void)
{
    struct timespec pause = { 0, 10 * NS_PER_MS };

    while (!file_done && now_ns() - file_last_nak < DONE_TIMEOUT_MS * NS_PER_MS) {
        nanosleep(&pause, NULL);
    }
    return file_done;
}

void send_pace_wait(void)
{
    static __thread bool slack_set;
    if (!slack_set) {
        prctl(PR_SET_TIMERSLACK, 1);
        slack_set = true;
    }

    int64_t now = now_ns();
    if (now - pace_last_adjust >= 10 * NS_PER_MS) {
        if (now - pace_last_loss > 10 * NS_PER_MS && pace_period > PERIOD_MIN_NS) {
            pace_period *= 0.995;
        }
        pace_last_adjust = now;
    }

    pace_next += (int64_t) pace_period;
    if (pace_next < now - 2 * NS_PER_MS) {
        pace_next = now;
    }
    if (pace_next > now) {
        struct timespec t = { pace_next / 1000000000LL, pace_next % 1000000000LL };
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
    }
}

int send_buffer_write(char *data, int len)
{
    packet_t packet;
    int size = 0;
    int seqnum;
    int boundary;
    int retval;
    char *buffer;

    size = len;
    retval = len;
    seqnum = PACKET_SEQ_BASE;  /* TODO: generate random number */
    buffer = data;
    boundary = PACKET_BOUNDARY_START;

    while (len > 0) {
        size = (len > PACKET_DATA_SIZE) ? PACKET_DATA_SIZE : len;
        len -= PACKET_DATA_SIZE;
        boundary |= (len > 0) ? PACKET_BOUNDARY_NONE : PACKET_BOUNDARY_END;

        packet_clear_header (packet);
        packet_set_data     (packet);
        packet_set_seqnum   (packet, seqnum++);
        packet_set_boundary (packet, boundary);
        packet_set_order    (packet, 1);
        packet_set_msgnum   (packet, 1);
        packet_set_timestamp(packet, 0x0000051c); /* TODO: calculate time */
        packet_set_id       (packet, 0x08c42c74); /* TODO: generate an id */

        packet_new(&packet, buffer, size);
        send_packet_buffer_write(&packet);

        buffer += size;
        boundary = PACKET_BOUNDARY_NONE;
    }

    packet_clear_header (packet);
    packet_set_ctrl     (packet);
    packet_set_type     (packet, PACKET_TYPE_ACK);
    packet_set_timestamp(packet, 0x0000051c); /* TODO: calculate time */
    packet_set_id       (packet, 0x08c42c74); /* TODO: generate an id */

    packet_new(&packet, NULL, 0);
    send_packet_buffer_write(&packet);

    return retval;
}

int64_t send_file_buffer_write(int fd, int64_t offset, int64_t size, int64_t blocksize)
{

    packet_t packet;

    int retval;
    int seqnum;
    char buffer[PACKET_DATA_SIZE];
    int boundary;
    int len;
    int bytes_to_read;

    retval 		= 0;
    seqnum 		= PACKET_SEQ_BASE;  /* TODO: generate random number */
    boundary 	= PACKET_BOUNDARY_START;	

    if (fd < 0) return -1;

    while (size > 0)
    {
        bytes_to_read = (size > PACKET_DATA_SIZE) ? PACKET_DATA_SIZE : size;
        len = pread(fd, buffer, bytes_to_read, offset);
        if (len < 0) break;
        retval += len;
        size -= len;

        /* if bytes read is less than the desired, then its EOF */
        if (len < bytes_to_read) {
            size = 0;
        }

        boundary |= (size > 0) ? PACKET_BOUNDARY_NONE : PACKET_BOUNDARY_END;

        packet_clear_header (packet);
        packet_set_data     (packet);
        packet_set_seqnum   (packet, seqnum++);
        packet_set_boundary (packet, boundary);
        packet_set_order    (packet, 1);
        packet_set_msgnum   (packet, 1);
        packet_set_timestamp(packet, 0x0000051c); /* TODO: calculate time */
        packet_set_id       (packet, 0x08c42c74); /* TODO: generate an id */

        packet_new(&packet, buffer, len);
        send_packet_buffer_write(&packet);

        boundary = PACKET_BOUNDARY_NONE;

        offset += len;
    }

    packet_clear_header (packet);
    packet_set_ctrl     (packet);
    packet_set_type     (packet, PACKET_TYPE_ACK);
    packet_set_timestamp(packet, 0x0000051c); /* TODO: calculate time */
    packet_set_id       (packet, 0x08c42c74); /* TODO: generate an id */

    packet_new(&packet, NULL, 0);
    send_packet_buffer_write(&packet);

    return retval;
}
