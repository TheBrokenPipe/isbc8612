#include "usart8251.h"

/*
 * Intel 8251A USART — state machine model.
 *
 * After reset the chip expects a mode word on the control port.
 * If synchronous mode is selected, one or two sync characters follow
 * before the chip becomes operational.  In async mode (used by the
 * iSBC 86/12 sources) the very next control write is a command word.
 *
 * Command word bits:
 *   0  TxEN    Transmitter enable
 *   1  DTR     Data terminal ready (directly drives pin)
 *   2  RxEN    Receiver enable
 *   3  SBRK    Send break
 *   4  ER      Error reset (clears PE/OE/FE)
 *   5  RTS     Request to send (directly drives pin)
 *   6  IR      Internal reset — returns to mode-expect state
 *   7  EH      Enter hunt mode (sync only)
 */

#define CMD_TXEN  0x01
#define CMD_DTR   0x02
#define CMD_RXEN  0x04
#define CMD_IR    0x40

void usart8251_init(usart8251_t *u)
{
    u->state = USART8251_EXPECT_MODE;
    u->mode = 0;
    u->command = 0;
    u->rx_data = 0;
    u->rx_ready = 0;
}

void usart8251_write_data(usart8251_t *u, uint8_t value)
{
    /*
     * Data written to the transmit buffer.  In this emulator the
     * actual output routing is done by the caller (io.c), so the
     * USART model just needs to accept the write.  TxRDY remains
     * asserted since we treat transmission as instantaneous.
     */
    (void) u;
    (void) value;
}

uint8_t usart8251_read_data(usart8251_t *u)
{
    uint8_t value = u->rx_data;
    u->rx_ready = 0;
    return value;
}

void usart8251_write_control(usart8251_t *u, uint8_t value)
{
    switch (u->state) {
    case USART8251_EXPECT_MODE:
        u->mode = value;
        /*
         * Mode word bits 1:0 select the baud rate factor in async mode.
         * 00 = synchronous mode, anything else = async.
         */
        if ((value & 0x03) == 0x00) {
            /* Synchronous mode: expect 1 or 2 sync characters.
             * Bits 7 (SCS) selects single (1) or double (0) sync. */
            u->state = (value & 0x80)
                ? USART8251_EXPECT_SYNC1    /* single sync: one byte */
                : USART8251_EXPECT_SYNC2;   /* double sync: two bytes */
        } else {
            /* Asynchronous mode — ready for command word. */
            u->state = USART8251_OPERATIONAL;
        }
        break;

    case USART8251_EXPECT_SYNC2:
        /* First of two sync bytes consumed. */
        u->state = USART8251_EXPECT_SYNC1;
        break;

    case USART8251_EXPECT_SYNC1:
        /* Last sync byte consumed. */
        u->state = USART8251_OPERATIONAL;
        break;

    case USART8251_OPERATIONAL:
        /* Command word. */
        u->command = value;

        /* Internal reset returns to mode-expect state. */
        if (value & CMD_IR) {
            u->state = USART8251_EXPECT_MODE;
            u->command = 0;
        }
        break;
    }
}

uint8_t usart8251_read_status(const usart8251_t *u, int rx_available)
{
    uint8_t status = 0;

    /*
     * Before the chip is operational (mode not yet loaded), all status
     * bits read as 0.  The ROM init sequence writes mode+command before
     * ever polling status, so this is safe.
     */
    if (u->state != USART8251_OPERATIONAL)
        return 0;

    /* Bit 0: TxRDY — 1 when TxEN is set and the transmit buffer is empty.
     * We model instantaneous transmission so the buffer is always empty. */
    if (u->command & CMD_TXEN)
        status |= 0x01;

    /* Bit 1: RxRDY — 1 when RxEN is set and a received byte is pending. */
    if ((u->command & CMD_RXEN) && (u->rx_ready || rx_available))
        status |= 0x02;

    /* Bit 2: TxEmpty — always 1 (instantaneous transmission). */
    if (u->command & CMD_TXEN)
        status |= 0x04;

    /* Bit 7: DSR — active (we tie DSR input low = asserted). */
    status |= 0x80;

    return status;
}

void usart8251_rx_put(usart8251_t *u, uint8_t value)
{
    u->rx_data = value;
    u->rx_ready = 1;
}

int usart8251_tx_enabled(const usart8251_t *u)
{
    return (u->state == USART8251_OPERATIONAL) && (u->command & CMD_TXEN);
}

int usart8251_rx_enabled(const usart8251_t *u)
{
    return (u->state == USART8251_OPERATIONAL) && (u->command & CMD_RXEN);
}
