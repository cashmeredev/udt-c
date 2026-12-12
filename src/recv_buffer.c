#include <unistd.h>
#include <stdio.h>
#include <stdbool.h>

#include "packet.h"
#include "buffer.h"
#include <stdlib.h>
#include <time.h>
#include <arpa/inet.h>

#define NAK_MAX_ENTRIES       (PACKET_DATA_SIZE / sizeof(uint32_t))
#define NAK_PACKETS_PER_ROUND 8
#define NAK_REPEAT_MS         1000
#define NAK_IDLE_MS           300
#define DONE_REPEAT           5

static buffer_t          buffer;
static volatile bool     file_mode;
static int file_fd;
static int64_t file_offset;
static int64_t file_size;
static uint32_t file_total;
static uint8_t *file_received;
static volatile uint32_t file_count;
static volatile uint32_t file_max_seen;
static volatile int64_t  file_last_arrival;
static int64_t          *file_last_nak;

static int64_t now_ms(void)
{
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}


int recv_buffer_init()
{
    return buffer_init(&buffer);
}

int recv_buffer_write(char *data, int len)
{
    return buffer_write(&buffer, data, len);
}

int recv_buffer_read(char *data, int len)
{
    return buffer_read(&buffer, data, len);
}

int recv_file_start(int fd, int64_t offset, int64_t size)
{
  file_fd = fd;
  file_offset = offset;
  file_size = size;
  file_total = (size + PACKET_DATA_SIZE -1) / PACKET_DATA_SIZE;
  file_received = calloc(file_total, sizeof(uint8_t));
  if (file_received == NULL) {
    return -1;
  }
  file_last_nak = calloc(file_total, sizeof(int64_t));
  if (file_last_nak == NULL) {
    free(file_received);
    return -1;
  }
  file_count = 0;
  file_max_seen = 0;
  file_last_arrival = now_ms();
  file_mode = true;
  return 0;
}

void recv_file_stop(void)
{
  file_mode = false;
  free(file_received);
  file_received = NULL;
  free(file_last_nak);
  file_last_nak = NULL;
}

void recv_file_write(packet_t *packet)
{
  uint32_t index = (packet->header._head0 & PACKET_MASK_SEQ) - PACKET_SEQ_BASE;
  if (index >= file_total || file_received[index]) {
    return;
  }
  int64_t pos = (int64_t) index * PACKET_DATA_SIZE;
  int64_t length = file_size - pos;
  if (length > PACKET_DATA_SIZE) {
    length = PACKET_DATA_SIZE;
  }

  if (pwrite(file_fd, packet->data, length, file_offset + pos) != length) {
    return;
  }

  file_received[index] = 1;
  file_count++;
  if (index + 1 > file_max_seen) {
    file_max_seen = index + 1;
  }
  file_last_arrival = now_ms();
}

bool recv_file_active(void)
{
  return file_mode;
}

bool recv_file_complete(void)
{
  return file_count >= file_total;
}

void recv_file_send_nak(void)
{
  int64_t now = now_ms();
  uint32_t limit = file_max_seen;
  if (now - file_last_arrival > NAK_IDLE_MS) {
    limit = file_total;
  }

  uint32_t i = 0;
  for (int round = 0; round < NAK_PACKETS_PER_ROUND; round++) {
    uint32_t list[NAK_MAX_ENTRIES];
    int n = 0;

    for (; i < limit && n < (int) NAK_MAX_ENTRIES; i++) {
      if (file_received[i] || now - file_last_nak[i] < NAK_REPEAT_MS) {
        continue;
      }
      file_last_nak[i] = now;
      list[n++] = htonl(i);
    }

    if (n == 0) {
      return;
    }

    packet_t packet;
    packet_clear_header(packet);
    packet_set_ctrl(packet);
    packet_set_type(packet, PACKET_TYPE_NAK);
    packet_new(&packet, (char *) list, n * (int) sizeof(uint32_t));
    send_packet_buffer_write(&packet);
  }
}

void recv_file_send_done(void)
{
  for (int k = 0; k < DONE_REPEAT; k++) {
    packet_t packet;
    packet_clear_header(packet);
    packet_set_ctrl(packet);
    packet_set_type(packet, PACKET_TYPE_ACK2);
    packet_new(&packet, NULL, 0);
    send_packet_buffer_write(&packet);
    usleep(10000);
  }
}

int64_t recv_file_buffer_read(int fd, int64_t *offset, int64_t size,
                              int64_t blocksize)
{
    char data[PACKET_DATA_SIZE];
    int retval = 0;
    int len = 0;
    int read;
    int bytes_to_write;

    if (fd < 0) return -1;

    while (size > 0) {

        read = buffer_read(&buffer, data, PACKET_DATA_SIZE);
        if (read == 0) continue;  /* keep polling until there is data */

        bytes_to_write = (size > PACKET_DATA_SIZE) ? PACKET_DATA_SIZE : size;
        len = pwrite(fd, &data, bytes_to_write, *offset);
        if (len < 1) return len;

        *offset += len;
        retval += len;
        size -= len;
    }

    return retval;
}
