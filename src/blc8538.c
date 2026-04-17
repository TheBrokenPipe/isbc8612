#include "blc8538.h"

/*
 * BLC 8538 — Signetics 2651 PCI USART model for the printer port.
 *
 * The 2651 has a two-step mode register programming sequence:
 * after reset, the first write to the mode port sets mode register 1,
 * the second sets mode register 2 (baud rate).  Subsequent mode port
 * writes are ignored until the next reset.
 *
 * Command register bits (2651):
 *   0  TxEN    Transmitter enable
 *   1  DTR     Data terminal ready
 *   2  RxEN    Receiver enable
 *   3  SBRK    Send break
 *   4  ER      Error reset
 *   5  RTS     Request to send
 *   6  Mode    Operating mode (not used here)
 *   7  HUNT    Enter hunt mode
 */

#define CMD_TXEN  0x01
#define CMD_DTR   0x02

void blc8538_init(blc8538_t *b)
{
    b->state = BLC_EXPECT_MODE1;
    b->mode1 = 0;
    b->mode2 = 0;
    b->command = 0;
}

void blc8538_reset(blc8538_t *b)
{
    b->state = BLC_EXPECT_MODE1;
    b->mode1 = 0;
    b->mode2 = 0;
    b->command = 0;
}

void blc8538_write_mode(blc8538_t *b, uint8_t value)
{
    switch (b->state) {
    case BLC_EXPECT_MODE1:
        b->mode1 = value;
        b->state = BLC_EXPECT_MODE2;
        break;
    case BLC_EXPECT_MODE2:
        b->mode2 = value;
        b->state = BLC_OPERATIONAL;
        break;
    case BLC_OPERATIONAL:
        /* Additional mode writes after init are ignored until reset. */
        break;
    }
}

void blc8538_write_command(blc8538_t *b, uint8_t value)
{
    b->command = value;
}

uint8_t blc8538_read_status(const blc8538_t *b)
{
    uint8_t status = 0;

    /*
     * The BIOS checks (status & 0x81) == 0x81:
     *   bit 0: TxRDY — 1 when TxEN is set and transmit buffer is empty
     *   bit 7: DSR   — 1 when DTR handshake is active
     *
     * We model instantaneous transmission and tie DSR to DTR.
     */
    if (b->state == BLC_OPERATIONAL) {
        if (b->command & CMD_TXEN)
            status |= 0x01;    /* TxRDY */
        if (b->command & CMD_DTR)
            status |= 0x80;    /* DSR */
    }

    return status;
}

int blc8538_tx_enabled(const blc8538_t *b)
{
    return (b->state == BLC_OPERATIONAL) && (b->command & CMD_TXEN);
}
