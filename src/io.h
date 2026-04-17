#ifndef ISBC_IO_H
#define ISBC_IO_H

#include "common.h"

struct isbc_machine;

void isbc_io_poll_console(struct isbc_machine *m);
uint8_t isbc_io_read8(void *ctx, uint16_t port);
void isbc_io_write8(void *ctx, uint16_t port, uint8_t value);

#endif
