#ifndef ISBC_BLC8538_H
#define ISBC_BLC8538_H

#include "common.h"

/*
 * BLC 8538 serial printer interface model.
 *
 * The BLC 8538 board contains 8 Signetics 2651 PCI (Programmable
 * Communication Interface) USARTs.  The BIOS only uses channel 0
 * for a serial printer.
 *
 * Port assignments for channel 0:
 *   0x40  Data register (read/write)
 *   0x41  Status register (read) / sync register (write, not used)
 *   0x42  Mode register 1 & 2 (write sequence)
 *   0x43  Command register (write) / status (read, alternate)
 *
 * Port 0x60 resets all USARTs on the BLC 8538 board.
 *
 * 2651 status register bits used by the BIOS:
 *   bit 0: TxRDY — transmitter ready
 *   bit 7: DSR   — data set ready
 * BIOS checks (status & 0x81) == 0x81 for "printer ready".
 *
 * The BIOS initialization sequence:
 *   out 0x60, 0xFF  — reset all USARTs
 *   out 0x42, 0x4E  — mode register 1: async, 8-bit, no parity, x16
 *   out 0x42, 0x3E  — mode register 2: 9600 baud (internal rate gen)
 *   out 0x43, 0x37  — command: TxEN, DTR, RxEN, RTS
 */

typedef enum {
    BLC_EXPECT_MODE1,
    BLC_EXPECT_MODE2,
    BLC_OPERATIONAL
} blc8538_state_t;

typedef struct {
    blc8538_state_t state;
    uint8_t mode1;      /* mode register 1 */
    uint8_t mode2;      /* mode register 2 */
    uint8_t command;    /* command register */
} blc8538_t;

void blc8538_init(blc8538_t *b);

/* Reset all USARTs (triggered by write to port 0x60). */
void blc8538_reset(blc8538_t *b);

/* Write to the mode register port (0x42). */
void blc8538_write_mode(blc8538_t *b, uint8_t value);

/* Write to the command register port (0x43). */
void blc8538_write_command(blc8538_t *b, uint8_t value);

/* Read the status register (port 0x41).
 * Returns TxRDY and DSR based on command register state. */
uint8_t blc8538_read_status(const blc8538_t *b);

/* Returns nonzero if the transmitter is enabled. */
int blc8538_tx_enabled(const blc8538_t *b);

#endif
