#ifndef ISBC_PIT8253_H
#define ISBC_PIT8253_H

#include "common.h"

/*
 * Intel 8253 Programmable Interval Timer model.
 *
 * The iSBC 86/12 uses the 8253 at ports 0xD0-0xD6:
 *   0xD0  Channel 0 count
 *   0xD2  Channel 1 count
 *   0xD4  Channel 2 count (used for baud rate generation)
 *   0xD6  Command/mode register
 *
 * Command word format:
 *   bits 7:6  SC  — select counter (0-2; 3 is illegal on 8253)
 *   bits 5:4  RW  — 00 = counter latch, 01 = R/W low, 10 = R/W high,
 *                    11 = R/W low then high
 *   bits 3:1  M   — operating mode (0-5)
 *   bit  0    BCD — 0 = binary, 1 = BCD
 */

typedef struct {
    uint16_t count;         /* programmed count value */
    uint16_t latch;         /* latched count for reading */
    uint8_t  mode;          /* operating mode (0-5) */
    uint8_t  bcd;           /* 1 if BCD counting */
    uint8_t  rw_mode;       /* 1=low, 2=high, 3=low-then-high */
    uint8_t  write_phase;   /* 0=low next, 1=high next */
    uint8_t  read_phase;    /* 0=low next, 1=high next */
    uint8_t  latched;       /* 1 if count has been latched */
} pit8253_channel_t;

typedef struct {
    pit8253_channel_t ch[3];
} pit8253_t;

void pit8253_init(pit8253_t *pit);

/* Write to the command register (port offset 6 on the SBC). */
void pit8253_write_command(pit8253_t *pit, uint8_t value);

/* Write to a channel's count register. */
void pit8253_write_count(pit8253_t *pit, int channel, uint8_t value);

/* Read from a channel's count register. */
uint8_t pit8253_read_count(pit8253_t *pit, int channel);

#endif
