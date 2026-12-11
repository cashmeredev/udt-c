#ifndef CORE_H_7KCLGLUV
#define CORE_H_7KCLGLUV

#include "udt.h"

void    handshake_init      (conn_t *);
void    handshake_terminate (conn_t *);

void    connection_close    (conn_t *);

#endif /* end of include guard: CORE_H_7KCLGLUV */
