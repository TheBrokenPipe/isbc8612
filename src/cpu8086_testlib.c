#include "cpu8086.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    cpu8086_t cpu;
    uint8_t *ram;
} cpu8086_test_ctx_t;

static uint8_t test_mem_read8(void *ctx, uint32_t addr)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) ctx;
    return t->ram[addr & 0xFFFFFu];
}

static uint16_t test_mem_read16(void *ctx, uint32_t addr)
{
    uint8_t lo = test_mem_read8(ctx, addr);
    uint8_t hi = test_mem_read8(ctx, (addr + 1) & 0xFFFFFu);
    return (uint16_t) (lo | (hi << 8));
}

static void test_mem_write8(void *ctx, uint32_t addr, uint8_t value)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) ctx;
    t->ram[addr & 0xFFFFFu] = value;
}

static void test_mem_write16(void *ctx, uint32_t addr, uint16_t value)
{
    test_mem_write8(ctx, addr, (uint8_t) value);
    test_mem_write8(ctx, (addr + 1) & 0xFFFFFu, (uint8_t) (value >> 8));
}

static uint8_t test_io_read8(void *ctx, uint16_t port)
{
    (void) ctx;
    (void) port;
    return 0xFF;
}

static void test_io_write8(void *ctx, uint16_t port, uint8_t value)
{
    (void) ctx;
    (void) port;
    (void) value;
}

void *cpu8086_test_create(void)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) calloc(1, sizeof(*t));
    if (!t)
        return NULL;
    t->ram = (uint8_t *) calloc(1, ISBC_ADDR_SPACE);
    if (!t->ram) {
        free(t);
        return NULL;
    }
    cpu8086_init(&t->cpu);
    t->cpu.mem_ctx = t;
    t->cpu.io_ctx = t;
    t->cpu.mem_read8 = test_mem_read8;
    t->cpu.mem_read16 = test_mem_read16;
    t->cpu.mem_write8 = test_mem_write8;
    t->cpu.mem_write16 = test_mem_write16;
    t->cpu.io_read8 = test_io_read8;
    t->cpu.io_write8 = test_io_write8;
    return t;
}

void cpu8086_test_destroy(void *opaque)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    if (!t)
        return;
    free(t->ram);
    free(t);
}

void cpu8086_test_clear(void *opaque)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    memset(t->ram, 0, ISBC_ADDR_SPACE);
    cpu8086_init(&t->cpu);
    t->cpu.mem_ctx = t;
    t->cpu.io_ctx = t;
    t->cpu.mem_read8 = test_mem_read8;
    t->cpu.mem_read16 = test_mem_read16;
    t->cpu.mem_write8 = test_mem_write8;
    t->cpu.mem_write16 = test_mem_write16;
    t->cpu.io_read8 = test_io_read8;
    t->cpu.io_write8 = test_io_write8;
}

void cpu8086_test_set_regs(void *opaque, const cpu8086_regs_t *regs)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    t->cpu.regs = *regs;
}

void cpu8086_test_get_regs(void *opaque, cpu8086_regs_t *regs)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    *regs = t->cpu.regs;
}

void cpu8086_test_set_mem8(void *opaque, uint32_t addr, uint8_t value)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    t->ram[addr & 0xFFFFFu] = value;
}

uint8_t cpu8086_test_get_mem8(void *opaque, uint32_t addr)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    return t->ram[addr & 0xFFFFFu];
}

int cpu8086_test_step(void *opaque)
{
    cpu8086_test_ctx_t *t = (cpu8086_test_ctx_t *) opaque;
    return cpu8086_step(&t->cpu);
}
