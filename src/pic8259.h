#ifndef ISBC_PIC8259_H
#define ISBC_PIC8259_H

#include "common.h"

/*
 * Intel 8259A Programmable Interrupt Controller model.
 *
 * The iSBC 86/12 uses the 8259A at ports 0xC0 (port 0) and 0xC2 (port 1).
 *
 * Initialization sequence (triggered by writing ICW1 to port 0):
 *   ICW1 (port 0) → ICW2 (port 1) → [ICW3 if cascade] → [ICW4 if needed]
 *
 * After initialization, port 0 accepts OCW2 (bit 3=0, bit 4=0) or
 * OCW3 (bit 3=1, bit 4=0), and port 1 accepts OCW1 (the interrupt mask).
 *
 * The ROM programs the 8259A as:
 *   ICW1 = 0x13  (edge-triggered, single, ICW4 needed)
 *   ICW2 = 0x10  (vector base = 0x10, so INT 10h-17h)
 *   ICW4 = 0x1F  (auto-EOI, 8086 mode, special fully nested)
 *   OCW1 = 0xFF  (mask all levels)
 */

typedef enum {
    PIC_READY,          /* operational — accepting OCWs */
    PIC_EXPECT_ICW2,
    PIC_EXPECT_ICW3,
    PIC_EXPECT_ICW4
} pic8259_init_state_t;

typedef struct {
    pic8259_init_state_t init_state;
    uint8_t icw1;       /* initialization command word 1 */
    uint8_t icw2;       /* vector base */
    uint8_t icw3;       /* cascade identity */
    uint8_t icw4;       /* mode control */
    uint8_t imr;        /* interrupt mask register (OCW1) */
    uint8_t irr;        /* interrupt request register */
    uint8_t isr;        /* in-service register */
    uint8_t ocw3;       /* last OCW3 written (controls read mode) */
} pic8259_t;

void pic8259_init(pic8259_t *pic);

/* Write to port 0 (even address: ICW1 or OCW2/OCW3). */
void pic8259_write_port0(pic8259_t *pic, uint8_t value);

/* Write to port 1 (odd address: ICW2-4 during init, OCW1 when ready). */
void pic8259_write_port1(pic8259_t *pic, uint8_t value);

/* Read from port 0.  Returns IRR or ISR depending on last OCW3. */
uint8_t pic8259_read_port0(const pic8259_t *pic);

/* Read from port 1.  Returns the interrupt mask register. */
uint8_t pic8259_read_port1(const pic8259_t *pic);

#endif
