#ifndef ISBC_MEMORY_H
#define ISBC_MEMORY_H

#include "common.h"

typedef struct {
    uint8_t *ram;
    uint32_t ram_size;
    uint8_t rom[ISBC_ROM_MAX];
    uint32_t rom_size;
    uint32_t rom_base;
} isbc_memory_t;

void isbc_memory_init(isbc_memory_t *mem, uint32_t ram_size, uint32_t rom_size);
void isbc_memory_destroy(isbc_memory_t *mem);
uint8_t isbc_memory_read8(void *ctx, uint32_t addr);
uint16_t isbc_memory_read16(void *ctx, uint32_t addr);
void isbc_memory_write8(void *ctx, uint32_t addr, uint8_t value);
void isbc_memory_write16(void *ctx, uint32_t addr, uint16_t value);

#endif
