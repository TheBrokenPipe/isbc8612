#include "memory.h"

#include <stdlib.h>
#include <string.h>

static uint32_t wrap_addr(uint32_t addr)
{
    return addr & 0xFFFFFu;
}

void isbc_memory_init(isbc_memory_t *mem, uint32_t ram_size, uint32_t rom_size)
{
    memset(mem, 0, sizeof(*mem));
    mem->ram_size = ram_size;
    mem->rom_size = rom_size;
    mem->rom_base = ISBC_ADDR_SPACE - rom_size;
    mem->ram = calloc(1, ram_size);
}

void isbc_memory_destroy(isbc_memory_t *mem)
{
    free(mem->ram);
    mem->ram = NULL;
}

uint8_t isbc_memory_read8(void *ctx, uint32_t addr)
{
    isbc_memory_t *mem = (isbc_memory_t *) ctx;
    addr = wrap_addr(addr);
    if (addr < mem->ram_size)
        return mem->ram[addr];
    if (addr >= mem->rom_base)
        return mem->rom[addr - mem->rom_base];
    return 0xFF;
}

uint16_t isbc_memory_read16(void *ctx, uint32_t addr)
{
    uint16_t lo = isbc_memory_read8(ctx, addr);
    uint16_t hi = isbc_memory_read8(ctx, addr + 1);
    return (uint16_t) (lo | (hi << 8));
}

void isbc_memory_write8(void *ctx, uint32_t addr, uint8_t value)
{
    isbc_memory_t *mem = (isbc_memory_t *) ctx;
    addr = wrap_addr(addr);
    if (addr < mem->ram_size)
        mem->ram[addr] = value;
}

void isbc_memory_write16(void *ctx, uint32_t addr, uint16_t value)
{
    isbc_memory_write8(ctx, addr, (uint8_t) value);
    isbc_memory_write8(ctx, addr + 1, (uint8_t) (value >> 8));
}
