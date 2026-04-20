#ifndef ISBC_COMMON_H
#define ISBC_COMMON_H

#include <stddef.h>
#include <stdint.h>

#define ISBC_ADDR_SPACE 0x100000u
#define ISBC_ROM_MIN (2u * 1024u)
#define ISBC_ROM_MAX (16u * 1024u)
#define ISBC_RAM_GRANULARITY (2u * 1024u)
#define ISBC_RAM_MIN (32u * 1024u)
#define ISBC_RAM_DEFAULT (64u * 1024u)

typedef struct {
    uint16_t ax;
    uint16_t bx;
    uint16_t cx;
    uint16_t dx;
    uint16_t sp;
    uint16_t bp;
    uint16_t si;
    uint16_t di;
    uint16_t cs;
    uint16_t ds;
    uint16_t es;
    uint16_t ss;
    uint16_t ip;
    uint16_t flags;
} cpu8086_regs_t;

enum {
    FLAG_CF = 0x0001,
    FLAG_PF = 0x0004,
    FLAG_AF = 0x0010,
    FLAG_ZF = 0x0040,
    FLAG_SF = 0x0080,
    FLAG_TF = 0x0100,
    FLAG_IF = 0x0200,
    FLAG_DF = 0x0400,
    FLAG_OF = 0x0800,
};

#endif
