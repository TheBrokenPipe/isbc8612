#ifndef CPU8086_H
#define CPU8086_H

#include "common.h"

typedef uint8_t (*cpu_mem_read8_fn)(void *ctx, uint32_t addr);
typedef uint16_t (*cpu_mem_read16_fn)(void *ctx, uint32_t addr);
typedef void (*cpu_mem_write8_fn)(void *ctx, uint32_t addr, uint8_t value);
typedef void (*cpu_mem_write16_fn)(void *ctx, uint32_t addr, uint16_t value);
typedef uint8_t (*cpu_io_read8_fn)(void *ctx, uint16_t port);
typedef void (*cpu_io_write8_fn)(void *ctx, uint16_t port, uint8_t value);

typedef struct {
    cpu8086_regs_t regs;
    void *mem_ctx;
    void *io_ctx;
    cpu_mem_read8_fn mem_read8;
    cpu_mem_read16_fn mem_read16;
    cpu_mem_write8_fn mem_write8;
    cpu_mem_write16_fn mem_write16;
    cpu_io_read8_fn io_read8;
    cpu_io_write8_fn io_write8;
    int halted;
    uint16_t seg_override;
    int has_seg_override;
    uint8_t rep_prefix;
} cpu8086_t;

void cpu8086_init(cpu8086_t *cpu);
void cpu8086_reset(cpu8086_t *cpu);
int cpu8086_step(cpu8086_t *cpu);

#endif
