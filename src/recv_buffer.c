#include <unistd.h>
#include <stdio.h>
#include <stdbool.h>

#include "packet.h"
#include "buffer.h"
#include <stdlib.h>

static buffer_t          buffer;
static volatile bool     file_mode;
static int file_fd;
static int64_t file_offset;
static int64_t file_size;
static uint32_t file_total;
static uint8_t *file_received;
static volatile uint32_t file_count;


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
  file_count = 0;
  file_mode = true;
  return 0;
}

void recv_file_stop(void)
{
  file_mode = false;
  free(file_received);
  file_received = NULL;
}

void recv_file_write(packet_t *packet)
{
  uint32_t index = (packet->header._head0 & PACKET_MASK_SEQ) - 2142894844;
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
}

bool recv_file_active(void)
{
  return file_mode;
}

bool recv_file_complete(void)
{
  return file_count >= file_total;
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
